#include "dock.hpp"
#include "../../core/i18n.hpp"

#include "../integration.hpp"
#include "../kit.hpp"

#include "../../core/text.hpp"

#include <obs-frontend-api.h>
#include <util/config-file.h>

#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QFileDialog>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QPointer>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QTextDocument>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <memory>
#include <utility>

namespace pbk {

namespace {

QString q(const std::string &s)
{
	return QString::fromStdString(s);
}

QString sessionTitle(const SessionRow &s)
{
	QString kind = s.kind == "stream" ? tl("配信") : tl("録画");
	QString when = QDateTime::fromMSecsSinceEpoch(s.startedAtMs).toString("M/d HH:mm");
	QString t = QString("%1 %2").arg(kind, when);
	if (s.kind == "recording") {
		if (s.layout.value_or("") == "split")
			t += tl("（録画全体（分割））");
		else if (s.layout.value_or("") != "single" && s.state != "active")
			t += tl("（録画全体（分割状況未確認））");
	}
	return t;
}

QString stateLabel(const std::string &st)
{
	if (st == "active")
		return tl("稼働中");
	if (st == "ended")
		return tl("終了");
	if (st == "interrupted")
		return tl("中断");
	return q(st);
}

int sessionPriority(const SessionRow &s)
{
	if (s.state == "active")
		return s.kind == "stream" ? 3 : 2;
	return s.state == "ended" ? 1 : 0;
}

QLabel *summaryLabel(const QString &text, QWidget *parent)
{
	auto *label = new QLabel(text, parent);
	label->setTextFormat(Qt::PlainText);
	label->setWordWrap(true);
	return label;
}

QLabel *sectionTitle(const QString &text, QWidget *parent)
{
	auto *label = summaryLabel(text, parent);
	QFont style = label->font();
	style.setBold(true);
	label->setFont(style);
	return label;
}

QPlainTextEdit *preview(QWidget *parent)
{
	auto *edit = new QPlainTextEdit(parent);
	edit->setReadOnly(true);
	edit->setFixedHeight(108);
	edit->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
	return edit;
}

bool writeExport(const QString &path, const QByteArray &data)
{
	QSaveFile file(path);
	if (file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit())
		return true;
	notify(QString(tl("ファイルを保存できませんでした。 %1")).arg(file.errorString()).toStdString());
	return false;
}

constexpr int kAdopt = 0, kObsTime = 1, kVideoTime = 2, kHeadings = 3;
constexpr char kSummaryConfig[] = "ChampionsBattleBroadcastKit";
constexpr char kNextOutputSince[] = "SummaryNextOutputSince";

} // namespace

SummaryTab::SummaryTab(QWidget *parent) : QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setSpacing(9);
	auto *top = new QHBoxLayout();
	top->addWidget(new QLabel(tl("対象"), this));
	session_ = new QComboBox(this);
	session_->setObjectName("pbkSummarySession");
	session_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	top->addWidget(session_, 1);
	auto *reset = new QPushButton(tl("一括リセット…"), this);
	reset->setObjectName("pbkResetSummary");
	reset->setToolTip(tl("次に開始する配信・録画のまとめを開く準備をします。"));
	top->addWidget(reset);
	connect(reset, &QPushButton::clicked, this, &SummaryTab::resetForNextOutput);
	layout->addLayout(top);
	state_ = summaryLabel(QString(), this);
	state_->setObjectName("pbkSummaryState");
	layout->addWidget(state_);

	chapterPreview_ = preview(this);
	chapterPreview_->setObjectName("pbkChapterPreview");
	chapterPreview_->setFixedHeight(132);
	layout->addWidget(chapterPreview_);
	copyChapters_ = new QPushButton(tl("チャプターをコピー"), this);
	copyChapters_->setObjectName("pbkCopyChapters");
	saveChapters_ = new QPushButton(tl("テキストを保存"), this);
	saveChapters_->setObjectName("pbkSaveChapters");
	auto *chapterButtons = new QHBoxLayout();
	chapterButtons->addWidget(copyChapters_);
	chapterButtons->addWidget(saveChapters_);
	chapterButtons->addStretch();
	layout->addLayout(chapterButtons);

