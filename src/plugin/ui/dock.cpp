#include "dock.hpp"
#include "../../core/i18n.hpp"

#include "../commands.hpp"
#include "../integration.hpp"
#include "../kit.hpp"
#include "../obs-util.hpp"
#include "../selection-service.hpp"
#include "../theme.hpp"

#include <obs-frontend-api.h>

#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QComboBox>
#include <QDockWidget>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QTabBar>
#include <QApplication>
#include <QClipboard>
#include <QFile>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QResizeEvent>
#include <QScrollArea>
#include <QTextEdit>
#include <QVBoxLayout>

#include <algorithm>
#include <atomic>
#include <sstream>
#include <functional>

namespace pbk {

namespace {

// A tab page in a scroll area (FB-46: the dock fits a 1080-high screen). The page asks for the height its wrapped
// labels need at the current width; QScrollArea would otherwise size it from sizeHint() alone.
class WrapPage : public QWidget {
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
			updateGeometry();
	}
};

QScrollArea *scrollPage(QWidget *page, QWidget *parent)
{
	auto *scroll = new QScrollArea(parent);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	auto *body = new WrapPage(scroll);
	auto *l = new QVBoxLayout(body);
	l->setContentsMargins(0, 0, 0, 0);
	l->addWidget(page);
	scroll->setWidget(body);
	return scroll;
}

// 相手の選出 buttons: the icon (120×104 crop) shown at this size.
const QSize kOppMarkIcon(55, 48);

Dock *g_dock = nullptr;
std::atomic<bool> g_textFocus{false};
std::atomic<int> g_modalDepth{0};

bool isTextInput(QWidget *w)
{
	if (!w)
		return false;
	if (qobject_cast<QLineEdit *>(w) || qobject_cast<QAbstractSpinBox *>(w) || qobject_cast<QTextEdit *>(w) ||
	    qobject_cast<QPlainTextEdit *>(w))
		return true;
	auto *combo = qobject_cast<QComboBox *>(w);
	return combo && combo->isEditable();
}

QString stateWord(bool on)
{
	return on ? tl("オン") : tl("オフ");
}

} // namespace

StatusToggle::StatusToggle(const QString &name, QWidget *parent) : QPushButton(parent), name_(name)
{
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	auto *l = new QVBoxLayout(this);
	l->setContentsMargins(12, 6, 12, 6);
	l->setSpacing(1);
	title_ = new QLabel(this);
	detail_ = new QLabel(this);
	for (QLabel *x : {title_, detail_}) {
		x->setAttribute(Qt::WA_TransparentForMouseEvents);
		x->setWordWrap(true);
	}
	QFont f = title_->font();
	f.setPointSizeF(f.pointSizeF() * 1.3);
	f.setBold(true);
	title_->setFont(f);
	l->addWidget(title_);
	l->addWidget(detail_);
	setState(QString(), QString(), Tone::Off);
}

void StatusToggle::setState(const QString &value, const QString &detail, Tone tone)
{
	title_->setText(value.isEmpty() ? name_ : QString(tl("%1　%2")).arg(name_, value));
	detail_->setText(detail);
	if (static_cast<int>(tone) == tone_)
		return;
	tone_ = static_cast<int>(tone);
	// Off keeps the theme's colours so it reads as "nothing applied"; the others are filled.
	QString button, text;
	switch (tone) {
	case Tone::On:
		button = "background-color: #1F6B3A; border: 2px solid #3FBF6A;";
		text = "color: #FFFFFF;";
		break;
	case Tone::Pending:
		button = "background-color: #6B5212; border: 2px solid #E8B04B;";
		text = "color: #FFFFFF;";
		break;
	case Tone::Alert:
		button = "background-color: #8E1F1A; border: 2px solid #F07167;";
		text = "color: #FFFFFF;";
		break;
	case Tone::Off:
		button = "border: 2px solid #7D8590;";
		break;
	}
	setStyleSheet(QString("QPushButton { %1 border-radius: 6px; } QPushButton:pressed { padding-top: 1px; } "
			      "QLabel { background: transparent; %2 }")
			      .arg(button, text));
}

Dock *Dock::instance()
{
	return g_dock;
}

