#pragma once

#include "selection.hpp"

namespace pbk::sel {

inline constexpr RefRect opponentBar{1484, 16, 420, 168};
inline constexpr RefRect opponentPortrait{1484, 47, 116, 104};

void blendMegaIcon(Image &strip, int slot, const Image &icon);

// Worker only. The immutable preview remains the reference even after changing the on-air icon.
struct Appearance {
	int slot = -1;
	int replaces = -1; // an uninterrupted change of identity at the same HP
	std::shared_ptr<Image> megaIcon;
};

class OpponentReader {
public:
	Appearance read(const Snapshot &team, const FrameView &frame, const Area &area, int64_t ms);

private:
	std::shared_ptr<const Image> preview_;
	std::array<std::vector<float>, 6> templates_;
	std::array<std::vector<uint8_t>, 6> names_;
	std::vector<uint8_t> hp_, previousHp_;
	int candidate_ = -1, previous_ = -1, run_ = 0;
	int64_t lastMs_ = -1, megaUntil_ = -1;
	int messageRun_ = 0;
	bool megaFound_ = false;
};

} // namespace pbk::sel