	auto *detailsButton = new QToolButton(this);
	detailsButton->setObjectName("pbkSummaryDetails");
	detailsButton->setText(tl("詳細"));
	detailsButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	detailsButton->setArrowType(Qt::RightArrow);
	detailsButton->setCheckable(true);
	layout->addWidget(detailsButton, 0, Qt::AlignLeft);
	auto *details = new QWidget(this);
	auto *detailsLayout = new QVBoxLayout(details);
	detailsLayout->setContentsMargins(0, 0, 0, 0);
	layout->addWidget(details);
	details->hide();
	connect(detailsButton, &QToolButton::toggled, this, [detailsButton, details](bool open) {
		details->setVisible(open);
		detailsButton->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
	});

	detailsState_ = summaryLabel(QString(), details);
	auto *detailsTop = new QHBoxLayout();
	detailsTop->addWidget(detailsState_, 1);
	clearVideoBtn_ = new QPushButton(tl("動画の調整を戻す…"), details);
	clearVideoBtn_->setObjectName("pbkClearVideoAdjustments");
	clearVideoBtn_->setToolTip(tl("この動画だけの見出しと時刻補正をクリアします。"));
	detailsTop->addWidget(clearVideoBtn_);
	detailsLayout->addLayout(detailsTop);
	connect(clearVideoBtn_, &QPushButton::clicked, this, &SummaryTab::clearVideoAdjustments);
	auto *off = new QHBoxLayout();
	off->addWidget(new QLabel(tl("動画時刻の補正（秒）"), this));
	offset_ = new QSpinBox(this);
	offset_->setObjectName("pbkSummaryOffset");
	offset_->setRange(-86400, 86400);
	offset_->setKeyboardTracking(false);
	off->addWidget(offset_);
	off->addStretch();
	detailsLayout->addLayout(off);

	detailsLayout->addWidget(sectionTitle(tl("見どころとチャプター"), details));
	table_ = new QTableWidget(0, 4, details);
	table_->setObjectName("pbkSummaryMarkers");
	table_->setHorizontalHeaderLabels({tl("採用"), tl("OBS時刻"), tl("動画時刻"), tl("見出し")});
	auto *header = table_->horizontalHeader();
	header->setSectionResizeMode(kAdopt, QHeaderView::ResizeToContents);
	header->setSectionResizeMode(kObsTime, QHeaderView::ResizeToContents);
	header->setSectionResizeMode(kVideoTime, QHeaderView::ResizeToContents);
	header->setSectionResizeMode(kHeadings, QHeaderView::Stretch);
	table_->verticalHeader()->hide();
	table_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
	detailsLayout->addWidget(table_);
	chapterInfo_ = summaryLabel(QString(), details);
	detailsLayout->addWidget(chapterInfo_);
	copyDesc_ = new QPushButton(tl("概要欄の下書きをコピー"), details);
	detailsLayout->addWidget(copyDesc_, 0, Qt::AlignLeft);

	detailsLayout->addWidget(sectionTitle(tl("勝敗とバトルの時刻"), details));
	battleState_ = summaryLabel(QString(), details);
	detailsLayout->addWidget(battleState_);
	battlePreview_ = preview(details);
	battlePreview_->setObjectName("pbkBattlePreview");
	detailsLayout->addWidget(battlePreview_);
	battleNote_ = summaryLabel(QString(), details);
	detailsLayout->addWidget(battleNote_);
	copyBattles_ = new QPushButton(tl("バトルの時刻をコピー"), details);
	copyBattles_->setObjectName("pbkCopyBattles");
	detailsLayout->addWidget(copyBattles_, 0, Qt::AlignLeft);
	saveCsv_ = new QPushButton(tl("進行ログを保存"), details);
	saveCsv_->setObjectName("pbkSaveProgressCsv");
	detailsLayout->addWidget(saveCsv_, 0, Qt::AlignLeft);
	layout->addStretch();

