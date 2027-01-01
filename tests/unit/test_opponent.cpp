#include "opponent.hpp"
#include "testing.hpp"

#include <algorithm>

using namespace pbk::sel;

TEST("OPP-01", "automatic order, repeated sightings, manual corrections and reset")
{
	OppMarks marks;
	CHECK(marks.observe(1, 4, -1));
	CHECK(!marks.observe(1, 4, -1));
	CHECK(marks.observe(1, 0, 4)); // illusion breaks after several turns
	CHECK(marks.order(1) == std::vector<int>({0}));
	CHECK(marks.observe(1, 2, -1));
	CHECK(!marks.observe(1, 0, -1));
	CHECK(marks.observe(1, 3, -1));
	CHECK(!marks.observe(1, 5, -1));
	CHECK(marks.order(1) == std::vector<int>({0, 2, 3}));
	CHECK(marks.toggle(1, true, 2, 3) == OppMarks::Result::Unmarked);
	CHECK(!marks.observe(1, 2, -1));
	CHECK(marks.toggle(1, true, 1, 3) == OppMarks::Result::Marked);
	CHECK(!marks.observe(1, 5, 1));
	CHECK(marks.order(1) == std::vector<int>({0, 3, 1}));
	marks.clear();
	CHECK(!marks.observe(1, 3, -1));
	CHECK(marks.order(1).empty());
	CHECK(marks.observe(2, 3, -1));
	CHECK(!marks.observe(1, 4, -1));
	CHECK(marks.order(2) == std::vector<int>({3}));
}

TEST("OPP-02", "Mega replacement only changes display and honours manual removal")
{
	OppMarks marks;
	Snapshot original;
	original.gameGen = 7;
	original.opp = std::make_shared<Image>();
	auto strip = std::make_shared<Image>();
	CHECK(!marks.observe(7, 1, -1, strip));
	CHECK(marks.observe(7, 1, -1));
	CHECK(marks.observe(7, 1, -1, strip));
	auto displayed = original;
	marks.applyDisplay(displayed);
	CHECK(displayed.opp == strip);
	CHECK(displayed.oppMega == 1);
	CHECK(original.opp != strip);
	CHECK(marks.order(7) == std::vector<int>({1}));
	marks.toggleMega(7, 1, strip);
	CHECK(!marks.observe(7, 1, -1, strip));
	displayed = original;
	marks.applyDisplay(displayed);
	CHECK(displayed.opp == original.opp);
	marks.toggleMega(7, 1, strip);
	CHECK(marks.toggle(7, true, 1, 3) == OppMarks::Result::Unmarked);
	marks.applyDisplay(displayed);
	CHECK(displayed.opp == original.opp);
}

TEST("OPP-03", "synthetic HP bar requires three consecutive readings and independent lanes")
{
	std::vector<uint8_t> data(1920 * 1080 * 4);
	FrameView frame{1920, 1080, 1920 * 4, data.data()};
	auto fill = [&](int x, int y, int w, int h, int r, int g, int b) {
		for (int j = y; j < y + h; ++j)
			for (int i = x; i < x + w; ++i) {
				auto p = &data[(j * 1920 + i) * 4];
				p[0] = b;
				p[1] = g;
				p[2] = r;
				p[3] = 255;
			}
	};
	fill(1484 + 125, 16 + 38, 190, 25, 200, 20, 60);
	fill(1484 + 160, 16 + 22, 150, 4, 250, 250, 250);
	fill(1484 + 245, 16 + 112, 22, 25, 250, 250, 250);
	std::vector<RefRect> boxes;
	for (int i = 0; i < 6; ++i)
		boxes.push_back({i * 120, 0, 120, 104});
	auto draw = [&](int x, int y, int seed) {
		for (int i = 0; i < 25; ++i)
			fill(x + 24 + (i * 31 + seed * i * i) % 60, y + 20 + (i * seed * 3) % 60, 9, 9, 238, 180, 92);
	};
	draw(240, 0, 7);
	draw(480, 0, 13);
	draw(1484, 48, 7);
	Snapshot team;
	team.opp = std::make_shared<Image>(cropStrip(frame, {}, boxes, 120, 104, 6));
	OpponentReader reader;
	int64_t ms = 0;
	auto next = [&]() {
		ms += 150;
		return reader.read(team, frame, {}, ms)[0];
	};
	team.picks = 0;
	for (int i = 0; i < 4; ++i)
		CHECK(next().slot == -1);
	team.picks = 3;
	CHECK(next().slot == -1);
	CHECK(next().slot == -1);
	ms += 1000;
	CHECK(next().slot == -1);
	CHECK(next().slot == -1);
	CHECK(next().slot == 2);
	CHECK(next().slot == -1);
	fill(1484, 48, 120, 104, 0, 0, 0);
	draw(1484, 48, 13);
	CHECK(next().slot == -1);
	CHECK(next().slot == -1);
	auto revealed = next();
	CHECK(revealed.slot == 4);
	CHECK(revealed.replaces == 2);

	// Simulate the offset of the capture device after measuring it at preview.
	team.battleDx = 24;
	team.battleDy = 12;
	std::vector<uint8_t> shifted(data.size());
	for (int y = 0; y < 1080 - team.battleDy; ++y)
		std::copy_n(data.data() + y * 1920 * 4, (1920 - team.battleDx) * 4,
			    shifted.data() + ((y + team.battleDy) * 1920 + team.battleDx) * 4);
	data.swap(shifted);
	frame.bgra = data.data();
	ms += 1000;
	CHECK(next().slot == -1);
	CHECK(next().slot == -1);
	CHECK(next().slot == 4);
	// Both leads in one frame, followed by a left-side Mega without a message.
	team.picks = 4;
	team.battleDx = team.battleDy = 0;
	fill(0, 0, 1920, 1080, 0, 0, 0);
	for (auto rect : doubleBars) {
		fill(rect.x + 125, 54, 190, 25, 200, 20, 60);
		fill(rect.x + 160, 38, 150, 4, 250, 250, 250);
		fill(rect.x + (rect.x == 1076 ? 130 : 180), 55, 15, 16, 255, 255, 255);
		draw(rect.x, 48, rect.x == 1076 ? 7 : 13);
	}
	auto pair = [&]() {
		ms += 150;
		return reader.read(team, frame, {}, ms);
	};
	CHECK(pair()[0].slot == -1);
	CHECK(pair()[1].slot == -1);
	auto leads = pair();
	CHECK(leads[0].slot == 2);
	CHECK(leads[1].slot == 4);
	fill(1076, 48, 120, 104, 0, 0, 0);
	CHECK(pair()[0].slot == -1);
	draw(1076, 48, 7);
	CHECK(pair()[0].slot == -1);
	fill(1076, 48, 120, 104, 0, 0, 0);
	draw(1076, 48, 19);
	CHECK(pair()[0].slot == -1);
	CHECK(pair()[0].slot == -1);
	auto mega = pair();
	CHECK(mega[0].slot == 2);
	CHECK(mega[0].megaIcon != nullptr);
	CHECK(mega[1].slot == -1);
}

