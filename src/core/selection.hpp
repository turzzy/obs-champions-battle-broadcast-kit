// v0.11 team-preview lists: screen classification, icon crops and the publish state machine.
// OBS-independent: the plugin feeds captured frames, the unit tests feed synthetic frames.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "tournament.hpp"

namespace pbk::sel {

// Tightly packed RGBA8 image (published icon strips and offline crops).
struct Image {
	int w = 0, h = 0;
	std::vector<uint8_t> rgba;
	bool empty() const { return w <= 0 || h <= 0; }
};

// One captured frame, BGRA8 (OBS stage surfaces and `ffmpeg -pix_fmt bgra`).
struct FrameView {
	int w = 0, h = 0, stride = 0;
	const uint8_t *bgra = nullptr;
	bool valid() const { return bgra && w > 0 && h > 0 && stride >= w * 4; }
};

// Rectangle in the 1920x1080 reference space of the game screen.
struct RefRect {
	int x = 0, y = 0, w = 0, h = 0;
};

// Normalised area of the input that holds the game screen (default: the whole input).
struct Area {
	double x = 0, y = 0, w = 1, h = 1;
	bool operator==(const Area &o) const { return x == o.x && y == o.y && w == o.w && h == o.h; }
};

// Supported screens: Pokémon Champions, single and double battle (3 / 4 chosen), player view (the reference recordings of the
// sibling project pokemon_battle_assistant_SV are Champions games; "_SV" there is only a historical name).
// Two layouts carry the lists: the team preview while choosing ("Preview") and the
// "対戦準備中" screen shown once both players have confirmed ("Ready").
struct Layout {
	std::array<RefRect, 6> oppStrip, oppIcon; // card background sample, published icon crop
	std::array<RefRect, 6> ownStrip, ownIcon;
	std::array<RefRect, 6> ownMark; // Preview: provisional-order badge / Ready: order digit
	RefRect previewCounter; // Selection limit next to the completion button
};

struct Profile {
	std::string id;    // saved with the settings
	std::string label; // shown in the dock
	Layout preview, ready, compactPreview;
	RefRect oppName;   // opponent name field, used to validate icon crop bounds
	RefRect compactOppName;
	RefRect header;    // Japanese battle format title ("シングルバトル" / "ダブルバトル")
	// One box size for both lists (FB-31): the opponent's wider card (150) is cut to its middle 120, where the
	// Pokémon stands; the own icon (110 on the preview, 120 on the confirmation screen) fills the box.
	int oppCellW = 120, ownCellW = 120, cellH = 104, gap = 6;
};
const Profile &championsSingleProfile();
// Generated templates (tests draw synthetic frames from them).
const double *digitTemplate(int digit);     // 1..4, 64 values
const double *headerTemplate(int picks = 3); // 3: single, 4: double; 144 values
// Test only (PBK_TEST_HOOKS): replaces the single-battle title (144 values) or a digit (1..3, 64 values)
// so drawn mock screens, whose fonts are not the game's, can stand in for recordings in the manual's
// screenshots. An empty `values` restores the built-in template. False when the size is wrong.
bool overrideTemplate(const std::string &which, const std::vector<double> &values);
// Also accepts the id saved by v0.11 builds ("sv-ja-single-player").
const Profile *profileById(const std::string &id);

enum class Screen { Other, PreviewPartial, Preview, Ready, Unsupported };
const char *screenName(Screen s);

struct Observation {
	Screen screen = Screen::Other;
	int picks = 3;                 // Preview / Ready: 3 (single battle) or 4 (double battle)
	int cardDx = 0, cardDy = 0;     // observed card grid translation in reference pixels
	double cardScale = 1.0;        // uniform scale about the game area centre
	bool readyAligned = false; // Ready displacement is usable for the battle HUD
	bool compactPreview = false;   // preview with the narrower, translucent opponent cards
	int provisional = 0;           // Preview: own cards marked as chosen so far
	std::array<int, 6> order{};    // Ready: 1..picks for chosen rows, 0 for others, -1 unreadable
	bool orderValid = false;       // Ready: exactly one row each for 1..picks
	std::array<uint8_t, 6 * 64> oppSig{}; // 8x8 grey thumbnails of the opponent icons
	std::array<uint8_t, 6 * 64> ownSig{}; // Ready only
};

Observation classify(const FrameView &f, const Area &area, const Profile &p);
const Layout &cardLayout(const Profile &profile, const Observation &observation);
Area alignedCardArea(Area area, const Observation &observation);
// Digit 1..maxDigit in the given box (reference coordinates), 0 when blank, -1 when unreadable.
int readDigit(const FrameView &f, const Area &area, const RefRect &box, int maxDigit = 3);
// Raw 8x8 coverage of the glyph in `box` (template generation): 1 ok, 0 blank, -1 unreadable.
int digitFeature(const FrameView &f, const Area &area, const RefRect &box, double *out64);
// 24x6 coverage of the format title (template generation).
int headerFeature(const FrameView &f, const Area &area, const RefRect &box, double *out144);
// Smallest mean distance of the title to the template (picks 3: single, 4: double) over the allowed
// horizontal offsets.
double headerDistance(const FrameView &f, const Area &area, const Profile &p, int *bestDx = nullptr, int picks = 3);
// 3 for a single battle, 4 for a double battle (the nearer template within its threshold), 0 otherwise.
int battlePicks(const FrameView &f, const Area &area, const Profile &p, int *bestDx = nullptr);
bool headerMatches(const FrameView &f, const Area &area, const Profile &p);
// False when a published icon rectangle would include a name, order mark or title (that side is never shown).
bool sideSafe(const Profile &p, bool opponent);

// Crops and scales the icons into one horizontal strip with transparent gaps.
Image cropStrip(const FrameView &f, const Area &area, const std::vector<RefRect> &cells, int cellW, int cellH,
		int gap);
Image cropRect(const FrameView &f, const Area &area, const RefRect &r);
int maxSigDiff(const uint8_t *a, const uint8_t *b, int icons);

enum class OwnState { None, Choosing, Waiting, Confirmed, Unconfirmed };
const char *ownStateLabel(OwnState s);

struct TrackerConfig {
	int stableFrames = 3;        // consecutive Preview/Ready frames with unchanged icons
	int readyFrames = 2;         // consecutive Ready frames with the same readable order
	int sigTolerance = 14;       // max mean grey difference of an icon between frames
	int64_t newGameGapMs = 20000; // non-preview time that separates two games
	bool includeNameCrop = false; // offline analysis or explicit opt-in for local battle history
};

// What may be shown now. Images are immutable once published.
struct Snapshot {
	uint64_t version = 0;      // changes on every publish or clear
	uint64_t controlGen = 0;   // control generation the content belongs to
	uint64_t gameGen = 0;
	std::shared_ptr<const Image> opp, own;
	std::shared_ptr<const Image> ownWithItems; // only for the personal player's list
	int ownIcons = 0;          // icons in `own`: 6 (0: none)
	// After the confirmation, `own` is still six: the chosen ones in their order first (3 single / 4 double),
	// then the others in team order. ownChosen: how many at the front are chosen (0: not confirmed yet).
	int ownChosen = 0;
	// Original team slot of each displayed own icon. Keeps held items aligned when exporting in team order.
	std::array<int, 6> ownSlots{0, 1, 2, 3, 4, 5};
	int picks = 3;             // chosen per player in the current game: 3 (single) or 4 (double)
	// The own six in team order: from the preview, then from the confirmation screen once the picks are read.
	std::shared_ptr<const Image> own6;
	// Set by composePlayers(): icons, chosen ones at the front and cell width of each list (0: six / none / the
	// profile's width).
	int oppIcons = 0, oppChosen = 0, oppCellW = 0, ownCellW = 0;
	// Scale and translation measured when the six stabilised. Relative to the configured 1920x1080 game area.
	int battleDx = 0, battleDy = 0;
	double battleScale = 1.0;
	Area battleArea(Area base) const;
	int oppMega = -1; // displayed Mega Evolution badge, 0..5; the tracker keeps the original strip
	std::shared_ptr<const Image> oppName; // optional name crop, never drawn on stream
	OwnState own_state = OwnState::None;
	bool suppressed = false;   // manual clear holds until a new game is seen
	bool inPreview = false;    // a preview / ready screen is on the input now
	int provisional = 0;
	std::string reason;        // why a list is empty (dock)
};

// Thread-safe. Control calls come from the UI / hotkey threads, frames from the analysis worker.
class Tracker {
public:
	explicit Tracker(TrackerConfig c = {}) : cfg_(c) {}