	connect(session_, &QComboBox::currentIndexChanged, this, [this] {
		pinnedSession_ = session_->currentData().toString();
		reloadEntries();
	});
	connect(offset_, &QSpinBox::valueChanged, this, [this](int value) {
		const std::string id = displayedSession_.toStdString();
		if (!id.empty() && offset_->isEnabled())
			saveChange([id, value] { Kit::get().sessions->setOffset(id, value); });
	});
	connect(copyChapters_, &QPushButton::clicked, this, &SummaryTab::copyChapters);
	connect(saveChapters_, &QPushButton::clicked, this, &SummaryTab::saveChapters);
	connect(copyBattles_, &QPushButton::clicked, this, &SummaryTab::copyBattles);
	connect(copyDesc_, &QPushButton::clicked, this, &SummaryTab::copyDescription);
	connect(saveCsv_, &QPushButton::clicked, this, &SummaryTab::saveCsv);
	clearEntries();
	reloadSessions();
}

bool SummaryTab::editingHeading() const
{
	auto *edit = qobject_cast<QLineEdit *>(QApplication::focusWidget());
	return edit && table_->isAncestorOf(edit) && edit->isModified();
}

void SummaryTab::showLatest()
{
	pinnedSession_.clear();
	reloadSessions();
}

bool SummaryTab::prepareNextOutput(int64_t afterMs)
{
	config_t *cfg = obs_frontend_get_profile_config();
	if (!cfg)
		return false;
	config_set_int(cfg, kSummaryConfig, kNextOutputSince, afterMs);
	const bool saved = config_save_safe(cfg, "tmp", nullptr) == CONFIG_SUCCESS;
	pinnedSession_.clear();
	clearEntries();
	reloadSessions();
	return saved;
}

void SummaryTab::resetForNextOutput()
{
	if (confirmClear(this, tl("配信まとめを空にして、次に開始する配信・録画を自動で開きます。\n"
				  "過去のまとめは対象欄から開けます。"))) {
		notify(prepareNextOutput(Kit::get().clock.wallMs()) ? tl("次の配信・録画を待っています")
								 : tl("配信まとめのリセットを保存できませんでした。"));
	}
}

void SummaryTab::reloadSessions()
{
	if (saving_ || editingHeading())
		return;
	++entriesRequest_;
	const auto request = ++sessionRequest_;
	if (!Kit::get().dbReady.load()) {
		const QSignalBlocker blocked(session_);
		session_->clear();
		session_->setEnabled(false);
		clearEntries();
		state_->setText(tl("DBが使用できないため配信まとめを表示できません"));
		return;
	}
	loadingEntries_ = true;
	updateActions();
	auto holder = std::make_shared<std::vector<SessionRow>>();
	const QPointer<SummaryTab> self(this);
	Kit::get().db([holder] { *holder = Kit::get().sessions->listSessions(); },
		      [self, holder, request](bool ok, const std::string &err) {
			      if (!self || self->sessionRequest_ != request)
				      return;
			      if (self->saving_ || self->editingHeading()) {
				      self->loadingEntries_ = false;
				      self->updateActions();
				      return;
			      }
			      if (!ok) {
				      self->clearEntries();
				      self->state_->setText(tl("配信まとめを読み込めませんでした。"));
				      notify(err);
				      return;
			      }
			      const QSignalBlocker blocked(self->session_);
			      self->sessions_ = std::move(*holder);
			      self->session_->clear();
			      config_t *cfg = obs_frontend_get_profile_config();
			      const int64_t since = cfg ? config_get_int(cfg, kSummaryConfig, kNextOutputSince) : 0;
			      int preferred = -1;
			      std::pair<int, int64_t> best{-1, 0};
			      for (size_t i = 0; i < self->sessions_.size(); ++i) {
				      const SessionRow &s = self->sessions_[i];
				      self->session_->addItem(QString(tl("%1　%2")).arg(sessionTitle(s), stateLabel(s.state)),
							     q(s.sessionId));
				      const auto rank = std::make_pair(sessionPriority(s), s.endedAtMs.value_or(s.startedAtMs));
				      if (s.startedAtMs > since && rank > best) {
					      best = rank;
					      preferred = static_cast<int>(i);
				      }
			      }
			      if (since > 0 && preferred < 0) {
				      preferred = self->session_->count();
				      self->session_->addItem(tl("次の配信・録画を待っています"));
			      }
			      const int pinned = self->session_->findData(self->pinnedSession_);
			      self->session_->setCurrentIndex(pinned >= 0 ? pinned : preferred);
			      self->session_->setEnabled(self->session_->count() > 0);
			      self->reloadEntries();
		      });
}

