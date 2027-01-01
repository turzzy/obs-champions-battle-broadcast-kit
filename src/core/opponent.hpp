#pragma once

#include "selection.hpp"

namespace pbk::sel {

inline constexpr RefRect opponentBar{1484, 16, 420, 168};
inline constexpr RefRect doubleBars[] = {{1076, 16, 420, 168}, {1472, 16, 420, 168}};
inline constexpr RefRect portraitOf(RefRect bar)
{
	return {bar.x, bar.y + 31, 116, 104};
}

void blendMegaIcon(Image &strip, int slot, const Image &icon);

// Worker only. The immutable preview remains the reference even after changing the on-air icon.
struct Appearance {
	int slot = -1;
	int replaces = -1; // an uninterrupted change of identity at the same HP
	std::shared_ptr<Image> megaIcon;
};

class OpponentReader {
public:
	std::array<Appearance, 2> read(const Snapshot &team, const FrameView &frame, const Area &area, int64_t ms);

private:
	std::shared_ptr<const Image> preview_;
	std::array<std::vector<float>, 6> templates_;
	std::array<std::vector<uint8_t>, 6> names_;
	struct Lane {
		std::vector<uint8_t> hp, previousHp;
		int candidate = -1, previous = -1, run = 0;
	};
	std::array<Lane, 2> lanes_;
	int picks_ = 0;
	Appearance readBar(Lane &lane, const FrameView &frame, const Area &area, RefRect rect, int64_t ms);
	int64_t lastMs_ = -1, megaUntil_ = -1;
	int messageRun_ = 0;
	bool megaFound_ = false;
};

} // namespace pbk::sel
