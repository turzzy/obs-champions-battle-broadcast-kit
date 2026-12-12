#include "protection.hpp"
#include "i18n.hpp"

#include <algorithm>
#include <cmath>

namespace pbk {

uint64_t ManualStateController::apply(uint32_t newBits)
{
	bits_.store(newBits);
	return ++gen_;
}

uint64_t ManualStateController::toggleName()
{
	std::lock_guard<std::mutex> lock(mtx_);
	return apply(bits_.load() ^ 1u);
}

uint64_t ManualStateController::toggleSelection()
{
	std::lock_guard<std::mutex> lock(mtx_);
	return apply(bits_.load() ^ 2u);
}

uint64_t ManualStateController::touch()
{
	std::lock_guard<std::mutex> lock(mtx_);
	return ++gen_;
}

uint64_t ManualStateController::set(const ManualState &s)
{
	std::lock_guard<std::mutex> lock(mtx_);
	return apply(pack(s));
}

std::optional<PixelRect> resolveRect(const NormRect &r, int width, int height)
{
	if (!r.set || width <= 0 || height <= 0)
		return std::nullopt;
	if (!std::isfinite(r.x) || !std::isfinite(r.y) || !std::isfinite(r.w) || !std::isfinite(r.h))
		return std::nullopt;
	double x0 = std::clamp(r.x, 0.0, 1.0), y0 = std::clamp(r.y, 0.0, 1.0);
	double x1 = std::clamp(r.x + r.w, 0.0, 1.0), y1 = std::clamp(r.y + r.h, 0.0, 1.0);
	if (r.w <= 0 || r.h <= 0 || x1 <= x0 || y1 <= y0)
		return std::nullopt;
	int px0 = static_cast<int>(std::floor(x0 * width + 1e-9));
	int py0 = static_cast<int>(std::floor(y0 * height + 1e-9));
	int px1 = static_cast<int>(std::ceil(x1 * width - 1e-9));
	int py1 = static_cast<int>(std::ceil(y1 * height - 1e-9));
	if (px1 - px0 <= 0 || py1 - py0 <= 0)
		return std::nullopt;
	return PixelRect{px0, py0, px1 - px0, py1 - py0};
}

const NameAreaDef &nameAreaDef(int index)
{
	constexpr auto px = [](int x, int y, int w, int h) {
		return NormRect{true, x / 1920.0, y / 1080.0, w / 1920.0, h / 1080.0};
	};
	// Message text starts at x 308, with up to ten 37 px glyphs. The two glyph bands are
	// y 800–840 and y 870–910. Keep a few pixels around them for antialiasing and capture scaling.
	static const NameAreaDef defs[kNameAreaCount] = { // i18n: table (labels are translated where they are shown)
		{"preview", "選出画面の相手の名前", px(1540, 102, 340, 44), px(1540, 90, 340, 60)},
		{"status", "「様子を見る」画面の相手の名前", px(1540, 160, 340, 64), {}},
		{"message", "メッセージ欄の1行目（名前が出る部分）", px(303, 797, 380, 46), px(296, 792, 394, 56)},
		{"message2", "メッセージ欄の2行目の先頭（交代技で戻るときのトレーナー名）",
		 px(303, 867, 380, 46), px(296, 864, 394, 52)},
		{"result", "結果画面の相手の名前", px(1160, 966, 520, 86), {}},
		// Cover the ready name plate at both measured vertical positions.
		{"ready", "選出確定画面の相手の名前", px(1300, 105, 354, 49), px(1300, 90, 354, 60)},
	};
	return defs[std::clamp(index, 0, kNameAreaCount - 1)];
}

int mosaicBlockSize(const PixelRect &r, int frameHeight)
{
	// Preserve 20 px cells at 1080p even around a tight single line of text.
	return std::max({8, r.h / 3, frameHeight / 54});
}

RenderPlan planRender(const RenderInputs &in)
{
	RenderPlan plan;
	const PixelRect full{0, 0, std::max(in.width, 1), std::max(in.height, 1)};
	if (!in.inputValid || in.width <= 0 || in.height <= 0) {
		plan.inputLost = true;
		plan.layers.push_back({RenderLayer::Kind::FullCover, full, "input_lost"});
		return plan;
	}

	std::optional<PixelRect> nameRect;
	if (in.state.name) {
		nameRect = resolveRect(in.nameRect, in.width, in.height);
		if (nameRect) {
			plan.layers.push_back({RenderLayer::Kind::Mosaic, *nameRect, {}});
		} else {
			plan.nameRectUnset = true;
			plan.layers.push_back({RenderLayer::Kind::FullCover, full, "rect_unset"});
		}
		if (nameRect)
			for (const NormRect &x : in.extraNameRects)
				if (auto r = resolveRect(x, in.width, in.height))
					plan.layers.push_back({RenderLayer::Kind::Mosaic, *r, {}});
	}
	if (in.state.selection) {
		PixelRect rect = full;
		if (in.scope == SelectionScope::Fixed) {
			auto r = resolveRect(in.selectionRect, in.width, in.height);
			if (r)
				rect = *r;
			else
				plan.selectionRectUnset = true;
		}
		plan.layers.push_back({RenderLayer::Kind::SelectionCover, rect, {}});
		if (nameRect) {
			const PixelRect &n = *nameRect;
			plan.selectionCoversName = rect.x <= n.x && rect.y <= n.y && rect.x + rect.w >= n.x + n.w &&
						   rect.y + rect.h >= n.y + n.h;
		}
	}
	if (in.hold)
		plan.layers.push_back({RenderLayer::Kind::FullCover, full, "hold"});
	return plan;
}

void CheckAggregator::report(const std::string &sourceId, const RenderedReport &r)
{
	std::lock_guard<std::mutex> lock(mtx_);
	auto it = last_.find(sourceId);
	if (it != last_.end() && it->second.generation > r.generation)
		return;
	last_[sourceId] = r;
}

void CheckAggregator::forget(const std::string &sourceId)
{
	std::lock_guard<std::mutex> lock(mtx_);
	last_.erase(sourceId);
}

void CheckAggregator::clear()
{
	std::lock_guard<std::mutex> lock(mtx_);
	last_.clear();
}

CheckSummary CheckAggregator::summarize(uint64_t requestedGeneration, const ManualState &requested,
					const std::vector<std::string> &programSourceIds, bool transitioning) const
{
	CheckSummary s;
	s.requested = requested;
	if (transitioning) {
		s.kind = CheckKind::Switching;
		s.headline = tl("切替中");
		return s;
	}
	if (programSourceIds.empty()) {
		s.kind = CheckKind::NoTarget;
		s.headline = tl("ゲーム枠なし");
		return s;
	}
	std::vector<RenderedReport> reports;
	{
		std::lock_guard<std::mutex> lock(mtx_);
		for (const auto &id : programSourceIds) {
			auto it = last_.find(id);
			if (it == last_.end() || it->second.generation < requestedGeneration) {
				s.kind = CheckKind::Pending;
				s.headline = tl("反映待ち");
				return s;
			}
			reports.push_back(it->second);
		}
	}
	for (size_t i = 1; i < reports.size(); ++i) {
		if (!reports[i].sameAs(reports[0])) {
			s.kind = CheckKind::Mixed;
			s.headline = tl("表示が混在");
			return s;
		}
	}
	const RenderedReport &r = reports[0];
	s.kind = CheckKind::Applied;
	s.shown = r;
	if (!r.inputValid)
		s.reasons.push_back(tl("入力断（待機カード表示中）"));
	if (r.nameRectUnset && r.state.name)
		s.reasons.push_back(tl("名前の領域未設定（全面を保護中）"));
	if (r.selectionRectUnset && r.state.selection)
		s.reasons.push_back(tl("選択の領域未設定（全面に表示中）"));
	if (r.selectionCoversName && r.state.selection && r.state.name)
		s.reasons.push_back(tl("名前欄は選択カバーで保護中"));
	if (!r.inputValid || (r.nameRectUnset && r.state.name))
		s.headline = tl("ゲーム枠全体を隠しています");
	else if (r.state.name || r.state.selection)
		s.headline = tl("一部を隠しています");
	else
		s.headline = tl("隠していません");
	return s;
}

bool KeyGate::isUpdateOp(const std::string &op)
{
	return op == "counter-plus" || op == "score-left" || op == "score-right" || op == "undo-score" ||
	       op == "result-win" || op == "result-loss" || op == "result-draw" || op == "result-undo" || op.rfind("opp-pick-", 0) == 0;
}

KeyGate::Decision KeyGate::onKey(const std::string &op, bool pressed, bool textInputActive)
{
	std::lock_guard<std::mutex> lock(mtx_);
	if (!pressed) {
		down_.erase(op);
		return Decision::Ignore;
	}
	if (!down_.insert(op).second)
		return Decision::Ignore; // key repeat or long press
	if (textInputActive && isUpdateOp(op))
		return Decision::Suppressed;
	return Decision::Execute;
}

void KeyGate::reset()
{
	std::lock_guard<std::mutex> lock(mtx_);
	down_.clear();
}

TargetDecision decideProgramTarget(const std::vector<std::string> &visibleIds, bool transitioning)
{
	TargetDecision d;
	if (transitioning) {
		d.kind = TargetDecision::Kind::Switching;
		d.reason = tl("シーン切替中");
		return d;
	}
	std::set<std::string> unique(visibleIds.begin(), visibleIds.end());
	if (unique.empty()) {
		d.kind = TargetDecision::Kind::None;
		d.reason = tl("本番に対象がありません");
		return d;
	}
	if (unique.size() > 1) {
		d.kind = TargetDecision::Kind::Multiple;
		d.reason = tl("対象が複数あります");
		return d;
	}
	d.kind = TargetDecision::Kind::Ok;
	d.id = *unique.begin();
	return d;
}

std::optional<int> counterIncrement(int value)
{
	if (value < 0 || value >= kCounterMax)
		return std::nullopt;
	return value + 1;
}

bool counterValueValid(long long value)
{
	return value >= 0 && value <= kCounterMax;
}

} // namespace pbk