	uint64_t controlGeneration() const { return ctl_.load(); }
	// 「一覧を消去」: empty both lists and keep them empty until a new game is seen.
	void clearManual();
	// 「次の試合を開始」: empty both lists; the next preview starts a new game.
	void nextMatch();
	// 大会の読み取り: both sides' six are taken from the team preview (spectators see no choice), the own list
	// included. Otherwise (個人配信) the own six are shown from the preview too, and replaced by the chosen three
	// once the confirmation screen is read. Changing it discards both lists.
	void setBothSix(bool on);
	void setNameCrop(bool on);
	bool bothSix() const { return bothSix_.load(); }
	// Input lost or changed, view / area / profile changed, feature turned off or on: discard everything.
	// The images are never restored from before; a manual clear stays in force.
	void inputReset(const std::string &reason);

	// Analysis of one frame captured while the control generation was `capturedGen`.
	// Returns false when the frame was dropped as stale.
	bool onFrame(uint64_t capturedGen, int64_t tMs, const FrameView &f, const Area &area, const Profile &p);
	// Same with a precomputed observation (unit tests drive the state machine directly).
	bool onObservation(uint64_t capturedGen, int64_t tMs, const Observation &o, const FrameView *f,
			   const Area &area, const Profile &p);

	Snapshot snapshot() const;
	// Snapshot only if it still belongs to the current control generation (render-time check).
	bool current(Snapshot &out) const;

private:
	void discardLocked();
	void publishLocked();

