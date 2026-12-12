#include "dock.hpp"
#include "../../core/i18n.hpp"

#include "../chat-source.hpp"
#include "../commands.hpp"
#include "../integration.hpp"
#include "../kit.hpp"
#include "../obs-util.hpp"
#include "../overlays.hpp"
#include "../selection-service.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QCheckBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QPainter>
#include <QPixmap>
#include <QProgressBar>
#include <QResizeEvent>
#include <QScrollArea>
#include <QStandardItemModel>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>
#include <iterator>
#include <set>

namespace pbk {

int execDialog(QDialog &dlg);

// Colours shared with the status buttons of the dock (dock.cpp).
namespace {
constexpr const char *kMuted = "#9AA3AE";
constexpr const char *kAccent = "#63BAF2";
constexpr const char *kGood = "#3FBF6A";
constexpr const char *kWarn = "#E8B04B";
constexpr const char *kLine = "#3A3F47";
} // namespace

// A label that shortens its text with "…" to the width it is given (full text in the tooltip).
class ElidedLabel : public QLabel {
public:
	explicit ElidedLabel(QWidget *parent) : QLabel(parent)
	{
		setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
		setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	}
	void setFullText(const QString &t)
	{
		full_ = t;
		setToolTip(t);
		refit();
	}

protected:
	void resizeEvent(QResizeEvent *e) override
	{
		QLabel::resizeEvent(e);
		refit();
	}

private:
	void refit() { QLabel::setText(fontMetrics().elidedText(full_, Qt::ElideRight, std::max(0, width()))); }
	QString full_;
};

// Scroll content that asks for the height its wrapped labels need at the current width. QScrollArea sizes its widget
// from sizeHint() alone, which would squeeze multi-line labels to fewer lines.
class WrapContent : public QWidget {
public:
	using QWidget::QWidget;
	QSize sizeHint() const override
	{
		QSize s = QWidget::sizeHint();
		if (layout() && layout()->hasHeightForWidth() && width() > 0)
			s.setHeight(std::max(s.height(), layout()->totalHeightForWidth(width())));
		return s;
	}

protected:
	void resizeEvent(QResizeEvent *e) override
	{
		QWidget::resizeEvent(e);
		if (e->size().width() != e->oldSize().width())
			updateGeometry(); // the needed height depends on the width
	}
};

// One step of the setup guide: a header (state badge, title, one-line summary) that opens a body.
class StepCard : public QFrame {
public:
	enum class State { Todo, Next, Done, Warn, Optional };

	StepCard(const QString &mark, const QString &title, QWidget *parent) : QFrame(parent), mark_(mark)
	{
		setObjectName("pbkStep");
		auto *v = new QVBoxLayout(this);
		v->setContentsMargins(0, 0, 0, 0);
		v->setSpacing(0);
		header_ = new QPushButton(this);
		header_->setFlat(true);
		header_->setCursor(Qt::PointingHandCursor);
		header_->setMinimumHeight(44);
		header_->setStyleSheet("QPushButton { border: none; background: transparent; text-align: left; }");
		auto *h = new QHBoxLayout(header_);
		h->setContentsMargins(10, 6, 10, 6);
		h->setSpacing(10);
		badge_ = new QLabel(header_);
		badge_->setFixedSize(24, 24);
		badge_->setAlignment(Qt::AlignCenter);
		title_ = new QLabel(title, header_);
		summary_ = new ElidedLabel(header_);
		chevron_ = new QLabel(header_);
		chevron_->setFixedWidth(12);
		for (QLabel *l : {badge_, title_, static_cast<QLabel *>(summary_), chevron_})
			l->setAttribute(Qt::WA_TransparentForMouseEvents);
		h->addWidget(badge_);
		h->addWidget(title_);
		h->addWidget(summary_, 1);
		h->addWidget(chevron_);
		v->addWidget(header_);
		body_ = new QWidget(this);
		bodyLayout_ = new QVBoxLayout(body_);
		bodyLayout_->setContentsMargins(44, 0, 12, 12);
		bodyLayout_->setSpacing(8);
		// What this step takes from the steps above it (shown first, so a change above is visible here).
		uses_ = new QLabel(body_);
		uses_->setWordWrap(true);
		uses_->setTextFormat(Qt::PlainText);
		uses_->setStyleSheet(QString("color: %1; background: rgba(99, 186, 242, 28); border-left: 3px solid %1; "
					     "padding: 4px 8px;")
					     .arg(kAccent));
		uses_->hide();
		bodyLayout_->addWidget(uses_);
		v->addWidget(body_);
		QObject::connect(header_, &QPushButton::clicked, this, [this] { setOpen(!open_); });
		setOpen(false);
		setState(State::Todo, {});
	}

	QVBoxLayout *body() { return bodyLayout_; }
	bool isOpen() const { return open_; }

	// Re-runs the body layout now. A text change in an open body is otherwise not always re-laid out, and a
	// multi-line label stays at its previous height.
	void relayout()
	{
		bodyLayout_->invalidate();
		bodyLayout_->activate();
		layout()->invalidate();
		layout()->activate();
		updateGeometry();
	}

	void setOpen(bool open)
	{
		open_ = open;
		body_->setVisible(open);
		chevron_->setText(open ? "▾" : "▸");
	}

	// "↳ 手順1で決めた対戦シーン：対戦・対戦B": the value taken from an earlier step (empty: hidden).
	void setUses(const QString &text)
	{
		uses_->setText(text);
		uses_->setVisible(!text.isEmpty());
	}
	QString uses() const { return uses_->text(); }

	// Briefly outlines the card: its content changed because of a choice in an earlier step.
	void flash()
	{
		setStyleSheet(QString("QFrame#pbkStep { border: 2px solid %1; border-radius: 8px; "
				      "background: rgba(99, 186, 242, 36); }")
				      .arg(kAccent));
		++flashGen_;
		int gen = flashGen_;
		QTimer::singleShot(1600, this, [this, gen] {
			if (gen == flashGen_)
				setStyleSheet(frameCss_);
		});
	}
	int flashes() const { return flashGen_; }

	// One or two sentences of help at the top of the body.
	QLabel *addHelp(const QString &text)
	{
		auto *l = new QLabel(text, body_);
		l->setWordWrap(true);
		l->setStyleSheet(QString("color: %1;").arg(kMuted));
		bodyLayout_->addWidget(l);
		return l;
	}

	void setState(State s, const QString &summary)
	{
		QString fill = "transparent", ring = "#5A616B", mark = mark_, frame = kLine, summaryColor = kMuted;
		bool dimTitle = false;
		switch (s) {
		case State::Done:
			fill = "#1F6B3A";
			ring = kGood;
			mark = "✓";
			break;
		case State::Next:
			fill = "#16405F";
			ring = kAccent;
			frame = kAccent;
			break;
		case State::Warn:
			fill = "#6B5212";
			ring = kWarn;
			mark = "!";
			frame = kWarn;
			summaryColor = kWarn;
			break;
		case State::Todo:
			dimTitle = true;
			break;
		case State::Optional:
			break;
		}
		badge_->setText(mark);
		badge_->setStyleSheet(QString("QLabel { background: %1; border: 2px solid %2; border-radius: 12px; "
					      "color: #FFFFFF; font-weight: bold; }")
					      .arg(fill, ring));
		QFont f = title_->font();
		f.setBold(s != State::Optional);
		title_->setFont(f);
		title_->setStyleSheet(dimTitle ? QString("color: %1;").arg(kMuted) : QString());
		summary_->setStyleSheet(QString("color: %1;").arg(summaryColor));
		summary_->setFullText(summary);
		frameCss_ = QString("QFrame#pbkStep { border: 1px solid %1; border-radius: 8px; "
				    "background: rgba(255, 255, 255, 8); }")
				    .arg(frame);
		setStyleSheet(frameCss_);
	}
	QString summary() const { return summary_->toolTip(); }

private:
	QString mark_;
	QPushButton *header_;
	QLabel *badge_, *title_, *chevron_;
	ElidedLabel *summary_;
	QWidget *body_;
	QVBoxLayout *bodyLayout_;
	QLabel *uses_;
	QString frameCss_;
	int flashGen_ = 0;
	bool open_ = false;
};

// The line between two steps, with what the lower step takes from the upper one ("↓ 決めた対戦シーンに置く").
// Green once the upper step is done.
class StepLink : public QWidget {
public:
	StepLink(const QString &text, QWidget *parent) : QWidget(parent), text_(text)
	{
		setFixedHeight(22);
		setToolTip(tl("次の手順は、ここで設定した内容を使います。"));
	}
	void setDone(bool done)
	{
		if (done_ != done) {
			done_ = done;
			update();
		}
	}
	QString text() const { return text_; }

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);
		QColor line(done_ ? kGood : "#5A616B");
		// Under the step badges (card border 1 + header margin 10 + half the 24 px badge).
		p.setPen(QPen(line, 2));
		p.drawLine(QPointF(23, 0), QPointF(23, height()));
		p.setPen(QColor(done_ ? kGood : kMuted));
		QFont f = font();
		f.setPointSizeF(f.pointSizeF() * 0.9);
		p.setFont(f);
		p.drawText(QRect(36, 0, width() - 40, height()), Qt::AlignVCenter | Qt::AlignLeft,
			   QFontMetrics(f).elidedText("↓ " + text_, Qt::ElideRight, width() - 40));
	}

