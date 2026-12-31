// v0.11 team-preview lists (UT-S01..UT-S04) on synthetic frames drawn in the measured layout
// (order digits from real ink masks, the title from the template).
#include "fixture.hpp"
#include "selection_glyphs.inc"
#include "selection_title.inc"
#include "selection.hpp"
#include "testing.hpp"

#include <algorithm>
#include <cmath>
#include <set>

using namespace pbk;
using namespace pbk::sel;

namespace {

struct Rgb {
	uint8_t r, g, b;
	bool operator<(const Rgb &o) const { return std::tie(r, g, b) < std::tie(o.r, o.g, o.b); }
};

// Opponent icons A..F and own icons 1..6 get colours that appear nowhere else in the frame.
const Rgb kOpp[6] = {{250, 200, 10}, {10, 200, 250}, {200, 250, 10}, {120, 40, 250}, {250, 120, 200}, {40, 250, 120}};
const Rgb kOwn[6] = {{11, 99, 33}, {99, 33, 11}, {33, 11, 99}, {66, 133, 22}, {133, 22, 66}, {22, 66, 133}};
const Rgb kName = {0, 255, 0};      // opponent name field
const Rgb kCursor = {255, 0, 255};  // cursor arrow
const Rgb kRed = {150, 10, 60}, kBlue = {110, 100, 240}, kWhite = {250, 250, 250}, kNavy = {20, 20, 60};

struct Canvas {
	int w = 1920, h = 1080;
	std::vector<uint8_t> px;
	Canvas() : px(static_cast<size_t>(1920) * 1080 * 4, 0) {}
	void set(int x, int y, Rgb c)
	{
		if (x < 0 || y < 0 || x >= w || y >= h)
			return;
		uint8_t *p = &px[(static_cast<size_t>(y) * w + x) * 4];
		p[0] = c.b;
		p[1] = c.g;
		p[2] = c.r;
		p[3] = 255;
	}
	void fill(const RefRect &r, Rgb c)
	{
		for (int y = r.y; y < r.y + r.h; ++y)
			for (int x = r.x; x < r.x + r.w; ++x)
				set(x, y, c);
	}
	// Coverage grid: cell (gx, gy) gets round(v/255 * cell) pixels of `on`, the rest `off`.
	void coverage(const RefRect &box, int gw, int gh, const double *v, Rgb on, Rgb off)
	{
		for (int gy = 0; gy < gh; ++gy)
			for (int gx = 0; gx < gw; ++gx) {
				int x0 = box.x + box.w * gx / gw, x1 = box.x + box.w * (gx + 1) / gw;
				int y0 = box.y + box.h * gy / gh, y1 = box.y + box.h * (gy + 1) / gh;
				// A centred block covering the cell's fraction: like a stroke, it does not touch the cell
				// edges, so a rescaled copy (pixel edges moved by a fraction) is sampled the same way.
				double side = std::sqrt(v[gy * gw + gx] / 255.0);
				double cx = (x0 + x1) / 2.0, cy = (y0 + y1) / 2.0, hw = (x1 - x0) * side / 2.0, hh = (y1 - y0) * side / 2.0;
				for (int y = y0; y < y1; ++y)
					for (int x = x0; x < x1; ++x)
						set(x, y, std::abs(x + 0.5 - cx) < hw && std::abs(y + 0.5 - cy) < hh ? on : off);
			}
	}
	FrameView view() const { return FrameView{w, h, w * 4, px.data()}; }
};

const Profile &P()
{
	return championsSingleProfile();
}

// Title of the battle format: 3 "シングルバトル", 4 "ダブルバトル" (the real titles' shapes), 0 another title.
void header(Canvas &c, int format = 3, int yOffset = 0, int xOffset = 0)
{
	RefRect h = P().header;
	h.x += xOffset;
	h.y += yOffset;
	if (format == 3 || format == 4) {
		for (int y = 0; y < h.h; ++y)
			for (int x = 0; x < h.w; ++x)
				c.set(h.x + x, h.y + y, (format == 3 ? kTitle : kTitleDouble)[y][x] == '#' ? kWhite : kNavy);
	} else { // another format's title: a different text shape
		std::vector<double> v(144);
		for (int i = 0; i < 144; ++i)
			v[static_cast<size_t>(i)] = 255.0 - headerTemplate()[i];
		c.coverage(h, 24, 6, v.data(), kWhite, kNavy);
	}
}

// The same screen as 1280x720 input: each output pixel is the mean of a 1.5 x 1.5 pixel area (3x3 samples).
std::vector<uint8_t> to720(const Canvas &c)
{
	const int W = 1280, H = 720;
	std::vector<uint8_t> out(static_cast<size_t>(W) * H * 4);
	for (int y = 0; y < H; ++y)
		for (int x = 0; x < W; ++x)
			for (int ch = 0; ch < 4; ++ch) {
				int sum = 0;
				for (int sy = 0; sy < 3; ++sy)
					for (int sx = 0; sx < 3; ++sx)
						sum += c.px[(static_cast<size_t>((y * 3 + sy) / 2) * 1920 + (x * 3 + sx) / 2) * 4 + ch];
				out[(static_cast<size_t>(y) * W + x) * 4 + ch] = static_cast<uint8_t>(sum / 9);
			}
	return out;
}

// Choosing screen. `marked` rows show a provisional-order badge; `cursor` is the cursor row.
Canvas preview(std::set<int> marked = {}, int cursor = 0, int missingOppCard = -1, int format = 3)
{
	Canvas c;
	const Layout &L = P().preview;
	header(c, format);
	c.fill(P().oppName, kName);
	for (int i = 0; i < 6; ++i) {
		if (i != missingOppCard) {
			c.fill({L.oppStrip[i].x - 4, L.oppIcon[i].y - 4, 300, 112}, kRed);
			c.fill({L.oppIcon[i].x + 20, L.oppIcon[i].y + 10, 110, 84}, kOpp[i]);
		}
		c.fill({85, L.ownIcon[i].y - 4, 520, 112}, kBlue);
		c.fill({L.ownIcon[i].x, L.ownIcon[i].y + 10, 90, 84}, kOwn[i]);
		if (marked.count(i))
			c.fill(L.ownMark[i], kWhite);
	}
	c.fill({40, P().preview.ownIcon[cursor].y + 30, 40, 40}, kCursor);
	return c;
}

// "対戦準備中": `order[i]` is the digit shown on own row i (0: not chosen). A digit < 0 draws a smudge.
Canvas ready(const std::array<int, 6> &order, int format = 3)
{
	Canvas c;
	const Layout &L = P().ready;
	header(c, format);
	for (int i = 0; i < 6; ++i) {
		c.fill({L.oppStrip[i].x - 4, L.oppIcon[i].y - 4, 290, 112}, kRed);
		c.fill({L.oppIcon[i].x + 20, L.oppIcon[i].y + 10, 110, 84}, kOpp[i]);
		Rgb bg = order[static_cast<size_t>(i)] != 0 ? kWhite : kBlue;
		c.fill({297, L.ownIcon[i].y - 4, 298, 112}, bg);
		c.fill({L.ownIcon[i].x + 10, L.ownIcon[i].y + 10, 100, 84}, kOwn[i]);
		int d = order[static_cast<size_t>(i)];
		const RefRect &m = L.ownMark[i];
		if (d >= 1 && d <= 4) {
			for (int y = 0; y < 72 && y < m.h; ++y)
				for (int x = 0; x < 46 && x < m.w; ++x)
					c.set(m.x + x, m.y + y, kGlyph[d - 1][y][x] == '#' ? kNavy : kWhite);
		} else if (d < 0)
			c.fill({m.x + 4, m.y + 30, 40, 8}, kNavy); // too short to be a digit
	}
	return c;
}

Canvas other()
{
	Canvas c;
	c.fill({0, 0, 1920, 1080}, {30, 60, 90});
	return c;
}

void previewCounter(Canvas &c, int limit, int dx = 0, int dy = 0, Rgb ink = kWhite)
{
	const char *digits[3][10] = {
		{".#####..", "##...##.", "......#.", "......#.", "...###..",
		 ".....##.", "......##", "......##", "##....#.", ".#####.."},
		{"....###.", "...####.", "...#.##.", "..##.##.", ".##..##.",
		 ".##..##.", "##...##.", "########", ".....##.", ".....##."},
		{"..####..", ".##..##.", "##......", "##......", "######..",
		 "##...##.", "##....##", "##....##", ".#...##.", "..####.."}
	};
	const int digit = limit == 6 ? 2 : limit - 3;
	for (int y = 0; y < 20; ++y) {
		for (int x = 0; x < 16; ++x) {
			if (digits[0][y / 2][x / 2] == '#')
				c.set(207 + x + dx, 938 + y + dy, ink);
			if (digits[digit][y / 2][x / 2] == '#')
				c.set(240 + x + dx, 938 + y + dy, ink);
		}
		for (int x = 0; x < 3; ++x)
			c.set(226 + x + (19 - y) / 2 + dx, 938 + y + dy, ink);
	}
}

std::set<Rgb> colours(const Image &img)
{
	std::set<Rgb> s;
	for (size_t i = 0; i + 3 < img.rgba.size(); i += 4)
		if (img.rgba[i + 3])
			s.insert({img.rgba[i], img.rgba[i + 1], img.rgba[i + 2]});
	return s;
}

bool has(const Image &img, Rgb c)
{
	return colours(img).count(c) > 0;
}

// Colour of the centre of cell i in a strip.
Rgb cellColour(const Image &img, int i, int cellW)
{
	int x = i * (cellW + P().gap) + cellW / 2, y = img.h / 2;
	const uint8_t *p = &img.rgba[(static_cast<size_t>(y) * img.w + x) * 4];
	return {p[0], p[1], p[2]};
}

struct Run {
	Tracker t;
	int64_t now = 0;
	int publishedOpp = 0, publishedOwn = 0;
	uint64_t lastVersion = 0;
	bool prevOpp = false, prevOwn = false;
	bool feed(const Canvas &c, int frames = 1, int64_t stepMs = 150, const Area &a = {})
	{
		bool ok = true;
		for (int i = 0; i < frames; ++i) {
			ok = t.onFrame(t.controlGeneration(), now, c.view(), a, P()) && ok;
			now += stepMs;
			Snapshot s = t.snapshot();
			if (s.opp && !prevOpp)
				++publishedOpp;
			if (s.own && !prevOwn)
				++publishedOwn;
			prevOpp = static_cast<bool>(s.opp);
			prevOwn = static_cast<bool>(s.own);
		}
		return ok;
	}
	Snapshot s() const { return t.snapshot(); }
};

} // namespace

