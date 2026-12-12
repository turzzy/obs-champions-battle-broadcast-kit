// Manual protection state, render planning and the dock's "rendered" check.
#pragma once

#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace pbk {

struct ManualState {
	bool name = true;       // 名前モザイク
	bool selection = false; // 選択カバー
	bool operator==(const ManualState &o) const { return name == o.name && selection == o.selection; }
	bool operator!=(const ManualState &o) const { return !(*this == o); }
};

// Lock-free holder read by the render thread every frame.
class ManualStateController {
public:
	ManualState get() const { return unpack(bits_.load()); }
	uint64_t generation() const { return gen_.load(); }
	// Each returns the new generation.
	uint64_t toggleName();
	uint64_t toggleSelection();
	uint64_t set(const ManualState &s);
	// New generation without changing the state (game view settings changed): the check waits for a
	// render that used the new settings.
	uint64_t touch();

private:
	static uint32_t pack(const ManualState &s)
	{
		return (s.name ? 1u : 0u) | (s.selection ? 2u : 0u);
	}
	static ManualState unpack(uint32_t b) { return ManualState{(b & 1u) != 0, (b & 2u) != 0}; }
	uint64_t apply(uint32_t newBits);

	std::mutex mtx_;
	std::atomic<uint32_t> bits_{1u};
	std::atomic<uint64_t> gen_{1};
};

struct NormRect {
	bool set = false;
	double x = 0, y = 0, w = 0, h = 0;
};

struct PixelRect {
	int x = 0, y = 0, w = 0, h = 0;
	bool operator==(const PixelRect &o) const { return x == o.x && y == o.y && w == o.w && h == o.h; }
};

// Places where the opponent's name appears in Pokémon Champions single battles, as fractions of a 1920x1080 frame
// (measured on the project's recordings). The first is the team preview name plate; the others are
// extra mosaic areas that can be switched off or moved one by one.
struct NameAreaDef {
	const char *key;   // part of the persisted settings key
	const char *label; // dock label
	NormRect rect;
	NormRect previousRect; // an older preset eligible for migration
};
constexpr int kNameAreaCount = 6;
const NameAreaDef &nameAreaDef(int index); // 0..kNameAreaCount-1

// Clamps to the input; nullopt when unset or when no positive area remains.
std::optional<PixelRect> resolveRect(const NormRect &r, int width, int height);
// Mosaic cell size for a resolved name rectangle.
int mosaicBlockSize(const PixelRect &r, int frameHeight);

enum class SelectionScope { Full, Fixed };

struct RenderInputs {
	ManualState state;
	bool inputValid = true;
	int width = 0, height = 0;
	NormRect nameRect;                    // team preview name plate (unset: whole frame covered)
	std::vector<NormRect> extraNameRects; // other mosaic areas that are switched on (unset ones are skipped)
	SelectionScope scope = SelectionScope::Full;
	NormRect selectionRect;
	bool hold = false; // hide the whole frame (until the scene collection's saved state is applied)
};

struct RenderLayer {
	enum class Kind { Mosaic, SelectionCover, FullCover };
	Kind kind;
	PixelRect rect;
	std::string caption;       // full cover caption key
};

struct RenderPlan {
	std::vector<RenderLayer> layers; // in draw order
	bool nameRectUnset = false;
	bool selectionRectUnset = false;
	bool selectionCoversName = false;
	bool inputLost = false;
};

RenderPlan planRender(const RenderInputs &in);

// What one render of a managed game frame actually showed.
struct RenderedReport {
	uint64_t generation = 0;
	ManualState state;
	bool inputValid = true;
	bool nameRectUnset = false;
	bool selectionRectUnset = false;
	bool selectionCoversName = false;
	bool sameAs(const RenderedReport &o) const
	{
		return state == o.state && inputValid == o.inputValid && nameRectUnset == o.nameRectUnset &&
		       selectionRectUnset == o.selectionRectUnset && selectionCoversName == o.selectionCoversName;
	}
};

enum class CheckKind { NoTarget, Pending, Switching, Mixed, Applied };

struct CheckSummary {
	CheckKind kind = CheckKind::NoTarget;
	ManualState requested;
	std::optional<RenderedReport> shown;
	std::vector<std::string> reasons;
	std::string headline; // 公開状態の文言
};

// Collects render reports and summarises the Program-visible frames for the dock.
class CheckAggregator {
public:
	// Older generations never overwrite newer ones.
	void report(const std::string &sourceId, const RenderedReport &r);
	void forget(const std::string &sourceId);
	void clear();
	CheckSummary summarize(uint64_t requestedGeneration, const ManualState &requested,
			       const std::vector<std::string> &programSourceIds, bool transitioning) const;

private:
	mutable std::mutex mtx_;
	std::map<std::string, RenderedReport> last_;
};

// Rising-edge filter for hotkeys and pedals. Key repeat and release never act.
class KeyGate {
public:
	enum class Decision { Execute, Ignore, Suppressed };
	Decision onKey(const std::string &op, bool pressed, bool textInputActive);
	void reset();
	static bool isUpdateOp(const std::string &op);

private:
	std::mutex mtx_;
	std::set<std::string> down_;
};

// Program-side target for numeric hotkeys (counter / score). The list holds the ids of
// visible kit sources found while walking Program, duplicates included.
struct TargetDecision {
	enum class Kind { Ok, None, Multiple, Switching };
	Kind kind = Kind::None;
	std::string id;
	std::string reason; // dock message
};
TargetDecision decideProgramTarget(const std::vector<std::string> &visibleIds, bool transitioning);

constexpr int kCounterMax = 9999;
// nullopt when the value cannot be incremented (already 9999 or invalid).
std::optional<int> counterIncrement(int value);
bool counterValueValid(long long value);

} // namespace pbk
