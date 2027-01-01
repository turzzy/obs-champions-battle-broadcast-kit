#include "opponent.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace pbk::sel {
namespace {

// Compare high-frequency colour detail, discarding the different card backgrounds.
// Average 2x2 pixels, then subtract a local mean. Sample a 20x20 grid at each offset.
constexpr int side = 20, channels = 3, row = side * channels;
std::vector<float> detail(const Image &im, int x0, int y0, int w, int h)
{
	std::vector<float> pixels(w * h * channels), out(pixels.size());
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			const auto *p = &im.rgba[((y0 + 2 * y) * im.w + x0 + 2 * x) * 4];
			for (int c = 0; c < channels; ++c)
				pixels[(y * w + x) * channels + c] =
					float(p[c] + p[c + 4] + p[im.w * 4 + c] + p[im.w * 4 + c + 4]);
		}
	}
	// Separable blur. The weights approximate a Gaussian with sigma 2.
	constexpr float weights[] = {1, 2, 4, 6, 7, 6, 4, 2, 1};
	std::vector<float> tmp(pixels.size());
	for (int y = 4; y < h - 4; ++y)
		for (int i = y * w * channels; i < (y + 1) * w * channels; ++i)
			for (int k = -4; k <= 4; ++k)
				tmp[i] += weights[k + 4] * pixels[i + k * w * channels];
	for (int y = 4; y < h - 4; ++y)
		for (int i = (y * w + 4) * channels; i < (y * w + w - 4) * channels; ++i) {
			float sum = 0;
			for (int k = -4; k <= 4; ++k)
				sum += weights[k + 4] * tmp[i + k * channels];
			out[i] = pixels[i] - sum / (33 * 33);
		}
	return out;
}

std::vector<float> reference(const Image &im, int x)
{
	const auto src = detail(im, x + 12, 4, 48, 48);
	std::vector<float> v;
	v.reserve(side * row);
	for (int y = 4; y < 44; y += 2)
		for (int x1 = 4; x1 < 44; x1 += 2)
			for (int c = 0; c < channels; ++c)
				v.push_back(src[(y * 48 + x1) * channels + c]);
	float norm = std::sqrt(std::inner_product(v.begin(), v.end(), v.begin(), 1.f));
	for (auto &n : v)
		n /= norm;
	return v;
}

int match(const Image &bar, const std::array<std::vector<float>, 6> &refs)
{
	auto src = detail(bar, 0, 20, 62, 64);
	std::array<float, 6> scores{};
	for (int y = 4; y <= 21; ++y) {
		for (int x = 4; x <= 19; ++x) {
			float v[side * row];
			int n = 0;
			for (int j = 0; j < side; ++j)
				for (int i = 0; i < side; ++i)
					for (int c = 0; c < channels; ++c)
						v[n++] = src[((y + 2 * j) * 62 + x + 2 * i) * channels + c];
			float norm = std::sqrt(std::inner_product(v, v + n, v, 1.f));
			for (size_t i = 0; i < refs.size(); ++i) {
				float dot = std::inner_product(v, v + n, refs[i].begin(), 0.f);
				scores[i] = std::max(scores[i], dot / norm);
			}
		}
	}
	auto best = std::max_element(scores.begin(), scores.end());
	int slot = int(best - scores.begin());
	const float score = *best;
	*best = 0;
	return score >= .28f && score >= *std::max_element(scores.begin(), scores.end()) + .08f ? slot : -1;
}

bool visible(const Image &bar)
{
	auto red = [&](int x, int y, int w, int h) {
		int sum = 0;
		for (int j = y; j < y + h; ++j)
			for (int i = x; i < x + w; ++i) {
				auto p = &bar.rgba[(j * bar.w + i) * 4];
				sum += p[0] - p[1];
			}
		return sum / (w * h);
	};
	if (red(125, 38, 190, 25) < 70 || red(150, 84, 160, 13) >= 45)
		return false;
	for (int y = 19; y < 31; ++y) {
		int sum = 0;
		for (int x = 160; x < 310; ++x)
			sum += bar.rgba[(y * bar.w + x) * 4 + 1];
		if (sum > 145 * 150)
			return true;
	}
	return false;
}

// Compare the white glyphs, including nicknames, without recognising or saving text.
std::vector<uint8_t> ink(const Image &bar, int x, int y, int w, int h)
{
	std::vector<uint8_t> out;
	out.reserve(w * h);
	for (int j = y; j < y + h; ++j)
		for (int i = x; i < x + w; ++i)
			out.push_back(bar.rgba[(j * bar.w + i) * 4 + 1] > 160);
	return out;
}

bool same(const std::vector<uint8_t> &a, const std::vector<uint8_t> &b)
{
	if (a.empty() || a.size() != b.size())
		return false;
	int both = 0, total = 0;
	for (size_t i = 0; i < a.size(); ++i) {
		both += a[i] & b[i];
		total += a[i] | b[i];
	}
	return both > 80 && both * 100 > total * 75;
}

