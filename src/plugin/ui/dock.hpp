// "チャンピオンズ対戦配信キット" dock: status header, manual cover buttons and four tabs.
#pragma once

#include "../../core/protection.hpp"
#include "../../core/record.hpp"
#include "../../core/sessions.hpp"
#include "../../core/summary.hpp"
#include "../../core/tournament.hpp"
#include "../game-view.hpp"

#include <obs.h>

#include <array>
#include <functional>

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTabWidget>
#include <QTimer>
#include <QWidget>

#include <mutex>
#include <optional>
#include <string>

namespace pbk {

bool confirmClear(QWidget *parent, const QString &message);

// Native OBS display that renders a raw input or a game view inside the dock.
class ObsDisplay : public QWidget {
	Q_OBJECT
public:
	enum class Mode { Raw, Processed };
	explicit ObsDisplay(QWidget *parent = nullptr);
	~ObsDisplay() override;

	void setSource(Mode mode, const std::string &uuid);
	void setOverride(std::optional<RenderOverride> ov);
	void setRect(std::optional<NormRect> rect); // outline drawn over a raw preview
	// Maps a widget position to input-normalised coordinates (nullopt outside the picture).
	std::optional<std::pair<double, double>> toNormalized(const QPoint &p) const;
	QPaintEngine *paintEngine() const override { return nullptr; }

signals:
	void mousePressed(QPoint p);
	void mouseMoved(QPoint p);
	void mouseReleased(QPoint p);

protected:
	void showEvent(QShowEvent *e) override;
	void hideEvent(QHideEvent *e) override;
	void resizeEvent(QResizeEvent *e) override;
	void paintEvent(QPaintEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mouseReleaseEvent(QMouseEvent *e) override;

private:
	static void draw(void *data, uint32_t cx, uint32_t cy);
	void create();
	void destroy();

	obs_display_t *display_ = nullptr;
	mutable std::mutex mtx_;
	Mode mode_ = Mode::Raw;
	std::string uuid_;
	std::optional<RenderOverride> override_;
	std::optional<NormRect> rect_;
	// Last picture placement in widget pixels (for mouse mapping).
	double picX_ = 0, picY_ = 0, picW_ = 0, picH_ = 0;
};

// Drag or type a rectangle on the raw input. The confirmed value is written only on OK.
class RectDialog : public QDialog {
	Q_OBJECT
public:
	// `preset`: the measured position offered by ［初期位置に戻す］ (unset: no such button).
	RectDialog(const QString &title, const std::string &rawUuid, const NormRect &initial, QWidget *parent,
		   const NormRect &preset = {});
	NormRect value() const;

private:
	void syncSpins();
	void fromSpins(QDoubleSpinBox *changed);
	ObsDisplay *display_;
	QDoubleSpinBox *x_, *y_, *w_, *h_;
	QCheckBox *keepAspect_;
	NormRect rect_;
	double aspect_ = 1.0; // h / w kept while 縦横比を維持する is on
	std::optional<std::pair<double, double>> dragStart_;
};

// Large two-line button used at the top of the dock: "名前モザイク　オン" over a plain explanation.
// Its colour shows what viewers get, so the streamer can tell the state at a glance.
class StatusToggle : public QPushButton {
public:
	enum class Tone { Off, On, Pending, Alert };
	StatusToggle(const QString &name, QWidget *parent);
	void setState(const QString &value, const QString &detail, Tone tone);

private:
	QString name_;
	QLabel *title_, *detail_;
	int tone_ = -1;
};

class SetupTab;
class PersonalTab;
class TournamentTab;
class SummaryTab;

class Dock : public QWidget {
	Q_OBJECT
public:
	explicit Dock(QWidget *parent = nullptr);
	~Dock() override;
	void openSummary();
	bool prepareNextSummary(int64_t afterMs);
	bool testInvoke(const std::string &action, const std::string &arg);
	static Dock *instance();
	TournamentTab *tournament() const { return tournament_; }

private:
	void refreshStatus();
	void showNotice(const QString &msg);