TEST("OPP-04", "Mega portrait blends into the original card without modifying other slots")
{
	const auto &p = championsSingleProfile();
	const int w = p.oppCellW, step = w + p.gap, h = p.cellH;
	Image strip{6 * step - p.gap, h, {}}, icon{w, h, {}};
	strip.rgba.resize(strip.w * h * 4);
	icon.rgba.resize(w * h * 4);
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < strip.w; ++x) {
			auto dst = &strip.rgba[(y * strip.w + x) * 4];
			dst[0] = 120 + y / 4;
			dst[1] = 8;
			dst[2] = 50;
			dst[3] = 255;
		}
		for (int x = 0; x < w; ++x) {
			auto dst = &icon.rgba[(y * w + x) * 4];
			dst[0] = x < 24 ? 22 : 245;
			dst[1] = x < 24 ? 24 : 57;
			dst[2] = x < 24 ? 88 : 131;
			dst[3] = 255;
			if (x >= 45 && x < 75 && y > 27 && y < 76) {
				dst[0] = 52;
				dst[1] = 160;
				dst[2] = 210;
			}
		}
	}
	const auto before = strip.rgba;
	blendMegaIcon(strip, 2, icon);
	auto at = [&](int x, int y) {
		return (y * strip.w + 2 * step + x) * 4;
	};
	CHECK_EQ(strip.rgba[at(12, 40)], 130);
	CHECK_EQ(strip.rgba[at(97, 80)], 140);
	CHECK_EQ(strip.rgba[at(60, 55) + 1], 160);
	CHECK_EQ(strip.rgba[at(60, 55) + 2], 210);
	for (int y = 0; y < h; ++y) {
		auto left = y * strip.w * 4;
		CHECK(std::equal(before.begin() + left, before.begin() + at(0, y), strip.rgba.begin() + left));
		CHECK(std::equal(before.begin() + at(w, y), before.begin() + left + strip.w * 4,
				 strip.rgba.begin() + at(w, y)));
	}
}

TEST("OPP-05", "doubles preserve manual order and Mega corrections until the next game")
{
	OppMarks marks;
	for (int i : {4, 1, 2, 5})
		CHECK(marks.observe(1, i, -1, {}, 4));
	CHECK(!marks.observe(1, 0, -1, {}, 4));
	CHECK(marks.toggle(1, true, 1, 4) == OppMarks::Result::Unmarked);
	CHECK(!marks.observe(1, 1, -1, {}, 4));
	CHECK(marks.toggle(1, true, 3, 4) == OppMarks::Result::Marked);
	CHECK(marks.order(1) == std::vector<int>({4, 2, 5, 3}));
	auto strip = std::make_shared<Image>();
	CHECK(marks.observe(1, 5, -1, strip, 4));
	marks.toggleMega(1, 3, strip);
	CHECK(!marks.observe(1, 5, -1, strip, 4));
	Snapshot team;
	team.gameGen = 1;
	team.opp = std::make_shared<Image>();
	marks.applyDisplay(team);
	CHECK(team.oppMega == 3);
	marks.toggleMega(1, 3, strip);
	CHECK(!marks.observe(1, 5, -1, strip, 4));
	CHECK(marks.observe(2, 1, -1, {}, 4));
	CHECK(marks.observe(2, 1, -1, strip, 4));
}