Dock::Dock(QWidget *parent) : QWidget(parent)
{
	g_dock = this;
	setObjectName("pokemonBroadcastKitDock");
	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(8, 8, 8, 8);

	// Top: what viewers see now, as three big buttons. Everything else lives in the tabs below.
	auto *statusRow = new QHBoxLayout();
	programLabel_ = new QLabel(this);
	publicLabel_ = new QLabel(this);
	publicLabel_->setTextFormat(Qt::RichText);
	statusRow->addWidget(programLabel_);
	statusRow->addStretch();
	statusRow->addWidget(publicLabel_);
	root->addLayout(statusRow);

	nameBtn_ = new StatusToggle(tl("名前モザイク"), this);
	selBtn_ = new StatusToggle(tl("選択カバー"), this);
	// Side by side, to keep the always-visible part short (FB-46). Where the hiding applies is in the tooltip.
	const QString where = tl("映像保護は OBS の配信・録画・会場出力に適用されます。");
	nameBtn_->setToolTip(QString(tl("ホットキー［名前モザイクを切り替え］でも操作できます。")) + "\n" + where);
	selBtn_->setToolTip(QString(tl("ホットキー［選択カバーを切り替え］でも操作できます。")) + "\n" + where);
	auto *toggles = new QHBoxLayout();
	toggles->setSpacing(6);
	toggles->addWidget(nameBtn_, 1);
	toggles->addWidget(selBtn_, 1);
	root->addLayout(toggles);
	connect(nameBtn_, &QPushButton::clicked, this, [] { commands::toggleName(); });
	connect(selBtn_, &QPushButton::clicked, this, [] { commands::toggleSelection(); });

	reasonLabel_ = new QLabel(this);
	reasonLabel_->setWordWrap(true);
	root->addWidget(reasonLabel_);

	// State of the automatic team lists.
	listLabel_ = new QLabel(this);
	listLabel_->setWordWrap(true);
	listLabel_->setTextFormat(Qt::RichText);
	root->addWidget(listLabel_);

	// 相手の選出（自動・手動）: press the ones that came out in battle; the same as the hotkeys 相手の選出（左から N 番目）.
	oppMarkRow_ = new QWidget(this);
	auto *mr = new QHBoxLayout(oppMarkRow_);
	mr->setContentsMargins(0, 0, 0, 0);
	mr->setSpacing(4);
	// Left column: the count, and the button that clears the marks (stacked, so the row stays narrow).
	auto *markCol = new QVBoxLayout();
	markCol->setSpacing(2);
	oppMarkLabel_ = new QLabel(oppMarkRow_);
	auto *clearMarks = new QPushButton(tl("印を消す"), oppMarkRow_);
	clearMarks->setToolTip(tl("相手のポケモンに付けた登場順をすべて消します。"));
	clearMarks->setStyleSheet("QPushButton { padding: 1px 4px; font-size: 11px; }");
	connect(clearMarks, &QPushButton::clicked, this, [this] {
		commands::clearOppMarks();
		refreshStatus();
	});
	// Fixed width: the count changing must not move the buttons.
	const int colW = std::max(oppMarkLabel_->fontMetrics().horizontalAdvance(tl("相手の選出")) + 8,
				  clearMarks->sizeHint().width());
	oppMarkLabel_->setFixedWidth(colW);
	clearMarks->setFixedWidth(colW);
	markCol->addWidget(oppMarkLabel_);
	markCol->addWidget(clearMarks);
	mr->addLayout(markCol);
	for (int i = 0; i < 6; ++i) {
		auto *b = new QPushButton(oppMarkRow_);
		// The frame and the order label are drawn on the icon (as on stream), so the button never changes size.
		b->setIconSize(kOppMarkIcon);
		b->setFixedSize(kOppMarkIcon + QSize(4, 4));
		b->setFlat(true);
		b->setCursor(Qt::PointingHandCursor);
		b->setStyleSheet("QPushButton { border: none; padding: 0; background: transparent; } "
				 "QPushButton:hover { background: rgba(255, 255, 255, 0.10); border-radius: 8px; }");
		b->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(b, &QWidget::customContextMenuRequested, this, [this, i] {
			SelectionService::get().toggleOppMega(i);
			refreshStatus();
		});
		connect(b, &QPushButton::clicked, this, [this, i] {
			commands::toggleOppMark(i);
			refreshStatus();
		});
		oppMarkBtns_[size_t(i)] = b;
		mr->addWidget(b);
	}
	mr->addStretch();
	root->addWidget(oppMarkRow_);

	noticeLabel_ = new QLabel(this);
	noticeLabel_->setWordWrap(true);
	noticeLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
	root->addWidget(noticeLabel_);

	tabs_ = new QTabWidget(this);
	setup_ = new SetupTab(this);
	personal_ = new PersonalTab(this);
	tournament_ = new TournamentTab(this);
	summary_ = new SummaryTab(this);
	// Every tab scrolls (設定・テスト and 大会運営 have their own scroll areas).
	personalPage_ = scrollPage(personal_, this);
	summaryPage_ = scrollPage(summary_, this);
	tabs_->addTab(personalPage_, tl("個人配信"));
	tabs_->addTab(tournament_, tl("大会運営"));
	tabs_->addTab(summaryPage_, tl("配信まとめ"));
	tabs_->addTab(setup_, tl("設定・テスト"));
	// Settings can change outside the dock (source properties, obs-websocket): re-read when the tab opens.
	connect(tabs_, &QTabWidget::currentChanged, this, [this](int) {
		if (tabs_->currentWidget() == setup_)
			setup_->reload();
	});
	// First run (no public game view yet): open the setup tab; afterwards start on the everyday tab.
	tabs_->setCurrentWidget(sourcesOfType(kGameViewId).empty() ? static_cast<QWidget *>(setup_)
								 : personalPage_);
	root->addWidget(tabs_, 1);

	Kit &k = Kit::get();
	connect(k.events, &KitEvents::notice, this, &Dock::showNotice);
	connect(k.events, &KitEvents::protectionChanged, this, &Dock::refreshStatus);
	connect(k.events, &KitEvents::programChanged, this, &Dock::refreshStatus);
	connect(k.events, &KitEvents::stationChanged, tournament_, &TournamentTab::refreshCard);
	connect(k.events, &KitEvents::externalDraftArrived, tournament_, &TournamentTab::onExternalDraft);
	connect(k.events, &KitEvents::sessionsChanged, summary_, &SummaryTab::reloadSessions);
	connect(k.events, &KitEvents::collectionChanged, setup_, &SetupTab::reload);
	connect(k.events, &KitEvents::collectionChanged, personal_, &PersonalTab::reload);

	// Text input in this dock (or one of its dialogs) suppresses the numeric hotkeys.
	connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
		bool mine = now && (isAncestorOf(now) || now->window()->property("pbkDialog").toBool());
		g_textFocus = mine && isTextInput(now);
	});
	setTextInputProbe([] { return g_textFocus.load() || g_modalDepth.load() > 0; });

	timer_ = new QTimer(this);
	timer_->setInterval(100);
	connect(timer_, &QTimer::timeout, this, &Dock::refreshStatus);
	timer_->start();

	if (!k.dbReady.load())
		showNotice(QString::fromStdString(k.dbError.empty() ? tl("DBを開けませんでした") : k.dbError) +
			   tl("（映像保護は使用できます。大会運営・配信まとめは使用できません）"));
	refreshStatus();
}

