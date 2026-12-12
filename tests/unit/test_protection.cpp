#include "protection.hpp"
#include "testing.hpp"

using namespace pbk;

namespace {
RenderInputs base()
{
	RenderInputs in;
	in.width = 1280;
	in.height = 720;
	in.nameRect = {true, 0.25, 0.25, 0.5, 0.5};
	return in;
}
int count(const RenderPlan &p, RenderLayer::Kind k)
{
	int n = 0;
	for (auto &l : p.layers)
		n += l.kind == k;
	return n;
}
} // namespace

TEST("UT-01", "manual state defaults, layer order and the hold while loading")
{
	ManualStateController c;
	ManualState s = c.get();
	CHECK(s.name);
	CHECK(!s.selection);

	// Both on, one on, both off.
	c.toggleSelection();
	auto in = base();
	in.state = c.get();
	auto plan = planRender(in);
	CHECK_EQ(plan.layers.size(), size_t(2));
	CHECK(plan.layers[0].kind == RenderLayer::Kind::Mosaic);
	CHECK(plan.layers[1].kind == RenderLayer::Kind::SelectionCover);
	c.toggleName();
	in.state = c.get();
	CHECK_EQ(count(planRender(in), RenderLayer::Kind::Mosaic), 0);
	CHECK_EQ(count(planRender(in), RenderLayer::Kind::SelectionCover), 1);
	c.toggleSelection();
	in.state = c.get();
	CHECK(planRender(in).layers.empty());

	// While the collection loads the whole frame is held on top; the toggles are kept.
	c.set(ManualState{true, true});
	in.state = c.get();
	in.hold = true;
	plan = planRender(in);
	CHECK(plan.layers.back().kind == RenderLayer::Kind::FullCover);
	CHECK_EQ(plan.layers.back().caption, std::string("hold"));
	in.hold = false;
	ManualState after = c.get();
	CHECK(after.name);
	CHECK(after.selection);
	// The frame image does not change state: planning twice with other dimensions keeps the toggles.
	in.state = after;
	in.width = 1920;
	in.height = 1080;
	auto p2 = planRender(in);
	CHECK_EQ(count(p2, RenderLayer::Kind::Mosaic), 1);
	CHECK_EQ(count(p2, RenderLayer::Kind::SelectionCover), 1);
	CHECK(c.get() == after);
}

TEST("UT-02", "normalized rectangles, unset and invalid regions")
{
	auto r = resolveRect({true, 0.25, 0.25, 0.5, 0.5}, 1280, 720);
	CHECK(r.has_value());
	CHECK(*r == (PixelRect{320, 180, 640, 360}));
	CHECK(!resolveRect({true, 0.25, 0.25, 0.0, 0.5}, 1280, 720)); // width 0
	CHECK(!resolveRect({true, 1.2, 0.2, 0.3, 0.3}, 1280, 720));   // outside the input
	CHECK(!resolveRect({false, 0.25, 0.25, 0.5, 0.5}, 1280, 720)); // unset
	auto clamped = resolveRect({true, 0.9, 0.9, 0.5, 0.5}, 1000, 1000);
	CHECK(clamped && clamped->w == 100 && clamped->h == 100);

	auto in = base();
	in.nameRect = {};
	in.state = ManualState{true, false};
	auto plan = planRender(in);
	CHECK(plan.nameRectUnset);
	CHECK_EQ(count(plan, RenderLayer::Kind::FullCover), 1);
	// Selection with a fixed but missing rectangle covers the whole frame.
	in = base();
	in.state = ManualState{false, true};
	in.scope = SelectionScope::Fixed;
	plan = planRender(in);
	CHECK(plan.selectionRectUnset);
	CHECK(plan.layers[0].rect == (PixelRect{0, 0, 1280, 720}));
}

TEST("UT-09a", "input loss draws the waiting card; media failure keeps the opaque cover")
{
	auto in = base();
	in.state = ManualState{true, true};
	in.inputValid = false;
	auto plan = planRender(in);
	CHECK(plan.inputLost);
	CHECK(plan.layers.size() == 1 && plan.layers[0].kind == RenderLayer::Kind::FullCover);
	in.inputValid = true;
	plan = planRender(in);
	CHECK(plan.layers.back().kind == RenderLayer::Kind::SelectionCover);
	// The selection covers the whole frame: the name field is reported as protected by it.
	CHECK(plan.selectionCoversName);
}

TEST("UT-03", "render check: pending, stale reports, no target, mixed, input loss")
{
	CheckAggregator agg;
	ManualState req{true, false};
	RenderedReport old;
	old.generation = 4;
	old.state = ManualState{false, false};
	agg.report("src", old);
	auto s = agg.summarize(5, req, {"src"}, false);
	CHECK(s.kind == CheckKind::Pending);
	CHECK_EQ(s.headline, std::string("反映待ち"));
	RenderedReport cur = old;
	cur.generation = 5;
	cur.state = req;
	agg.report("src", cur);
	agg.report("src", old); // late older report must not roll back
	s = agg.summarize(5, req, {"src"}, false);
	CHECK(s.kind == CheckKind::Applied);
	CHECK(s.shown && s.shown->state.name);
	CHECK_EQ(agg.summarize(5, req, {}, false).headline, std::string("ゲーム枠なし"));
	CHECK(agg.summarize(5, req, {"src"}, true).kind == CheckKind::Switching);
	RenderedReport other = cur;
	other.inputValid = false;
	agg.report("src2", other);
	CHECK(agg.summarize(5, req, {"src", "src2"}, false).kind == CheckKind::Mixed);
	s = agg.summarize(5, req, {"src2"}, false);
	CHECK(s.kind == CheckKind::Applied);
	CHECK(!s.reasons.empty() && s.reasons[0].find("入力断") != std::string::npos);
}