// White ink coverage per 4x4 cell, 0..16, measured from Japanese battle messages.
bool message(const FrameView &f, const Area &area)
{
	const auto first = cropStrip(f, area, {{308, 800, 98, 40}}, 98, 40, 0);
	Image second;
	auto glyph = [](const Image &im, int dx0, int dy0, const char *pattern) {
		int dot = 0, a = 0, b = 0;
		for (int j = dy0; j < dy0 + 36; j += 4)
			for (int i = dx0; i < dx0 + im.w - 6; i += 4) {
				int count = 0;
				for (int dy = 0; dy < 4; ++dy)
					for (int dx = 0; dx < 4; ++dx) {
						const auto *p = &im.rgba[((j + dy) * im.w + i + dx) * 4];
						count += (p[0] + 2 * p[1] + p[2] > 700);
					}
				int target = *pattern <= '9' ? *pattern - '0' : *pattern - 'a' + 10;
				++pattern;
				dot += count * target;
				a += count * count;
				b += target * target;
			}
		return dot > .82 * std::sqrt(double(a) * b);
	};
	// Small residual differences between the ranked and casual text layouts.
	for (int dx : {0, 2, 4, 6})
		for (int dy : {0, 2, 4}) {
			if (!glyph(first, dx, dy,
				   "036046661004444682000000490c54e401ca9f8410002a6eg9c34d400000c000003d40dg5ccce403cccgcc600c305b87c00c400000c00000d009580cecf40bccdgccc20c020480c00c400000c00000e390480c98e400035c000003ec0360944a200058500000000"))
				continue;
			if (second.empty())
				second = cropStrip(f, area, {{308, 864, 78, 40}}, 78, 40, 0);
			if (glyph(second, dx, dy,
				  "000000000000000122000008300000c4037800000d200188eb88820a501e000044d744d404aeb9000000d200c40003fe600002e000c4002d52aa000b6000c428e5000200aa0144e397100000007003cb50"))
				return true;
		}
	return false;
}

// The HP portrait has a pink backing, a sloped left edge and a rounded
// bottom right corner. Coordinates are in the normalised 120 x 104 crop.
float leftEdge(int y)
{
	constexpr int edge[] = {70, 52, 44, 38, 35, 32, 29, 26, 23, 20, 17, 14, 11, 8};
	const int i = y / 8;
	return edge[i] + (edge[i + 1] - edge[i]) * (y % 8) / 8.f;
}

std::vector<float> portraitMask(const Image &icon)
{
	const int w = icon.w, h = icon.h;
	std::vector<float> alpha(w * h);
	for (int y = 0; y < h; ++y) {
		// Trace outwards from the portrait. Wings and limbs sometimes cover
		// the rim, so stop at the first actual border rather than hard-cropping.
		for (int dir : {-1, 1}) {
			for (int x = dir < 0 ? w / 2 - 1 : w / 2; x >= 0 && x < w; x += dir) {
				const auto *p = &icon.rgba[(y * w + x) * 4];
				const int r = p[0], g = p[1], b = p[2];
				const float distance =
					dir < 0 ? x - leftEdge(y)
						: (y < 68 ? 10.f : 123.f - x - .022f * (y - 68) * (y - 68));
				const bool rim = b - g > 33 && (g < 74 || b - r > 16);
				const int key = std::min({r - 165, r - g - 106, b - g - 28, b - 87});
				// In doubles the white slant can sit further inside the crop.
				// Stop before the dark blue rim and the field behind it.
				if (dir < 0 && distance < 14 && rim)
					break;
				if (distance < (dir < 0 ? -5 : -16) || (distance < 3 && (rim || key > 8)))
					break;
				if (y < 4 && (rim || r < 120))
					continue;
				alpha[y * w + x] = std::clamp((22 - key) / 22.f, 0.f, 1.f);
			}
		}
	}
	return alpha;
}
} // namespace