private:
	QString text_;
	bool done_ = false;
};

namespace {

struct Placement {
	double x, y, w, h;
};

// Scene templates on the 1920x1080 reference canvas (FB-49 and FB-51).
constexpr Placement kPersonalGame{24, 104, 1576, 886};
constexpr Placement kTournamentGame{176, 108, 1568, 882};
constexpr int kTopRowGap = 16;
constexpr int kRecordX = 1896 - kDefaultRecordWidth;
constexpr int kCounterX = kRecordX - kTopRowGap - kDefaultCounterWidth;
constexpr int kClockX = kCounterX - kTopRowGap - kDefaultClockWidth;
constexpr int kPersonalTitleWidth = kClockX - kTopRowGap - 24;
constexpr double kListIconHeight = 80;

obs_sceneitem_t *findItemOfSource(obs_scene_t *scene, obs_source_t *src)
{
	struct Ctx {
		obs_source_t *src;
		obs_sceneitem_t *found = nullptr;
	} ctx{src};
	obs_scene_enum_items(
		scene,
		[](obs_scene_t *, obs_sceneitem_t *item, void *param) {
			auto *c = static_cast<Ctx *>(param);
			if (obs_sceneitem_get_source(item) == c->src) {
				c->found = item;
				return false;
			}
			return true;
		},
		&ctx);
	return ctx.found;
}

// Adds `src` to `scene` at the preset position unless it is already there (current position is kept).
bool placeItem(obs_scene_t *scene, obs_source_t *src, const Placement &pl, double scale, bool bounds)
{
	if (findItemOfSource(scene, src))
		return false;
	obs_sceneitem_t *item = obs_scene_add(scene, src);
	if (!item)
		return false;
	struct vec2 pos;
	vec2_set(&pos, float(pl.x * scale), float(pl.y * scale));
	obs_sceneitem_set_pos(item, &pos);
	if (bounds) {
		struct vec2 b;
		vec2_set(&b, float(pl.w * scale), float(pl.h * scale));
		obs_sceneitem_set_bounds_type(item, OBS_BOUNDS_SCALE_INNER);
		obs_sceneitem_set_bounds(item, &b);
	} else {
		struct vec2 sc;
		vec2_set(&sc, float(scale), float(scale));
		obs_sceneitem_set_scale(item, &sc);
	}
	return true;
}

// Adds `src` with its `align` corner at (x, y) on the 1920x1080 reference canvas, unless it is already there.
bool placeAnchored(obs_scene_t *scene, obs_source_t *src, double x, double y, uint32_t align, double itemScale,
		   double canvasScale)
{
	if (findItemOfSource(scene, src))
		return false;
	obs_sceneitem_t *item = obs_scene_add(scene, src);
	if (!item)
		return false;
	obs_sceneitem_set_alignment(item, align);
	struct vec2 pos;
	vec2_set(&pos, float(x * canvasScale), float(y * canvasScale));
	obs_sceneitem_set_pos(item, &pos);
	struct vec2 sc;
	vec2_set(&sc, float(itemScale), float(itemScale));
	obs_sceneitem_set_scale(item, &sc);
	return true;
}

std::string uniqueSourceName(const std::string &base)
{
	std::string n = base;
	for (int i = 2;; ++i) {
		obs_source_t *s = obs_get_source_by_name(n.c_str());
		if (!s)
			return n;
		obs_source_release(s);
		n = base + " " + std::to_string(i);
	}
}

obs_source_t *firstOrCreate(const char *typeId, const char *name, obs_data_t *settings)
{
	auto refs = sourcesOfType(typeId);
	if (!refs.empty()) {
		obs_source_t *s = obs_get_source_by_uuid(refs.front().uuid.c_str());
		if (s)
			return s;
	}
	return obs_source_create(typeId, name, settings, nullptr);
}

// Source types that carry a game picture, most likely first (capture devices, then screen capture, then video).
int gameInputRank(const char *id)
{
	static const char *const kOrder[] = {"macos-avcapture", "macos-avcapture-fast", "av_capture_input_v2",
					     "av_capture_input", "dshow_input", "v4l2_input", "decklink-input",
					     "screen_capture", "display_capture", "window_capture", "game_capture",
					     "monitor_capture", "xshm_input", "pipewire-screen-capture-source",
					     "ffmpeg_source", "vlc_source"};
	for (int i = 0; i < int(std::size(kOrder)); ++i)
		if (id && std::strcmp(id, kOrder[i]) == 0)
			return i;
	return -1;
}

std::set<std::string> rawInputIds()
{
	std::set<std::string> ids;
	for (const auto &ref : sourcesOfType(kGameViewId)) {
		obs_source_t *gv = obs_get_source_by_uuid(ref.uuid.c_str());
		if (!gv)
			continue;
		GameViewInfo info = readGameView(gv);
		const std::pair<const std::string &, const std::string &> feeds[] = {
			{info.playerUuid, info.playerName}, {info.player2Uuid, info.player2Name},
			{info.spectatorUuid, info.spectatorName}};
		for (const auto &[uuid, name] : feeds) {
			if (!uuid.empty())
				ids.insert(uuid);
			// The game view falls back to a source of the same name when the saved one is gone (an input
			// deleted and made again): the check looks at that source too, the one actually drawn.
			if (obs_source_t *s = findSource(uuid, name)) {
				if (s != gv)
					ids.insert(uuidOf(s));
				obs_source_release(s);
			}
		}
		obs_source_release(gv);
	}
	return ids;
}

// What the public scenes look like now. The problem texts are those of the scene check (notified as they are).
struct SceneScan {
	std::vector<std::string> battle;       // names of the scenes assigned to 対戦
	std::vector<std::string> battleNoView; // 対戦 scenes without a visible public game view
	int checked = 0;                       // scenes with any assignment
	int directRaw = 0;                     // scene items that show a raw input directly (each counted once)
	QStringList problems;
};

SceneScan scanScenes()
{
	Kit &k = Kit::get();
	SceneScan scan;
	std::set<std::string> rawIds = rawInputIds();
	std::set<obs_sceneitem_t *> directItems; // a nested scene shows the same item in several public scenes
	for (const auto &ref : sourcesOfType(kGameViewId)) {
		obs_source_t *gv = obs_get_source_by_uuid(ref.uuid.c_str());
		if (!gv)
			continue;
		GameViewInfo info = readGameView(gv);
		obs_source_t *raw = gameViewRawSource(gv);
		if (!raw)
			scan.problems << QString(tl("「%1」の入力参照がありません")).arg(QString::fromStdString(ref.name));
		obs_source_release(raw);
		if (!info.nameRect.set)
			scan.problems << QString(tl("「%1」名前の領域未設定")).arg(QString::fromStdString(ref.name));
		obs_source_release(gv);
	}
	for (const auto &sc : listScenes()) {
		SceneRole role = k.roleOfScene(sc.uuid);
		if (role == SceneRole::None)
			continue;
		++scan.checked;
		if (role == SceneRole::Battle)
			scan.battle.push_back(sc.name);
		obs_source_t *sceneSrc = obs_get_source_by_uuid(sc.uuid.c_str());
		if (!sceneSrc)
			continue;
		bool hasView = false;
		walkVisibleItems(sceneSrc, [&](obs_sceneitem_t *item, obs_source_t *src, const std::vector<std::string> &path) {
			const char *id = obs_source_get_unversioned_id(src);
			if (id && std::string(id) == kGameViewId)
				hasView = true;
			if (rawIds.count(uuidOf(src))) {
				QString where = QString::fromStdString(sc.name);
				for (const auto &p : path)
					where += " ▸ " + QString::fromStdString(p);
				scan.problems << QString(tl("元映像の直接配置：%1 に「%2」")).arg(where, QString::fromStdString(nameOf(src)));
				directItems.insert(item);
			}
		});
		if (!hasView && role == SceneRole::Battle) {
			scan.battleNoView.push_back(sc.name);
			scan.problems << QString(tl("対戦シーン「%1」に公開用ゲーム映像がありません")).arg(QString::fromStdString(sc.name));
		}
		obs_source_release(sceneSrc);
	}
	if (scan.checked == 0)
		scan.problems << tl("シーン割当がありません");
	scan.directRaw = static_cast<int>(directItems.size());
	return scan;
}

QString joinNames(const std::vector<std::string> &names)
{
	QStringList l;
	for (const auto &n : names)
		l << QString::fromStdString(n);
	return l.join(tl("・"));
}

QPushButton *primaryButton(const QString &text, QWidget *parent)
{
	auto *b = new QPushButton(text, parent);
	b->setMinimumHeight(32);
	b->setStyleSheet(QString("QPushButton { background: #2D6FA3; border: 1px solid %1; border-radius: 6px; color: #FFFFFF; "
				 "font-weight: bold; padding: 4px 14px; } QPushButton:hover { background: #3580BA; } "
				 "QPushButton:pressed { background: #245B86; } QPushButton:disabled { background: transparent; "
				 "color: #7D8590; border-color: #4A5058; }")
				 .arg(kAccent));
	return b;
}

QLabel *sectionLabel(const QString &text, QWidget *parent)
{
	auto *l = new QLabel(text, parent);
	l->setStyleSheet(QString("color: %1; font-weight: bold; padding-top: 6px;").arg(kMuted));
	return l;
}

} // namespace