TEST("UT-S01", "opponent six: only a stable supported preview, all six at once, icons only")
{
	// Another screen and a preview with one card hidden never publish.
	Run r;
	r.feed(other(), 10);
	CHECK(!r.s().opp);
	CHECK(classify(preview({}, 0, 3).view(), {}, P()).screen == Screen::PreviewPartial);
	r.feed(preview({}, 0, 3), 10);
	CHECK(!r.s().opp);

	// A stable preview publishes once, all six from the same frame, in screen order.
	Run ok;
	ok.feed(preview(), 2);
	CHECK(!ok.s().opp); // two frames are not yet stable
	ok.feed(preview(), 8);
	Snapshot s = ok.s();
	CHECK(s.opp != nullptr);
	CHECK_EQ(ok.publishedOpp, 1);
	CHECK(!s.oppName); // The live tracker does not crop the name field.
	TrackerConfig offlineConfig;
	offlineConfig.includeNameCrop = true;
	Tracker offline(offlineConfig);
	const auto canvas = preview();
	for (int fr = 0; fr < offlineConfig.stableFrames; ++fr)
		offline.onFrame(offline.controlGeneration(), fr * 150, canvas.view(), {}, P());
	CHECK(offline.snapshot().oppName != nullptr);
	offline.setNameCrop(false);
	CHECK(!offline.snapshot().oppName && offline.snapshot().opp);
	offline.setNameCrop(true);
	offline.onFrame(offline.controlGeneration(), 900, canvas.view(), {}, P());
	CHECK(offline.snapshot().oppName && has(*offline.snapshot().oppName, kName));
	offline.nextMatch();
	CHECK(!offline.snapshot().oppName);
	if (s.opp) {
		CHECK_EQ(s.opp->w, 6 * P().oppCellW + 5 * P().gap);
		for (int i = 0; i < 6; ++i) {
			Rgb c = cellColour(*s.opp, i, P().oppCellW);
			CHECK(c.r == kOpp[i].r && c.g == kOpp[i].g && c.b == kOpp[i].b);
		}
		// No pixel of the name field, cursor, title or order badges in the published strip.
		CHECK(!has(*s.opp, kName));
		CHECK(!has(*s.opp, kCursor));
		CHECK(!has(*s.opp, kWhite));
		CHECK(!has(*s.opp, kNavy));
		// Gaps are transparent.
		CHECK_EQ(int(s.opp->rgba[(static_cast<size_t>(P().oppCellW) + 1) * 4 + 3]), 0);
	}
	// 個人配信: the own six come from the same preview frame (cards only: no badge, cursor or name pixels).
	CHECK(s.own != nullptr);
	CHECK_EQ(s.ownIcons, 6);
	CHECK(s.own_state != OwnState::Confirmed);
	if (s.own) {
		CHECK_EQ(s.own->w, 6 * P().ownCellW + 5 * P().gap);
		for (int i = 0; i < 6; ++i) {
			Rgb c = cellColour(*s.own, i, P().ownCellW);
			CHECK(c.r == kOwn[i].r && c.g == kOwn[i].g && c.b == kOwn[i].b);
		}
		CHECK(!has(*s.own, kCursor));
		CHECK(!has(*s.own, kName));
		CHECK(!has(*s.own, kWhite));
	}

	// Letterboxed input: found only once the game area is set.
	Canvas big = preview();
	Canvas boxed;
	for (int y = 0; y < 1080; ++y)
		for (int x = 0; x < 1920; ++x) {
			int sx = (x - 192) * 1920 / 1536, sy = (y - 108) * 1080 / 864;
			if (sx >= 0 && sy >= 0 && sx < 1920 && sy < 1080)
				std::copy_n(&big.px[(static_cast<size_t>(sy) * 1920 + sx) * 4], 4,
					    &boxed.px[(static_cast<size_t>(y) * 1920 + x) * 4]);
		}
	CHECK(classify(boxed.view(), {}, P()).screen == Screen::Other);
	CHECK(classify(boxed.view(), {0.1, 0.1, 0.8, 0.8}, P()).screen == Screen::Preview);

	// 1280x720 input (area-averaged from the 1080p screen): the same screen.
	{
		std::vector<uint8_t> small = to720(big);
		CHECK(classify(FrameView{1280, 720, 1280 * 4, small.data()}, {}, P()).screen == Screen::Preview);
	}

	// Another battle format (title differs): nothing at all, with the reason.
	Run otherFormat;
	otherFormat.feed(preview({}, 0, -1, 0), 10);
	CHECK(!otherFormat.s().opp);
	CHECK(otherFormat.s().reason.find("シングル・ダブルのみ") != std::string::npos);

	// One frame with an unreadable title (the preview fading in) does not make the game unsupported.
	Run fade;
	fade.feed(preview({}, 0, -1, 0), 1);
	fade.feed(preview(), 5);
	CHECK(fade.s().opp != nullptr);
	CHECK(fade.s().reason.empty());

	// A profile whose icon box would include the name field is never published.
	Profile bad = P();
	bad.preview.oppIcon[0] = {1548, 98, 150, 104};
	CHECK(!sideSafe(bad, true));
	CHECK(sideSafe(P(), true));
	CHECK(sideSafe(P(), false));
	Tracker tb;
	for (int i = 0; i < 10; ++i)
		tb.onFrame(tb.controlGeneration(), i * 150, preview().view(), {}, bad);
	CHECK(!tb.snapshot().opp);

	// Changing the view or input discards what was taken.
	ok.t.inputReset("観戦用の映像では「大会（両者の6匹）」の読み取りだけ使えます");
	CHECK(!ok.s().opp);
}