// Reconstruct the original card's vertical gradient from its margins. The
// other five cards provide fallback samples if the old sprite fills the row.
void blendMegaIcon(Image &strip, int slot, const Image &icon)
{
	const auto &p = championsSingleProfile();
	const int w = p.oppCellW, h = p.cellH, step = w + p.gap;
	if (slot < 0 || slot >= 6 || strip.w != 6 * step - p.gap || strip.h != h || icon.w != w || icon.h != h ||
	    strip.rgba.size() != size_t(strip.w * h * 4) || icon.rgba.size() != size_t(w * h * 4))
		return;
	using Colour = std::array<int, 3>;
	std::vector<Colour> rows(h);
	for (int y = 0; y < h; ++y) {
		std::vector<Colour> samples;
		for (int n = 0; n < 6; ++n) {
			for (int i = 0; i < 12; ++i) {
				for (int x : {i, w - 1 - i}) {
					const auto *v = &strip.rgba[(y * strip.w + ((slot + n) % 6) * step + x) * 4];
					if (v[0] - v[1] > 65 && v[2] - v[1] > 18 && v[0] - v[2] > 35)
						samples.push_back({v[0], v[1], v[2]});
				}
			}
			if (n == 0 && samples.size() >= 10)
				break;
		}
		std::sort(samples.begin(), samples.end());
		rows[y] = samples.empty() ? (y ? rows[y - 1] : Colour{135, 6, 52}) : samples[samples.size() / 2];
	}

	const auto alpha = portraitMask(icon);
	for (int y = 0; y < h; ++y) {
		Colour bg{};
		for (int dy = -3; dy <= 3; ++dy)
			for (int c = 0; c < 3; ++c)
				bg[c] += rows[std::clamp(y + dy, 0, h - 1)][c];
		for (int x = 0; x < w; ++x) {
			// Reduce single-pixel remnants of the curved rim and soften the matte.
			const int i = y * w + x;
			float a = alpha[i];
			if (x > 0 && x + 1 < w && y > 0 && y + 1 < h) {
				const float neighbours = alpha[i - 1] + alpha[i + 1] + alpha[i - w] + alpha[i + w];
				a *= std::clamp((neighbours - 1.f) / 3.f, 0.f, 1.f);
			}
			auto *dst = &strip.rgba[(y * strip.w + slot * step + x) * 4];
			const auto *src = &icon.rgba[(y * w + x) * 4];
			for (int c = 0; c < 3; ++c)
				dst[c] = static_cast<uint8_t>(src[c] * a + bg[c] * (1 - a) / 7.f + .5f);
		}
	}
}

std::array<Appearance, 2> OpponentReader::read(const Snapshot &s, const FrameView &f, const Area &base, int64_t ms)
{
	if (s.opp != preview_ || s.picks != picks_ || s.suppressed)
		*this = {};
	if (!s.opp || (s.picks != 3 && s.picks != 4) || s.inPreview || s.suppressed || !f.valid())
		return {};
	if (!preview_) {
		const auto &p = championsSingleProfile();
		if (s.opp->w != 6 * p.oppCellW + 5 * p.gap || s.opp->h != p.cellH)
			return {};
		preview_ = s.opp;
		picks_ = s.picks;
		for (int i = 0; i < 6; ++i)
			templates_[i] = reference(*s.opp, i * (p.oppCellW + p.gap));
	}
	if (ms - lastMs_ > 400 || ms <= lastMs_) {
		for (auto &lane : lanes_)
			lane.run = 0;
		messageRun_ = 0;
	}
	lastMs_ = ms;
	const Area area = s.battleArea(base);
	if (!megaFound_ && picks_ == 3) {
		messageRun_ = message(f, area) ? messageRun_ + 1 : 0;
		if (messageRun_ == 2)
			megaUntil_ = ms + 45000;
	}
	// Commit simultaneous appearances from screen left to right.
	std::array<Appearance, 2> events{};
	if (picks_ == 4) {
		for (int i = 0; i < 2; ++i)
			events[i] = readBar(lanes_[i], f, area, doubleBars[i], ms);
	} else {
		events[0] = readBar(lanes_[0], f, area, opponentBar, ms);
	}
	return events;
}

Appearance OpponentReader::readBar(Lane &lane, const FrameView &f, const Area &area, RefRect rect, int64_t ms)
{
	auto bar = cropStrip(f, area, {rect}, rect.w, rect.h, 0);
	if (!visible(bar)) {
		lane.run = 0;
		return {};
	}
	int slot = match(bar, templates_);
	bool mega = false;
	auto name = ink(bar, 116, 36, 210, 40);
	if (slot < 0 && !megaFound_ && (picks_ == 4 || ms <= megaUntil_)) {
		for (int i = 0; i < 6; ++i) {
			if (!same(name, names_[i]))
				continue;
			if (slot >= 0) {
				lane.run = 0;
				return {};
			}
			slot = i;
			mega = true;
		}
	}
	if (slot < 0) {
		lane.run = 0;
		return {};
	}
	const int key = slot + (mega ? 6 : 0);
	if (!lane.run || lane.candidate != key) {
		lane.previous = lane.run >= 3 && lane.candidate < 6 && !mega ? lane.candidate : -1;
		lane.previousHp = lane.hp;
		lane.candidate = key;
		lane.run = 0;
	}
	lane.hp = ink(bar, 220, 97, 145, 54);
	if (++lane.run != 3)
		return {};
	if (mega) {
		megaFound_ = true;
		return {slot, -1, std::make_shared<Image>(cropStrip(f, area, {portraitOf(rect)}, 120, 104, 0))};
	}
	names_[slot] = std::move(name);
	return {slot, picks_ == 3 && same(lane.hp, lane.previousHp) ? lane.previous : -1, {}};
}
} // namespace pbk::sel