TEST("UT-04", "press edge only; repeat/release ignored; text input suppresses numeric keys only")
{
	KeyGate g;
	int exec = 0;
	auto feed = [&](const std::string &op, bool pressed, bool text = false) {
		auto d = g.onKey(op, pressed, text);
		exec += d == KeyGate::Decision::Execute;
		return d;
	};
	for (const char *op : {"toggle-name-mask", "score-left", "marker"}) {
		exec = 0;
		feed(op, true);
		feed(op, true);
		feed(op, true);
		feed(op, true); // three repeats
		feed(op, false);
		feed(op, true);
		CHECK_EQ(exec, 2);
		feed(op, false);
	}
	CHECK(feed("score-left", true, true) == KeyGate::Decision::Suppressed);
	feed("score-left", false);
	CHECK(feed("toggle-name-mask", true, true) == KeyGate::Decision::Execute);
	feed("toggle-name-mask", false);
	CHECK(feed("undo-score", true, true) == KeyGate::Decision::Suppressed);
	CHECK(feed("counter-plus", true, true) == KeyGate::Decision::Suppressed);
}

TEST("UT-05", "counter increments and corrections")
{
	CHECK_EQ(counterIncrement(0).value_or(-1), 1);
	CHECK_EQ(counterIncrement(58).value_or(-1), 59);
	CHECK_EQ(counterIncrement(9998).value_or(-1), 9999);
	CHECK(!counterIncrement(9999).has_value()); // stays 9999
	CHECK(counterValueValid(58));
	CHECK(!counterValueValid(-1));
	CHECK(!counterValueValid(10000));
}

TEST("UT-12", "program target: duplicates are one target; none, multiple and switching do nothing")
{
	auto d = decideProgramTarget({"counterA", "counterA"}, false);
	CHECK(d.kind == TargetDecision::Kind::Ok && d.id == "counterA");
	CHECK(decideProgramTarget({"counterA", "counterB"}, false).kind == TargetDecision::Kind::Multiple);
	CHECK(decideProgramTarget({}, false).kind == TargetDecision::Kind::None);
	CHECK(decideProgramTarget({"counterA"}, true).kind == TargetDecision::Kind::Switching);
}

TEST("FB-02u", "name mosaic: default areas from the recordings, extra areas only with the plate set")
{
	CHECK(std::string(nameAreaDef(0).key) == "preview");
	for (int i = 0; i < kNameAreaCount; ++i) {
		const NormRect &r = nameAreaDef(i).rect;
		CHECK(r.set && r.x > 0 && r.y > 0 && r.x + r.w < 1 && r.y + r.h < 1);
	}
	// Preview and ready rectangles leave room around the measured glyphs on a 1920x1080 frame.
	auto p = resolveRect(nameAreaDef(0).rect, 1920, 1080);
	CHECK((p && *p == PixelRect{1540, 102, 340, 44}));
	CHECK(p && mosaicBlockSize(*p, 1080) == 20);
	auto ready = resolveRect(nameAreaDef(5).rect, 1920, 1080);
	CHECK((ready && *ready == PixelRect{1300, 105, 354, 49}));
	// Message lines only where a trainer name can be (FB-32): ten characters from the start of each line.
	CHECK(std::string(nameAreaDef(3).key) == "message2");
	auto m2 = resolveRect(nameAreaDef(3).rect, 1920, 1080);
	auto m1 = resolveRect(nameAreaDef(2).rect, 1920, 1080);
	CHECK((m1 && *m1 == PixelRect{303, 797, 380, 46}));
	CHECK((m2 && *m2 == PixelRect{303, 867, 380, 46}));
	CHECK(m1 && m2 && m1->y + m1->h <= m2->y);
	// Text starts at x 308, 37 px a character: ten characters (370 px) fit, the rest of the line (from x 702) is left.
	CHECK(m1 && m1->x < 308 && m1->x + m1->w >= 308 + 370 && m1->x + m1->w < 702);
	auto in = base();
	in.state = ManualState{true, false};
	for (int i = 1; i < kNameAreaCount; ++i)
		in.extraNameRects.push_back(nameAreaDef(i).rect);
	in.extraNameRects.push_back(NormRect{}); // a cleared area is skipped
	auto plan = planRender(in);
	CHECK_EQ(count(plan, RenderLayer::Kind::Mosaic), kNameAreaCount);
	// Mosaic off: none of them.
	in.state = ManualState{false, false};
	CHECK_EQ(count(planRender(in), RenderLayer::Kind::Mosaic), 0);
	// Plate unset: the whole frame is covered, the extra areas do not matter.
	in.state = ManualState{true, false};
	in.nameRect = {};
	plan = planRender(in);
	CHECK(plan.nameRectUnset && count(plan, RenderLayer::Kind::Mosaic) == 0);
}