TEST("UT-S01b", "localized preview uses the visible pick limit and ready requires all distinct order marks")
{
	auto single = preview({}, 0, -1, 0);
	previewCounter(single, 3);
	auto a = classify(single.view(), {}, P());
	CHECK(a.screen == Screen::Preview && a.picks == 3);
	auto doubles = preview({}, 0, -1, 0);
	previewCounter(doubles, 4);
	auto b = classify(doubles.view(), {}, P());
	CHECK(b.screen == Screen::Preview && b.picks == 4);
	auto small = to720(doubles);
	auto c = classify(FrameView{1280, 720, 1280 * 4, small.data()}, {}, P());
	CHECK(c.screen == Screen::Preview && c.picks == 4);
	auto unsupported = preview({}, 0, -1, 0);
	previewCounter(unsupported, 6);
	CHECK(classify(unsupported.view(), {}, P()).screen == Screen::Unsupported);
	auto confirmed = classify(ready({2, 3, 0, 4, 1, 0}, 0).view(), {}, P());
	CHECK(confirmed.screen == Screen::Ready && confirmed.picks == 4 && confirmed.orderValid);
	CHECK(classify(ready({2, 2, 0, 4, 1, 0}, 0).view(), {}, P()).screen == Screen::PreviewPartial);
}

TEST("UT-S01-localized-layout", "localized team preview reads dim counts and the compact card layout")
{
	Canvas dim = preview({}, 0, -1, 0);
	previewCounter(dim, 4, 0, 0, {62, 62, 72});
	const auto dimObs = classify(dim.view(), {}, P());
	CHECK(dimObs.screen == Screen::Preview && dimObs.picks == 4 && !dimObs.compactPreview);

	const Layout &layout = P().compactPreview;
	const Rgb stadium{43, 87, 153}, tint{89, 53, 122};
	Canvas compact;
	compact.fill({0, 0, 1920, 1080}, stadium);
	compact.fill(P().compactOppName, kName);
	for (int i = 0; i < 6; ++i) {
		compact.fill(layout.oppStrip[i], tint);
		compact.fill(layout.oppIcon[i], kOpp[i]);
		compact.fill(layout.ownStrip[i], kBlue);
		compact.fill(layout.ownIcon[i], kOwn[i]);
	}
	compact.fill(layout.previewCounter, kNavy);
	previewCounter(compact, 3, -43);
	const auto obs = classify(compact.view(), {}, P());
	CHECK(obs.screen == Screen::Preview && obs.picks == 3 && obs.compactPreview);
	CHECK(&cardLayout(P(), obs) == &layout);

	Run run;
	run.feed(compact, 3);
	const auto visible = run.s();
	CHECK(visible.opp && visible.own && !visible.ownWithItems && !visible.oppName);
	Tracker named;
	named.setNameCrop(true);
	for (int fr = 0; fr < 3; ++fr)
		named.onFrame(named.controlGeneration(), fr * 150, compact.view(), {}, P());
	CHECK(named.snapshot().oppName && has(*named.snapshot().oppName, kName));
	if (visible.opp && visible.own)
		for (int i = 0; i < 6; ++i) {
			CHECK(has(*visible.opp, kOpp[i]));
			CHECK(has(*visible.own, kOwn[i]));
		}
	CHECK(!visible.opp || !has(*visible.opp, kName));

	Canvas withoutCount = compact;
	withoutCount.fill(layout.previewCounter, kNavy);
	CHECK(classify(withoutCount.view(), {}, P()).screen != Screen::Preview);
	compact.fill(layout.oppStrip[1], stadium);
	CHECK(classify(compact.view(), {}, P()).screen != Screen::Preview);
	Profile unsafe = P();
	unsafe.compactPreview.oppIcon[0] = P().compactOppName;
	CHECK(!sideSafe(unsafe, true));
}