void SummaryTab::reloadEntries()
{
	const auto request = ++entriesRequest_;
	const QString selected = session_->currentData().toString();
	if (selected.isEmpty()) {
		clearEntries();
		state_->setVisible(session_->currentIndex() < 0);
		if (state_->isVisibleTo(this))
			state_->setText(tl("配信や録画の記録がありません。"));
		return;
	}
	if (selected != displayedSession_) {
		clearEntries();
		state_->setText(tl("読み込み中…"));
	}
	loadingEntries_ = true;
	updateActions();
	const std::string id = selected.toStdString();
	struct Data {
		std::optional<SessionRow> session;
		std::vector<MarkerEntry> entries;
		std::vector<SessionResult> results;
	};
	auto data = std::make_shared<Data>();
	const QPointer<SummaryTab> self(this);
	Kit::get().db(
		[id, data] {
			data->session = Kit::get().sessions->session(id);
			data->entries = Kit::get().sessions->entries(id);
			data->results = Kit::get().records->resultsForSession(id);
		},
		[self, selected, data, request](bool ok, const std::string &err) {
			if (!self || self->entriesRequest_ != request || self->session_->currentData().toString() != selected)
				return;
			self->loadingEntries_ = false;
			if (self->saving_ || self->editingHeading()) {
				self->updateActions();
				return;
			}
			if (!ok || !data->session) {
				self->clearEntries();
				self->state_->setText(tl("配信まとめを読み込めませんでした。"));
				if (!ok)
					notify(err);
				return;
			}
			self->displayedSession_ = selected;
			self->sessions_[self->session_->currentIndex()] = std::move(*data->session);
			self->entries_ = std::move(data->entries);
			self->results_ = std::move(data->results);
			self->render();
		});
}

void SummaryTab::clearEntries()
{
	displayedSession_.clear();
	entries_.clear();
	results_.clear();
	summary_ = {};
	battles_ = {};
	haveDescription_ = false;
	loadingEntries_ = false;
	table_->setRowCount(0);
	table_->hide();
	state_->clear();
	state_->show();
	detailsState_->clear();
	chapterInfo_->clear();
	chapterPreview_->clear();
	chapterPreview_->setPlaceholderText(QString());
	battleState_->clear();
	battlePreview_->clear();
	battlePreview_->hide();
	battleNote_->hide();
	updateActions();
}

void SummaryTab::updateActions()
{
	const bool selected = !displayedSession_.isEmpty() && displayedSession_ == session_->currentData().toString();
	const bool editable = selected && !saving_;
	const bool ready = editable && !loadingEntries_;
	const bool chapters = !chapterPreview_->document()->isEmpty();
	offset_->setEnabled(editable);
	table_->setEnabled(editable);
	copyBattles_->setEnabled(ready && !battles_.lines.empty());
	copyChapters_->setEnabled(ready && chapters);
	saveChapters_->setEnabled(ready && chapters);
	copyDesc_->setEnabled(ready && haveDescription_);
	saveCsv_->setEnabled(ready && !entries_.empty());
	const bool adjusted = offset_->value() != 0 ||
			      std::any_of(entries_.begin(), entries_.end(), [](const auto &e) { return e.chapterLabel.has_value(); });
	clearVideoBtn_->setEnabled(ready && adjusted);
}

void SummaryTab::clearVideoAdjustments()
{
	const QString selected = displayedSession_;
	const QString question = QString(tl("%1\nこの動画だけの見出しと時刻補正をクリアします。"))
				 .arg(session_->currentText());
	if (!confirmClear(this, question) || saving_ || selected != displayedSession_ ||
	    selected != session_->currentData().toString())
		return;
	const std::string id = selected.toStdString();
	saveChange([id] { Kit::get().sessions->clearVideoAdjustments(id); });
}