	QLabel *programLabel_, *publicLabel_, *reasonLabel_, *noticeLabel_;
	StatusToggle *nameBtn_, *selBtn_;
	QLabel *listLabel_;
	// 相手の選出（手動の印、FB-42）: the opponent's six as they were cut out, one button each.
	QWidget *oppMarkRow_;
	QLabel *oppMarkLabel_;
	std::array<QPushButton *, 6> oppMarkBtns_{};
	const void *oppMarkImage_ = nullptr; // the strip the button icons were cut from
	std::array<QImage, 6> oppMarkCells_{}; // the icons cut from it, corners rounded
	std::array<int, 6> oppMarkShown_{};    // what each button shows: order number, 0 plain, -1 dimmed, -2 not yet
	bool grabAt(const QString &path, int minH, int maxH);
	void refreshOppMarks(const struct SelectionStatus &ls);
	QTabWidget *tabs_;
	SetupTab *setup_;
	PersonalTab *personal_;
	TournamentTab *tournament_;
	SummaryTab *summary_;
	QWidget *personalPage_ = nullptr; // the scroll areas the two tabs sit in
	QWidget *summaryPage_ = nullptr;
	QTimer *timer_;
};

// Starts `timer` (single-shot, on its own thread) whenever an OBS source is added, removed or renamed.
void watchSourceList(QTimer *timer);
void unwatchSourceList(QTimer *timer);

class StepCard;
class StepLink;

// 設定・テスト: a setup guide. Required steps tick themselves off from the real OBS state and only the next one is
// open; optional settings stay collapsed below.
class SetupTab : public QWidget {
	Q_OBJECT
public:
	explicit SetupTab(QWidget *parent = nullptr);
	~SetupTab() override;
	void reload();
	void runSceneCheck();
	// Makes a battle scene from the 配信者用 / 大会用 template (FB-39); `into` names a scene to fill instead
	// (tests). Returns the scene name, empty on failure.
	QString createScene(bool tournament, const std::string &into = {});
	QImage checkImage(QString *summary) const;
	// Hides raw game inputs that are shown directly in a public scene. Returns how many items were hidden.
	// Adds a capture device (video=false) or a video file as the player input, kept hidden in the first 対戦 scene.
	// Test hooks: the entries of the game input list and the hint under it; the state of each step.
	QString inputsReport() const;
	QString stepsReport() const;
	// 「すべて初期位置に戻す」: the four name areas at the measured positions, all on.
	void resetNameAreas();

private:
	obs_source_t *currentGameView() const; // strong ref or nullptr
	void writeSelection();
	void writeInputs();
	void reloadRoles();
	void updateSteps();
	void showCheck(bool notifyResult);

	QComboBox *gameView_, *player_, *tournamentLeft_, *player2_, *spectator_, *view_, *scope_;
	QComboBox *listMode_, *oppArrange_, *ownArrange_;
	QCheckBox *areaOn_[kNameAreaCount];
	QPushButton *areaBtn_[kNameAreaCount];
	QLabel *areaState_[kNameAreaCount];
	QWidget *gameViewRow_;
	QTableWidget *roles_;
	QLabel *checkResult_, *placeResult_, *nameHint_;
	QStringList shownProblems_; // problems in the check result shown now (re-checked every 2 s)
	QLabel *inputHint_;                 // why the input list cannot be used yet
	QLabel *suggestLabel_;
	QPushButton *selRectBtn_, *personalSceneBtn_, *tournamentSceneBtn_, *nameRectBtn_, *suggestBtn_;
	std::string suggestUuid_;
	QCheckBox *listEnable_;
	QLabel *listStatus_, *listModeHelp_;
	QLabel *progressTitle_, *progressNext_;
	QProgressBar *progress_;
	std::vector<StepCard *> steps_; // required steps, in order
	std::vector<StepLink *> links_; // lines between the steps (links_[i] joins step i and i + 1)
	std::vector<QString> lastStepKey_; // what each step showed last time (outlined when it changes)
	StepCard *rolesCard_, *nameCard_, *coverCard_, *spectatorCard_, *listCard_, *keysCard_, *aboutCard_;
	std::vector<std::string> stepState_; // done / next / todo / warn, for the test hook
	int lastFirst_ = -2;                 // first unfinished step when the cards were last opened automatically
	QTimer *sourcesChanged_ = nullptr;   // a source was added, removed or renamed: re-read the lists once
	bool loading_ = false;
};

class PersonalTab : public QWidget {
	Q_OBJECT
public:
	explicit PersonalTab(Dock *dock);
	~PersonalTab() override;
	void reload();
	void addCounter();
	void setCounterValue(int v);
	void marker();
	QString markerHintText() const;
	// 今日の勝敗: "win" / "loss" / "draw" / "undo" / "start", "edit" (the 「勝敗を直す」 dialog) or "set=W-L[-D]" (no
	// dialog).
	// `ask` shows the confirmation of a new tally.
	void recordAction(const std::string &action, bool ask = true);
	// RTAタイマー: "toggle" (start / pause), "start", "pause", "reset", "set=H:MM:SS". `ask` confirms the reset.
	bool clockAction(const std::string &action, bool ask = true);
	// Test hook: selects the 勝敗 source by name.
	bool selectRecordSource(const std::string &name);
	// コメント欄: puts the pasted URL into the comment view(s).
	void applyChatUrl(const std::string &input);
	void pasteChatUrl(); // the URL on the clipboard

private:
	obs_source_t *currentTitle() const;
	obs_source_t *currentCounter() const;
	std::string currentRecordUuid() const;
	void loadFields();
	void saveTitle();
	void clearStreamInputs();
	void refreshRecord();