TEST("UT-S02", "own list: the six in team order until a readable confirmation reorders them: the chosen three in order, then the others")
{
	Run r;
	r.feed(preview(), 5);
	std::shared_ptr<const Image> six = r.s().own;
	CHECK(six != nullptr);
	// Provisional 2 -> 5 -> 1, cancelled, then 4 -> 2 -> 6: the six stay as taken, no provisional pick is shown.
	r.feed(preview({1}, 1), 3);
	r.feed(preview({1, 4}, 4), 3);
	r.feed(preview({1, 4, 0}, 0), 3);
	CHECK(r.s().own_state == OwnState::Choosing);
	r.feed(preview({}, 0), 3);
	r.feed(preview({3, 1, 5}, 5), 3);
	CHECK(r.s().own == six);
	CHECK_EQ(r.s().ownIcons, 6);
	CHECK_EQ(r.publishedOwn, 1);
	// Confirmation screen with 4 -> 2 -> 6 (rows 3, 1, 5).
	Observation o = classify(ready({0, 2, 0, 1, 0, 3}).view(), {}, P());
	CHECK(o.screen == Screen::Ready);
	CHECK(o.orderValid);
	{ // the same screen as 1280x720 input: the same order
		std::vector<uint8_t> small = to720(ready({0, 2, 0, 1, 0, 3}));
		Observation o7 = classify(FrameView{1280, 720, 1280 * 4, small.data()}, {}, P());
		CHECK(o7.screen == Screen::Ready);
		CHECK(o7.orderValid);
		CHECK(o7.order[1] == 2 && o7.order[3] == 1 && o7.order[5] == 3);
	}
	r.feed(ready({0, 2, 0, 1, 0, 3}), 1);
	CHECK(r.s().own == six); // one frame is not enough
	r.feed(ready({0, 2, 0, 1, 0, 3}), 3);
	Snapshot s = r.s();
	CHECK(s.own != nullptr && s.own != six);
	CHECK_EQ(s.ownIcons, 6); // the six stay: the chosen three first, then the others in team order
	CHECK_EQ(s.ownChosen, 3);
	CHECK(s.own_state == OwnState::Confirmed);
	if (s.own) {
		CHECK_EQ(s.own->w, 6 * P().ownCellW + 5 * P().gap);
		const int want[6] = {3, 1, 5, 0, 2, 4};
		for (int k = 0; k < 6; ++k) {
			Rgb c = cellColour(*s.own, k, P().ownCellW);
			CHECK(c.r == kOwn[want[k]].r && c.g == kOwn[want[k]].g && c.b == kOwn[want[k]].b);
		}
		CHECK(!has(*s.own, kNavy)); // no digit pixels
	}
	// Kept through the battle.
	r.feed(other(), 100);
	CHECK(r.s().own != nullptr && r.s().ownChosen == 3);

	// Evidence missing or ambiguous: the six stay, state 選出未確認.
	struct Bad {
		const char *what;
		std::array<int, 6> order;
		int frames;
	};
	for (const Bad &b : {Bad{"duplicate", {1, 1, 0, 3, 0, 0}, 6}, Bad{"missing", {1, 0, 0, 3, 0, 0}, 6},
			     Bad{"unreadable", {1, -1, 0, 3, 0, 0}, 6}, Bad{"one frame", {0, 2, 0, 1, 0, 3}, 1}}) {
		Run x;
		x.feed(preview(), 5);
		x.feed(ready(b.order), b.frames);
		x.feed(other(), 40); // battle starts
		CHECK(x.s().own != nullptr && x.s().ownIcons == 6);
		CHECK(x.s().own_state == OwnState::Unconfirmed);
		if (x.s().ownIcons != 6)
			std::printf("    (%s)\n", b.what);
	}
	// Time ran out on the choosing screen and the confirmation was never seen; a dark screen alone.
	Run timeout;
	timeout.feed(preview({1, 2, 3}, 3), 5);
	timeout.feed(other(), 40);
	CHECK(timeout.s().own != nullptr && timeout.s().ownIcons == 6);
	if (timeout.s().own)
		CHECK(!has(*timeout.s().own, kWhite)); // taken with badges on screen: the badges are not in the crop
	CHECK(timeout.s().own_state == OwnState::Unconfirmed);
	Run dark;
	dark.feed(other(), 50);
	CHECK(!dark.s().own);
	CHECK(!dark.s().opp);
}

TEST("UT-S02-items", "held items follow their Pokémon from the preview to confirmation and clear with the list")
{
	const Rgb berry{210, 40, 10}, stone{90, 200, 45}, pill{86, 74, 202};
	Canvas choosing = preview();
	auto itemRow = [&](int row, const Rgb &item, int height) {
		const int y = P().preview.ownIcon[row].y;
		choosing.fill({139, y + 52, 53, 44}, pill);
		choosing.fill({154, y + 74 - height / 2, 22, height}, item);
	};
	itemRow(0, berry, 22);
	itemRow(3, stone, 24);
	itemRow(5, kWhite, 3); // the empty slot's dash

	auto checkBadges = [&](const Snapshot &s, int berrySlot, int stoneSlot) {
		CHECK(s.own && s.ownWithItems);
		if (!s.own || !s.ownWithItems)
			return;
		const Image &raw = *s.own, &shown = *s.ownWithItems;
		CHECK_EQ(raw.w, shown.w);
		CHECK_EQ(raw.h, shown.h);
		int lowerRightColors = 0;
		bool outsideBadgesUnchanged = true;
		for (int y = 0; y < shown.h; ++y)
			for (int x = 0; x < shown.w; ++x) {
				const int slot = x / (P().ownCellW + P().gap), localX = x % (P().ownCellW + P().gap);
				const size_t byte = (static_cast<size_t>(y) * shown.w + x) * 4;
				const bool changed = !std::equal(raw.rgba.begin() + byte, raw.rgba.begin() + byte + 4,
								 shown.rgba.begin() + byte);
				if (!changed)
					continue;
				if ((slot != berrySlot && slot != stoneSlot) || localX < 65 || localX >= 114 || y < 50 ||
				    y >= 98)
					outsideBadgesUnchanged = false;
				const Rgb expected = slot == berrySlot ? berry : stone;
				lowerRightColors += shown.rgba[byte] == expected.r && shown.rgba[byte + 1] == expected.g &&
						    shown.rgba[byte + 2] == expected.b;
			}
		CHECK(outsideBadgesUnchanged);
		CHECK(lowerRightColors > 500);
		CHECK(!has(shown, pill));
		CHECK(!has(shown, kWhite) || has(raw, kWhite));
	};

	Run personal;
	personal.feed(choosing, 3);
	checkBadges(personal.s(), 0, 3);
	const Canvas confirmed = ready({0, 2, 0, 1, 0, 3});
	personal.feed(confirmed, 3);
	CHECK_EQ(personal.s().ownChosen, 3);
	checkBadges(personal.s(), 3, 0);
	const auto tournament = composePlayers(personal.s(), personal.s(), P());
	CHECK(tournament.own == personal.s().own && tournament.opp == personal.s().own);
	CHECK(!tournament.ownWithItems);
	personal.t.nextMatch();
	personal.feed(confirmed, 3);
	CHECK(personal.s().own && !personal.s().ownWithItems);

	Run shared;
	shared.t.setBothSix(true);
	shared.feed(choosing, 3);
	CHECK(shared.s().own && !shared.s().ownWithItems);
}