void SummaryTab::saveChange(std::function<void()> work)
{
	if (saving_)
		return;
	saving_ = true;
	updateActions();
	const QPointer<SummaryTab> self(this);
	Kit::get().db(std::move(work), [self](bool ok, const std::string &err) {
		if (!self)
			return;
		self->saving_ = false;
		if (!ok)
			notify(std::string(tl("配信まとめの変更を保存できませんでした。")) + " " + err);
		self->reloadSessions();
	});
}

void SummaryTab::render()
{
	const SessionRow &s = sessions_[static_cast<size_t>(session_->currentIndex())];
	{
		const QSignalBlocker blocked(offset_);
		offset_->setValue(static_cast<int>(s.offsetSeconds));
	}
	QString len = s.durationMs ? q(text::formatElapsedMs(*s.durationMs)) : QString(tl("不明"));
	state_->hide();
	detailsState_->setText(QString(tl("状態　%1　　長さ　%2")).arg(stateLabel(s.state), len));
	summary_ = buildSummary(s, entries_);
	battles_ = buildBattleText(s, results_);

	int w = 0, losses = 0, draws = 0;
	for (const auto &r : results_)
		(r.outcome == "win" ? w : r.outcome == "draw" ? draws : losses) += 1;
	battleState_->setText(results_.empty()
				      ? QString(tl("この動画で記録した勝敗はありません"))
				      : QString(tl("勝敗　この動画の有効な試合 %1（%2）\n"))
						.arg(results_.size()).arg(q(recordShortText(w, losses, draws))).trimmed());
	battlePreview_->setPlainText(q(battles_.text).trimmed());
	battlePreview_->setVisible(!battles_.lines.empty());
	battleNote_->setText(q(battles_.note));
	battleNote_->setVisible(!results_.empty() && !battles_.note.empty());
	table_->setRowCount(0);
	const std::string sid = s.sessionId;
	for (const auto &c : summary_.candidates) {
		if (!c.publicKind)
			continue;
		const int row = table_->rowCount();
		table_->insertRow(row);
		auto *check = new QCheckBox(table_);
		check->setAccessibleName(tl("採用"));
		check->setChecked(c.included);
		check->setToolTip(q(c.excludedReason));
		const std::string mid = c.markerId;
		connect(check, &QCheckBox::toggled, this, [this, mid, sid](bool on) {
			saveChange([mid, sid, on] { Kit::get().sessions->setIncluded(mid, sid, on); });
		});
		table_->setCellWidget(row, kAdopt, check);
		auto *obsTime = new QTableWidgetItem(q(text::formatElapsedMs(c.elapsedMs)));
		obsTime->setFlags(Qt::ItemIsEnabled);
		table_->setItem(row, kObsTime, obsTime);
		const bool outside = c.adjustedMs < 0 || (s.durationMs && c.elapsedMs >= *s.durationMs);
		QString video = outside ? QString(tl("範囲外")) : q(text::formatElapsedMs(c.adjustedMs));
		auto *videoTime = new QTableWidgetItem(video);
		videoTime->setFlags(Qt::ItemIsEnabled);
		videoTime->setToolTip(q(c.excludedReason));
		table_->setItem(row, kVideoTime, videoTime);

		auto *headings = new QWidget(table_);
		auto *editors = new QVBoxLayout(headings);
		editors->setContentsMargins(3, 2, 3, 2);
		editors->setSpacing(3);
		auto addHeading = [&](const QString &label, const QString &placeholder, const std::optional<std::string> &value,
				      bool shared) {
			auto *edit = new QLineEdit(q(value.value_or("")), headings);
			edit->setAccessibleName(label);
			edit->setPlaceholderText(placeholder);
			edit->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
			editors->addWidget(edit);
			connect(edit, &QLineEdit::editingFinished, this, [this, edit, mid, sid, shared, value] {
				if (!edit->isModified())
					return;
				edit->setModified(false);
				std::string v = text::trim(edit->text().toStdString());
				if (text::validateLabel(v, false, text::kMaxMarkerLabelCodepoints) != text::FieldError::None) {
					edit->setText(q(value.value_or("")));
					notify(tl("見出しは120文字以内で、改行を含めないでください"));
					reloadSessions();
					return;
				}
				std::optional<std::string> val = v.empty() ? std::nullopt : std::optional<std::string>(v);
				saveChange([mid, sid, val, shared] {
					if (shared)
						Kit::get().sessions->setSharedLabel(mid, val);
					else
						Kit::get().sessions->setChapterLabel(mid, sid, val);
				});
			});
		};
		addHeading(tl("共通見出し"), q(c.originalLabel), c.sharedLabel, true);
		addHeading(tl("この動画だけの見出し"), tl("この動画だけの見出し"), c.chapterLabel, false);
		table_->setCellWidget(row, kHeadings, headings);
	}
	table_->resizeRowsToContents();
	int tableHeight = table_->horizontalHeader()->sizeHint().height() + 4;
	for (int i = 0; i < std::min(table_->rowCount(), 3); ++i)
		tableHeight += table_->rowHeight(i);
	table_->setFixedHeight(tableHeight);
	table_->setVisible(table_->rowCount() > 0);
	chapterPreview_->setPlaceholderText(table_->rowCount() == 0 ? tl("このセッションに見どころはありません。")
								    : tl("コピーできる見どころがありません。"));
	QStringList lines;
	if (summary_.hasTimestamps)
		for (const auto &line : summary_.lines)
			lines << q(line);
	const QString chapterText = lines.join('\n');
	if (chapterText != chapterPreview_->toPlainText())
		chapterPreview_->setPlainText(chapterText);
	QStringList notes;
	if (!summary_.scopeNote.empty())
		notes << q(summary_.scopeNote);
	if (summary_.hasTimestamps && summary_.isMemo)
		notes << q(summary_.memoReason);
	chapterInfo_->setText(notes.join('\n'));
	chapterInfo_->setVisible(!notes.empty());
	haveDescription_ = summary_.hasTimestamps || !text::trim(s.titleSnapshot).empty() || !text::trim(s.conditionsSnapshot).empty() ||
			   std::any_of(entries_.begin(), entries_.end(), [](const auto &e) { return e.kind == "match_start"; });
	updateActions();
}