Dock::~Dock()
{
	setTextInputProbe(nullptr);
	if (g_dock == this)
		g_dock = nullptr;
}

void Dock::showNotice(const QString &msg)
{
	noticeLabel_->setText(msg);
}

void Dock::openSummary()
{
	tabs_->setCurrentWidget(summaryPage_);
	summary_->showLatest();
}

bool Dock::prepareNextSummary(int64_t afterMs)
{
	return summary_->prepareNextOutput(afterMs);
}

void Dock::refreshStatus()
{
	Kit &k = Kit::get();
	bool switching = transitionInProgress();
	k.transitioning = switching;
	obs_source_t *scene = programScene();
	QString sceneName = scene ? QString::fromStdString(nameOf(scene)) : QString("—");
	SceneRole role = scene ? k.roleOfScene(uuidOf(scene)) : SceneRole::None;
	obs_source_release(scene);
	programLabel_->setText(QString(tl("本番シーン　%1%2"))
				       .arg(sceneName)
				       .arg(role == SceneRole::None ? QString() : QString(tl("（%1）")).arg(roleLabel(role))));

	ManualState req = k.manual.get();
	CheckSummary s = k.checks.summarize(k.manual.generation(), req, programIdsOfType(kGameViewId), switching);
	QString color = "#63BAF2";
	if (s.kind == CheckKind::Pending || s.kind == CheckKind::Switching || s.kind == CheckKind::Mixed)
		color = "#E8B04B";
	else if (s.kind == CheckKind::NoTarget)
		color = "#B6C8DC";
	else if (s.shown && !s.shown->inputValid)
		color = "#F07167";
	publicLabel_->setText(QString(tl("配信の映像：<span style='color:%1; font-weight:bold'>%2</span>"))
				      .arg(color, QString::fromStdString(s.headline)));

	// The buttons follow what Program actually rendered; until then they show the request as "反映待ち".
	using Tone = StatusToggle::Tone;
	bool pending = s.kind == CheckKind::Pending || s.kind == CheckKind::Switching || s.kind == CheckKind::Mixed;
	bool full = s.shown && !s.shown->inputValid;
	auto apply = [&](StatusToggle *b, bool requested, std::optional<bool> shown, const QString &onText,
			 const QString &offText) {
		if (pending) {
			b->setState(stateWord(requested), tl("反映待ち…"), Tone::Pending);
		} else if (!s.shown) {
			b->setState(stateWord(requested), tl("今の本番シーンにはゲーム映像がありません"), Tone::Off);
		} else if (full) {
			b->setState(QString(tl("解除後 %1")).arg(stateWord(requested)), tl("今はゲーム枠を全部隠しています"),
				    Tone::Off);
		} else {
			bool v = shown.value_or(requested);
			b->setState(stateWord(v), v ? onText : offText, v ? Tone::On : Tone::Off);
		}
	};
	apply(nameBtn_, req.name, s.shown ? std::optional<bool>(s.shown->state.name) : std::nullopt,
	      tl("配信では相手の名前を隠しています"), tl("配信に相手の名前が映ります"));
	apply(selBtn_, req.selection, s.shown ? std::optional<bool>(s.shown->state.selection) : std::nullopt,
	      tl("配信では選択画面を隠しています"), tl("配信に選択画面が映ります"));


	QStringList reasons;
	for (const auto &r : s.reasons)
		reasons << QString::fromStdString(r);
	reasonLabel_->setText(reasons.join(tl("　")));
	reasonLabel_->setVisible(!reasons.isEmpty());

	// v0.11 lists: what was taken, and whether Program actually draws it.
	SelectionStatus ls = SelectionService::get().status();
	listLabel_->setVisible(ls.enabled);
	if (ls.enabled) {
		QString text;
		if (!ls.problem.empty()) {
			text = tl("選出一覧：<span style='color:#E8B04B'>") + QString::fromStdString(ls.problem) + "</span>";
		} else {
			const sel::Snapshot &sn = ls.snap;
			bool oppInProgram = !programIdsOfType(kOppListId).empty();
			bool ownInProgram = !programIdsOfType(kOwnListId).empty();
			auto shown = [&](bool drawn, bool inProgram, const QString &taken) {
				if (inProgram && drawn)
					return taken + tl("・<b>配信に表示中</b>");
				return taken + tl("（本番シーンに未配置）");
			};
			QString opp = sn.opp ? shown(ls.oppDrawn, oppInProgram, tl("相手6匹を取得"))
					     : QString(sn.inPreview ? tl("見せ合いを確認中") : tl("見せ合い待ち"));
			QString own;
			if (ls.perPlayer) {
				// 大会 with both players' screens: the own list is the left player's, the opponent list the right's.
				auto side = [&](bool has, int chosen, bool drawn, bool inProgram) {
					return has ? shown(drawn, inProgram,
							   chosen > 0 ? QString(tl("選出%1匹が先頭の6匹")).arg(chosen) : tl("6匹"))
						   : QString(sn.inPreview ? tl("見せ合いを確認中") : tl("見せ合い待ち"));
				};
				const bool leftPicked = ls.leftState == sel::OwnState::Confirmed;
				const bool rightPicked = ls.rightState == sel::OwnState::Confirmed;
				QString note;
				if (sn.ownChosen > 0)
					note = QString(tl("両者の選出がそろったので、選出%1匹を先頭に並べています")).arg(sn.ownChosen);
				else if (ls.leftState == sel::OwnState::Unconfirmed || ls.rightState == sel::OwnState::Unconfirmed)
					note = tl("<span style='color:#E8B04B'>選出未確認（両者とも6匹のまま）</span>");
				else if (leftPicked != rightPicked)
					note = QString(tl("%1の選出を取得。%2の選出がそろうまで両者とも元の並びです"))
						       .arg(leftPicked ? tl("左の選手") : tl("右の選手"), leftPicked ? tl("右の選手") : tl("左の選手"));
				else if (sn.own)
					note = QString(tl("両者の選出が決まると選出%1匹を先頭に並べ替えます")).arg(sn.picks);
				text = QString(tl("選出一覧（左右の選手）　左：%1　／　右：%2"))
					       .arg(side(static_cast<bool>(sn.own), sn.ownChosen, ls.ownDrawn, ownInProgram),
						    side(static_cast<bool>(sn.opp), sn.oppChosen, ls.oppDrawn, oppInProgram));
				if (!note.isEmpty())
					text += "<br><span style='color:#9AA3AE'>" + note + "</span>";
				if (sn.suppressed || (!sn.opp && !sn.reason.empty()))
					text += "<br><span style='color:#9AA3AE'>" + QString::fromStdString(tl(sn.reason)) + "</span>";
			} else {
				switch (sn.own_state) {
				case sel::OwnState::Confirmed:
					own = shown(ls.ownDrawn, ownInProgram,
						    sn.ownChosen > 0 ? QString(tl("選出%1匹を先頭に並べ替え")).arg(sn.ownChosen)
								     : tl("味方6匹を取得"));
					break;
				case sel::OwnState::Choosing:
				case sel::OwnState::Waiting:
					own = sn.own ? shown(ls.ownDrawn, ownInProgram, tl("味方6匹を取得")) + QString(tl("　選出が決まると%1匹を先頭に並べ替え")).arg(sn.picks)
						     : QString(sn.own_state == sel::OwnState::Choosing ? tl("選出中") : tl("選出確定待ち"));
					break;
				case sel::OwnState::Unconfirmed:
					own = sn.own ? tl("<span style='color:#E8B04B'>選出未確認（味方は6匹のまま）</span>")
						     : tl("<span style='color:#E8B04B'>選出未確認（味方は空）</span>");
					break;
				default:
					own = sn.own ? shown(ls.ownDrawn, ownInProgram, tl("味方6匹を取得"))
						     : QString(sn.inPreview ? tl("見せ合いを確認中") : tl("見せ合い待ち"));
					break;
				}
				text = QString(tl("選出一覧　相手：%1　／　味方：%2")).arg(opp, own);
				if (sn.suppressed || (!sn.opp && !sn.reason.empty()))
					text += "<br><span style='color:#9AA3AE'>" + QString::fromStdString(tl(sn.reason)) + "</span>";
			}
		}
		listLabel_->setText(text);
	}
	refreshOppMarks(ls);
}