TEST("UT-S03", "clear, late results, same screen continuing, next game with the same six")
{
	Run r;
	r.feed(preview(), 5);
	CHECK(r.s().opp != nullptr);
	uint64_t before = r.t.controlGeneration();
	r.t.clearManual();
	CHECK(!r.s().opp);
	// A frame captured before the clear arrives late: dropped.
	CHECK(!r.t.onFrame(before, r.now, preview().view(), {}, P()));
	// The same preview keeps being recognised: nothing comes back.
	r.feed(preview(), 50);
	r.feed(ready({1, 2, 3, 0, 0, 0}), 10);
	CHECK(!r.s().opp);
	CHECK(!r.s().own);
	CHECK(r.s().suppressed);
	// A short gap (menu, input glitch) is not a new game.
	r.feed(other(), 20); // 3 s
	r.feed(preview(), 10);
	CHECK(!r.s().opp);
	// The battle, then the next game's preview: taken again, even with the same six.
	r.feed(other(), 200); // 30 s
	r.feed(preview(), 5);
	CHECK(r.s().opp != nullptr);
	CHECK(!r.s().suppressed);
	CHECK_EQ(r.publishedOpp, 2);

	// Game 1 confirmed; game 2 shows the same icons: the own list of game 1 is not carried over.
	Run g;
	g.feed(preview(), 5);
	g.feed(ready({1, 2, 3, 0, 0, 0}), 4);
	CHECK(g.s().own != nullptr);
	uint64_t game1 = g.s().gameGen;
	// A lone partial match mid-battle (seen in real recordings) is not a new game.
	g.feed(other(), 200);
	g.feed(preview({}, 0, 2), 1);
	g.feed(other(), 10);
	CHECK(g.s().gameGen == game1);
	CHECK(g.s().own != nullptr);
	CHECK(g.s().ownChosen == 3);
	g.feed(other(), 200);
	g.feed(preview(), 5);
	CHECK(g.s().gameGen == game1 + 1);
	CHECK(g.s().own != nullptr && g.s().ownIcons == 6 && g.s().ownChosen == 0); // game 2's six, not game 1's
	CHECK(g.s().opp != nullptr);

	// Next card: cleared at once, and the next preview is taken without waiting for a gap.
	g.t.nextMatch();
	CHECK(!g.s().opp);
	g.feed(preview(), 5);
	CHECK(g.s().opp != nullptr);

	// Input lost after a manual clear: the clear holds when the same preview comes back.
	Run in;
	in.feed(preview(), 5);
	in.t.clearManual();
	in.t.inputReset("入力が途切れました");
	in.now += 60000; // a long outage is not evidence of a new game
	in.feed(preview(), 10);
	CHECK(!in.s().opp);
	// Input lost without a clear: nothing is restored; the list is taken again from new frames.
	Run in2;
	in2.feed(preview(), 5);
	auto firstGame = in2.s().gameGen;
	in2.t.inputReset("入力が途切れました");
	CHECK(!in2.s().opp);
	in2.feed(preview(), 1);
	CHECK(!in2.s().opp);
	in2.feed(preview(), 3);
	CHECK(in2.s().opp != nullptr);
	CHECK(in2.s().gameGen != firstGame);

	// Render-time check: a snapshot from before a control change is never "current".
	Snapshot cur;
	CHECK(in2.t.current(cur));
	in2.t.clearManual();
	CHECK(in2.t.current(cur));
	CHECK(!cur.opp);
}

TEST("FB-08u", "大会の読み取り: both sides' six from the preview at once, no order, cursor not taken")
{
	Run r;
	r.t.setBothSix(true);
	CHECK(r.t.bothSix());
	r.feed(other(), 3);
	r.feed(preview({0, 2}, 1), 10); // provisional marks and the cursor do not matter
	Snapshot s = r.s();
	CHECK(s.opp != nullptr && s.own != nullptr);
	CHECK(s.own_state == OwnState::Confirmed);
	CHECK_EQ(r.publishedOpp, 1);
	CHECK_EQ(r.publishedOwn, 1);
	if (s.own) {
		CHECK_EQ(s.own->w, 6 * P().ownCellW + 5 * P().gap);
		for (int i = 0; i < 6; ++i) {
			Rgb c = cellColour(*s.own, i, P().ownCellW);
			CHECK(c.r == kOwn[i].r && c.g == kOwn[i].g && c.b == kOwn[i].b);
		}
		CHECK(!has(*s.own, kCursor));
		CHECK(!has(*s.own, kName));
	}
	// The ready screen changes nothing (no order is read in this mode).
	r.feed(ready({1, 0, 2, 0, 3, 0}), 5);
	CHECK(r.s().own == s.own);
	// Switching back discards both lists; the next preview gives the six, to be replaced by the chosen three.
	r.t.setBothSix(false);
	CHECK(!r.s().opp && !r.s().own);
	r.feed(preview(), 10);
	CHECK(r.s().opp != nullptr && r.s().own != nullptr && r.s().ownIcons == 6);
	CHECK(r.s().own_state != OwnState::Confirmed);
	r.feed(ready({1, 0, 2, 0, 3, 0}), 4);
	CHECK_EQ(r.s().ownChosen, 3);
}

TEST("FB-17u", "大会（左右の選手）: each player's list from their own screen, the picks first in both only once both are known")
{
	Run left, right;
	// Only the left screen so far: the right list is the six seen on the left screen.
	left.feed(other(), 3);
	left.feed(preview(), 10);
	Snapshot c = composePlayers(left.s(), Snapshot{}, P());
	CHECK(c.own == left.s().own6 && c.ownIcons == 6);
	CHECK(c.opp == left.s().opp && c.oppIcons == 6 && c.oppCellW == P().oppCellW);
	// Both screens: each list is that player's own six, drawn at the own cell width.
	right.feed(other(), 3);
	right.feed(preview(), 10);
	c = composePlayers(left.s(), right.s(), P());
	CHECK(c.own == left.s().own6 && c.opp == right.s().own6);
	CHECK(c.ownIcons == 6 && c.oppIcons == 6 && c.oppCellW == P().ownCellW && c.ownCellW == P().ownCellW);
	const uint64_t v6 = c.version;
	// The left player's choice is known first: both stay six (neither side's choice is shown first).
	left.feed(ready({1, 0, 2, 0, 3, 0}), 4);
	CHECK_EQ(left.s().ownChosen, 3);
	c = composePlayers(left.s(), right.s(), P());
	CHECK(c.own == left.s().own6 && c.ownIcons == 6 && c.opp == right.s().own6 && c.oppIcons == 6);
	CHECK(c.own_state == OwnState::Waiting);
	CHECK(c.version != v6);
	// Both known: three each, in each player's order.
	right.feed(ready({0, 1, 0, 2, 0, 3}), 4);
	c = composePlayers(left.s(), right.s(), P());
	CHECK(c.own == left.s().own && c.ownIcons == 6 && c.ownChosen == 3);
	CHECK(c.opp == right.s().own && c.oppIcons == 6 && c.oppChosen == 3);
	CHECK(c.own_state == OwnState::Confirmed);
	if (c.own && c.opp) {
		CHECK_EQ(c.opp->w, 6 * P().ownCellW + 5 * P().gap);
		const int rightOrder[6] = {1, 3, 5, 0, 2, 4};
		for (int i = 0; i < 6; ++i) {
			Rgb got = cellColour(*c.opp, i, P().ownCellW), want = kOwn[rightOrder[i]];
			CHECK(got.r == want.r && got.g == want.g && got.b == want.b);
		}
	}
	// A clear on either screen hides both lists.
	right.t.clearManual();
	CHECK(composePlayers(left.s(), right.s(), P()).suppressed);
	// One confirmation unreadable: both stay six.
	Run l2, r2;
	for (Run *r : {&l2, &r2}) {
		r->feed(other(), 3);
		r->feed(preview(), 10);
	}
	l2.feed(ready({1, 0, 2, 0, 3, 0}), 4);
	r2.feed(other(), 30); // left the preview without a readable confirmation
	c = composePlayers(l2.s(), r2.s(), P());
	CHECK(c.ownIcons == 6 && c.oppIcons == 6 && c.own_state == OwnState::Unconfirmed);
}