	TrackerConfig cfg_;
	std::atomic<bool> bothSix_{false};
	mutable std::mutex mtx_;
	std::atomic<uint64_t> ctl_{1};
	Snapshot snap_;
	uint64_t version_ = 0;
	uint64_t gameGen_ = 0;
	bool contextKnown_ = false;         // a preview of the current game has been seen
	std::optional<int64_t> otherSince_; // start of the current run of non-preview frames
	bool suppressed_ = false;
	int oppStable_ = 0, readyStable_ = 0;
	std::array<uint8_t, 6 * 64> lastOppSig_{}, lastOwnSig_{};
	std::array<Image, 6> heldItems_; // Preview crops in team order, cleared with the list
	bool haveLastOpp_ = false, haveLastOwn_ = false;
	bool lastCompactPreview_ = false;
	std::array<int, 6> lastOrder_{};
	Screen lastScreen_ = Screen::Other;
	bool sawReady_ = false;
	bool ownPicked_ = false; // the own list holds the chosen three (four in a double battle)
	int picks_ = 3;          // format of the current game
	bool unsupportedGame_ = false;
	int unsupportedRun_ = 0; // consecutive frames with another format's title
};

// 大会（左右の選手の画面）: the left player's list (`own`) from the left screen and the right player's list
// (`opp`) from the right screen, each read as in 個人配信. The chosen three (four in a double battle) are shown
// only once both players' are known, so neither side's choice is shown first; until then both show their six. Without the right
// player's six, the right list is the six seen on the left screen.
Snapshot composePlayers(const Snapshot &left, const Snapshot &right, const Profile &p);

// 相手の選出（自動・手動、FB-42）: which of the opponent's six the streamer saw in battle, in the order they were
// marked (index 0..5 in the list's team order). The marks belong to one game: another game starts from none.
// Thread-safe (dock, hotkeys and the graphics thread).
class OppMarks {
public:
	enum class Result { Marked, Unmarked, Full, NoList };
	// Marks `index`, or unmarks it when it is marked (the later ones move up). At most `picks` marks.
	Result toggle(uint64_t gameGen, bool haveList, int index, int picks);
	std::vector<int> order(uint64_t gameGen) const; // empty for another game
	void clear();
	// Automatic reads never undo an operator's decision about a slot.
	bool observe(uint64_t game, int slot, int replaces, std::shared_ptr<const Image> mega = {}, int picks = 3);
	void toggleMega(uint64_t game, int slot, std::shared_ptr<const Image> strip);
	void applyDisplay(Snapshot &s) const;

private:
	void startGame(uint64_t game);
	std::array<bool, 6> manual_{};
	int replaceable_ = -1;
	int mega_ = -1;
	bool manualMega_ = false;
	std::shared_ptr<const Image> display_;
	mutable std::mutex mtx_;
	uint64_t game_ = 0;
	std::vector<int> order_;
};

} // namespace pbk::sel
