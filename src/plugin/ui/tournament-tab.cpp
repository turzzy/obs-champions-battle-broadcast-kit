#include "dock.hpp"
#include "../../core/i18n.hpp"

#include "../commands.hpp"
#include "../game-view.hpp"
#include "../obs-util.hpp"
#include "../integration.hpp"
#include "../kit.hpp"
#include "../selection-service.hpp"

#include "../../core/text.hpp"

#include <QClipboard>
#include <QContextMenuEvent>
#include <QFrame>
#include <QScrollArea>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMenu>
#include <QPointer>
#include <QVBoxLayout>

namespace pbk {

int execDialog(QDialog &dlg);

namespace {

QString q(const std::string &s)
{
	return QString::fromStdString(s);
}

constexpr const char *kAccent = "#63BAF2";
constexpr const char *kMuted = "#9AA3AE";

// A framed group with a bold title and an optional one-line explanation.
QVBoxLayout *section(QVBoxLayout *parentLayout, QWidget *parent, const QString &title, const QString &help)
{
	auto *box = new QFrame(parent);
	box->setObjectName("pbkSection");
	box->setStyleSheet("QFrame#pbkSection { border: 1px solid #3A3F47; border-radius: 8px; "
			   "background: rgba(255, 255, 255, 8); }");
	auto *v = new QVBoxLayout(box);
	v->setContentsMargins(12, 10, 12, 12);
	v->setSpacing(8);
	auto *t = new QLabel(title, box);
	QFont f = t->font();
	f.setBold(true);
	f.setPointSizeF(f.pointSizeF() * 1.1);
	t->setFont(f);
	v->addWidget(t);
	if (!help.isEmpty()) {
		auto *h = new QLabel(help, box);
		h->setWordWrap(true);
		h->setStyleSheet(QString("color: %1;").arg(kMuted));
		v->addWidget(h);
	}
	parentLayout->addWidget(box);
	return v;
}

QPushButton *bigButton(const QString &text, QWidget *parent)
{
	auto *b = new QPushButton(text, parent);
	b->setMinimumHeight(36);
	b->setStyleSheet(QString("QPushButton { background: #2D6FA3; border: 1px solid %1; border-radius: 6px; color: #FFFFFF; "
				 "font-weight: bold; padding: 4px 14px; } QPushButton:hover { background: #3580BA; } "
				 "QPushButton:disabled { background: transparent; color: #7D8590; border-color: #4A5058; }")
				 .arg(kAccent));
	return b;
}

} // namespace

TournamentTab::TournamentTab(Dock *dock) : QWidget(dock), dock_(dock)
{
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	outer->addWidget(scroll);
	auto *page = new QWidget(scroll);
	scroll->setWidget(page);
	auto *layout = new QVBoxLayout(page);
	layout->setSpacing(10);

	// The whole job in one line: write the next match, start it, score it.
	auto *flow = new QLabel(tl("次の試合を準備 → 配信に出す → 勝った選手に［＋1］"), page);
	flow->setWordWrap(true);
	flow->setStyleSheet(QString("color: %1; background: rgba(99, 186, 242, 28); border-left: 3px solid %1; "
				    "padding: 6px 8px;")
				    .arg(kAccent));
	resetBtn_ = new QPushButton(tl("一括リセット…"), page);
	resetBtn_->setObjectName("pbkResetTournament");
	resetBtn_->setToolTip(tl("新しい配信に向けて大会運営の入力と進行状況をリセットします。"));
	connect(resetBtn_, &QPushButton::clicked, this, &TournamentTab::resetTournament);
	auto *flowRow = new QHBoxLayout();
	flowRow->addWidget(flow, 1);
	flowRow->addWidget(resetBtn_, 0, Qt::AlignTop);
	layout->addLayout(flowRow);

	// --- The match on air.
	QVBoxLayout *live = section(layout, page, tl("配信中の試合"), QString());
	cardHeader_ = new QLabel(page);
	cardHeader_->setWordWrap(true);
	live->addWidget(cardHeader_);
	auto *card = new QGridLayout();
	leftName_ = new QLabel(page);
	rightName_ = new QLabel(page);
	leftScore_ = new QLabel(page);
	rightScore_ = new QLabel(page);
	for (QLabel *l : {leftScore_, rightScore_})
		l->setStyleSheet("font-size: 22px; font-weight: bold;");
	for (QLabel *l : {leftName_, rightName_})
		l->setStyleSheet("font-size: 15px;");
	rightName_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	card->addWidget(leftName_, 0, 0);
	card->addWidget(leftScore_, 0, 1, Qt::AlignRight);
	card->addWidget(new QLabel("―", page), 0, 2, Qt::AlignCenter);
	card->addWidget(rightScore_, 0, 3, Qt::AlignLeft);
	card->addWidget(rightName_, 0, 4);
	card->setColumnStretch(0, 1);
	card->setColumnStretch(4, 1);
	live->addLayout(card);
	auto *ops = new QHBoxLayout();
	leftBtn_ = bigButton(tl("＋1　左"), page);
	rightBtn_ = bigButton(tl("＋1　右"), page);
	leftBtn_->setToolTip(tl("左の選手が1勝したときに押します"));
	rightBtn_->setToolTip(tl("右の選手が1勝したときに押します"));
	ops->addWidget(leftBtn_);
	ops->addWidget(rightBtn_);
	live->addLayout(ops);
	auto *fixes = new QHBoxLayout();
	undoBtn_ = new QPushButton(tl("直前の＋1を取り消す"), page);
	correctBtn_ = new QPushButton(tl("得点を直す…"), page);
	swapBtn_ = new QPushButton(tl("左右を入れ替える"), page);
	swapBtn_->setToolTip(tl("配信のスコアボードの左右（名前と得点）を入れ替えます"));
	fixes->addWidget(new QLabel(tl("間違えたとき："), page));
	fixes->addWidget(undoBtn_);
	fixes->addWidget(correctBtn_);
	fixes->addWidget(swapBtn_);
	fixes->addStretch();
	live->addLayout(fixes);
	scoreNote_ = new QLabel(page);
	scoreNote_->setWordWrap(true);
	scoreNote_->setStyleSheet(QString("color: %1;").arg(kMuted));
	live->addWidget(scoreNote_);
	// Shown only when the right player's or the spectator's screen is registered (設定・テスト).
	feedRow_ = new QWidget(page);
	auto *feeds = new QHBoxLayout(feedRow_);
	feeds->setContentsMargins(0, 0, 0, 0);
	feeds->addWidget(new QLabel(tl("配信に使う映像："), feedRow_));
	const char *const kFeedText[] = {tl("左の選手"), tl("右の選手"), tl("観戦")};
	for (int i = 0; i < 3; ++i) {
		auto *b = new QPushButton(kFeedText[i], feedRow_);
		b->setCheckable(true);
		b->setStyleSheet(QString("QPushButton:checked { background: #2D6FA3; border: 1px solid %1; color: #FFFFFF; "
					 "font-weight: bold; }")
					 .arg(kAccent));
		connect(b, &QPushButton::clicked, this, [this, i] { setFeed(i); });
		feeds->addWidget(b);
		feedBtns_[static_cast<size_t>(i)] = b;
	}
	feedBtns_[0]->setToolTip(tl("［ゲーム映像を選ぶ］で選んだ左選手の映像を配信します。"));
	feedBtns_[1]->setToolTip(tl("右の選手の Switch の映像を配信に出します"));
	feedBtns_[2]->setToolTip(tl("「観戦」で試合に入った Switch の映像を配信に出します"));
	feeds->addStretch();
	live->addWidget(feedRow_);
	auto *feedTimer = new QTimer(this);
	feedTimer->setInterval(1000);
	connect(feedTimer, &QTimer::timeout, this, &TournamentTab::refreshFeeds);
	feedTimer->start();

	// --- The next match: written ahead, shown only after 次の試合を開始.
	QVBoxLayout *next = section(layout, page, tl("次の試合（下書き）"),
				    tl("下書きは自動保存され、［次の試合を開始］で配信に反映されます。"));
	auto *form = new QGridLayout();
	left_ = new QLineEdit(page);
	right_ = new QLineEdit(page);
	round_ = new QLineEdit(page);
	format_ = new QComboBox(page);
	format_->addItem(tl("BO1（1本先取）"), "BO1");
	format_->addItem(tl("BO3（2本先取）"), "BO3");
	left_->setPlaceholderText(tl("左の選手名"));
	right_->setPlaceholderText(tl("右の選手名"));
	round_->setPlaceholderText(tl("例：準決勝（省略可）"));
	form->addWidget(new QLabel(tl("左の選手"), page), 0, 0);
	form->addWidget(left_, 0, 1);
	form->addWidget(new QLabel(tl("右の選手"), page), 0, 2);
	form->addWidget(right_, 0, 3);
	// Public X of each player, as sent by the tournament side (read-only here; shown next to the name).
	leftX_ = new QLabel(page);
	rightX_ = new QLabel(page);
	for (QLabel *l : {leftX_, rightX_})
		l->setStyleSheet(QString("color: %1;").arg(kMuted));
	form->addWidget(leftX_, 1, 1);
	form->addWidget(rightX_, 1, 3);
	form->addWidget(new QLabel(tl("ラウンド"), page), 2, 0);
	form->addWidget(round_, 2, 1);
	form->addWidget(new QLabel(tl("試合形式"), page), 2, 2);
	form->addWidget(format_, 2, 3);
	form->setColumnStretch(1, 1);
	form->setColumnStretch(3, 1);
	next->addLayout(form);
	setTabOrder(left_, right_);
	setTabOrder(right_, round_);
	setTabOrder(round_, format_);
	auto *nrow = new QHBoxLayout();
	swapDraftBtn_ = new QPushButton(tl("左右を入れ替える"), page);
	swapDraftBtn_->setToolTip(tl("下書きの選手を左右で入れ替えます。"));
	nrow->addWidget(swapDraftBtn_);
	nrow->addStretch();
	next->addLayout(nrow);

	externalNote_ = new QLabel(page);
	externalNote_->setWordWrap(true);
	next->addWidget(externalNote_);

	conflictPanel_ = new QWidget(page);
	auto *cp = new QVBoxLayout(conflictPanel_);
	cp->setContentsMargins(0, 0, 0, 0);
	conflictText_ = new QLabel(conflictPanel_);
	conflictText_->setWordWrap(true);
	cp->addWidget(conflictText_);
	auto *cpb = new QHBoxLayout();
	auto *loadExt = new QPushButton(tl("外部の下書きを読み込む"), conflictPanel_);
	auto *keepMine = new QPushButton(tl("入力中の下書きを保存"), conflictPanel_);
	cpb->addWidget(loadExt);
	cpb->addWidget(keepMine);
	cp->addLayout(cpb);
	conflictPanel_->setStyleSheet("QWidget { background: #3A2E12; }");
	conflictPanel_->hide();
	next->addWidget(conflictPanel_);

	auto *bottom = new QHBoxLayout();
	draftState_ = new QLabel(tl("下書き　保存済み"), page);
	draftState_->setStyleSheet(QString("color: %1;").arg(kMuted));
	retryBtn_ = new QPushButton(tl("再試行"), page);
	retryBtn_->hide();
	startBtn_ = bigButton(tl("次の試合を開始 ▶ 配信に出す"), page);
	startBtn_->setToolTip(tl("下書きを配信に出し、0–0 から開始します。配信・録画中は時刻を記録します。"));
	bottom->addWidget(draftState_);
	bottom->addWidget(retryBtn_);
	bottom->addStretch();
	bottom->addWidget(startBtn_);
	next->addLayout(bottom);

	result_ = new QLabel(page);
	result_->setWordWrap(true);
	layout->addWidget(result_);

	// --- Rarely changed.
	QVBoxLayout *more = section(layout, page, tl("設定と記録"), QString());
	auto *src = new QHBoxLayout();
	src->addWidget(new QLabel(tl("点を入れるのは"), page));
	scoreSource_ = new QComboBox(page);
	scoreSource_->addItem(tl("このドック（［＋1］ボタン）"), "local");
	scoreSource_->addItem(tl("大会ソフト（外部から自動）"), "external");
	src->addWidget(scoreSource_, 1);
	more->addLayout(src);
	auto *srcHelp =
		new QLabel(tl("［大会ソフト］を選ぶと、連携先の得点を表示し、ドックでの加点を停止します。"), page);
	srcHelp->setWordWrap(true);
	srcHelp->setStyleSheet(QString("color: %1;").arg(kMuted));
	more->addWidget(srcHelp);
	auto *summaryBtn = new QPushButton(tl("配信まとめを開く（試合の結果と章の一覧）"), page);
	more->addWidget(summaryBtn);
	layout->addStretch();

	autosave_ = new QTimer(this);
	autosave_->setSingleShot(true);
	autosave_->setInterval(500);
	connect(autosave_, &QTimer::timeout, this, &TournamentTab::saveNow);

	for (QLineEdit *e : {left_, right_, round_}) {
		connect(e, &QLineEdit::textEdited, this, &TournamentTab::onEdited);
		e->installEventFilter(this);
	}
	connect(format_, &QComboBox::currentIndexChanged, this, [this] { onEdited(); });
	connect(swapDraftBtn_, &QPushButton::clicked, this, [this] {
		// Names and their X move together.
		DraftFields f = swapDraftSides(working());
		xOwner_ = swapDraftSides(xOwner_);
		loading_ = true;
		left_->setText(q(f.left));
		right_->setText(q(f.right));
		loading_ = false;
		onEdited();
	});
	connect(retryBtn_, &QPushButton::clicked, this, &TournamentTab::saveNow);
	connect(startBtn_, &QPushButton::clicked, this, &TournamentTab::startNext);
	connect(loadExt, &QPushButton::clicked, this, [this] {
		if (!conflictDraft_)
			return;
		Draft d = *conflictDraft_;
		conflictDraft_.reset();
		conflictPanel_->hide();
		draftRevision_ = d.revision;
		setWorking(d.fields);
		setDraftState(DraftState::Saved);
		externalNote_->setText(tl("外部の下書きを読み込みました"));
	});
	connect(keepMine, &QPushButton::clicked, this, [this] {
		if (!conflictDraft_)
			return;
		draftRevision_ = conflictDraft_->revision;
		conflictDraft_.reset();
		conflictPanel_->hide();
		state_ = DraftState::Editing;
		saveNow();
	});

	auto report = [this](const CommandResult &r) { showResult(q(r.message), r.ok); };
	connect(leftBtn_, &QPushButton::clicked, this, [report] { commands::score(Side::Left, report); });
	connect(rightBtn_, &QPushButton::clicked, this, [report] { commands::score(Side::Right, report); });
	connect(undoBtn_, &QPushButton::clicked, this, [report] { commands::undoScore(report); });
	connect(correctBtn_, &QPushButton::clicked, this, &TournamentTab::correctScore);
	connect(swapBtn_, &QPushButton::clicked, this, [this] {
		StationState s = Kit::get().station();
		if (!s.current)
			return;
		std::string mid = s.current->matchId;
		int64_t rev = s.current->revision;
		Kit::get().tournament([mid, rev](TournamentStore &ts) { return ts.swapSides(mid, rev); },
				      [this](const OpResult &r) {
					      showResult(r.ok() ? tl("本番の左右を入れ替えました") : q(r.message), r.ok());
				      });
	});
	connect(scoreSource_, &QComboBox::currentIndexChanged, this, [this] {
		if (loading_)
			return;
		StationState s = Kit::get().station();
		std::string next = scoreSource_->currentData().toString().toStdString();
		if (next == s.scoreSource)
			return;
		std::optional<std::string> mid;
		std::optional<int64_t> rev;
		if (s.current) {
			mid = s.current->matchId;
			rev = s.current->revision;
		}
		std::string expected = s.scoreSource;
		scoreSource_->setEnabled(false);
		Kit::get().tournament(
			[expected, next, mid, rev](TournamentStore &ts) {
				return ts.setScoreSource(expected, next, mid, rev);
			},
			[this](const OpResult &r) {
				scoreSource_->setEnabled(true);
				showResult(r.ok() ? tl("採点元を変更しました") : q(r.message), r.ok());
				refreshCard(); // shows the committed source either way
			});
	});
	connect(summaryBtn, &QPushButton::clicked, this, [this] { dock_->openSummary(); });

	StationState s = Kit::get().station();
	draftRevision_ = s.draft.revision;
	setWorking(s.draft.fields);
	refreshCard();
}

DraftFields TournamentTab::working() const
{
	DraftFields f;
	f.left = left_->text().toStdString();
	f.right = right_->text().toStdString();
	f.round = round_->text().toStdString();
	f.format = format_->currentData().toString().toStdString();
	f.externalRef = externalRef_;
	// An X stays only while its side still shows the name it was sent with.
	DraftFields owner = xOwner_;
	owner.left = f.left;
	owner.right = f.right;
	owner = dropXOfRenamedSides(xOwner_, owner);
	f.leftX = owner.leftX;
	f.rightX = owner.rightX;
	return f;
}

void TournamentTab::setWorking(const DraftFields &f)
{
	loading_ = true;
	left_->setText(q(f.left));
	right_->setText(q(f.right));
	round_->setText(q(f.round));
	format_->setCurrentIndex(f.format == "BO3" ? 1 : 0);
	externalRef_ = f.externalRef;
	xOwner_ = f;
	loading_ = false;
	showX();
}

void TournamentTab::showX()
{
	DraftFields f = working();
	leftX_->setText(f.leftX ? tl("X：") + q(*f.leftX) : QString());
	rightX_->setText(f.rightX ? tl("X：") + q(*f.rightX) : QString());
}

void TournamentTab::setDraftState(DraftState s, const QString &extra)
{
	state_ = s;
	QString t;
	switch (s) {
	case DraftState::Saved:
		t = tl("下書き　保存済み");
		break;
	case DraftState::Editing:
		t = tl("下書き　編集中");
		break;
	case DraftState::Saving:
		t = tl("下書き　保存中");
		break;
	case DraftState::Failed:
		t = tl("下書き　保存失敗");
		break;
	case DraftState::Conflict:
		t = tl("下書き　外部の下書きと競合");
		break;
	}
	if (!extra.isEmpty())
		t += tl("（") + extra + tl("）");
	draftState_->setText(t);
	retryBtn_->setVisible(s == DraftState::Failed);
	refreshCard();
}

void TournamentTab::onEdited()
{
	if (loading_)
		return;
	++editGen_;
	{
		// A rewritten name drops the X that came with the previous player.
		DraftFields f = working();
		xOwner_.leftX = f.leftX;
		xOwner_.rightX = f.rightX;
		showX();
	}
	if (externalRef_) {
		externalRef_.reset();
		externalNote_->setText(tl("外部試合との対応付けを解除"));
	}
	if (state_ == DraftState::Conflict)
		return; // wait for the user's choice
	setDraftState(DraftState::Editing);
	autosave_->start();
}

void TournamentTab::saveNow()
{
	autosave_->stop();
	if (state_ == DraftState::Conflict || busy_)
		return;
	if (saving_) {
		resave_ = true;
		return;
	}
	DraftFields f = working();
	uint64_t gen = editGen_;
	int64_t rev = draftRevision_;
	saving_ = true;
	setDraftState(DraftState::Saving);
	Kit::get().tournament([rev, f](TournamentStore &ts) { return ts.saveDraft(rev, f); },
			      [this, gen](const OpResult &r) {
				      saving_ = false;
				      if (r.ok()) {
					      draftRevision_ = r.state.draft.revision;
					      bool newer = resave_ || gen != editGen_;
					      resave_ = false;
					      if (startPending_) {
						      runStart();
						      return;
					      }
					      if (newer) {
						      if (!autosave_->isActive())
							      saveNow();
						      else
							      setDraftState(DraftState::Editing);
						      return;
					      }
					      setDraftState(DraftState::Saved);
					      return;
				      }
				      resave_ = false;
				      startPending_ = false;
				      if (r.err == Err::DraftConflict) {
					      showConflict(r.state.draft);
					      return;
				      }
				      setDraftState(DraftState::Failed, q(r.message));
			      });
}

void TournamentTab::resetTournament()
{
	const auto before = Kit::get().station();
	const bool pending = autosave_->isActive();
	autosave_->stop();
	if (!confirmClear(this, tl("表示中の試合と得点、次の試合の下書きをリセットします。\n"
				  "試合形式はBO1、採点はこのドック、映像は左の選手に戻ります。\n"
				  "過去の試合は履歴に保存されます。"))) {
		if (pending && state_ == DraftState::Editing)
			autosave_->start();
		return;
	}
	const std::optional<std::string> matchId = before.current ? std::optional(before.current->matchId) : std::nullopt;
	const std::optional<int64_t> matchRev = before.current ? std::optional(before.current->revision) : std::nullopt;
	busy_ = true;
	refreshCard();
	const QPointer<TournamentTab> self(this);
	const int64_t afterMs = Kit::get().clock.wallMs();
	Kit::get().tournament(
		[revision = before.draft.revision, matchId, matchRev](TournamentStore &store) {
			return store.resetForNewStream(revision, matchId, matchRev);
		},
		[self, pending, afterMs](const OpResult &r) {
			if (!self)
				return;
			self->busy_ = false;
			if (!r.ok()) {
				if (pending && self->state_ == DraftState::Editing)
					self->autosave_->start();
				self->showResult(q(r.message), false);
				self->refreshCard();
				return;
			}
			self->conflictDraft_.reset();
			self->conflictPanel_->hide();
			self->draftRevision_ = r.state.draft.revision;
			self->setWorking(r.state.draft.fields);
			self->externalNote_->clear();
			++self->editGen_;
			self->setFeed(static_cast<int>(Feed::Player), false);
			SelectionService::get().nextMatch();
			commands::scheduleCollectionSave();
			const bool summarySaved = self->dock_->prepareNextSummary(afterMs);
			self->setDraftState(DraftState::Saved);
			self->showResult(summarySaved ? tl("大会運営をリセットしました")
						      : tl("大会運営をリセットしました。配信まとめの設定を保存できませんでした。"),
					 summarySaved);
		});
}

void TournamentTab::showConflict(const Draft &external)
{
	conflictDraft_ = external;
	autosave_->stop();
	DraftFields mine = working();
	const DraftFields &ext = external.fields;
	auto withX = [](const std::string &name, const std::optional<std::string> &x) {
		return x ? q(name) + tl("（") + q(*x) + tl("）") : q(name);
	};
	conflictText_->setText(QString(tl("外部から次戦が届きました\n外部：%1 vs %2　%3 %4\n入力中：%5 vs %6　%7 %8"))
				       .arg(withX(ext.left, ext.leftX), withX(ext.right, ext.rightX), q(ext.round),
					    q(ext.format), withX(mine.left, mine.leftX), withX(mine.right, mine.rightX),
					    q(mine.round), q(mine.format)));
	conflictPanel_->show();
	setDraftState(DraftState::Conflict);
}

void TournamentTab::onExternalDraft()
{
	StationState s = Kit::get().station();
	if (s.draft.revision == draftRevision_)
		return;
	bool localEdits = state_ == DraftState::Editing || state_ == DraftState::Saving || saving_ ||
			  state_ == DraftState::Failed || state_ == DraftState::Conflict;
	if (localEdits) {
		showConflict(s.draft);
		return;
	}
	draftRevision_ = s.draft.revision;
	setWorking(s.draft.fields);
	externalNote_->setText(tl("外部から次戦が届きました（下書きに反映）"));
	setDraftState(DraftState::Saved);
}

void TournamentTab::startNextFromKey(KeyDone done)
{
	if (keyDone_)
		keyDone_(false, tl("次の試合を開始の結果を待たずに次の操作が来ました"));
	keyDone_ = std::move(done);
	if (busy_) {
		finishKey(false, tl("前の操作を処理中です"));
		return;
	}
	startNext();
}

void TournamentTab::finishKey(bool ok, const std::string &message)
{
	if (!keyDone_)
		return;
	KeyDone done = std::move(keyDone_);
	keyDone_ = nullptr;
	done(ok, message);
}

bool TournamentTab::setFeedFromKey(int feed, std::string *why)
{
	refreshFeeds();
	if (feed < 0 || feed > 2 || !feedBtns_[static_cast<size_t>(feed)]->isEnabled()) {
		if (why)
			*why = tl("その映像はまだ選ばれていません（設定・テストの「ゲーム映像を選ぶ」）");
		return false;
	}
	setFeed(feed);
	return true;
}

void TournamentTab::startNext()
{
	autosave_->stop();
	if (state_ == DraftState::Conflict) {
		showResult(tl("外部の下書きとの競合を解決してから開始してください"), false);
		return;
	}
	if (busy_)
		return;
	if (saving_) {
		startPending_ = true; // runs with the latest values once the save in flight is confirmed
		return;
	}
	runStart();
}

void TournamentTab::runStart()
{
	startPending_ = false;
	DraftFields f = working();
	int64_t rev = draftRevision_;
	auto positions = Kit::get().outputs->positionsNow();
	busy_ = true;
	refreshCard();
	Kit::get().tournament(
		[rev, f, positions](TournamentStore &ts) { return ts.startNextMatch(rev, f, positions); },
		[this](const OpResult &r) {
			busy_ = false;
			if (r.ok()) {
				draftRevision_ = r.state.draft.revision;
				setWorking(r.state.draft.fields);
				externalNote_->clear();
				++editGen_;
				setDraftState(DraftState::Saved);
				const MatchRow &m = *r.state.current;
				showResult(q(tl("試合を開始：") + text::matchTitle(m.round, m.leftName(), m.rightName())), true);
				SelectionService::get().nextMatch(); // the new card starts with empty lists
				emit Kit::get().events->sessionsChanged();
				return;
			}
			if (r.err == Err::DraftConflict) {
				showConflict(r.state.draft);
				finishKey(false, tl("外部の下書きとの競合を解決してから開始してください"));
				return;
			}
			showResult(tl("保存できませんでした：") + q(r.message), false);
			refreshCard();
		});
}

void TournamentTab::showResult(const QString &msg, bool ok)
{
	result_->setText(msg);
	result_->setStyleSheet(ok ? QString() : QString("color: #F07167;"));
	notify(msg.toStdString());
	finishKey(ok, msg.toStdString());
}

void TournamentTab::refreshCard()
{
	StationState s = Kit::get().station();
	bool dbReady = Kit::get().dbReady.load();
	loading_ = true;
	scoreSource_->setCurrentIndex(s.scoreSource == "external" ? 1 : 0);
	loading_ = false;
	bool local = s.scoreSource == "local";
	if (s.current) {
		const MatchRow &m = *s.current;
		QString round = m.round.empty() ? QString() : q(m.round) + " / ";
		cardHeader_->setText(QString("%1%2 / %3")
					     .arg(round, q(m.format), m.complete() ? tl("決着（次の試合を開始できます）") : tl("試合中")));
		leftName_->setText(m.leftX() ? q(m.leftName()) + "\n" + q(*m.leftX()) : q(m.leftName()));
		rightName_->setText(m.rightX() ? q(m.rightName()) + "\n" + q(*m.rightX()) : q(m.rightName()));
		leftScore_->setText(QString::number(m.leftScore()));
		rightScore_->setText(QString::number(m.rightScore()));
	} else {
		cardHeader_->setText(tl("［次の試合］を入力し、［次の試合を開始］を押してください。"));
		leftName_->clear();
		rightName_->clear();
		leftScore_->clear();
		rightScore_->clear();
	}
	auto shortName = [](const std::string &n) {
		QString t = q(n);
		return t.size() > 10 ? t.left(9) + "…" : t;
	};
	leftBtn_->setText(s.current ? tl("＋1　") + shortName(s.current->leftName()) : QString(tl("＋1　左")));
	rightBtn_->setText(s.current ? tl("＋1　") + shortName(s.current->rightName()) : QString(tl("＋1　右")));
	scoreNote_->setText(!local       ? QString(tl("点は大会ソフトから届きます（このタブの［＋1］は使えません）。"))
			    : !s.current ? QString()
			    : s.current->complete() ? QString(tl("この試合は決着しました。次の試合を開始してください。"))
						    : QString());
	scoreNote_->setVisible(!scoreNote_->text().isEmpty());
	bool canScore = dbReady && local && s.current && !s.current->complete();
	leftBtn_->setEnabled(canScore);
	rightBtn_->setEnabled(canScore);
	undoBtn_->setEnabled(dbReady && local && s.current && s.undoAvailable);
	correctBtn_->setEnabled(dbReady && local && s.current.has_value());
	swapBtn_->setEnabled(dbReady && s.current.has_value());
	scoreSource_->setEnabled(dbReady);
	bool draftEditable = dbReady && !busy_;
	for (QWidget *w : std::initializer_list<QWidget *>{left_, right_, round_, format_, swapDraftBtn_})
		w->setEnabled(draftEditable);
	resetBtn_->setEnabled(draftEditable && !saving_ && !startPending_);
	startBtn_->setEnabled(dbReady && !busy_ && state_ != DraftState::Conflict);
}

void TournamentTab::refreshFeeds()
{
	// Several 公開用ゲーム映像 are shown as one: a button is usable when any of them has that input, and checked
	// when any of them puts it on air.
	std::array<bool, 3> set{true, false, false}, on{false, false, false};
	for (const auto &ref : sourcesOfType(kGameViewId)) {
		obs_source_t *gv = obs_get_source_by_uuid(ref.uuid.c_str());
		if (!gv)
			continue;
		GameViewInfo info = readGameView(gv);
		obs_source_release(gv);
		set[1] = set[1] || info.feedSet(Feed::Player2);
		set[2] = set[2] || info.feedSet(Feed::Spectator);
		on[static_cast<size_t>(info.feed)] = true;
	}
	feedRow_->setVisible(set[1] || set[2]);
	for (size_t i = 0; i < 3; ++i) {
		feedBtns_[i]->setEnabled(set[i]);
		feedBtns_[i]->setChecked(on[i]);
	}
}

void TournamentTab::setFeed(int feed, bool requireConfigured)
{
	auto f = static_cast<Feed>(feed);
	for (const auto &ref : sourcesOfType(kGameViewId)) {
		obs_source_t *gv = obs_get_source_by_uuid(ref.uuid.c_str());
		if (!gv)
			continue;
		GameViewInfo info = readGameView(gv);
		if (info.feed != f && (!requireConfigured || info.feedSet(f))) {
			info.feed = f;
			writeGameView(gv, info);
		}
		obs_source_release(gv);
	}
	emit Kit::get().events->protectionChanged();
	refreshFeeds();
}

QString TournamentTab::feedsReport() const
{
	QStringList out;
	out << QString("visible=%1").arg(feedRow_->isVisibleTo(this) ? 1 : 0);
	for (QPushButton *b : feedBtns_)
		out << QString("%1=%2%3").arg(b->text()).arg(b->isEnabled() ? 1 : 0).arg(b->isChecked() ? "*" : "");
	return out.join(";");
}

void TournamentTab::correctScore()
{
	StationState s = Kit::get().station();
	if (!s.current)
		return;
	const MatchRow m = *s.current;
	int maxWins = text::winsNeeded(m.format);
	QDialog dlg(this);
	dlg.setWindowTitle(tl("得点を訂正"));
	auto *l = new QFormLayout(&dlg);
	auto *ls = new QSpinBox(&dlg);
	auto *rs = new QSpinBox(&dlg);
	ls->setRange(0, maxWins);
	rs->setRange(0, maxWins);
	ls->setValue(m.leftScore());
	rs->setValue(m.rightScore());
	l->addRow(new QLabel(q(text::matchTitle(m.round, m.leftName(), m.rightName())), &dlg));
	l->addRow(q(m.leftName()), ls);
	l->addRow(q(m.rightName()), rs);
	auto *bb = new QDialogButtonBox(&dlg);
	bb->addButton(tl("訂正を確定"), QDialogButtonBox::AcceptRole);
	bb->addButton(tl("キャンセル"), QDialogButtonBox::RejectRole);
	connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
	l->addRow(bb);
	if (execDialog(dlg) != QDialog::Accepted)
		return;
	int lv = ls->value(), rv = rs->value();
	std::string mid = m.matchId;
	int64_t rev = m.revision;
	auto positions = Kit::get().outputs->positionsNow();
	Kit::get().tournament(
		[mid, rev, lv, rv, positions](TournamentStore &ts) { return ts.correctScore(mid, rev, lv, rv, positions); },
		[this](const OpResult &r) {
			if (r.err == Err::MatchConflict) {
				showResult(tl("現在のカードが切り替わっています。対戦カードを再確認してください"), false);
				return;
			}
			showResult(r.ok() ? tl("得点を訂正しました") : q(r.message), r.ok());
		});
}

void TournamentTab::handlePaste(QLineEdit *target, const QString &clip)
{
	text::PasteRow row = text::parsePasteRow(clip.toStdString());
	switch (row.kind) {
	case text::PasteRow::Kind::Single:
		target->insert(q(row.cells[0]));
		onEdited();
		return;
	case text::PasteRow::Kind::Names:
		// A pasted row is a new card from the bracket: it brings no X, even for a player of the same name.
		xOwner_.leftX.reset();
		xOwner_.rightX.reset();
		loading_ = true;
		left_->setText(q(row.cells[0]));
		right_->setText(q(row.cells[1]));
		loading_ = false;
		onEdited();
		return;
	case text::PasteRow::Kind::Full:
		xOwner_.leftX.reset();
		xOwner_.rightX.reset();
		loading_ = true;
		left_->setText(q(row.cells[0]));
		right_->setText(q(row.cells[1]));
		round_->setText(q(row.cells[2]));
		format_->setCurrentIndex(row.cells[3] == "BO3" ? 1 : 0);
		loading_ = false;
		onEdited();
		return;
	case text::PasteRow::Kind::Error:
		showResult(tl("貼り付けできません：") + q(row.error) + tl("（現在の値を保持しました）"), false);
		return;
	}
}

bool TournamentTab::eventFilter(QObject *obj, QEvent *ev)
{
	auto *edit = qobject_cast<QLineEdit *>(obj);
	if (edit && ev->type() == QEvent::KeyPress) {
		auto *ke = static_cast<QKeyEvent *>(ev);
		if (ke->matches(QKeySequence::Paste)) {
			handlePaste(edit, QGuiApplication::clipboard()->text());
			return true;
		}
	}
	if (edit && ev->type() == QEvent::ContextMenu) {
		auto *ce = static_cast<QContextMenuEvent *>(ev);
		QMenu *menu = edit->createStandardContextMenu();
		for (QAction *a : menu->actions()) {
			if (a->objectName() == "edit-paste") {
				disconnect(a, &QAction::triggered, nullptr, nullptr);
				connect(a, &QAction::triggered, this,
					[this, edit] { handlePaste(edit, QGuiApplication::clipboard()->text()); });
			}
		}
		menu->exec(ce->globalPos());
		delete menu;
		return true;
	}
	return QWidget::eventFilter(obj, ev);
}

bool TournamentTab::testInvoke(const std::string &action, const std::string &arg)
{
	auto report = [this](const CommandResult &r) { showResult(q(r.message), r.ok); };
	if (action == "paste") {
		handlePaste(left_, q(arg));
		return true;
	}
	if (action == "typeLeft" || action == "typeRight" || action == "typeRound") {
		QLineEdit *e = action == "typeLeft" ? left_ : action == "typeRight" ? right_ : round_;
		e->setText(q(arg));
		onEdited();
		return true;
	}
	if (action == "format") {
		format_->setCurrentIndex(arg == "BO3" ? 1 : 0);
		return true;
	}
	if (action == "startNext") {
		startNext();
		return true;
	}
	if (action == "feed") { // arg: player / player2 / spectator, as the button would
		refreshFeeds();
		int i = arg == "player2" ? 1 : arg == "spectator" ? 2 : 0;
		if (!feedBtns_[static_cast<size_t>(i)]->isEnabled())
			return false;
		feedBtns_[static_cast<size_t>(i)]->click();
		return true;
	}
	if (action == "feedReport") {
		refreshFeeds();
		notify(feedsReport().toStdString());
		return true;
	}
	if (action == "scoreLeft" || action == "scoreRight") {
		commands::score(action == "scoreLeft" ? Side::Left : Side::Right, report);
		return true;
	}
	if (action == "undo") {
		commands::undoScore(report);
		return true;
	}
	if (action == "swapDraft") {
		swapDraftBtn_->click();
		return true;
	}
	if (action == "swap") {
		swapBtn_->click();
		return true;
	}
	if (action == "scoreSource") {
		scoreSource_->setCurrentIndex(arg == "external" ? 1 : 0);
		return true;
	}
	if (action == "loadExternal" || action == "keepMine") {
		for (QPushButton *b : conflictPanel_->findChildren<QPushButton *>())
			if ((action == "loadExternal") == (b->text() == tl("外部の下書きを読み込む")))
				b->click();
		return true;
	}
	if (action == "draftState") {
		notify(draftState_->text().toStdString());
		return true;
	}
	if (action == "scoreButtons") { // labels of the +1 buttons and the note under them
		notify((leftBtn_->text() + "|" + rightBtn_->text() + "|" + scoreNote_->text() + "|" + startBtn_->text())
			       .toStdString());
		return true;
	}
	return false;
}

} // namespace pbk