TEST("FB-13u", "screen profile: the Champions ID and the ID saved before the rename (sv-ja-single-player) give the same profile")
{
	const Profile *now = profileById("champions-ja-single-player");
	const Profile *old = profileById("sv-ja-single-player");
	CHECK(now != nullptr);
	CHECK(now == old); // settings saved before the rename keep working
	CHECK(now == &championsSingleProfile());
	CHECK(profileById("") == nullptr);
	CHECK(profileById("champions-en-single-player") == nullptr);
}

TEST("UT-S05", "team preview with a lowered format title still publishes both lists")
{
	for (const int picks : {3, 4}) {
		Canvas details = preview();
		details.fill(P().header, kNavy);
		header(details, picks, 12, 26);
		const Observation o = classify(details.view(), {}, P());
		CHECK_EQ(o.cardDx, 0);
		CHECK_EQ(o.cardDy, 0);
		Run r;
		r.feed(details, 4);
		const Snapshot s = r.s();
		CHECK_EQ(s.picks, picks);
		CHECK(s.opp && s.own);
	}
	Canvas unsupported = preview();
	unsupported.fill(P().header, kNavy);
	header(unsupported, 0, 12);
	CHECK(classify(unsupported.view(), {}, P()).screen == Screen::Unsupported);
}

TEST("UT-S06", "shifted cards produce the same preview crops and confirmed picks as the reference")
{
	const Canvas normal = preview();
	const Canvas confirmed = ready({1, 0, 2, 0, 0, 3});
	auto translate = [](const Canvas &input, int dx, int dy) {
		Canvas shifted;
		for (int y = 0; y < input.h - dy; ++y) {
			const auto *from = input.px.data() + static_cast<size_t>(y) * input.w * 4;
			auto *to = shifted.px.data() + (static_cast<size_t>(y + dy) * shifted.w + dx) * 4;
			std::copy_n(from, (input.w - dx) * 4, to);
		}
		return shifted;
	};
	Run reference;
	reference.feed(normal, 4);
	const Snapshot a = reference.s();
	reference.feed(confirmed, 4);
	const Snapshot expected = reference.s();
	CHECK_EQ(expected.ownChosen, 3);
	for (const int dx : {10, 24}) {
		constexpr int dy = 12;
		Canvas shifted = translate(normal, dx, dy);
		const Observation o = classify(shifted.view(), {}, P());
		CHECK(o.screen == Screen::Preview);
		CHECK_EQ(o.cardDx, dx);
		CHECK_EQ(o.cardDy, dy);
		Run moved;
		moved.feed(shifted, 4);
		const Snapshot b = moved.s();
		CHECK_EQ(b.battleDx, dx);
		CHECK_EQ(b.battleDy, dy);
		const Area base{0.1, 0.2, 0.75, 0.6};
		const auto corrected = b.battleArea(base);
		CHECK(std::abs(corrected.x - (0.1 + dx * 0.75 / 1920)) < 1e-8);
		CHECK(std::abs(corrected.y - (0.2 + dy * 0.6 / 1080)) < 1e-8);
		CHECK(a.opp && b.opp && a.opp->rgba == b.opp->rgba);
		CHECK(a.own && b.own && a.own->rgba == b.own->rgba);
		Run fromReady;
		fromReady.feed(translate(confirmed, dx, dy), 4);
		CHECK_EQ(fromReady.s().battleDx, dx);
		CHECK_EQ(fromReady.s().battleDy, dy);
		moved.feed(translate(confirmed, dx, dy), 4);
		const Snapshot picks = moved.s();
		CHECK_EQ(picks.battleDx, dx);
		CHECK_EQ(picks.battleDy, dy);
		moved.feed(other(), 3);
		CHECK_EQ(moved.s().battleDx, dx);
		CHECK_EQ(moved.s().battleDy, dy);
		moved.t.nextMatch();
		CHECK_EQ(moved.s().battleDx, 0);
		CHECK_EQ(moved.s().battleDy, 0);
		CHECK_EQ(picks.ownChosen, expected.ownChosen);
		CHECK(expected.own && picks.own && expected.own->rgba == picks.own->rgba);
	}

	// In the recorded Ready layout the columns move down while the format title stays at the original height.
	constexpr int readyDy = 16;
	Canvas lowered = translate(confirmed, 0, readyDy);
	RefRect titleStrip = P().header;
	titleStrip.h += readyDy;
	lowered.fill(titleStrip, kNavy);
	header(lowered);
	const Observation o = classify(lowered.view(), {}, P());
	CHECK(o.screen == Screen::Ready && o.orderValid);
	CHECK_EQ(o.cardDx, 0);
	CHECK_EQ(o.cardDy, readyDy);
	Run late;
	late.feed(lowered, 4);
	CHECK_EQ(late.s().battleDy, 0);
	Run readyOnly;
	readyOnly.feed(normal, 4);
	readyOnly.feed(lowered, 4);
	const Snapshot picks = readyOnly.s();
	CHECK_EQ(picks.battleDy, 0); // Ready-only vertical movement never shifts the battle HUD
	CHECK_EQ(picks.ownChosen, expected.ownChosen);
	CHECK(expected.own && picks.own && expected.own->rgba == picks.own->rgba);
}