SetupTab::SetupTab(QWidget *parent) : QWidget(parent)
{
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	outer->addWidget(scroll);
	auto *body = new WrapContent(scroll);
	scroll->setWidget(body);
	auto *layout = new QVBoxLayout(body);
	layout->setSpacing(8);

	// Progress: how much is left, and what to do next.
	auto *head = new QFrame(body);
	head->setObjectName("pbkProgress");
	head->setStyleSheet(QString("QFrame#pbkProgress { border: 1px solid %1; border-radius: 8px; "
				    "background: rgba(255, 255, 255, 14); }")
				    .arg(kLine));
	auto *hv = new QVBoxLayout(head);
	hv->setContentsMargins(12, 10, 12, 10);
	hv->setSpacing(6);
	progressTitle_ = new QLabel(head);
	QFont tf = progressTitle_->font();
	tf.setBold(true);
	tf.setPointSizeF(tf.pointSizeF() * 1.15);
	progressTitle_->setFont(tf);
	progress_ = new QProgressBar(head);
	progress_->setRange(0, 3);
	progress_->setTextVisible(false);
	progress_->setFixedHeight(6);
	progressNext_ = new QLabel(head);
	progressNext_->setWordWrap(true);
	hv->addWidget(progressTitle_);
	hv->addWidget(progress_);
	hv->addWidget(progressNext_);
	layout->addWidget(head);

	// Only shown when there is more than one public game view (for example one per station).
	gameViewRow_ = new QWidget(body);
	auto *gvr = new QHBoxLayout(gameViewRow_);
	gvr->setContentsMargins(0, 0, 0, 0);
	gameView_ = new QComboBox(gameViewRow_);
	gvr->addWidget(new QLabel(tl("設定する公開用ソース"), gameViewRow_));
	gvr->addWidget(gameView_, 1);
	layout->addWidget(gameViewRow_);

	layout->addWidget(sectionLabel(tl("はじめに行う設定（上から順に）"), body));
	// Steps follow one another closely, joined by a line that says what the lower step takes from the upper one.
	auto *stepBox = new QVBoxLayout();
	stepBox->setSpacing(0);
	layout->addLayout(stepBox);
	auto addStep = [&](const QString &title, const QString &link = QString()) {
		if (!link.isEmpty()) {
			auto *l = new StepLink(link, body);
			links_.push_back(l);
			stepBox->addWidget(l);
		}
		auto *card = new StepCard(QString::number(steps_.size() + 1), title, body);
		steps_.push_back(card);
		stepBox->addWidget(card);
		return card;
	};

	// 1. A battle scene from one of the templates (FB-39).
	StepCard *s1 = addStep(tl("対戦シーンを作る"));
	s1->addHelp(tl(
		"配信者用は企画名・タイマー・勝敗・コメント欄、大会用はスコアボードを配置します。位置やサイズは OBS のプレビューで調整できます。"));
	auto *prow = new QHBoxLayout();
	personalSceneBtn_ = primaryButton(tl("配信者用のシーンを作る"), body);
	tournamentSceneBtn_ = new QPushButton(tl("大会用のシーンを作る"), body);
	prow->addWidget(personalSceneBtn_);
	prow->addWidget(tournamentSceneBtn_);
	prow->addStretch();
	s1->body()->addLayout(prow);
	placeResult_ = new QLabel(body);
	placeResult_->setWordWrap(true);
	placeResult_->setTextInteractionFlags(Qt::TextSelectableByMouse);
	s1->body()->addWidget(placeResult_);

	// 2. Which OBS source carries the game.
	StepCard *s3 = addStep(tl("ゲーム映像を選ぶ"), tl("選んだ入力を対戦シーンの公開用ゲーム映像に使います。"));
	s3->addHelp(tl(
		"Switch の入力を選びます。入力の追加は OBS の［ソース］→［＋］から行います（映像キャプチャデバイス、メディアソースなど）。大会では左選手の入力を選びます。"));
	player_ = new QComboBox(body);
	auto *pform = new QFormLayout();
	pform->setRowWrapPolicy(QFormLayout::WrapLongRows);
	pform->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	pform->addRow(tl("ゲームの映像"), player_);
	s3->body()->addLayout(pform);
	inputHint_ = new QLabel(body);
	inputHint_->setWordWrap(true);
	inputHint_->setStyleSheet(QString("color: %1;").arg(kWarn));
	inputHint_->setVisible(false);
	s3->body()->addWidget(inputHint_);
	auto *srow = new QHBoxLayout();
	suggestLabel_ = new QLabel(body);
	suggestLabel_->setWordWrap(true);
	suggestBtn_ = primaryButton(tl("これを使う"), body);
	srow->addWidget(suggestLabel_, 1);
	srow->addWidget(suggestBtn_);
	s3->body()->addLayout(srow);

	// Name mosaic areas (optional, FB-33: only a personal stream hides names; shown under 「必要なときだけ」):
	// measured defaults, adjusted only when the capture differs.
	nameCard_ = new StepCard(tl("＋"), tl("名前を隠す（個人配信）"), body);
	StepCard *s4 = nameCard_;
	s4->addHelp(tl("相手の名前欄は設定済みです。位置がずれる場合は［合わせる］で調整してください。"));
	auto *areas = new QGridLayout();
	areas->setHorizontalSpacing(8);
	areas->setVerticalSpacing(4);
	for (int i = 0; i < kNameAreaCount; ++i) {
		areaOn_[i] = new QCheckBox(QString::fromUtf8(tl(nameAreaDef(i).label)), body);
		areaBtn_[i] = new QPushButton(tl("合わせる"), body);
		areaState_[i] = new QLabel(body);
		areaState_[i]->setStyleSheet(QString("color: %1;").arg(kMuted));
		areas->addWidget(areaOn_[i], i, 0);
		areas->addWidget(areaState_[i], i, 1);
		areas->addWidget(areaBtn_[i], i, 2);
	}
	areas->setColumnStretch(0, 1);
	areaOn_[0]->setEnabled(false); // the preview plate is always hidden while the mosaic is on
	areaOn_[0]->setToolTip(tl("選出画面の名前は、名前モザイクがオンの間は必ず隠します"));
	nameRectBtn_ = areaBtn_[0];
	s4->body()->addLayout(areas);
	auto *nrow = new QHBoxLayout();
	auto *resetAreas = new QPushButton(tl("すべて初期位置に戻す"), body);
	nrow->addStretch();
	nrow->addWidget(resetAreas);
	s4->body()->addLayout(nrow);
	nameHint_ = new QLabel(body);
	nameHint_->setWordWrap(true);
	nameHint_->setStyleSheet(QString("color: %1;").arg(kWarn));
	s4->body()->addWidget(nameHint_);

	// 3. Final check of the public scenes.
	StepCard *s5 = addStep(tl("配信に出る映像を確かめる"), tl("ここまでの設定で、配信に出る映像を点検します"));
	s5->addHelp(tl(
		"対戦シーンを自動で点検します。元映像が直接表示されている場合は、OBS の［ソース］で目のアイコンを押して非表示にします。"));
	checkResult_ = new QLabel(body);
	checkResult_->setTextFormat(Qt::PlainText);
	checkResult_->setWordWrap(true);
	checkResult_->setTextInteractionFlags(Qt::TextSelectableByMouse);
	s5->body()->addWidget(checkResult_);
	auto *pv = new QHBoxLayout();
	auto *checkBtn = new QPushButton(tl("もう一度点検"), body);
	pv->addWidget(checkBtn);
	pv->addStretch();
	s5->body()->addLayout(pv);
	connect(resetAreas, &QPushButton::clicked, this, &SetupTab::resetNameAreas);
	for (int i = 1; i < kNameAreaCount; ++i)
		connect(areaOn_[i], &QCheckBox::toggled, this, [this, i](bool on) {
			if (loading_)
				return;
			obs_source_t *gv = currentGameView();
			if (!gv)
				return;
			GameViewInfo info = readGameView(gv);
			info.extraOn[size_t(i - 1)] = on;
			writeGameView(gv, info);
			obs_source_release(gv);
			emit Kit::get().events->protectionChanged();
			commands::scheduleCollectionSave();
			reload();
		});

	// Optional settings: collapsed until needed.
	layout->addWidget(sectionLabel(tl("必要なときだけ"), body));
	rolesCard_ = new StepCard(tl("＋"), tl("シーンの用途（自分で作ったシーンを使う）"), body);
	rolesCard_->addHelp(
		tl("自分で作った対戦シーンは、用途を［対戦］に設定し、OBS で［公開用ゲーム映像］を追加します。"));
	roles_ = new QTableWidget(0, 2, body);
	roles_->setHorizontalHeaderLabels({tl("OBS のシーン"), tl("用途")});
	roles_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
	roles_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	roles_->verticalHeader()->setVisible(false);
	roles_->setWordWrap(false);
	roles_->setStyleSheet("QComboBox { height: 1em; min-height: 0px; padding-top: 2px; padding-bottom: 2px; }");
	roles_->setSelectionMode(QAbstractItemView::NoSelection);
	roles_->setFocusPolicy(Qt::NoFocus);
	roles_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	rolesCard_->body()->addWidget(roles_);
	layout->addWidget(rolesCard_);
	layout->addWidget(nameCard_);

	coverCard_ = new StepCard(tl("＋"), tl("選択カバー"), body);
	coverCard_->addHelp(tl(
		"ゲーム枠全体と技選択欄に別々の画像や動画を設定できます。素材は枠いっぱいに表示され、動画は無音でループします。"));
	auto *mask = new QHBoxLayout();
	scope_ = new QComboBox(body);
	scope_->addItem(tl("ゲーム枠全体"), "full");
	scope_->addItem(tl("技選択欄だけ"), "fixed");
	selRectBtn_ = new QPushButton(tl("範囲を調整"), body);
	mask->addWidget(new QLabel(tl("隠す範囲"), body));
	mask->addWidget(scope_, 1);
	mask->addWidget(selRectBtn_);
	coverCard_->body()->addLayout(mask);
	auto *trow = new QHBoxLayout();
	auto *coverFilesBtn = new QPushButton(tl("画像・動画を設定…"), body);
	auto *testBtn = new QPushButton(tl("見え方を試す"), body);
	trow->addWidget(coverFilesBtn);
	trow->addWidget(testBtn);
	trow->addStretch();
	coverCard_->body()->addLayout(trow);
	layout->addWidget(coverCard_);

	spectatorCard_ = new StepCard(tl("＋"), tl("大会の映像入力（左・右・観戦）"), body);
	spectatorCard_->addHelp(tl(
		"配信用OBSの［ソース］に左右の選手映像を追加し、ここで割り当てます。観戦映像は、取り込める場合に追加します。"));
	tournamentLeft_ = new QComboBox(body);
	player2_ = new QComboBox(body);
	spectator_ = new QComboBox(body);
	view_ = new QComboBox(body);
	for (Feed f : {Feed::Player, Feed::Player2, Feed::Spectator})
		view_->addItem(feedLabel(f), feedKey(f));
	auto *vform = new QFormLayout();
	vform->setRowWrapPolicy(QFormLayout::WrapLongRows);
	vform->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	vform->addRow(tl("左の選手の画面"), tournamentLeft_);
	vform->addRow(tl("右の選手の画面"), player2_);
	vform->addRow(tl("観戦の画面"), spectator_);
	vform->addRow(tl("配信に使う映像"), view_);
	spectatorCard_->body()->addLayout(vform);
	spectatorCard_->addHelp(tl("［選出一覧］の読み取り方を［大会：左右の選手の画面から読む］にすると、配信する映像を切り替えても左右の選出を読み取り続けます。"));
	auto *viewHelp = new QLabel(tl("名前モザイクとカバーは、映像を切り替えても同じ位置に適用されます。"), body);
	viewHelp->setWordWrap(true);
	viewHelp->setStyleSheet(QString("color: %1;").arg(kMuted));
	spectatorCard_->body()->addWidget(viewHelp);
	layout->addWidget(spectatorCard_);

	listCard_ = new StepCard(tl("＋"), tl("選出一覧（相手・味方のポケモン）"), body);
	listCard_->addHelp(tl("シングル・ダブルの見せ合いから両チームの6匹を表示します。日本語以外のゲーム画面にも試験対応しています。"));
	listEnable_ = new QCheckBox(tl("選出一覧を自動表示"), body);
	listCard_->body()->addWidget(listEnable_);
	auto *lform = new QFormLayout();
	lform->setRowWrapPolicy(QFormLayout::WrapLongRows);
	lform->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	listMode_ = new QComboBox(body);
	listMode_->addItem(tl("個人配信：自分の画面から読む"), false);
	listMode_->addItem(tl("大会：左右の選手の画面から読む"), true);
	oppArrange_ = new QComboBox(body);
	ownArrange_ = new QComboBox(body);
	lform->addRow(tl("読み取り方"), listMode_);
	// What the chosen mode shows in which source and what it needs (FB-34), kept current in updateSteps().
	listModeHelp_ = new QLabel(body);
	listModeHelp_->setWordWrap(true);
	listModeHelp_->setStyleSheet(QString("color: %1;").arg(kMuted));
	lform->addRow(QString(), listModeHelp_);
	lform->addRow(tl("相手の並べ方"), oppArrange_);
	lform->addRow(tl("味方の並べ方"), ownArrange_);
	listCard_->body()->addLayout(lform);
	auto *lrow = new QHBoxLayout();
	auto *areaBtn = new QPushButton(tl("ゲーム画面の範囲を合わせる"), body);
	auto *checkListBtn = new QPushButton(tl("判定位置を確認"), body);
	lrow->addWidget(areaBtn);
	lrow->addWidget(checkListBtn);
	listCard_->body()->addLayout(lrow);
	listStatus_ = new QLabel(body);
	listStatus_->setWordWrap(true);
	listStatus_->setStyleSheet(QString("color: %1;").arg(kMuted));
	listCard_->body()->addWidget(listStatus_);
	layout->addWidget(listCard_);

	keysCard_ = new StepCard(tl("＋"), tl("キーの割り当て"), body);
	keysCard_->addHelp(tl("OBS の［設定］→［ホットキー］で「対戦配信」を検索します。"));
	layout->addWidget(keysCard_);

	aboutCard_ = new StepCard(tl("＋"), tl("このプラグインについて"), body);
	aboutCard_->addHelp(QString(tl("チャンピオンズ対戦配信キット %1")).arg(QStringLiteral(PLUGIN_VERSION)));
	aboutCard_->addHelp(tl("任天堂・株式会社ポケモン・ゲームフリーク・クリーチャーズとは関係のない、非公式のファン製ツールです。"
			    "ゲームの画像・ロゴ・フォントは使っていません。"));
	aboutCard_->addHelp(tl("Ko-fi の支援は開発と検証機材に使います。"));
	auto *arow = new QHBoxLayout();
	auto *support = new QPushButton(tl("開発を支援する（Ko-fi）"), body);
	connect(support, &QPushButton::clicked, this,
		[] { QDesktopServices::openUrl(QUrl(QStringLiteral("https://ko-fi.com/turzzy"))); });
	arow->addWidget(support);
	arow->addStretch();
	aboutCard_->body()->addLayout(arow);
	layout->addWidget(aboutCard_);
	layout->addStretch();

	connect(listEnable_, &QCheckBox::toggled, this, [this] { writeSelection(); });
	for (QComboBox *c : {listMode_, oppArrange_, ownArrange_})
		connect(c, &QComboBox::currentIndexChanged, this, [this] { writeSelection(); });
	connect(areaBtn, &QPushButton::clicked, this, [this] {
		obs_source_t *gv = currentGameView();
		SelectionSettings s = SelectionService::get().settings();
		// The range is set on the screen the lists are read from (the left player's input; in 大会 without it,
		// the spectator's), not on the input that is on air now: with the spectator on air the operator would
		// otherwise adjust a picture that is never read. The range is shared by both players' screens.
		obs_source_t *raw = nullptr;
		if (gv) {
			GameViewInfo info = readGameView(gv);
			if (info.feedSet(Feed::Player))
				raw = findSource(info.playerUuid, info.playerName);
			else if (s.bothSix && info.feedSet(Feed::Spectator))
				raw = findSource(info.spectatorUuid, info.spectatorName);
			if (!raw)
				raw = gameViewRawSource(gv);
		}
		obs_source_release(gv);
		if (!raw) {
			listStatus_->setText(tl("先に「ゲーム映像を選ぶ」で映像を選んでください。"));
			return;
		}
		NormRect init{true, s.area.x, s.area.y, s.area.w, s.area.h};
		RectDialog dlg(QString(tl("ゲーム画面の範囲（黒い帯や枠を除いた部分）：%1")).arg(QString::fromStdString(nameOf(raw))),
			       uuidOf(raw), init, this);
		obs_source_release(raw);
		if (execDialog(dlg) != QDialog::Accepted)
			return;
		NormRect r = dlg.value();
		s.areaSet = r.set;
		s.area = r.set ? sel::Area{r.x, r.y, r.w, r.h} : sel::Area{};
		SelectionService::get().setSettings(s);
		// Re-confirming the position always starts over, even with the same values.
		SelectionService::get().inputReset(tl("位置を合わせ直したため一覧を消去しました"));
		commands::scheduleCollectionSave();
		reload();
	});
	connect(checkListBtn, &QPushButton::clicked, this, [this] {
		QString summary;
		QImage img = checkImage(&summary);
		QDialog dlg(this);
		dlg.setWindowTitle(tl("判定位置を確認（手元だけ・保存しません）"));
		auto *l = new QVBoxLayout(&dlg);
		auto *pic = new QLabel(&dlg);
		if (img.isNull())
			pic->setText(summary);
		else
			pic->setPixmap(QPixmap::fromImage(img.scaled(960, 540, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
		l->addWidget(pic);
		auto *legend = new QLabel(tl("水色：相手のアイコン　緑：自分のアイコン　桃色：選出順　赤：名前欄（文字認識のみ）　黄：ゲーム画面の範囲\n") +
					  summary,
					  &dlg);
		legend->setWordWrap(true);
		l->addWidget(legend);
		auto *bb = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
		connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
		l->addWidget(bb);
		execDialog(dlg);
	});

	connect(gameView_, &QComboBox::currentIndexChanged, this, [this] {
		if (!loading_)
			reload();
	});
	connect(player_, &QComboBox::currentIndexChanged, this, [this] { writeInputs(); });
	connect(tournamentLeft_, &QComboBox::currentIndexChanged, this, [this](int index) {
		if (!loading_)
			player_->setCurrentIndex(index);
	});
	connect(player2_, &QComboBox::currentIndexChanged, this, [this] { writeInputs(); });
	connect(spectator_, &QComboBox::currentIndexChanged, this, [this] { writeInputs(); });
	connect(view_, &QComboBox::currentIndexChanged, this, [this] { writeInputs(); });
	connect(scope_, &QComboBox::currentIndexChanged, this, [this] { writeInputs(); });
	connect(personalSceneBtn_, &QPushButton::clicked, this, [this] { createScene(false); });
	connect(tournamentSceneBtn_, &QPushButton::clicked, this, [this] { createScene(true); });
	connect(checkBtn, &QPushButton::clicked, this, &SetupTab::runSceneCheck);
	connect(suggestBtn_, &QPushButton::clicked, this, [this] {
		int i = player_->findData(QString::fromStdString(suggestUuid_));
		if (i > 0)
			player_->setCurrentIndex(i); // writeInputs() saves it
	});

	// area: -1 the selection cover range, 0.. a name mosaic area.
	auto editRect = [this](int area) {
		obs_source_t *gv = currentGameView();
		if (!gv)
			return;
		GameViewInfo info = readGameView(gv);
		obs_source_t *raw = gameViewRawSource(gv);
		if (!raw) {
			obs_source_release(gv);
			return;
		}
		const bool selection = area < 0;
		RectDialog dlg(selection ? QString(tl("技選択欄を隠す範囲")) : QString::fromUtf8(tl(nameAreaDef(area).label)),
			       uuidOf(raw), selection ? info.selectionRect : info.area(area), this,
			       selection ? NormRect{} : nameAreaDef(area).rect);
		obs_source_release(raw);
		if (execDialog(dlg) == QDialog::Accepted) {
			if (selection)
				info.selectionRect = dlg.value();
			else if (area == 0)
				info.nameRect = dlg.value();
			else
				info.extra[size_t(area - 1)] = dlg.value();
			writeGameView(gv, info);
			emit Kit::get().events->protectionChanged();
			commands::scheduleCollectionSave();
		}
		obs_source_release(gv);
		reload();
		showCheck(false);
	};
	for (int i = 0; i < kNameAreaCount; ++i)
		connect(areaBtn_[i], &QPushButton::clicked, this, [editRect, i] { editRect(i); });
	connect(selRectBtn_, &QPushButton::clicked, this, [editRect] { editRect(-1); });

	connect(coverFilesBtn, &QPushButton::clicked, this, [this] {
		if (obs_source_t *gv = currentGameView()) {
			obs_frontend_open_source_properties(gv);
			obs_source_release(gv);
		}
	});
	connect(testBtn, &QPushButton::clicked, this, [this] {
		obs_source_t *gv = currentGameView();
		if (!gv)
			return;
		std::string uuid = uuidOf(gv);
		obs_source_release(gv);
		QDialog dlg(this);
		dlg.setWindowTitle(tl("選択カバーを試す（配信には影響しません）"));
		dlg.resize(900, 360);
		auto *l = new QVBoxLayout(&dlg);
		auto *h = new QHBoxLayout();
		auto make = [&](SelectionScope scope, const QString &caption) {
			auto *col = new QVBoxLayout();
			col->addWidget(new QLabel(caption, &dlg));
			auto *d = new ObsDisplay(&dlg);
			d->setSource(ObsDisplay::Mode::Processed, uuid);
			RenderOverride ov{ManualState{Kit::get().manual.get().name, true}, scope};
			d->setOverride(ov);
			col->addWidget(d, 1);
			h->addLayout(col, 1);
		};
		make(SelectionScope::Fixed, tl("技選択欄だけ"));
		make(SelectionScope::Full, tl("ゲーム枠全体"));
		l->addLayout(h, 1);
		auto *bb = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
		connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
		l->addWidget(bb);
		execDialog(dlg);
	});

	auto *refresh = new QTimer(this);
	refresh->setInterval(2000);
	// The raw input is hidden with OBS's own eye icon: notice scene changes made in OBS without a button.
	connect(refresh, &QTimer::timeout, this, [this] {
		if (scanScenes().problems != shownProblems_)
			showCheck(false);
	});
	refresh->start();
	// A capture device or media source added while this tab is open appears without switching tabs.
	sourcesChanged_ = new QTimer(this);
	sourcesChanged_->setSingleShot(true);
	sourcesChanged_->setInterval(300);
	connect(sourcesChanged_, &QTimer::timeout, this, &SetupTab::reload);
	watchSourceList(sourcesChanged_);
	reload();
	showCheck(false);
}

SetupTab::~SetupTab()
{
	unwatchSourceList(sourcesChanged_);
}

QString SetupTab::inputsReport() const
{
	QStringList rows;
	rows << QString("enabled=%1").arg(player_->isEnabled() ? 1 : 0);
	rows << "current=" + player_->currentText();
	for (int i = 0; i < player_->count(); ++i)
		rows << "item=" + player_->itemText(i);
	rows << "hint=" + inputHint_->text();
	return rows.join("\n");
}

void SetupTab::resetNameAreas()
{
	obs_source_t *gv = currentGameView();
	if (!gv)
		return;
	GameViewInfo info = readGameView(gv);
	info.nameRect = nameAreaDef(0).rect;
	for (int i = 1; i < kNameAreaCount; ++i) {
		info.extra[size_t(i - 1)] = nameAreaDef(i).rect;
		info.extraOn[size_t(i - 1)] = true;
	}
	writeGameView(gv, info);
	obs_source_release(gv);
	emit Kit::get().events->protectionChanged();
	commands::scheduleCollectionSave();
	reload();
}

QString SetupTab::stepsReport() const
{
	QStringList states, open;
	for (size_t i = 0; i < steps_.size(); ++i) {
		states << QString::fromStdString(i < stepState_.size() ? stepState_[i] : std::string("?"));
		if (steps_[i]->isOpen())
			open << QString::number(i + 1);
	}
	QStringList rows;
	rows << "steps=" + states.join(",");
	rows << "open=" + open.join(",");
	rows << "progress=" + QString("%1/%2").arg(progress_->value()).arg(progress_->maximum());
	rows << "title=" + progressTitle_->text();
	rows << "suggest=" + (suggestBtn_->isVisible() || !suggestUuid_.empty() ? suggestLabel_->text() : QString());
	QStringList uses, links, flashes, areas;
	for (StepCard *c : steps_) {
		uses << c->uses();
		flashes << QString::number(c->flashes());
	}
	for (StepLink *l : links_)
		links << l->text();
	for (int i = 0; i < kNameAreaCount; ++i)
		areas << QString("%1:%2:%3").arg(nameAreaDef(i).key).arg(areaOn_[i]->isChecked() ? 1 : 0).arg(areaState_[i]->text());
	rows << "uses=" + uses.join("|");
	rows << "links=" + links.join("|");
	rows << "flashes=" + flashes.join(",");
	rows << "areas=" + areas.join(",");
	rows << "names=" + nameCard_->summary();
	return rows.join("\n");
}

obs_source_t *SetupTab::currentGameView() const
{
	std::string uuid = gameView_->currentData().toString().toStdString();
	return uuid.empty() ? nullptr : obs_get_source_by_uuid(uuid.c_str());
}

void SetupTab::reload()
{
	if (loading_)
		return; // combo changes made by this function must not re-enter it
	loading_ = true;
	std::string keep = gameView_->currentData().toString().toStdString();
	gameView_->clear();
	for (const auto &r : sourcesOfType(kGameViewId))
		gameView_->addItem(QString::fromStdString(r.name), QString::fromStdString(r.uuid));
	int idx = gameView_->findData(QString::fromStdString(keep));
	if (idx >= 0)
		gameView_->setCurrentIndex(idx);
	gameViewRow_->setVisible(gameView_->count() > 1);

	auto inputs = videoInputs();
	for (QComboBox *c : {player_, tournamentLeft_, player2_, spectator_}) {
		c->clear();
		c->addItem(tl("未設定"), "");
		for (const auto &r : inputs)
			c->addItem(QString::fromStdString(r.name), QString::fromStdString(r.uuid));
	}
	obs_source_t *gv = currentGameView();
	bool have = gv != nullptr;
	for (QWidget *w : std::initializer_list<QWidget *>{player_, tournamentLeft_, player2_, spectator_, view_, scope_, selRectBtn_})
		w->setEnabled(have);
	// Say why the lists cannot be used: they belong to a 公開用ゲーム映像, and list OBS's own sources.
	QString hint;
	if (!have)
		hint = gameView_->count() == 0 ? tl("「対戦シーンを作る」でシーンを作ってから、ゲーム映像を選びます。")
					       : tl("上の「設定する公開用ソース」を選んでください。");
	else if (inputs.empty())
		hint = tl("OBS の［ソース］→［＋］から映像を追加してください。");
	inputHint_->setText(hint);
	inputHint_->setVisible(!hint.isEmpty());
	bool rawSet = false;
	if (gv) {
		GameViewInfo info = readGameView(gv);
		int p = player_->findData(QString::fromStdString(info.playerUuid));
		player_->setCurrentIndex(p >= 0 ? p : 0);
		tournamentLeft_->setCurrentIndex(player_->currentIndex());
		int p2 = player2_->findData(QString::fromStdString(info.player2Uuid));
		player2_->setCurrentIndex(p2 >= 0 ? p2 : 0);
		int s = spectator_->findData(QString::fromStdString(info.spectatorUuid));
		spectator_->setCurrentIndex(s >= 0 ? s : 0);
		view_->setCurrentIndex(static_cast<int>(info.feed));
		scope_->setCurrentIndex(info.scope == SelectionScope::Fixed ? 1 : 0);
		obs_source_t *raw = gameViewRawSource(gv);
		rawSet = raw != nullptr;
		obs_source_release(raw);
		for (int i = 0; i < kNameAreaCount; ++i) {
			NormRect r = info.area(i), d = nameAreaDef(i).rect;
			bool same = r.set && std::abs(r.x - d.x) < 1e-4 && std::abs(r.y - d.y) < 1e-4 &&
				    std::abs(r.w - d.w) < 1e-4 && std::abs(r.h - d.h) < 1e-4;
			areaOn_[i]->setChecked(info.areaOn(i));
			areaState_[i]->setText(!r.set ? tl("未設定") : same ? tl("初期位置") : tl("調整済み"));
		}
		obs_source_release(gv);
	}
	for (int i = 0; i < kNameAreaCount; ++i)
		areaBtn_[i]->setEnabled(rawSet && (i == 0 || areaOn_[i]->isChecked()));
	nameHint_->setText(rawSet ? QString() : tl("先に「ゲーム映像を選ぶ」で映像を選んでください。"));
	nameHint_->setVisible(!rawSet);

	// Suggest the game input already shown in a 対戦 scene (the usual setup before this plugin).
	suggestUuid_.clear();
	if (have && player_->currentIndex() <= 0) {
		std::set<std::string> listed;
		for (const auto &r : inputs)
			listed.insert(r.uuid);
		int best = INT_MAX;
		std::string bestName;
		Kit &k = Kit::get();
		for (const auto &sc : listScenes()) {
			if (k.roleOfScene(sc.uuid) != SceneRole::Battle)
				continue;
			obs_source_t *sceneSrc = obs_get_source_by_uuid(sc.uuid.c_str());
			walkVisible(sceneSrc, [&](obs_source_t *src, const std::vector<std::string> &) {
				int rank = gameInputRank(obs_source_get_unversioned_id(src));
				if (rank >= 0 && rank < best && listed.count(uuidOf(src))) {
					best = rank;
					suggestUuid_ = uuidOf(src);
					bestName = nameOf(src);
				}
			});
			obs_source_release(sceneSrc);
		}
		if (!suggestUuid_.empty())
			suggestLabel_->setText(QString(tl("対戦シーンにある「%1」がゲームの映像のようです。"))
						       .arg(QString::fromStdString(bestName)));
	}
	suggestLabel_->setVisible(!suggestUuid_.empty());
	suggestBtn_->setVisible(!suggestUuid_.empty());

	// The right player's and the spectator's screens cannot be chosen while unset.
	if (auto *model = qobject_cast<QStandardItemModel *>(view_->model())) {
		if (auto *item = model->item(1))
			item->setEnabled(player2_->currentIndex() > 0);
		if (auto *item = model->item(2))
			item->setEnabled(spectator_->currentIndex() > 0);
	}
	selRectBtn_->setEnabled(have && scope_->currentIndex() == 1);
	SelectionSettings ls = SelectionService::get().settings();
	listEnable_->setChecked(ls.enabled);
	listMode_->setCurrentIndex(ls.bothSix ? 1 : 0);
	auto fillArrange = [](QComboBox *c, int count, Arrange cur) {
		c->clear();
		std::vector<Arrange> opts{Arrange::Row, Arrange::Column};
		if (count == 6)
			opts = {Arrange::Row, Arrange::Column, Arrange::TwoRows, Arrange::ThreeRows};
		for (Arrange a : opts)
			c->addItem(QString::fromUtf8(arrangeLabel(a, count)), static_cast<int>(a));
		int i = c->findData(static_cast<int>(cur));
		c->setCurrentIndex(i >= 0 ? i : 0);
	};
	fillArrange(oppArrange_, 6, ls.oppArrange);
	fillArrange(ownArrange_, ls.ownCount(), ls.ownArrange);
	{
		SelectionStatus st = SelectionService::get().status();
		QString t = QString::fromStdString(st.profileLabel);
		t += ls.areaSet ? tl("　ゲーム画面の範囲：設定済み") : tl("　ゲーム画面の範囲：入力全体");
		if (st.enabled && !st.problem.empty())
			t += "\n" + QString::fromStdString(st.problem);
		listStatus_->setText(t);
	}
	reloadRoles();
	loading_ = false;
	updateSteps();
}

void SetupTab::updateSteps()
{
	SceneScan scan = scanScenes();
	obs_source_t *gv = currentGameView();
	GameViewInfo info = gv ? readGameView(gv) : GameViewInfo{};
	obs_source_t *raw = gv ? gameViewRawSource(gv) : nullptr;
	std::string rawName = raw ? nameOf(raw) : std::string();
	obs_source_release(raw);
	bool haveGv = gv != nullptr;
	obs_source_release(gv);

	bool rolesDone = !scan.battle.empty();
	bool placed = rolesDone && haveGv && scan.battleNoView.empty();
	bool inputDone = placed && !rawName.empty();
	bool inputMissing = haveGv && rawName.empty() && !info.playerUuid.empty();
	bool checkDone = inputDone && scan.problems.isEmpty();
	const bool done[] = {placed, inputDone, checkDone};
	constexpr int kSteps = 3;

	QString summary[kSteps];
	summary[0] = placed       ? tl("対戦：") + joinNames(scan.battle)
		     : rolesDone && haveGv ? tl("公開用ゲーム映像がないシーン：") + joinNames(scan.battleNoView)
					   : QString(tl("未作成"));
	summary[1] = !rawName.empty() ? QString::fromStdString(rawName)
		     : inputMissing  ? QString(tl("選んだ映像が見つかりません"))
				     : QString(tl("未設定"));
	int areasOn = 0, areasMoved = 0;
	for (int i = 0; i < kNameAreaCount; ++i) {
		if (!info.areaOn(i) || !info.area(i).set)
			continue;
		++areasOn;
		NormRect r = info.area(i), d = nameAreaDef(i).rect;
		if (std::abs(r.x - d.x) > 1e-4 || std::abs(r.y - d.y) > 1e-4 || std::abs(r.w - d.w) > 1e-4 ||
		    std::abs(r.h - d.h) > 1e-4)
			++areasMoved;
	}
	const QString nameSummary = !info.nameRect.set ? QString(tl("未設定（ゲーム枠全体を隠し中）"))
		     : !inputDone       ? QString(tl("%1 か所（映像を選ぶと確かめられます）")).arg(areasOn)
		     : areasMoved == 0  ? QString(tl("%1 か所・初期位置")).arg(areasOn)
					: QString(tl("%1 か所・%2 か所を調整済み")).arg(areasOn).arg(areasMoved);
	int first = -1, count = 0;
	for (int i = 0; i < kSteps; ++i) {
		if (done[i])
			++count;
		else if (first < 0)
			first = i;
	}
	// The check counts problems that the earlier steps fix: show them only when it is the check's turn.
	summary[2] = checkDone                    ? QString(tl("問題なし"))
		     : first < 2 || scan.problems.empty() ? QString(tl("前の手順のあとで点検"))
						      : QString(tl("要確認 %1 件")).arg(scan.problems.size());
	stepState_.assign(kSteps, "todo");
	for (int i = 0; i < kSteps; ++i) {
		StepCard::State st = done[i] ? StepCard::State::Done : i == first ? StepCard::State::Next : StepCard::State::Todo;
		if (i == 1 && inputMissing)
			st = StepCard::State::Warn;
		if (i == 2 && !done[2] && first == 2 && !scan.problems.empty())
			st = StepCard::State::Warn;
		stepState_[size_t(i)] = st == StepCard::State::Done   ? "done"
					: st == StepCard::State::Next ? "next"
					: st == StepCard::State::Warn ? "warn"
								      : "todo";
		steps_[size_t(i)]->setState(st, summary[i]);
	}
	// What each step takes from the one above, so that a change above shows here as well.
	QString scenes = joinNames(scan.battle);
	steps_[1]->setUses(placed ? QString(tl("↳ 手順1のシーン（%1）で使うゲーム映像を選びます。")).arg(scenes)
				  : QString(tl("↳ 手順1でシーンを作ると、ここでゲーム映像を選べます")));
	nameCard_->setUses(inputDone ? QString(tl("↳ 手順2で選んだゲーム映像：%1")).arg(QString::fromStdString(rawName))
				     : QString(tl("↳ 手順2で映像を選ぶと、位置を確認できます。")));
	steps_[2]->setUses(rolesDone ? QString(tl("↳ 点検するシーン「%1」・ゲーム映像「%2」"))
					       .arg(scenes, rawName.empty() ? QString(tl("未設定"))
									    : QString::fromStdString(rawName))
				     : QString(tl("↳ 手順1・2が終わると点検します")));
	for (size_t i = 0; i < links_.size(); ++i)
		links_[i]->setDone(done[i]);
	// A step whose content changed because of an earlier step is outlined for a moment.
	if (lastFirst_ != -2) {
		for (int i = 1; i < kSteps; ++i) {
			QString key = steps_[size_t(i)]->uses() + "|" + summary[i];
			if (i < int(lastStepKey_.size()) && lastStepKey_[size_t(i)] != key && !steps_[size_t(i)]->isOpen())
				steps_[size_t(i)]->flash();
		}
	}
	lastStepKey_.assign(kSteps, QString());
	for (int i = 0; i < kSteps; ++i)
		lastStepKey_[size_t(i)] = steps_[size_t(i)]->uses() + "|" + summary[i];

	// Open the next step when it changes (the user may open or close any card in between).
	if (first != lastFirst_) {
		for (int i = 0; i < kSteps; ++i)
			steps_[size_t(i)]->setOpen(i == first);
		lastFirst_ = first;
	}
	progress_->setValue(count);
	progress_->setStyleSheet(QString("QProgressBar { border: none; border-radius: 3px; background: %1; } "
					 "QProgressBar::chunk { border-radius: 3px; background: %2; }")
					 .arg(kLine, first < 0 ? kGood : kAccent));
	placeResult_->setVisible(!placeResult_->text().isEmpty());
	if (first < 0) {
		progressTitle_->setText(tl("準備ができました"));
		progressTitle_->setStyleSheet(QString("color: %1;").arg(kGood));
		progressNext_->setText(tl("OBS のプレビューで配信映像を確認してください。"));
	} else {
		progressTitle_->setText(QString(tl("初期設定　%1 / %2 完了")).arg(count).arg(kSteps));
		progressTitle_->setStyleSheet(QString());
		const char *const kTitles[] = {tl("対戦シーンを作る"), tl("ゲーム映像を選ぶ"), tl("配信に出る映像を確かめる")};
		progressNext_->setText(QString(tl("次は「%1」です。")).arg(kTitles[first]));
	}
	progressNext_->setStyleSheet(QString("color: %1;").arg(kMuted));

	// Optional cards: their current choice in one line.
	rolesCard_->setState(StepCard::State::Optional,
			     rolesDone ? tl("対戦：") + joinNames(scan.battle) : QString(tl("未設定")));
	nameCard_->setState(StepCard::State::Optional, nameSummary);
	coverCard_->setState(StepCard::State::Optional, scope_->currentText());
	spectatorCard_->setState(StepCard::State::Optional,
				 player2_->currentIndex() > 0 || spectator_->currentIndex() > 0
					 ? QString(tl("配信中：%1")).arg(view_->currentText())
					 : QString(tl("使わない")));
	listCard_->setState(StepCard::State::Optional,
			    !listEnable_->isChecked() ? QString(tl("オフ"))
			    : listMode_->currentIndex() == 1 ? QString(tl("オン・大会（左右の選手）"))
							     : QString(tl("オン・個人配信")));
	const bool rightPlayer = player2_->currentIndex() > 0;
	listModeHelp_->setText(
		listMode_->currentIndex() == 0
			? QString(tl(
				  "自分の映像から両チームを読み取ります。選出確定後は、味方の3匹（ダブルは4匹）を先発順に表示します。"))
		: rightPlayer
			? QString(tl("左選手（%1）を味方、右選手（%2）を相手に表示します。選出は両者がそろってから表示します。"))
				  .arg(player_->currentText(), player2_->currentText())
			: QString(tl(
				  "左選手の映像から両チームの6匹を表示します。選出も表示するには、右選手の映像を追加してください。")));
	keysCard_->setState(StepCard::State::Optional, tl("OBS の設定で割り当て"));
	aboutCard_->setState(StepCard::State::Optional, QStringLiteral(PLUGIN_VERSION));
	for (StepCard *c : steps_)
		c->relayout();
	for (StepCard *c : {rolesCard_, nameCard_, coverCard_, spectatorCard_, listCard_, keysCard_, aboutCard_})
		c->relayout();
}

void SetupTab::reloadRoles()
{
	Kit &k = Kit::get();
	roles_->setRowCount(0);
	auto scenes = listScenes();
	roles_->setRowCount(static_cast<int>(scenes.size()));
	for (int i = 0; i < static_cast<int>(scenes.size()); ++i) {
		const auto &sc = scenes[static_cast<size_t>(i)];
		auto *name = new QTableWidgetItem(QString::fromStdString(sc.name));
		name->setFlags(name->flags() & ~Qt::ItemIsEditable);
		name->setToolTip(name->text());
		roles_->setItem(i, 0, name);
		auto *combo = new QComboBox(roles_);
		for (SceneRole r : {SceneRole::None, SceneRole::Battle, SceneRole::Commentary, SceneRole::Break,
				    SceneRole::Result})
			combo->addItem(roleLabel(r), roleKey(r));
		combo->setCurrentIndex(combo->findData(roleKey(k.roleOfScene(sc.uuid))));
		std::string uuid = sc.uuid;
		connect(combo, &QComboBox::currentIndexChanged, this, [this, combo, uuid] {
			Kit::get().setRole(uuid, roleFromKey(combo->currentData().toString().toStdString()));
			commands::scheduleCollectionSave();
			emit Kit::get().events->programChanged();
			runSceneCheck();
		});
		roles_->setCellWidget(i, 1, combo);
	}
	// Show every scene without an inner scroll bar: the tab itself scrolls.
	roles_->resizeRowsToContents();
	roles_->setFixedHeight(roles_->horizontalHeader()->sizeHint().height() + roles_->verticalHeader()->length() +
			       2 * roles_->frameWidth());
}

void SetupTab::writeInputs()
{
	if (loading_)
		return;
	obs_source_t *gv = currentGameView();
	if (!gv)
		return;
	GameViewInfo info = readGameView(gv);
	auto assign = [](QComboBox *c, std::string &uuid, std::string &name) {
		uuid = c->currentData().toString().toStdString();
		name = c->currentIndex() > 0 ? c->currentText().toStdString() : std::string();
	};
	assign(player_, info.playerUuid, info.playerName);
	assign(player2_, info.player2Uuid, info.player2Name);
	assign(spectator_, info.spectatorUuid, info.spectatorName);
	info.feed = static_cast<Feed>(view_->currentIndex());
	if (!info.feedSet(info.feed))
		info.feed = Feed::Player;
	info.scope = scope_->currentIndex() == 1 ? SelectionScope::Fixed : SelectionScope::Full;
	writeGameView(gv, info);
	obs_source_release(gv);
	emit Kit::get().events->protectionChanged();
	reload();
	runSceneCheck();
}

QString SetupTab::createScene(bool tournament, const std::string &into)
{
	Kit &k = Kit::get();
	obs_video_info ovi = {};
	obs_get_video_info(&ovi);
	const double scale = ovi.base_width > 0 ? ovi.base_width / 1920.0 : 1.0;

	// A new scene named after the template; `into` (tests) names a scene to fill instead.
	obs_scene_t *scene = nullptr;
	if (!into.empty()) {
		obs_source_t *existing = obs_get_source_by_name(into.c_str());
		if (obs_scene_t *sc = existing ? obs_scene_from_source(existing) : nullptr)
			scene = obs_scene_get_ref(sc);
		obs_source_release(existing);
	}
	if (!scene) {
		std::string base = !into.empty() ? into : tournament ? tl("対戦（大会用）") : tl("対戦（配信者用）");
		scene = obs_scene_create(uniqueSourceName(base).c_str());
	}
	if (!scene) {
		placeResult_->setText(tl("シーンを作成できませんでした。"));
		return {};
	}
	obs_source_t *sceneSrc = obs_scene_get_source(scene);
	const std::string sceneName = nameOf(sceneSrc);
	k.setRole(uuidOf(sceneSrc), SceneRole::Battle);

	obs_source_t *gv = firstOrCreate(kGameViewId, tl("公開用ゲーム映像"), nullptr);
	if (!gv) {
		obs_scene_release(scene);
		placeResult_->setText(tl("公開用ゲーム映像を作成できませんでした。"));
		return {};
	}
	// A new view starts from the game input chosen in step 2.
	GameViewInfo info = readGameView(gv);
	if (info.playerUuid.empty() && player_->currentIndex() > 0) {
		info.playerUuid = player_->currentData().toString().toStdString();
		info.playerName = player_->currentText().toStdString();
		writeGameView(gv, info);
	}
	QStringList added;
	auto note = [&](bool placed, const QString &what) {
		if (placed)
			added << what;
	};
	note(placeItem(scene, gv, tournament ? kTournamentGame : kPersonalGame, scale, true), tl("公開用ゲーム映像"));
	std::vector<obs_source_t *> made;
	auto overlay = [&](const char *typeId, const char *name, double x, double y, obs_data_t *settings,
			   int maxWidth = 0) {
		obs_source_t *src = firstOrCreate(typeId, name, settings);
		if (src) {
			// Fit a wider source from a previous scene while preserving its settings and other scene items.
			const bool fit = maxWidth > 0 && obs_source_get_width(src) > static_cast<uint32_t>(maxWidth);
			note(placeItem(scene, src, Placement{x, y, double(maxWidth), 64}, scale, fit),
			     QString::fromUtf8(name));
			made.push_back(src);
		}
	};
	if (tournament) {
		overlay(kScoreboardId, tl("対戦カード"), 24, 24, nullptr);
	} else {
		obs_data_t *ts = obs_data_create();
		obs_data_set_int(ts, "width", kPersonalTitleWidth);
		overlay(kTitleId, tl("企画名・条件"), 24, 24, ts, kPersonalTitleWidth);
		obs_data_release(ts);
		overlay(kClockId, tl("RTAタイマー"), kClockX, 24, nullptr, kDefaultClockWidth);
		overlay(kCounterId, tl("カウンター"), kCounterX, 24, nullptr, kDefaultCounterWidth);
		overlay(kRecordId, tl("今日の勝敗"), kRecordX, 24, nullptr, kDefaultRecordWidth);
		// The free column right of the game (FB-43): the URL is pasted in the 個人配信 tab.
		overlay(kChatId, tl("コメント欄"), 1896 - 280, kPersonalGame.y, nullptr);
	}
	// Other list arrangements grow from the same bottom corners.
	const sel::Profile &pr = sel::championsSingleProfile();
	const double iconScale = kListIconHeight / pr.cellH;
	const char *ownName = tl("味方のポケモン");
	if (obs_source_t *opp = firstOrCreate(kOppListId, tl("相手の6匹"), nullptr)) {
		note(placeAnchored(scene, opp, 1920 - 24, 1080 - 4, OBS_ALIGN_BOTTOM | OBS_ALIGN_RIGHT, iconScale * scale, scale),
		     tl("相手の6匹（右下）"));
		made.push_back(opp);
	}
	if (obs_source_t *own = firstOrCreate(kOwnListId, ownName, nullptr)) {
		note(placeAnchored(scene, own, 24, 1080 - 4, OBS_ALIGN_BOTTOM | OBS_ALIGN_LEFT, iconScale * scale, scale),
		     QString(tl("%1（左下）")).arg(ownName));
		made.push_back(own);
	}
	if (char *path = obs_module_file(tournament ? "backgrounds/tournament.png" : "backgrounds/personal.png")) {
		const char *name = tournament ? tl("背景（大会用）") : tl("背景（配信者用）");
		obs_source_t *bg = obs_get_source_by_name(name);
		if (bg && std::strcmp(obs_source_get_id(bg), "image_source") != 0) {
			obs_source_release(bg);
			bg = nullptr;
		}
		if (!bg) {
			obs_data_t *settings = obs_data_create();
			obs_data_set_string(settings, "file", path);
			bg = obs_source_create("image_source", uniqueSourceName(name).c_str(), settings, nullptr);
			obs_data_release(settings);
		}
		const double height = ovi.base_height > 0 ? ovi.base_height / scale : 1080.0;
		if (bg && placeItem(scene, bg, Placement{0, 0, 1920, height}, scale, true)) {
			if (obs_sceneitem_t *item = findItemOfSource(scene, bg)) {
				obs_sceneitem_set_bounds_type(item, OBS_BOUNDS_STRETCH);
				obs_sceneitem_set_order(item, OBS_ORDER_MOVE_BOTTOM);
			}
			added << QString::fromStdString(nameOf(bg));
		}
		obs_source_release(bg);
		bfree(path);
	}
	for (obs_source_t *src : made)
		obs_source_release(src);
	obs_source_release(gv);
	obs_scene_release(scene);

	// The lists are on, read the way the template is meant for; a tournament does not hide names.
	SelectionSettings ss = SelectionService::get().settings();
	ss.enabled = true;
	ss.bothSix = tournament;
	SelectionService::get().setSettings(ss);
	if (tournament && k.manual.get().name)
		commands::toggleName();

	placeResult_->setText(
		QString(tl("「%1」を作りました（用途：対戦）。置いたもの：%2。"))
			.arg(QString::fromStdString(sceneName),
			     added.isEmpty() ? QString(tl("なし（置いてあります）")) : added.join(tl("、"))) +
		(tournament
			 ? QString(tl("\n名前モザイクをオフにしました。位置と大きさは OBS のプレビューで変えられます。"))
			 : QString(tl("\nコメントを出すには、［個人配信］の［コメント欄］で URL を設定します。"))));
	emit k.events->programChanged();
	commands::scheduleCollectionSave();
	reload();
	runSceneCheck();
	return QString::fromStdString(sceneName);
}

void SetupTab::writeSelection()
{
	if (loading_)
		return;
	SelectionSettings s = SelectionService::get().settings();
	s.enabled = listEnable_->isChecked();
	s.bothSix = listMode_->currentIndex() == 1;
	s.oppArrange = static_cast<Arrange>(oppArrange_->currentData().toInt());
	s.ownArrange = static_cast<Arrange>(ownArrange_->currentData().toInt());
	std::string gv = gameView_->currentData().toString().toStdString();
	if (!gv.empty())
		s.gameViewUuid = gv;
	SelectionService::get().setSettings(s);
	commands::scheduleCollectionSave();
	reload();
}

QImage SetupTab::checkImage(QString *summary) const
{
	std::string s;
	QImage img = SelectionService::get().checkImage(&s);
	if (summary)
		*summary = QString::fromStdString(s);
	return img;
}

void SetupTab::runSceneCheck()
{
	showCheck(true);
}

void SetupTab::showCheck(bool notifyResult)
{
	SceneScan scan = scanScenes();
	shownProblems_ = scan.problems;
	// Plain text: a wrapped rich-text list under-reports its height in the collapsible card.
	if (scan.problems.isEmpty()) {
		checkResult_->setStyleSheet(QString("color: %1;").arg(kGood));
		checkResult_->setText(QString(tl("✓ 問題は見つかりませんでした（%1 シーンを点検）")).arg(scan.checked));
	} else {
		checkResult_->setStyleSheet(QString("color: %1;").arg(kWarn));
		checkResult_->setText(QString(tl("確認が必要な所が %1 件あります\n・")).arg(scan.problems.size()) +
				      scan.problems.join(tl("\n・")) +
				      (scan.directRaw > 0 ? QString(tl("\n→ OBS の［ソース］の一覧で、その項目の目のアイコンを押して非表示にしてください。"))
							  : QString()));
	}
	if (notifyResult)
		notify(scan.problems.isEmpty() ? tl("公開シーンの確認：問題なし")
					       : tl("公開シーンの確認：") + scan.problems.join(" / ").toStdString());
	updateSteps();
}

} // namespace pbk
