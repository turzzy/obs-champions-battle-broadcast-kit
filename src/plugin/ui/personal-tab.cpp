#include "dock.hpp"
#include "../../core/i18n.hpp"

#include "../chat-source.hpp"
#include "../commands.hpp"
#include "../integration.hpp"
#include "../kit.hpp"
#include "../obs-util.hpp"
#include "../overlays.hpp"
#include "../selection-service.hpp"

#include "../../core/text.hpp"

#include <obs-frontend-api.h>
#include <util/bmem.h>

#include <QClipboard>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>
#include <QUrl>
#include <QVBoxLayout>

#include <cstring>
#include <set>

namespace pbk {

int execDialog(QDialog &dlg);

namespace {

void addHistoryControls(QWidget *parent, QVBoxLayout *layout)
{
	auto *row = new QHBoxLayout();
	auto *enable = new QCheckBox(tl("勝敗入力時に対戦画像を保存"), parent);
	enable->setChecked(Kit::get().history.enabled);
	auto *options = new QPushButton(tl("保存設定…"), parent);
	auto *open = new QPushButton(tl("フォルダを開く"), parent);
	row->addWidget(enable);
	row->addStretch();
	row->addWidget(options);
	row->addWidget(open);
	layout->addLayout(row);

	auto *status = new QLabel(parent);
	status->setWordWrap(true);
	status->setTextFormat(Qt::PlainText);
	status->setStyleSheet("color: #B8CAEB;");
	status->hide();
	layout->addWidget(status);
	auto notify = [status](const QString &message) {
		status->setText(message);
		status->setVisible(!message.isEmpty());
	};
	QObject::connect(Kit::get().events, &KitEvents::historyNotice, status, notify);
	auto apply = [enable, open, notify](const HistorySettings &s) {
		const bool ok = saveHistorySettings(s);
		enable->setChecked(Kit::get().history.enabled);
		open->setToolTip(QDir::toNativeSeparators(Kit::get().history.folder));
		notify(ok ? QString() : QString(tl("対戦画像の設定を保存できませんでした")));
	};
	open->setToolTip(QDir::toNativeSeparators(Kit::get().history.folder));
	QObject::connect(enable, &QCheckBox::clicked, parent, [apply](bool on) {
		auto s = Kit::get().history;
		s.enabled = on;
		apply(s);
	});
	QObject::connect(open, &QPushButton::clicked, parent, [notify] {
		const QDir dir(Kit::get().history.folder);
		if (!dir.mkpath(".") || !QDesktopServices::openUrl(QUrl::fromLocalFile(dir.absolutePath())))
			notify(tl("保存先を開けませんでした"));
	});
	QObject::connect(options, &QPushButton::clicked, parent, [parent, apply] {
		auto s = Kit::get().history;
		QDialog dialog(parent);
		dialog.setWindowTitle(tl("対戦履歴の保存設定"));
		auto *form = new QVBoxLayout(&dialog);
		form->addWidget(new QLabel(tl("保存先（PNG）"), &dialog));
		auto *pathRow = new QHBoxLayout();
		auto *path = new QLineEdit(QDir::toNativeSeparators(s.folder), &dialog);
		path->setReadOnly(true);
		path->setMinimumWidth(270);
		auto *browse = new QPushButton(tl("変更…"), &dialog);
		auto *reset = new QPushButton(tl("標準に戻す"), &dialog);
		pathRow->addWidget(path);
		pathRow->addWidget(browse);
		pathRow->addWidget(reset);
		form->addLayout(pathRow);
		QObject::connect(browse, &QPushButton::clicked, &dialog, [&] {
			const QString folder = QFileDialog::getExistingDirectory(&dialog, tl("対戦画像の保存先"), s.folder);
			if (!folder.isEmpty()) {
				s.folder = folder;
				path->setText(QDir::toNativeSeparators(folder));
			}
		});
		QObject::connect(reset, &QPushButton::clicked, &dialog, [&] {
			s.folder = defaultHistoryFolder();
			path->setText(QDir::toNativeSeparators(s.folder));
		});
		auto *name = new QCheckBox(tl("相手のトレーナー名を画像に含める"), &dialog);
		name->setChecked(s.includeName);
		form->addWidget(name);
		auto *hint = new QLabel(tl("オンにすると、配信のモザイク設定にかかわらず、見せ合い時の相手名をそのまま保存します。"), &dialog);
		hint->setWordWrap(true);
		form->addWidget(hint);
		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
		form->addWidget(buttons);
		QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
		QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
		if (execDialog(dialog) == QDialog::Accepted) {
			s.includeName = name->isChecked();
			apply(s);
		}
	});
}

std::string currentCollection()
{
	char *name = obs_frontend_get_current_scene_collection();
	std::string result = name ? name : "";
	bfree(name);
	return result;
}

// libobs signal (any thread): asks the tab to re-read its source lists.
void onSourceListChanged(void *data, calldata_t *)
{
	auto *timer = static_cast<QTimer *>(data);
	QMetaObject::invokeMethod(timer, [timer] { timer->start(); }, Qt::QueuedConnection);
}

constexpr const char *kSourceSignals[] = {"source_create", "source_remove", "source_destroy", "source_rename"};

// Settings of a public game view changed (source properties, obs-websocket): its input and name position may differ.
// Other sources are ignored, so a text source that updates every second does not keep re-reading the lists.
void onSourceUpdated(void *data, calldata_t *cd)
{
	auto *src = static_cast<obs_source_t *>(calldata_ptr(cd, "source"));
	const char *id = src ? obs_source_get_unversioned_id(src) : nullptr;
	if (id && std::strcmp(id, kGameViewId) == 0)
		onSourceListChanged(data, cd);
}

} // namespace

void watchSourceList(QTimer *timer)
{
	for (const char *sig : kSourceSignals)
		signal_handler_connect(obs_get_signal_handler(), sig, onSourceListChanged, timer);
	signal_handler_connect(obs_get_signal_handler(), "source_update", onSourceUpdated, timer);
}

void unwatchSourceList(QTimer *timer)
{
	for (const char *sig : kSourceSignals)
		signal_handler_disconnect(obs_get_signal_handler(), sig, onSourceListChanged, timer);
	signal_handler_disconnect(obs_get_signal_handler(), "source_update", onSourceUpdated, timer);
}

namespace {


// Sources of a type that appear in the scenes assigned to `role` (all of that type when none).
std::vector<SourceRef> sourcesForRole(SceneRole role, const char *typeId)
{
	std::vector<SourceRef> out;
	std::set<std::string> seen;
	Kit &k = Kit::get();
	for (const auto &sc : listScenes()) {
		if (k.roleOfScene(sc.uuid) != role)
			continue;
		obs_source_t *scene = obs_get_source_by_uuid(sc.uuid.c_str());
		if (!scene)
			continue;
		walkVisible(scene, [&](obs_source_t *src, const std::vector<std::string> &) {
			const char *id = obs_source_get_unversioned_id(src);
			if (id && std::string(id) == typeId && seen.insert(uuidOf(src)).second)
				out.push_back({uuidOf(src), nameOf(src)});
		});
		obs_source_release(scene);
	}
	if (out.empty())
		out = sourcesOfType(typeId);
	return out;
}

} // namespace

PersonalTab::PersonalTab(Dock *dock) : QWidget(dock), dock_(dock)
{
	auto *layout = new QVBoxLayout(this);
	auto *top = new QHBoxLayout();
	top->addWidget(new QLabel(tl("設定する場面"), this));
	role_ = new QComboBox(this);
	for (SceneRole r : {SceneRole::Battle, SceneRole::Commentary, SceneRole::Break, SceneRole::Result})
		role_->addItem(roleLabel(r), roleKey(r));
	top->addWidget(role_);
	top->addStretch();
	resetBtn_ = new QPushButton(tl("一括リセット…"), this);
	resetBtn_->setObjectName("pbkClearStreamInputs");
	resetBtn_->setToolTip(tl("新しい配信に向けて個人配信の入力と進行状況をリセットします。"));
	top->addWidget(resetBtn_);
	connect(resetBtn_, &QPushButton::clicked, this, &PersonalTab::clearStreamInputs);
	layout->addLayout(top);
	auto *form = new QFormLayout();
	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	titleSource_ = new QComboBox(this);
	title_ = new QLineEdit(this);
	conditions_ = new QLineEdit(this);
	form->addRow(tl("テロップ"), titleSource_);
	form->addRow(tl("企画名"), title_);
	form->addRow(tl("条件文"), conditions_);
	counterSource_ = new QComboBox(this);
	counterName_ = new QLineEdit(this);
	form->addRow(tl("対象ソース"), counterSource_);
	form->addRow(tl("カウンター名"), counterName_);
	layout->addLayout(form);

	auto *counterRow = new QHBoxLayout();
	counterValue_ = new QLabel("0", this);
	counterValue_->setStyleSheet("font-size: 20px; font-weight: bold;");
	plusBtn_ = new QPushButton("+1", this);
	counterEdit_ = new QSpinBox(this);
	counterEdit_->setRange(0, kCounterMax);
	setBtn_ = new QPushButton(tl("値を訂正"), this);
	counterRow->addWidget(counterValue_);
	counterRow->addWidget(plusBtn_);
	counterRow->addStretch();
	counterRow->addWidget(counterEdit_);
	counterRow->addWidget(setBtn_);
	layout->addLayout(counterRow);

	// 今日の勝敗 (adopted item ①): one press per game. The new-tally button is kept apart from the daily three.
	auto *line = new QFrame(this);
	line->setFrameShape(QFrame::HLine);
	line->setFrameShadow(QFrame::Sunken);
	layout->addWidget(line);
	auto *recHead = new QHBoxLayout();
	recHead->addWidget(new QLabel(tl("<b>今日の勝敗</b>"), this));
	recHead->addStretch();
	recHead->addWidget(new QLabel(tl("勝敗ソース"), this));
	recordSource_ = new QComboBox(this);
	recHead->addWidget(recordSource_);
	layout->addLayout(recHead);
	recordValue_ = new QLabel("—", this);
	recordValue_->setStyleSheet("font-size: 22px; font-weight: bold;");
	layout->addWidget(recordValue_);
	auto *recRow = new QHBoxLayout();
	winBtn_ = new QPushButton(tl("勝ち"), this);
	lossBtn_ = new QPushButton(tl("負け"), this);
	drawBtn_ = new QPushButton(tl("引き分け"), this);
	recordUndoBtn_ = new QPushButton(tl("直前を戻す"), this);
	recordEditBtn_ = new QPushButton(tl("勝敗を直す…"), this);
	recordEditBtn_->setToolTip(tl("勝ち・負け・引き分けの件数を直接入力できます。"));
	for (QPushButton *b : {winBtn_, lossBtn_})
		b->setMinimumHeight(36);
	recRow->addWidget(winBtn_);
	recRow->addWidget(lossBtn_);
	recRow->addWidget(drawBtn_);
	recRow->addWidget(recordUndoBtn_);
	recRow->addWidget(recordEditBtn_);
	layout->addLayout(recRow);
	auto *tallyRow = new QHBoxLayout();
	recordHint_ = new QLabel(this);
	recordHint_->setWordWrap(true);
	recordHint_->setStyleSheet("color: #9AA3AE;");
	tallyBtn_ = new QPushButton(tl("本日の集計を開始"), this);
	tallyRow->addWidget(recordHint_, 1);
	tallyRow->addSpacing(24);
	tallyRow->addWidget(tallyBtn_, 0, Qt::AlignRight | Qt::AlignBottom);
	layout->addSpacing(8);
	layout->addLayout(tallyRow);
	addHistoryControls(this, layout);
	auto *line2 = new QFrame(this);
	line2->setFrameShape(QFrame::HLine);
	line2->setFrameShadow(QFrame::Sunken);
	layout->addWidget(line2);

	// RTAタイマー (A-27): built in, counts in total hours and keeps going while OBS is closed.
	auto *clockHead = new QHBoxLayout();
	clockHead->addWidget(new QLabel(tl("<b>RTAタイマー（経過時間）</b>"), this));
	clockHead->addStretch();
	clockValue_ = new QLabel("0:00:00", this);
	clockValue_->setStyleSheet("font-size: 22px; font-weight: bold;");
	clockHead->addWidget(clockValue_);
	layout->addLayout(clockHead);
	auto *clockRow = new QHBoxLayout();
	clockToggleBtn_ = new QPushButton(tl("開始"), this);
	clockToggleBtn_->setMinimumHeight(32);
	clockResetBtn_ = new QPushButton(tl("0に戻す"), this);
	clockSetBtn_ = new QPushButton(tl("経過時間を設定…"), this);
	clockRow->addWidget(clockToggleBtn_);
	clockRow->addWidget(clockResetBtn_);
	clockRow->addWidget(clockSetBtn_);
	layout->addLayout(clockRow);
	clockHint_ = new QLabel(this);
	clockHint_->setWordWrap(true);
	clockHint_->setStyleSheet("color: #9AA3AE;");
	layout->addWidget(clockHint_);
	connect(clockToggleBtn_, &QPushButton::clicked, this, [this] { clockAction("toggle"); });
	connect(clockResetBtn_, &QPushButton::clicked, this, [this] { clockAction("reset"); });
	connect(clockSetBtn_, &QPushButton::clicked, this, [this] {
		bool ok = false;
		QString t = QInputDialog::getText(this, tl("RTAタイマー"),
						  tl("表示する経過時間（時:分:秒。例 23:59:55）"), QLineEdit::Normal,
						  QString::fromStdString(challengeClockText()), &ok);
		if (ok)
			clockAction("set=" + t.toStdString());
	});
	auto *line3 = new QFrame(this);
	line3->setFrameShape(QFrame::HLine);
	line3->setFrameShadow(QFrame::Sunken);
	layout->addWidget(line3);

	// 見どころ = a chapter: what it does and when it can be pressed, next to the button.
	auto *chapterTitle = new QLabel(tl("<b>見どころ（章）</b>"), this);
	layout->addWidget(chapterTitle);
	auto *chapterHelp = new QLabel(tl("見どころの時刻は［配信まとめ］からチャプターとしてコピーできます。"), this);
	chapterHelp->setWordWrap(true);
	chapterHelp->setStyleSheet("color: #9AA3AE;");
	layout->addWidget(chapterHelp);
	auto *actions = new QHBoxLayout();
	markerBtn_ = new QPushButton(tl("見どころを記録"), this);
	markerBtn_->setMinimumHeight(32);
	auto *summaryBtn = new QPushButton(tl("配信まとめを開く"), this);
	actions->addWidget(markerBtn_);
	actions->addWidget(summaryBtn);
	layout->addLayout(actions);
	markerHint_ = new QLabel(this);
	markerHint_->setWordWrap(true);
	markerHint_->setStyleSheet("color: #9AA3AE;");
	layout->addWidget(markerHint_);
	result_ = new QLabel(this);
	result_->setWordWrap(true);
	layout->addWidget(result_);

	// コメント欄 (FB-43): paste the stream's (or channel's) URL; the comment view source does the rest.
	auto *chatLine = new QFrame(this);
	chatLine->setFrameShape(QFrame::HLine);
	chatLine->setFrameShadow(QFrame::Sunken);
	layout->addWidget(chatLine);
	layout->addWidget(new QLabel(tl("<b>コメント欄</b>"), this));
	auto *chatRow = new QHBoxLayout();
	chatUrl_ = new QLineEdit(this);
	chatUrl_->setPlaceholderText(tl("YouTube の配信の URL、Twitch・Kick のチャンネルの URL など"));
	chatApplyBtn_ = new QPushButton(tl("表示する"), this);
	chatRow->addWidget(chatUrl_, 1);
	chatRow->addWidget(chatApplyBtn_);
	layout->addLayout(chatRow);
	// Getting the URL (FB-45): copy it where it is shown, then one press here.
	auto *chatHow =
		new QLabel(tl("YouTube は配信ページ、Twitch・Kick はチャンネルページの URL を貼り付けます。"), this);
	chatHow->setWordWrap(true);
	layout->addWidget(chatHow);
	auto *chatRow2 = new QHBoxLayout();
	chatPasteBtn_ = new QPushButton(tl("コピーした URL で表示"), this);
	auto *studioBtn = new QPushButton(tl("YouTube Studio を開く"), this);
	studioBtn->setToolTip(tl("YouTube Studio の［ライブ配信を開始］から配信 URL を確認できます。"));
	chatRow2->addWidget(chatPasteBtn_);
	chatRow2->addWidget(studioBtn);
	chatRow2->addStretch();
	layout->addLayout(chatRow2);
	connect(chatPasteBtn_, &QPushButton::clicked, this, [this] { pasteChatUrl(); });
	connect(studioBtn, &QPushButton::clicked, this,
		[] { QDesktopServices::openUrl(QUrl(QStringLiteral("https://studio.youtube.com/"))); });
	chatState_ = new QLabel(this);
	chatState_->setWordWrap(true);
	chatState_->setStyleSheet("color: #9AA3AE;");
	layout->addWidget(chatState_);
	layout->addStretch();
	connect(chatApplyBtn_, &QPushButton::clicked, this, [this] { applyChatUrl(chatUrl_->text().toStdString()); });
	connect(chatUrl_, &QLineEdit::returnPressed, this, [this] { applyChatUrl(chatUrl_->text().toStdString()); });

	connect(role_, &QComboBox::currentIndexChanged, this, [this] {
		if (!loading_)
			reload();
	});
	connect(titleSource_, &QComboBox::currentIndexChanged, this, [this] { loadFields(); });
	connect(counterSource_, &QComboBox::currentIndexChanged, this, [this] { loadFields(); });
	connect(title_, &QLineEdit::editingFinished, this, &PersonalTab::saveTitle);
	connect(conditions_, &QLineEdit::editingFinished, this, &PersonalTab::saveTitle);
	connect(counterName_, &QLineEdit::editingFinished, this, [this] {
		if (loading_)
			return;
		obs_source_t *c = currentCounter();
		if (!c)
			return;
		CounterInfo info = readCounter(c);
		std::string name = text::trim(counterName_->text().toStdString());
		if (text::validateLabel(name, false) != text::FieldError::None) {
			result_->setText(tl("カウンター名は64文字以内で、改行を含めないでください"));
			obs_source_release(c);
			return;
		}
		info.name = name;
		writeCounter(c, info);
		commands::scheduleCollectionSave();
		obs_source_release(c);
	});
	connect(plusBtn_, &QPushButton::clicked, this, &PersonalTab::addCounter);
	connect(setBtn_, &QPushButton::clicked, this, [this] { setCounterValue(counterEdit_->value()); });
	connect(markerBtn_, &QPushButton::clicked, this, &PersonalTab::marker);
	connect(winBtn_, &QPushButton::clicked, this, [this] { recordAction("win"); });
	connect(lossBtn_, &QPushButton::clicked, this, [this] { recordAction("loss"); });
	connect(drawBtn_, &QPushButton::clicked, this, [this] { recordAction("draw"); });
	connect(recordUndoBtn_, &QPushButton::clicked, this, [this] { recordAction("undo"); });
	connect(recordEditBtn_, &QPushButton::clicked, this, [this] { recordAction("edit"); });
	connect(tallyBtn_, &QPushButton::clicked, this, [this] { recordAction("start"); });
	connect(recordSource_, &QComboBox::currentIndexChanged, this, [this] {
		if (loading_)
			return;
		Kit::get().loadRecord(currentRecordUuid());
		refreshRecord();
	});
	connect(Kit::get().events, &KitEvents::recordsChanged, this, &PersonalTab::refreshRecord);
	// A newly added 勝敗 source (or counter / title) appears without changing the scene choice.
	sourcesChanged_ = new QTimer(this);
	sourcesChanged_->setSingleShot(true);
	sourcesChanged_->setInterval(300);
	connect(sourcesChanged_, &QTimer::timeout, this, &PersonalTab::reload);
	watchSourceList(sourcesChanged_);
	connect(summaryBtn, &QPushButton::clicked, this, [this] { dock_->openSummary(); });

	auto *poll = new QTimer(this);
	poll->setInterval(250);
	connect(poll, &QTimer::timeout, this, [this] {
		refreshClock();
		bool live = !Kit::get().outputs->positionsNow().empty();
		markerBtn_->setEnabled(live);
		markerHint_->setText(!live ? tl("配信か録画を始めると記録できます（一時停止中を除く）。")
				     : Kit::get().outputs->recordingRunning()
					     ? tl("時刻を記録し、録画に章「見どころ」を追加します。")
					     : tl("配信の経過時刻を記録します。"));
		// Hotkeys and other docks can change the counter: keep the shown value current.
		obs_source_t *c = currentCounter();
		if (c) {
			counterValue_->setText(QString::number(readCounter(c).value));
			obs_source_release(c);
		}
	});
	poll->start();
	reload();
}

PersonalTab::~PersonalTab()
{
	unwatchSourceList(sourcesChanged_);
}

obs_source_t *PersonalTab::currentTitle() const
{
	std::string u = titleSource_->currentData().toString().toStdString();
	return u.empty() ? nullptr : obs_get_source_by_uuid(u.c_str());
}

obs_source_t *PersonalTab::currentCounter() const
{
	std::string u = counterSource_->currentData().toString().toStdString();
	return u.empty() ? nullptr : obs_get_source_by_uuid(u.c_str());
}

void PersonalTab::reload()
{
	if (loading_)
		return;
	loading_ = true;
	SceneRole role = roleFromKey(role_->currentData().toString().toStdString());
	auto fill = [](QComboBox *c, const std::vector<SourceRef> &refs) {
		QString keep = c->currentData().toString();
		c->clear();
		for (const auto &r : refs)
			c->addItem(QString::fromStdString(r.name), QString::fromStdString(r.uuid));
		int i = c->findData(keep);
		if (i >= 0)
			c->setCurrentIndex(i);
	};
	fill(titleSource_, sourcesForRole(role, kTitleId));
	fill(counterSource_, sourcesForRole(role, kCounterId));
	fill(recordSource_, sourcesForRole(role, kRecordId));
	loading_ = false;
	loadFields();
	Kit::get().loadRecord(currentRecordUuid());
	refreshRecord();
	refreshChat();
}

void PersonalTab::applyChatUrl(const std::string &input)
{
	chatState_->setText(QString::fromStdString(setChatInput(input)));
	commands::scheduleCollectionSave();
	refreshChat();
}

void PersonalTab::pasteChatUrl()
{
	const QString text = QGuiApplication::clipboard()->text().trimmed();
	if (text.isEmpty()) {
		chatState_->setText(tl("コピーした文字がありません。URL をコピーしてから押してください"));
		return;
	}
	chatUrl_->setText(text);
	applyChatUrl(text.toStdString());
}

void PersonalTab::refreshChat()
{
	auto chats = chatSources();
	if (chats.empty()) {
		chatState_->setText(tl("OBS の［ソース］→［＋］から［コメント欄（対戦配信）］を追加してください。"));
		return;
	}
	if (!chatUrl_->hasFocus())
		chatUrl_->setText(QString::fromStdString(chats.front().input));
	chatState_->setText(QString::fromStdString(chats.front().state));
}

std::string PersonalTab::currentRecordUuid() const
{
	return recordSource_->currentData().toString().toStdString();
}

bool PersonalTab::selectRecordSource(const std::string &name)
{
	int i = recordSource_->findText(QString::fromStdString(name));
	if (i < 0) {
		reload();
		i = recordSource_->findText(QString::fromStdString(name));
	}
	if (i < 0)
		return false;
	recordSource_->setCurrentIndex(i);
	return true;
}

void PersonalTab::refreshClock()
{
	ChallengeClock c = challengeClock();
	clockValue_->setText(QString::fromStdString(challengeClockText()));
	clockToggleBtn_->setText(c.running ? tl("一時停止") : (c.heldMs > 0 ? tl("再開") : tl("開始")));
	bool placed = false;
	obs_enum_sources(
		[](void *d, obs_source_t *s) {
			if (std::string(obs_source_get_unversioned_id(s)) == kClockId) {
				*static_cast<bool *>(d) = true;
				return false;
			}
			return true;
		},
		&placed);
	clockHint_->setText(!placed ? tl("OBSのソース追加から「RTAタイマー（対戦配信）」を配置してください")
				    : tl("24時間を超えても計測を続けます。OBS を閉じても進みます。"));
}

bool PersonalTab::clockAction(const std::string &action, bool ask)
{
	if (action == "reset" && ask &&
	    QMessageBox::question(this, tl("RTAタイマー"), tl("RTAタイマーを止めて 0:00:00 に戻します。")) != QMessageBox::Yes)
		return false;
	std::optional<int64_t> setTo;
	if (action.rfind("set=", 0) == 0) {
		setTo = parseClock(action.substr(4));
		if (!setTo) {
			result_->setText(tl("時刻は「時:分:秒」（例 23:59:55、時は0〜9999）で入力してください"));
			return false;
		}
	} else if (action != "toggle" && action != "start" && action != "pause" && action != "reset") {
		return false;
	}
	bool saved = changeChallengeClock([&](ChallengeClock &c, int64_t now) {
		if (setTo)
			c.set(now, *setTo);
		else if (action == "reset")
			c.reset();
		else if (action == "start" || (action == "toggle" && !c.running))
			c.start(now);
		else
			c.pause(now);
	});
	result_->setText(saved ? QString() : QString(tl("RTAタイマーの状態を保存できませんでした（OBS を閉じるまでは動きます）")));
	refreshClock();
	return true;
}

void PersonalTab::refreshRecord()
{
	std::string uuid = currentRecordUuid();
	bool db = Kit::get().dbReady.load();
	if (uuid.empty()) {
		recordValue_->setText("—");
		recordHint_->setText(tl("OBSのソース追加から「今日の勝敗（対戦配信）」を配置してください"));
		for (QPushButton *b : {winBtn_, lossBtn_, drawBtn_, recordUndoBtn_, recordEditBtn_, tallyBtn_})
			b->setEnabled(false);
		return;
	}
	auto s = Kit::get().recordState(uuid);
	bool open = s && s->tallyId;
	recordValue_->setText(open ? tl("本日 ") + QString::fromStdString(s->text()) : QString(tl("集計前")));
	recordHint_->setText(open ? QString(tl("新しく数えるときだけ、右のボタンで0勝0敗から始めます"))
				  : QString(tl("初回は「本日の集計を開始」を押してください")));
	winBtn_->setEnabled(db && open && !recordBusy_);
	lossBtn_->setEnabled(db && open && !recordBusy_);
	drawBtn_->setEnabled(db && open && !recordBusy_);
	recordUndoBtn_->setEnabled(db && open && s->undoAvailable && !recordBusy_);
	recordEditBtn_->setEnabled(db && !recordBusy_); // also starts a tally when none is open
	tallyBtn_->setEnabled(db && !recordBusy_);
}

void PersonalTab::recordAction(const std::string &action, bool ask)
{
	std::string uuid = currentRecordUuid();
	auto done = [this](const CommandResult &r) {
		recordBusy_ = false;
		result_->setText(QString::fromStdString(r.message));
		result_->setStyleSheet(r.ok ? QString() : QString("color: #F07167;"));
		notify(r.message);
		refreshRecord();
	};
	if (action == "start") {
		auto s = Kit::get().recordState(uuid);
		if (ask && s && s->tallyId) {
			QMessageBox box(QMessageBox::Question, tl("本日の集計を開始"),
					QString(tl("現在の集計（%1）を閉じて、0勝0敗から新しく数えます。\n"
						"閉じた集計は配信まとめから参照できます。"))
						.arg(QString::fromStdString(s->text())),
					QMessageBox::NoButton, this);
			auto *yes = box.addButton(tl("新しく数える"), QMessageBox::AcceptRole);
			box.addButton(tl("キャンセル"), QMessageBox::RejectRole);
			execDialog(box); // modal: the dock's update keys stay suppressed while it is open
			if (box.clickedButton() != yes)
				return;
		}
		recordBusy_ = true;
		refreshRecord();
		commands::recordStart(uuid, done);
		return;
	}
	if (action == "edit" || action.rfind("set=", 0) == 0) {
		auto s = Kit::get().recordState(uuid);
		int wins = s && s->tallyId ? s->wins : 0, losses = s && s->tallyId ? s->losses : 0;
		int draws = s && s->tallyId ? s->draws : 0;
		if (action == "edit") {
			QDialog dlg(this);
			dlg.setWindowTitle(tl("勝敗を直す"));
			auto *form = new QFormLayout(&dlg);
			auto *note = new QLabel(
				tl("今日の集計を指定した件数に更新します。配信・録画の時刻は記録しません。"), &dlg);
			note->setWordWrap(true);
			form->addRow(note);
			auto *w = new QSpinBox(&dlg), *l = new QSpinBox(&dlg), *dr = new QSpinBox(&dlg);
			for (QSpinBox *b : {w, l, dr}) {
				b->setRange(0, RecordStore::kMaxManual);
				b->setMinimumWidth(100);
			}
			w->setValue(wins);
			l->setValue(losses);
			dr->setValue(draws);
			form->addRow(tl("勝ち"), w);
			form->addRow(tl("負け"), l);
			form->addRow(tl("引き分け"), dr);
			auto *buttons = new QDialogButtonBox(&dlg);
			buttons->addButton(tl("直す"), QDialogButtonBox::AcceptRole);
			buttons->addButton(tl("キャンセル"), QDialogButtonBox::RejectRole);
			form->addRow(buttons);
			connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
			connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
			w->selectAll();
			if (execDialog(dlg) != QDialog::Accepted)
				return;
			wins = w->value();
			losses = l->value();
			draws = dr->value();
		} else {
			// "set=W-L" or "set=W-L-D" (test hook and scripts; without D the draws stay as they are)
			const std::string v = action.substr(4);
			const auto dash = v.find('-');
			const auto dash2 = dash == std::string::npos ? std::string::npos : v.find('-', dash + 1);
			try {
				if (dash == std::string::npos)
					throw std::invalid_argument("no dash");
				wins = std::stoi(v.substr(0, dash));
				losses = std::stoi(v.substr(dash + 1, dash2 == std::string::npos ? std::string::npos : dash2 - dash - 1));
				draws = dash2 == std::string::npos ? -1 : std::stoi(v.substr(dash2 + 1));
			} catch (const std::exception &) {
				done({false, tl("勝敗は「勝ち-負け」または「勝ち-負け-引き分け」の形で入れてください（例 58-20-1）")});
				return;
			}
		}
		recordBusy_ = true;
		refreshRecord();
		commands::recordSet(uuid, wins, losses, draws, done);
		return;
	}
	recordBusy_ = true;
	refreshRecord();
	if (action == "undo")
		commands::recordUndo(uuid, done);
	else
		commands::recordResult(uuid, action == "win" ? Outcome::Win : action == "draw" ? Outcome::Draw : Outcome::Loss,
				       Kit::get().outputs->positionsNow(), done);
}

void PersonalTab::loadFields()
{
	if (loading_)
		return;
	loading_ = true;
	obs_source_t *t = currentTitle();
	title_->setEnabled(t != nullptr);
	conditions_->setEnabled(t != nullptr);
	if (t) {
		TitleInfo info = readTitle(t);
		title_->setText(QString::fromStdString(info.title));
		conditions_->setText(QString::fromStdString(info.conditions));
		obs_source_release(t);
	} else {
		title_->clear();
		conditions_->clear();
	}
	obs_source_t *c = currentCounter();
	for (QWidget *w : std::initializer_list<QWidget *>{counterName_, plusBtn_, setBtn_, counterEdit_})
		w->setEnabled(c != nullptr);
	if (c) {
		CounterInfo info = readCounter(c);
		counterName_->setText(QString::fromStdString(info.name));
		counterValue_->setText(QString::number(info.value));
		counterEdit_->setValue(info.value);
		obs_source_release(c);
	} else {
		counterName_->clear();
		counterValue_->setText("—");
	}
	loading_ = false;
}

void PersonalTab::saveTitle()
{
	if (loading_)
		return;
	obs_source_t *t = currentTitle();
	if (!t)
		return;
	std::string title = text::trim(title_->text().toStdString());
	std::string cond = text::trim(conditions_->text().toStdString());
	if (text::validateLabel(title, false, text::kMaxMarkerLabelCodepoints) != text::FieldError::None ||
	    text::validateLabel(cond, false, text::kMaxMarkerLabelCodepoints) != text::FieldError::None) {
		result_->setText(tl("企画名・条件文は120文字以内で、改行を含めないでください"));
		obs_source_release(t);
		return;
	}
	writeTitle(t, {title, cond});
	commands::scheduleCollectionSave();
	obs_source_release(t);
}

void PersonalTab::clearStreamInputs()
{
	const auto collection = currentCollection();
	if (recordBusy_ || !confirmClear(this, tl("全シーンの企画名・条件文・コメントURLを消去します。\n"
						 "カウンターと勝敗をゼロにし、RTAタイマーを停止してゼロに戻します。\n"
						 "過去の記録は履歴に保存されます。")) ||
	    collection != currentCollection())
		return;
	std::vector<std::string> recordSources;
	for (const auto &source : sourcesOfType(kRecordId))
		recordSources.push_back(source.uuid);
	recordBusy_ = true;
	resetBtn_->setEnabled(false);
	refreshRecord();
	const QPointer<PersonalTab> self(this);
	const int64_t afterMs = Kit::get().clock.wallMs();
	Kit::get().restartTallies(recordSources, [self, collection, afterMs](bool ok, const std::string &err) {
		if (!self)
			return;
		self->recordBusy_ = false;
		self->resetBtn_->setEnabled(true);
		self->refreshRecord();
		if (!ok) {
			notify(QString(tl("個人配信をリセットできませんでした。 %1")).arg(QString::fromStdString(err)).toStdString());
			return;
		}
		if (collection != currentCollection()) {
			notify(tl("シーンコレクションが変わったため、勝敗だけリセットしました。"));
			return;
		}
		for (const auto &r : sourcesOfType(kTitleId)) {
			if (auto *source = obs_get_source_by_uuid(r.uuid.c_str())) {
				writeTitle(source, {});
				obs_source_release(source);
			}
		}
		for (const auto &r : sourcesOfType(kCounterId)) {
			if (auto *source = obs_get_source_by_uuid(r.uuid.c_str())) {
				writeCounter(source, {});
				obs_source_release(source);
			}
		}
		setChatInput({});
		SelectionService::get().nextMatch();
		const bool clockSaved = changeChallengeClock([](ChallengeClock &clock, int64_t) { clock.reset(); });
		const bool summarySaved = self->dock_->prepareNextSummary(afterMs);
		commands::scheduleCollectionSave();
		self->loadFields();
		self->refreshChat();
		self->refreshClock();
		self->result_->clear();
		notify(clockSaved && summarySaved ? tl("個人配信をリセットしました")
					  : tl("個人配信をリセットしました。一部の変更は再起動後に引き継がれません。"));
	});
}

void PersonalTab::addCounter()
{
	obs_source_t *c = currentCounter();
	commands::counterPlusSource(c, [this](const CommandResult &r) {
		result_->setText(QString::fromStdString(r.message));
		notify(r.message);
		loadFields();
	});
	obs_source_release(c);
}

void PersonalTab::setCounterValue(int v)
{
	obs_source_t *c = currentCounter();
	commands::counterSet(c, v, [this](const CommandResult &r) {
		result_->setText(QString::fromStdString(r.message));
		notify(r.message);
		loadFields();
	});
	obs_source_release(c);
}

QString PersonalTab::markerHintText() const
{
	return markerHint_->text();
}

void PersonalTab::marker()
{
	commands::marker([this](const CommandResult &r) {
		result_->setText(QString::fromStdString(r.message));
		notify(r.message);
	});
}

} // namespace pbk