TEST("FB-20u", "double battle: told apart by the title, the chosen four first in order then the other two, single battles unchanged")
{
	// Titles: each format matches its own template only.
	CHECK_EQ(battlePicks(preview().view(), {}, P()), 3);
	CHECK_EQ(battlePicks(preview({}, 0, -1, 4).view(), {}, P()), 4);
	CHECK_EQ(battlePicks(preview({}, 0, -1, 0).view(), {}, P()), 0);
	CHECK(headerDistance(preview({}, 0, -1, 4).view(), {}, P(), nullptr, 3) > 20.0);
	// A single battle's title is nearer its own template (both end in "バトル", so the other is not far).
	CHECK(headerDistance(preview().view(), {}, P(), nullptr, 4) > headerDistance(preview().view(), {}, P(), nullptr, 3) + 4.0);
	CHECK(digitTemplate(4) != nullptr && digitTemplate(5) == nullptr);

	// Choosing screen of a double battle: the same preview, four to pick.
	Observation op = classify(preview({}, 0, -1, 4).view(), {}, P());
	CHECK(op.screen == Screen::Preview);
	CHECK_EQ(op.picks, 4);
	// 対戦準備中 of a double battle (the recording's order: 2, 4, 3, -, -, 1).
	const std::array<int, 6> order{2, 4, 3, 0, 0, 1};
	Observation o = classify(ready(order, 4).view(), {}, P());
	CHECK(o.screen == Screen::Ready);
	CHECK_EQ(o.picks, 4);
	CHECK(o.orderValid);
	CHECK(o.order == order);
	{ // 1280x720 input: the same order
		std::vector<uint8_t> small = to720(ready(order, 4));
		Observation o7 = classify(FrameView{1280, 720, 1280 * 4, small.data()}, {}, P());
		CHECK(o7.screen == Screen::Ready && o7.picks == 4 && o7.orderValid && o7.order == order);
	}
	// Only three readable digits on four chosen cards (one smudged): not a confirmation.
	CHECK(!classify(ready({2, -1, 3, 0, 0, 1}, 4).view(), {}, P()).orderValid);
	// Three chosen on a double battle's screen: not a confirmation either.
	CHECK(!classify(ready({2, 0, 3, 0, 0, 1}, 4).view(), {}, P()).orderValid);
	// A single battle never reads a 4 (only 1..3 are compared), so a stray 4 is unreadable.
	Observation s4 = classify(ready({1, 4, 2, 0, 0, 3}).view(), {}, P());
	CHECK(s4.screen == Screen::Ready && s4.picks == 3);
	CHECK(!s4.orderValid);
	CHECK_EQ(s4.order[1], -1);

	// The own list: six from the preview, then the chosen four in order.
	Run r;
	r.feed(other(), 3);
	r.feed(preview({}, 0, -1, 4), 5);
	Snapshot s = r.s();
	CHECK(s.opp != nullptr && s.own != nullptr);
	CHECK_EQ(s.ownIcons, 6);
	CHECK_EQ(s.picks, 4);
	r.feed(preview({0, 2, 5}, 1, -1, 4), 3);
	CHECK(r.s().own_state == OwnState::Choosing && r.s().provisional == 3);
	r.feed(ready(order, 4), 4);
	s = r.s();
	CHECK_EQ(s.ownIcons, 6);
	CHECK_EQ(s.ownChosen, 4);
	CHECK_EQ(s.provisional, 4);
	CHECK(s.own_state == OwnState::Confirmed);
	if (s.own) {
		CHECK_EQ(s.own->w, 6 * P().ownCellW + 5 * P().gap);
		const int want[6] = {5, 0, 2, 1, 3, 4}; // rows holding 1, 2, 3, 4, then the two not chosen
		for (int k = 0; k < 6; ++k) {
			Rgb c = cellColour(*s.own, k, P().ownCellW);
			CHECK(c.r == kOwn[want[k]].r && c.g == kOwn[want[k]].g && c.b == kOwn[want[k]].b);
		}
		CHECK(!has(*s.own, kNavy)); // no digit pixels
	}
	// The next game is a single battle: three again.
	r.feed(other(), 200);
	r.feed(preview(), 5);
	CHECK_EQ(r.s().picks, 3);
	r.feed(ready({0, 2, 0, 1, 0, 3}), 4);
	CHECK_EQ(r.s().ownChosen, 3);

	// 大会（左右の選手）: four first in each list only once both are known.
	Run left, right;
	for (Run *x : {&left, &right}) {
		x->feed(other(), 3);
		x->feed(preview({}, 0, -1, 4), 10);
	}
	left.feed(ready(order, 4), 4);
	Snapshot c = composePlayers(left.s(), right.s(), P());
	CHECK(c.ownIcons == 6 && c.oppIcons == 6 && c.ownChosen == 0 && c.oppChosen == 0 &&
	      c.own_state == OwnState::Waiting);
	right.feed(ready({1, 2, 3, 4, 0, 0}, 4), 4);
	c = composePlayers(left.s(), right.s(), P());
	CHECK(c.ownIcons == 6 && c.oppIcons == 6 && c.ownChosen == 4 && c.oppChosen == 4 &&
	      c.own_state == OwnState::Confirmed);
	CHECK(c.own == left.s().own && c.opp == right.s().own);
}

TEST("FB-29u", "the own six are taken again from the confirmation screen: a card sticking out of its cell on the preview is replaced")
{
	const Rgb kPop = {201, 255, 202}; // the enlarged card under the cursor, over the edge of its cell
	Canvas pv = preview();
	const RefRect &cell = P().preview.ownIcon[0];
	pv.fill({cell.x + 2, cell.y + 1, 10, 6}, kPop);
	Run left, right;
	left.feed(other(), 3);
	left.feed(pv, 10);
	right.feed(other(), 3);
	right.feed(preview(), 10);
	CHECK(left.s().own6 && has(*left.s().own6, kPop));
	left.feed(ready({1, 0, 2, 0, 3, 0}), 4);
	CHECK_EQ(left.s().ownChosen, 3);
	Snapshot s = left.s();
	const std::array<int, 6> slotsInOrder{0, 2, 4, 1, 3, 5};
	CHECK(s.ownSlots == slotsInOrder);
	CHECK(s.own6 && !has(*s.own6, kPop) && s.own && !has(*s.own, kPop));
	if (s.own6)
		for (int i = 0; i < 6; ++i) {
			Rgb c = cellColour(*s.own6, i, P().ownCellW);
			CHECK(c.r == kOwn[i].r && c.g == kOwn[i].g && c.b == kOwn[i].b); // team order
		}
	// 大会 while the right player is still choosing: the left list is the new six in team order.
	Snapshot c = composePlayers(s, right.s(), P());
	CHECK(c.own == s.own6 && c.ownChosen == 0 && c.ownIcons == 6);
}

