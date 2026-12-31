// "相手の6匹" and "味方のポケモン": draw the published icons in the chosen arrangement (横1列・縦1列・2段・3段),
// outlined slots when empty. The own list holds six from the preview; in 個人配信, once the choice is confirmed, the
// six are reordered: the chosen three (four in a double battle) in their order, then the others, which can be
// dimmed (as on the game's own confirmation screen). In 大会 with both players' screens, the own list is the left
// player's and the opponent list the right player's.
#include "selection-sources.hpp"
#include "../core/i18n.hpp"

#include "obs-util.hpp"
#include "selection-service.hpp"

#include <obs-module.h>

#include "theme.hpp"

#include <QPainter>

#include <algorithm>
#include <atomic>

namespace pbk {

namespace {

// Overlays for one box size (FB-44): the veil over the ones not chosen and the frame with order label of a marked
// pick, painted with QPainter when the size changes and drawn premultiplied.
struct Overlays {
	int w = 0, h = 0;
	TextureImage emptyCell;
	TextureImage veil;
	std::array<TextureImage, 4> marks; // order 1..4

	void ensure(int cw, int ch)
	{
		if (cw == w && ch == h)
			return;
		w = cw;
		h = ch;
		emptyCell.set(theme::paintEmptyListCell(w, h));
		veil.set(theme::paintListVeil(w, h));
		for (size_t i = 0; i < marks.size(); ++i)
			marks[i].set(theme::paintPickMark(w, h, static_cast<int>(i) + 1));
	}
	void destroy()
	{
		emptyCell.destroy();
		veil.destroy();
		for (auto &m : marks)
			m.destroy();
	}
};

void drawOverlay(gs_effect_t *def, TextureImage &t, uint32_t w, uint32_t h)
{
	gs_texture_t *tex = t.texture();
	if (!tex)
		return;
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	gs_effect_set_texture(gs_effect_get_param_by_name(def, "image"), tex);
	while (gs_effect_loop(def, "Draw"))
		gs_draw_sprite(tex, 0, w, h);
	gs_blend_state_pop();
}

struct ListSource {
	obs_source_t *self = nullptr;
	bool opponent = true;
	gs_texture_t *tex = nullptr;
	uint64_t texVersion = 0;
	std::weak_ptr<const sel::Image> textureImage;
	bool texWithItems = false;
	std::atomic<bool> dimOthers{true}; // 選ばなかったポケモンを薄く表示する
	Overlays overlays;                  // graphics thread
};

// Cells, cell width and grid of one list under the current settings.
struct Grid {
	int cellW, cellH, gap, rows, cols;
};

constexpr int kSlots = 6;

Grid gridFor(bool opponent, const sel::Snapshot &snap)
{
	const sel::Profile &p = sel::championsSingleProfile();
	SelectionSettings st = SelectionService::get().settings();
	int cellW = opponent ? (snap.oppCellW > 0 ? snap.oppCellW : p.oppCellW)
			     : (snap.ownCellW > 0 ? snap.ownCellW : p.ownCellW);
	Grid g{cellW, p.cellH, p.gap, 1, 1};
	arrangeGrid(opponent ? st.oppArrange : st.ownArrange, kSlots, g.rows, g.cols);
	return g;
}

Grid gridFor(bool opponent)
{
	return gridFor(opponent, SelectionService::get().lists());
}

uint32_t listWidth(bool opponent)
{
	Grid g = gridFor(opponent);
	return static_cast<uint32_t>(g.cols * g.cellW + (g.cols - 1) * g.gap);
}

template<bool Opponent> void *lsCreate(obs_data_t *settings, obs_source_t *source)
{
	auto *s = new ListSource();
	s->self = source;
	s->opponent = Opponent;
	s->dimOthers = obs_data_get_bool(settings, "dim_others");
	return s;
}

void lsDefaults(obs_data_t *settings)
{
	obs_data_set_default_bool(settings, "dim_others", true);
}

void lsUpdate(void *data, obs_data_t *settings)
{
	static_cast<ListSource *>(data)->dimOthers = obs_data_get_bool(settings, "dim_others");
}

void lsDestroy(void *data)
{
	auto *s = static_cast<ListSource *>(data);
	obs_enter_graphics();
	if (s->tex)
		gs_texture_destroy(s->tex);
	s->overlays.destroy();
	obs_leave_graphics();
	delete s;
}

uint32_t lsWidth(void *data)
{
	return listWidth(static_cast<ListSource *>(data)->opponent);
}

uint32_t lsHeight(void *data)
{
	Grid g = gridFor(static_cast<ListSource *>(data)->opponent);
	return static_cast<uint32_t>(g.rows * g.cellH + (g.rows - 1) * g.gap);
}

void lsRender(void *data, gs_effect_t *)
{
	auto *s = static_cast<ListSource *>(data);
	SelectionService &svc = SelectionService::get();
	sel::Snapshot snap;
	if (!svc.drawable(snap))
		return;
	const bool withItems = !s->opponent && snap.ownWithItems;
	const auto &img = s->opponent ? snap.opp : (withItems ? snap.ownWithItems : snap.own);
	Grid g = gridFor(s->opponent, snap);
	const bool hasImage = img && !img->empty();
	if (hasImage && (!s->tex || s->textureImage.lock() != img || s->texVersion != snap.version || s->texWithItems != withItems)) {
		if (s->tex)
			gs_texture_destroy(s->tex);
		// Each icon as a box with rounded corners (FB-44).
		const QImage strip(img->rgba.data(), img->w, img->h, img->w * 4, QImage::Format_RGBA8888);
		const QImage rounded = theme::roundListCells(strip, g.cellW, g.gap);
		const uint8_t *planes[1] = {rounded.constBits()};
		s->tex = gs_texture_create(static_cast<uint32_t>(img->w), static_cast<uint32_t>(img->h), GS_RGBA, 1,
					   planes, 0);
		s->texVersion = snap.version;
		s->textureImage = img;
		s->texWithItems = withItems;
	}
	const bool prevSrgb = gs_framebuffer_srgb_enabled();
	gs_enable_framebuffer_srgb(false);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA);
	gs_effect_t *def = obs_get_base_effect(OBS_EFFECT_DEFAULT);
	// The strip holds the icons left to right; each one goes to its place in the grid, row by row.
	const int stripCells = hasImage && s->tex ? (img->w + g.gap) / (g.cellW + g.gap) : 0;
	// The ones after the chosen ones were not chosen: a dark veil over them (the cells are opaque crops).
	const int chosen = s->opponent ? snap.oppChosen : snap.ownChosen;
	const int dimFrom = chosen > 0 && s->dimOthers ? chosen : kSlots;
	// Opponent picks (FB-42): a rounded frame and the order label (FB-44); once all are marked, the
	// others are veiled like the own list's.
	const std::vector<int> marks = stripCells > 0 && s->opponent && chosen == 0 ? svc.oppMarks(snap) : std::vector<int>{};
	const bool marksFull = !marks.empty() && static_cast<int>(marks.size()) >= snap.picks;
	const uint32_t cellH = static_cast<uint32_t>(hasImage ? std::min(g.cellH, img->h) : g.cellH);
	s->overlays.ensure(g.cellW, g.cellH);
	const uint32_t cellW = static_cast<uint32_t>(g.cellW);
	for (int i = 0; i < kSlots; ++i) {
		const int r = i / g.cols, c = i % g.cols;
		gs_matrix_push();
		gs_matrix_translate3f(float(c * (g.cellW + g.gap)), float(r * (g.cellH + g.gap)), 0.0f);
		if (i >= stripCells) {
			drawOverlay(def, s->overlays.emptyCell, cellW, static_cast<uint32_t>(g.cellH));
			gs_matrix_pop();
			continue;
		}
		gs_effect_set_texture(gs_effect_get_param_by_name(def, "image"), s->tex);
		while (gs_effect_loop(def, "Draw"))
			gs_draw_sprite_subregion(s->tex, 0, static_cast<uint32_t>(i * (g.cellW + g.gap)), 0,
						 static_cast<uint32_t>(g.cellW), cellH);
		const auto mark = std::find(marks.begin(), marks.end(), i);
		const bool marked = mark != marks.end();
		if (i >= dimFrom || (marksFull && !marked && s->dimOthers))
			drawOverlay(def, s->overlays.veil, cellW, cellH);
		if (marked) {
			const size_t n = static_cast<size_t>(mark - marks.begin());
			if (n < s->overlays.marks.size())
				drawOverlay(def, s->overlays.marks[n], cellW, cellH);
		}
		gs_matrix_pop();
	}
	gs_blend_state_pop();
	gs_enable_framebuffer_srgb(prevSrgb);
	if (stripCells > 0)
		svc.reportDrawn(s->opponent, snap.version);
}

obs_properties_t *lsProperties(void *)
{
	obs_properties_t *props = obs_properties_create();
	obs_properties_add_text(
		props, "help",
		tl("見せ合いから選出一覧を表示します。読み取り方と並べ方は［設定・テスト］→［選出一覧］で設定します。"),
		OBS_TEXT_INFO);
	obs_properties_add_bool(props, "dim_others", tl("選ばなかったポケモンを薄く表示する"));
	return props;
}

void registerOne(const char *id, const char *(*name)(void *), void *(*create)(obs_data_t *, obs_source_t *))
{
	struct obs_source_info info = {};
	info.id = id;
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
	info.get_name = name;
	info.create = create;
	info.destroy = lsDestroy;
	info.get_width = lsWidth;
	info.get_height = lsHeight;
	info.video_render = lsRender;
	info.get_properties = lsProperties;
	info.get_defaults = lsDefaults;
	info.update = lsUpdate;
	info.icon_type = OBS_ICON_TYPE_IMAGE;
	obs_register_source(&info);
}

} // namespace

void registerSelectionSources()
{
	registerOne(
		kOppListId, [](void *) { return tl("相手の6匹（対戦配信）"); }, lsCreate<true>);
	registerOne(
		kOwnListId, [](void *) { return tl("味方のポケモン（対戦配信）"); }, lsCreate<false>);
}

} // namespace pbk