void SummaryTab::copyChapters()
{
	if (!copyChapters_->isEnabled())
		return;
	QGuiApplication::clipboard()->setText(chapterPreview_->toPlainText());
	notify(tl("チャプターをコピーしました"));
}

void SummaryTab::saveChapters()
{
	if (!saveChapters_->isEnabled())
		return;
	const QByteArray data = chapterPreview_->toPlainText().toUtf8();
	const QString path = QFileDialog::getSaveFileName(this, tl("テキストを保存"), "chapters.txt", "Text (*.txt)");
	if (!path.isEmpty() && writeExport(path, data))
		notify(tl("チャプターを保存しました"));
}

void SummaryTab::copyBattles()
{
	if (!copyBattles_->isEnabled())
		return;
	QGuiApplication::clipboard()->setText(q(battles_.text));
	notify(tl("バトルの時刻をコピーしました"));
}

void SummaryTab::copyDescription()
{
	if (!copyDesc_->isEnabled())
		return;
	QGuiApplication::clipboard()->setText(q(summary_.descriptionText));
	notify(tl("概要欄の下書きをコピーしました"));
}

void SummaryTab::saveCsv()
{
	if (!saveCsv_->isEnabled())
		return;
	const QByteArray csv = "\xEF\xBB\xBF" + QByteArray::fromStdString(buildCsv(entries_));
	const QString path = QFileDialog::getSaveFileName(this, tl("進行ログを保存"), "progress-log.csv", "CSV (*.csv)");
	if (!path.isEmpty() && writeExport(path, csv))
		notify(tl("進行ログを保存しました：") + path.toStdString());
}

} // namespace pbk