TEST("FB-31u", "one box size for both lists: the opponent's card cut to its middle at the own box width, not stretched")
{
	CHECK_EQ(P().oppCellW, P().ownCellW);
	Run r;
	r.feed(other(), 3);
	r.feed(preview(), 10);
	Snapshot s = r.s();
	CHECK(s.opp && s.own);
	if (s.opp && s.own) {
		CHECK_EQ(s.opp->w, s.own->w);
		CHECK_EQ(s.opp->h, s.own->h);
		// The middle 120 of each 150-wide card: the icon (drawn 20..130 in the card) keeps its width, so both
		// edges of the box are still the card and the icon's own colour is in the middle.
		for (int i = 0; i < 6; ++i) {
			Rgb c = cellColour(*s.opp, i, P().oppCellW);
			CHECK(c.r == kOpp[i].r && c.g == kOpp[i].g && c.b == kOpp[i].b);
		}
	}
}

TEST("FB-42u", "opponent picks marked by hand: order, unmark, limit, another game, no list")
{
	using R = OppMarks::Result;
	OppMarks m;
	CHECK(m.toggle(7, false, 1, 3) == R::NoList);
	CHECK(m.toggle(7, true, 6, 3) == R::NoList);
	CHECK(m.order(7).empty());
	CHECK(m.toggle(7, true, 4, 3) == R::Marked);
	CHECK(m.toggle(7, true, 1, 3) == R::Marked);
	CHECK(m.order(7) == std::vector<int>({4, 1}));
	CHECK(m.toggle(7, true, 4, 3) == R::Unmarked); // the later ones move up
	CHECK(m.order(7) == std::vector<int>({1}));
	CHECK(m.toggle(7, true, 0, 3) == R::Marked);
	CHECK(m.toggle(7, true, 5, 3) == R::Marked);
	CHECK(m.toggle(7, true, 2, 3) == R::Full); // three in a single battle
	CHECK(m.order(7) == std::vector<int>({1, 0, 5}));
	CHECK(m.toggle(7, true, 2, 4) == R::Marked); // four in a double battle
	CHECK(m.order(8).empty());                   // another game sees none
	CHECK(m.toggle(8, true, 3, 3) == R::Marked); // and starts from none
	CHECK(m.order(8) == std::vector<int>({3}));
	CHECK(m.order(7).empty());
	m.clear();
	CHECK(m.order(8).empty());
}

TEST("DOC-01u", "test-only template replacement (mock screens for the manual): used while set, restored when cleared")
{
	const double *builtIn = headerTemplate(3);
	const double *digit1 = digitTemplate(1);
	CHECK(!overrideTemplate("header", std::vector<double>(10, 0.0))); // wrong size
	CHECK(!overrideTemplate("digit4", std::vector<double>(64, 0.0))); // only 1..3
	CHECK(!overrideTemplate("title", {}));
	std::vector<double> feat(144);
	CHECK(headerFeature(preview().view(), {}, P().header, feat.data()) == 1);
	for (double &v : feat)
		v = 255.0 - v; // a "font" unlike the game's
	CHECK(headerDistance(preview().view(), {}, P(), nullptr, 3) < 12.0);
	CHECK(overrideTemplate("header", feat));
	CHECK(headerTemplate(3) != builtIn);
	CHECK(headerTemplate(4) != headerTemplate(3)); // the double title is never replaced
	CHECK(headerDistance(preview().view(), {}, P(), nullptr, 3) > 50.0);
	CHECK(overrideTemplate("digit1", std::vector<double>(64, 1.0)));
	CHECK(digitTemplate(1) != digit1 && digitTemplate(1)[0] == 1.0);
	CHECK(overrideTemplate("header", {}) && overrideTemplate("digit1", {}));
	CHECK(headerTemplate(3) == builtIn && digitTemplate(1) == digit1);
	CHECK(headerDistance(preview().view(), {}, P(), nullptr, 3) < 12.0);
}

TEST("UT-S07", "zoom and translation follow the stable card grid through battle and reset between matches")
{
	const Canvas normal = preview(), confirmed = ready({1, 0, 2, 0, 0, 3});
	for (double scale : {0.90, 1.05}) {
		const int dx = scale < 1 ? 24 : -16, dy = scale < 1 ? -12 : 24;
		auto transform = [&](const Canvas &input, int shiftY = 0) {
			Canvas output;
			for (int y = 0; y < input.h; ++y) {
				const int sy = static_cast<int>(std::floor((y + .5 - 540 - dy - shiftY) / scale + 540));
				if (sy < 0 || sy >= input.h)
					continue;
				for (int x = 0; x < input.w; ++x) {
					const int sx = static_cast<int>(std::floor((x + .5 - 960 - dx) / scale + 960));
					if (sx >= 0 && sx < input.w)
						std::copy_n(&input.px[(sy * input.w + sx) * 4], 4, &output.px[(y * input.w + x) * 4]);
				}
			}
			return output;
		};
		Run run;
		const Canvas scaled = transform(normal);
		Canvas counted = normal;
		previewCounter(counted, 3);
		auto small = to720(transform(counted));
		const auto low = classify(FrameView{1280, 720, 1280 * 4, small.data()}, {}, P());
		CHECK(low.screen == Screen::Preview);
		CHECK(std::abs(low.cardScale - scale) < .005);
		const auto doubles = classify(transform(preview({}, 0, -1, 4)).view(), {}, P());
		CHECK(doubles.screen == Screen::Preview);
		CHECK_EQ(doubles.picks, 4);
		CHECK(classify(transform(preview({}, 0, 2)).view(), {}, P()).screen != Screen::Preview);
		run.feed(scaled, 4);
		const Snapshot team = run.s();
		CHECK(team.opp && team.own);
		CHECK(std::abs(team.battleScale - scale) < .005);
		CHECK(std::abs(team.battleDx - dx) <= 4);
		CHECK(std::abs(team.battleDy - dy) <= 4);
		const Canvas scaledReady = transform(confirmed);
		Run late;
		late.feed(scaledReady, 4);
		CHECK(std::abs(late.s().battleScale - scale) < .005);
		CHECK(std::abs(late.s().battleDy - dy) <= 4);
		if (scale > 1.) {
			Run cropped;
			cropped.feed(transform(confirmed, -34), 4);
			CHECK_EQ(cropped.s().ownChosen, 3);
			CHECK(std::abs(cropped.s().battleDy - (dy - 34)) <= 4);
		}
		run.feed(scaledReady, 4);
		CHECK_EQ(run.s().ownChosen, 3);
		run.feed(other(), 3);
		const Area game{.1, .2, .75, .6};
		const auto area = run.s().battleArea(game);
		CHECK(std::abs(area.w / game.w - scale) < .005);
		CHECK(std::abs(area.h / game.h - scale) < .005);
		CHECK(std::abs(((area.x - game.x + area.w / 2) / game.w - .5) * 1920 - dx) <= 4);
		CHECK(std::abs(((area.y - game.y + area.h / 2) / game.h - .5) * 1080 - dy) <= 4);
		run.t.nextMatch();
		CHECK_EQ(run.s().battleScale, 1.);
	}
}