void Dock::refreshOppMarks(const SelectionStatus &ls)
{
	const sel::Snapshot &sn = ls.snap;
	const bool show = ls.enabled && ls.problem.empty() && !ls.perPlayer && sn.opp && sn.oppChosen == 0;
	oppMarkRow_->setVisible(show);
	if (!show) {
		oppMarkImage_ = nullptr;
		return;
	}
	// The icons as they were cut out of the team preview, each a box with rounded corners (FB-44).
	if (oppMarkImage_ != sn.opp.get()) {
		oppMarkImage_ = sn.opp.get();
		const sel::Image &img = *sn.opp;
		const sel::Profile &p = sel::championsSingleProfile();
		const int cellW = sn.oppCellW > 0 ? sn.oppCellW : p.oppCellW;
		const QImage strip(img.rgba.data(), img.w, img.h, img.w * 4, QImage::Format_RGBA8888);
		const QImage rounded = theme::roundListCells(strip, cellW, p.gap);
		for (int i = 0; i < 6; ++i) {
			QString tip = QString(tl("左から%1番目のポケモンに登場順を付けます。もう一度押すと解除します。")).arg(i + 1);
			if (sn.picks == 3)
				tip += QStringLiteral("\n") + tl("シングルは登場順を自動認識します。印のあるポケモンを右クリックするとメガシンカの印（M）を切り替えます。");
			oppMarkBtns_[size_t(i)]->setToolTip(tip);
			const int x = i * (cellW + p.gap);
			oppMarkCells_[size_t(i)] = x < img.w ? rounded.copy(x, 0, std::min(cellW, img.w - x), img.h) : QImage();
		}
		oppMarkShown_.fill(-2);
	}
	// The same drawing as on stream: the frame and order label on a marked pick; once all are marked, the rest dimmed.
	const std::vector<int> marks = SelectionService::get().oppMarks(sn);
	const bool full = !marks.empty() && static_cast<int>(marks.size()) >= sn.picks;
	for (int i = 0; i < 6; ++i) {
		auto it = std::find(marks.begin(), marks.end(), i);
		const int order = it != marks.end() ? int(it - marks.begin()) + 1 : (full ? -1 : 0);
		if (oppMarkShown_[size_t(i)] == order)
			continue;
		oppMarkShown_[size_t(i)] = order;
		QImage icon = oppMarkCells_[size_t(i)].convertToFormat(QImage::Format_ARGB32_Premultiplied);
		if (!icon.isNull()) {
			QPainter pt(&icon);
			if (order < 0)
				pt.drawImage(0, 0, theme::paintListVeil(icon.width(), icon.height()));
			else if (order > 0)
				pt.drawImage(0, 0, theme::paintPickMark(icon.width(), icon.height(), order, 0.42));
		}
		oppMarkBtns_[size_t(i)]->setIcon(QIcon(QPixmap::fromImage(icon)));
	}
	oppMarkLabel_->setText(QString(tl("相手の選出\n%1／%2")).arg(marks.size()).arg(sn.picks));
}