	Dock *dock_;
	QComboBox *role_, *titleSource_, *counterSource_;
	QLineEdit *title_, *conditions_, *counterName_;
	QLabel *counterValue_, *result_, *markerHint_;
	QSpinBox *counterEdit_;
	QPushButton *plusBtn_, *setBtn_, *markerBtn_, *resetBtn_;
	QComboBox *recordSource_;
	QLabel *recordValue_, *recordHint_;
	QPushButton *winBtn_, *lossBtn_, *drawBtn_, *recordUndoBtn_, *recordEditBtn_, *tallyBtn_;
	QLabel *clockValue_, *clockHint_;
	QPushButton *clockToggleBtn_, *clockResetBtn_, *clockSetBtn_;
	void refreshClock();
	void refreshChat();
	QLineEdit *chatUrl_;
	QPushButton *chatApplyBtn_;
	QPushButton *chatPasteBtn_;
	QLabel *chatState_;
	QTimer *sourcesChanged_ = nullptr; // a source was added, removed or renamed: re-read the lists once
	bool recordBusy_ = false;
	bool loading_ = false;
};

class TournamentTab : public QWidget {
	Q_OBJECT
public:
	explicit TournamentTab(Dock *dock);
	void refreshCard();
	void onExternalDraft();
	bool testInvoke(const std::string &action, const std::string &arg);
	void startNext();
	// Stream Deck keys (UI thread): the same as the dock's buttons. `done` gets the outcome once.
	using KeyDone = std::function<void(bool ok, const std::string &message)>;
	void startNextFromKey(KeyDone done);
	bool setFeedFromKey(int feed, std::string *why); // false when no 公開用ゲーム映像 has that input

protected:
	bool eventFilter(QObject *obj, QEvent *ev) override;

private:
	enum class DraftState { Saved, Editing, Saving, Failed, Conflict };
	DraftFields working() const;
	void setWorking(const DraftFields &f);
	void onEdited();
	void saveNow();
	void resetTournament();
	void setDraftState(DraftState s, const QString &extra = {});
	void handlePaste(QLineEdit *target, const QString &clip);
	void correctScore();
	void showResult(const QString &msg, bool ok);
	void showConflict(const Draft &external);
	void runStart();
	void finishKey(bool ok, const std::string &message);
	KeyDone keyDone_; // the Stream Deck key waiting for the outcome of 次の試合を開始
	void showX();
	// 配信に使う映像: which of the left player / right player / spectator inputs every 公開用ゲーム映像 puts on air.
	void refreshFeeds();
	void setFeed(int feed, bool requireConfigured = true);
	QString feedsReport() const;

	Dock *dock_;
	QComboBox *scoreSource_;
	QLabel *cardHeader_, *leftName_, *rightName_, *leftScore_, *rightScore_, *result_;
	QPushButton *leftBtn_, *rightBtn_, *undoBtn_, *correctBtn_, *swapBtn_;
	QLineEdit *left_, *right_, *round_;
	QComboBox *format_;
	QPushButton *swapDraftBtn_, *resetBtn_, *startBtn_, *retryBtn_;
	QLabel *draftState_, *externalNote_, *scoreNote_;
	QWidget *conflictPanel_;
	QLabel *conflictText_;
	QTimer *autosave_;
	QWidget *feedRow_;
	std::array<QPushButton *, 3> feedBtns_{};

	int64_t draftRevision_ = 0;
	std::optional<std::string> externalRef_;
	// Public X sent by the tournament side, with the names they belong to (cleared when that name is edited).
	DraftFields xOwner_;
	QLabel *leftX_, *rightX_;
	uint64_t editGen_ = 0;
	bool saving_ = false;
	bool resave_ = false;
	bool startPending_ = false;
	bool busy_ = false;
	DraftState state_ = DraftState::Saved;
	std::optional<Draft> conflictDraft_;
	bool loading_ = false;
	bool scoreSourceBusy_ = false;
};

class SummaryTab : public QWidget {
	Q_OBJECT
public:
	explicit SummaryTab(QWidget *parent = nullptr);
	void reloadSessions();
	void showLatest();
	bool prepareNextOutput(int64_t afterMs);

private:
	void reloadEntries();
	void clearEntries();
	void clearVideoAdjustments();
	void resetForNextOutput();
	void updateActions();
	bool editingHeading() const;
	void saveChange(std::function<void()> work);
	void render();
	void copyChapters();
	void saveChapters();
	void copyBattles();
	void copyDescription();
	void saveCsv();

	QComboBox *session_;
	QLabel *state_, *detailsState_, *chapterInfo_, *battleState_, *battleNote_;
	QPlainTextEdit *chapterPreview_, *battlePreview_;
	QSpinBox *offset_;
	QTableWidget *table_;
	QPushButton *copyChapters_, *saveChapters_, *copyBattles_, *copyDesc_, *saveCsv_, *clearVideoBtn_;
	std::vector<SessionRow> sessions_;
	std::vector<MarkerEntry> entries_;
	std::vector<SessionResult> results_;
	SummaryResult summary_;
	BattleText battles_;
	QString pinnedSession_, displayedSession_;
	uint64_t sessionRequest_ = 0, entriesRequest_ = 0;
	bool loadingEntries_ = false, saving_ = false, haveDescription_ = false;
};

} // namespace pbk