// Test evidence at a given height. The dock frame (QDockWidget) decides the size, so the height is held with the
// size limits while the dock is laid out and grabbed, then released.
bool Dock::grabAt(const QString &path, int minH, int maxH)
{
	setMinimumHeight(minH);
	setMaximumHeight(maxH);
	if (width() < 420)
		setMinimumWidth(420);
	for (int i = 0; i < 3; ++i) {
		QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
		QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
	}
	if (height() < minH || height() > maxH)
		resize(width(), std::clamp(height(), minH, maxH));
	const bool ok = grab().save(path);
	setMinimumSize(0, 0);
	setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
	return ok;
}

bool Dock::testInvoke(const std::string &action, const std::string &arg)
{
	if (action == "makeScene") { // arg: "personal" or "tournament", then optionally "|<scene to fill>"
		const auto bar = arg.find('|');
		const std::string kind = arg.substr(0, bar);
		return !setup_->createScene(kind == "tournament", bar == std::string::npos ? std::string() : arg.substr(bar + 1))
				.isEmpty();
	}
	if (action == "chatUrl") { // arg: what is pasted into 「コメント欄」
		personal_->applyChatUrl(arg);
		return true;
	}
	if (action == "dockSize") { // arg: a JSON file to write the dock's smallest height to (FB-46)
		QFile f(QString::fromStdString(arg));
		if (!f.open(QIODevice::WriteOnly))
			return false;
		const QSize m = minimumSizeHint().expandedTo(minimumSize());
		f.write(QString("{\"minHeight\": %1, \"minWidth\": %2}").arg(m.height()).arg(m.width()).toUtf8());
		return true;
	}
	if (action == "chatPaste") { // arg: put on the clipboard, then ［コピーした URL で表示］
		QGuiApplication::clipboard()->setText(QString::fromStdString(arg));
		personal_->pasteChatUrl();
		return true;
	}
	if (action == "oppMark") { // arg: 1..6, as the dock button
		commands::toggleOppMark(std::atoi(arg.c_str()) - 1);
		refreshStatus();
		return true;
	}
	if (action == "checkScenes") {
		setup_->runSceneCheck();
		return true;
	}
	if (action == "marker") {
		personal_->marker();
		return true;
	}
	if (action == "markerHint") {
		notify(personal_->markerHintText().toStdString());
		return true;
	}
	if (action == "setupResetAreas") {
		setup_->resetNameAreas();
		return true;
	}
	if (action == "rectAspect") {
		// The size spin boxes of the rectangle dialog with 縦横比を維持する on, then off (no dialog is shown).
		RectDialog dlg("test", std::string(), NormRect{true, 0.1, 0.1, 0.2, 0.1}, this, NormRect{true, 0.5, 0.5, 0.1, 0.1});
		auto spins = dlg.findChildren<QDoubleSpinBox *>();
		auto boxes = dlg.findChildren<QCheckBox *>();
		if (spins.size() != 4 || boxes.size() != 1)
			return false;
		QStringList out;
		out << (boxes[0]->isChecked() ? "on" : "off");
		spins[2]->setValue(40.0); // width 20% -> 40%
		NormRect a = dlg.value();
		out << QString("%1x%2").arg(a.w * 100, 0, 'f', 1).arg(a.h * 100, 0, 'f', 1);
		spins[3]->setValue(10.0); // height 20% -> 10%: width follows
		a = dlg.value();
		out << QString("%1x%2").arg(a.w * 100, 0, 'f', 1).arg(a.h * 100, 0, 'f', 1);
		boxes[0]->setChecked(false);
		spins[2]->setValue(30.0);
		a = dlg.value();
		out << QString("%1x%2").arg(a.w * 100, 0, 'f', 1).arg(a.h * 100, 0, 'f', 1);
		for (QPushButton *b : dlg.findChildren<QPushButton *>())
			if (b->text() == tl("初期位置に戻す"))
				b->click();
		a = dlg.value();
		out << QString("%1,%2,%3x%4").arg(a.x * 100, 0, 'f', 1).arg(a.y * 100, 0, 'f', 1).arg(a.w * 100, 0, 'f', 1).arg(a.h * 100, 0, 'f', 1);
		notify(out.join("|").toStdString());
		return true;
	}
	if (action == "counterSet") {
		personal_->setCounterValue(std::atoi(arg.c_str()));
		return true;
	}
	if (action == "counterPlus") {
		personal_->addCounter();
		return true;
	}
	if (action == "recordSelect") { // arg: name of the 勝敗 source shown in the personal tab
		return personal_->selectRecordSource(arg);
	}
	if (action == "clock") // arg: toggle / start / pause / reset / set=H:MM:SS (reset without the confirmation)
		return personal_->clockAction(arg, false);
	if (action == "record") { // arg: win / loss / undo / start (start without the confirmation) / set=W-L
		personal_->recordAction(arg, false);
		return true;
	}
	if (action == "quitObs") {
		// Test hook: graceful shutdown through the main window (same path as the user closing OBS).
		QMetaObject::invokeMethod(
			static_cast<QWidget *>(obs_frontend_get_main_window()), [] {
				static_cast<QWidget *>(obs_frontend_get_main_window())->close();
			},
			Qt::QueuedConnection);
		return true;
	}
	if (action == "setRole") {
		// arg: "<scene name>=<role key>"
		auto eq = arg.find('=');
		if (eq == std::string::npos)
			return false;
		obs_source_t *scene = obs_get_source_by_name(arg.substr(0, eq).c_str());
		if (!scene)
			return false;
		Kit::get().setRole(uuidOf(scene), roleFromKey(arg.substr(eq + 1)));
		obs_source_release(scene);
		commands::scheduleCollectionSave();
		setup_->reload();
		emit Kit::get().events->programChanged();
		return true;
	}
	if (action == "hotkeyRaw") { // "<suffix>:1" press, "<suffix>:0" release
		auto pos = arg.rfind(':');
		if (pos == std::string::npos)
			return false;
		return injectHotkey(arg.substr(0, pos), arg.substr(pos + 1) == "1");
	}
	if (action == "battleText") { // arg: "<stream|recording>|<path>": the latest session's battle timestamps (tests)
		const auto bar = arg.find('|');
		if (bar == std::string::npos)
			return false;
		const std::string kind = arg.substr(0, bar), path = arg.substr(bar + 1);
		auto text = std::make_shared<std::string>();
		Kit::get().db(
			[kind, text] {
				std::optional<SessionRow> latest;
				for (const auto &row : Kit::get().sessions->listSessions())
					if (row.kind == kind && (!latest || row.startedAtMs >= latest->startedAtMs))
						latest = row;
				if (!latest)
					return;
				if (auto full = Kit::get().sessions->session(latest->sessionId))
					latest = *full;
				BattleText b = buildBattleText(*latest, Kit::get().records->resultsForSession(latest->sessionId));
				*text = b.text + "---\n" + (b.chaptersOk ? "chapters" : "memo") + "\n" + b.note;
			},
			[path, text](bool, const std::string &) {
				QFile f(QString::fromStdString(path));
				if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
					f.write(text->data(), static_cast<qint64>(text->size()));
			});
		return true;
	}
	if (action == "overrideTemplate") { // arg: "header|<144 numbers>", "digit1|<64 numbers>" (to 3), or a name alone
		// Mock screens for the manual (tools/docs): their title and digits are drawn with another font.
		const std::string a = arg;
		const auto bar = a.find('|');
		std::vector<double> values;
		if (bar != std::string::npos) {
			std::string rest = a.substr(bar + 1);
			for (char &c : rest)
				if (c == ',')
					c = ' ';
			std::istringstream in(rest);
			for (double v; in >> v;)
				values.push_back(v);
		}
		return sel::overrideTemplate(a.substr(0, bar), values);
	}
	if (action == "grabDock") { // arg: "<png path>|<tab index>[|<height>]" — test evidence of the dock as drawn
		// With a height the dock is shown at that size (scrolling); without, it grows to show the whole tab.
		std::string a = arg;
		int fixedH = 0;
		auto bar = a.rfind('|');
		if (bar != std::string::npos && a.find('|') != bar) {
			fixedH = std::atoi(a.substr(bar + 1).c_str());
			a = a.substr(0, bar);
			bar = a.rfind('|');
		}
		if (bar != std::string::npos)
			tabs_->setCurrentIndex(std::atoi(a.substr(bar + 1).c_str()));
		refreshStatus();
		if (fixedH > 0) {
			for (int i = 0; i < 3; ++i) {
				QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
				QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
			}
			return grabAt(QString::fromStdString(a.substr(0, bar)), fixedH, fixedH);
		}
		// Lay out pending changes (text set just before) as the screen would show them.
		for (int i = 0; i < 3; ++i) {
			QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
			QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
		}
		// Evidence shows the whole tab: the dock grows by what its scroll area hides.
		int h = height();
		QWidget *cur = tabs_->currentWidget();
		auto *sa = qobject_cast<QScrollArea *>(cur);
		if (!sa && cur)
			sa = cur->findChild<QScrollArea *>();
		if (sa && sa->widget())
			h += std::max(0, sa->widget()->sizeHint().height() - sa->viewport()->height());
		return grabAt(QString::fromStdString(arg.substr(0, bar)), std::max(h, 900), QWIDGETSIZE_MAX);
	}
	if (action == "uiTexts") { // arg: text file; every text the dock can show, one per line as "<kind>\t<text>"
		QStringList out;
		auto add = [&out](const char *kind, const QString &t) {
			if (!t.trimmed().isEmpty())
				out << QString::fromLatin1(kind) + "\t" + QString(t).replace('\n', "\\n");
		};
		if (auto *dw = qobject_cast<QDockWidget *>(parentWidget()))
			add("dock", dw->windowTitle());
		for (QWidget *w : findChildren<QWidget *>()) {
			add("tip", w->toolTip());
			if (auto *l = qobject_cast<QLabel *>(w))
				add("label", l->text());
			else if (auto *b = qobject_cast<QAbstractButton *>(w))
				add("button", b->text());
			else if (auto *g = qobject_cast<QGroupBox *>(w))
				add("group", g->title());
			else if (auto *e = qobject_cast<QLineEdit *>(w)) {
				add("placeholder", e->placeholderText());
				add("edit", e->text()); // what the user typed or a reading shown for correction
			}
			else if (auto *t = qobject_cast<QTabBar *>(w))
				for (int i = 0; i < t->count(); ++i)
					add("tab", t->tabText(i));
			if (auto *c = qobject_cast<QComboBox *>(w))
				for (int i = 0; i < c->count(); ++i)
					add("item", c->itemText(i));
		}
		// Texts OBS shows for this plugin outside the dock: source names, property labels, hotkey descriptions.
		std::function<void(obs_properties_t *)> addProps = [&](obs_properties_t *props) {
			for (obs_property_t *pr = obs_properties_first(props); pr; obs_property_next(&pr)) {
				add("property", QString::fromUtf8(obs_property_description(pr)));
				add("property", QString::fromUtf8(obs_property_long_description(pr)));
				if (obs_property_get_type(pr) == OBS_PROPERTY_LIST)
					for (size_t i = 0; i < obs_property_list_item_count(pr); ++i)
						add("property", QString::fromUtf8(obs_property_list_item_name(pr, i)));
				if (obs_property_get_type(pr) == OBS_PROPERTY_GROUP) // e.g. 見た目
					addProps(obs_property_group_content(pr));
				if (obs_property_get_type(pr) == OBS_PROPERTY_PATH)
					add("property", QString::fromUtf8(obs_property_path_filter(pr)));
			}
		};
		for (const char *id : {kGameViewId, kScoreboardId, kTitleId, kCounterId, kRecordId, kClockId, kOppListId,
				       kOwnListId}) {
			add("source", QString::fromUtf8(obs_source_get_display_name(id)));
			obs_properties_t *props = obs_get_source_properties(id);
			addProps(props);
			obs_properties_destroy(props);
		}
		obs_enum_hotkeys(
			[](void *data, obs_hotkey_id, obs_hotkey_t *key) {
				if (QString::fromUtf8(obs_hotkey_get_name(key)).startsWith("obs-champions-battle-broadcast-kit."))
					*static_cast<QStringList *>(data)
						<< "hotkey\t" + QString::fromUtf8(obs_hotkey_get_description(key));
				return true;
			},
			&out);
		QFile f(QString::fromStdString(arg));
		if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
			return false;
		f.write(out.join('\n').toUtf8());
		return true;
	}
	if (action == "setupInputs") { // arg: text file to write SetupTab::inputsReport() to (the tab is not switched)
		QFile f(QString::fromStdString(arg));
		if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
			return false;
		f.write(setup_->inputsReport().toUtf8());
		return true;
	}
	if (action == "setupSteps") { // arg: text file to write SetupTab::stepsReport() to
		QFile f(QString::fromStdString(arg));
		if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
			return false;
		f.write(setup_->stepsReport().toUtf8());
		return true;
	}
	if (action == "textFocus") {
		g_textFocus = arg == "1";
		return true;
	}
	if (action == "selSet") { // "enabled=1;both=0;opp=0;own=0;area=x,y,w,h" (area= with no value: unset)
		SelectionSettings s = SelectionService::get().settings();
		for (const QString &kv : QString::fromStdString(arg).split(';', Qt::SkipEmptyParts)) {
			QString k = kv.section('=', 0, 0), v = kv.section('=', 1);
			if (k == "enabled")
				s.enabled = v == "1";
			else if (k == "both")
				s.bothSix = v == "1";
			else if (k == "opp")
				s.oppArrange = static_cast<Arrange>(std::clamp(v.toInt(), 0, 3));
			else if (k == "own")
				s.ownArrange = static_cast<Arrange>(std::clamp(v.toInt(), 0, 3));
			else if (k == "area") {
				QStringList n = v.split(',');
				s.areaSet = n.size() == 4;
				s.area = s.areaSet ? sel::Area{n[0].toDouble(), n[1].toDouble(), n[2].toDouble(), n[3].toDouble()}
						   : sel::Area{};
			}
		}
		SelectionService::get().setSettings(s);
		setup_->reload();
		return true;
	}
	if (action == "selCheck") { // arg: png path of the local check image
		QString summary;
		QImage img = setup_->checkImage(&summary);
		return !img.isNull() && img.save(QString::fromStdString(arg));
	}
	return tournament_->testInvoke(action, arg);
}

bool dockTestInvoke(const std::string &action, const std::string &arg)
{
	Dock *d = Dock::instance();
	return d ? d->testInvoke(action, arg) : false;
}

// Dialogs opened by the dock count as text input while they are open.
struct ModalGuard {
	ModalGuard() { ++g_modalDepth; }
	~ModalGuard() { --g_modalDepth; }
};

int execDialog(QDialog &dlg)
{
	ModalGuard guard;
	dlg.setProperty("pbkDialog", true);
	return dlg.exec();
}

bool confirmClear(QWidget *parent, const QString &message)
{
	QMessageBox box(QMessageBox::Question, tl("リセット"), message, QMessageBox::NoButton, parent);
	box.setTextFormat(Qt::PlainText);
	auto *clear = box.addButton(tl("リセットする"), QMessageBox::DestructiveRole);
	auto *cancel = box.addButton(tl("キャンセル"), QMessageBox::RejectRole);
	box.setDefaultButton(cancel);
	box.setEscapeButton(cancel);
	execDialog(box);
	return box.clickedButton() == clear;
}

} // namespace pbk
