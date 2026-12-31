#include "game-view.hpp"
#include "../core/i18n.hpp"

#include "kit.hpp"
#include "obs-util.hpp"
#include "selection-service.hpp"
#include "theme.hpp"

#include <obs-module.h>
#include <util/platform.h>


#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <utility>
#include <vector>

namespace pbk {

namespace {

gs_effect_t *g_mosaic = nullptr;
TextureImage g_selCard, g_hideCard, g_waitCard;
const RenderOverride *g_override = nullptr;

constexpr uint32_t kPanelRgba = 0xFF2B1A10; // #101A2B as 0xAABBGGRR

enum class CoverMode { BuiltIn, Image, Video, Transparent };

struct CoverFields {
	const char *group, *mode, *image, *video, *builtIn;
};

constexpr CoverFields kCovers[] = {
	{"cover_full", "cover_full_mode", "cover_full_image", "cover_full_video", "covers/full.mp4"},
	{"cover_fixed", "cover_fixed_mode", "cover_fixed_image", "cover_fixed_video", "covers/moves.mp4"},
};

struct CoverConfig {
	CoverMode mode = CoverMode::BuiltIn;
	std::string path;
	bool operator!=(const CoverConfig &other) const { return mode != other.mode || path != other.path; }
};

struct CoverMedia {
	CoverConfig config;
	obs_source_t *source = nullptr;
	bool requested = false, attempted = false;
	float idleSeconds = 0;
};

CoverConfig coverConfig(obs_data_t *settings, const CoverFields &keys)
{
	const char *mode = obs_data_get_string(settings, keys.mode);
	if (std::strcmp(mode, "image") == 0)
		return {CoverMode::Image, obs_data_get_string(settings, keys.image)};
	if (std::strcmp(mode, "video") == 0)
		return {CoverMode::Video, obs_data_get_string(settings, keys.video)};
	if (std::strcmp(mode, "transparent") == 0)
		return {CoverMode::Transparent, {}};
	return {};
}

obs_source_t *openCover(const CoverConfig &config, const CoverFields &keys)
{
	if (config.mode == CoverMode::Transparent)
		return nullptr;
	std::string path = config.path;
	if (config.mode == CoverMode::BuiltIn) {
		char *file = obs_module_file(keys.builtIn);
		path = file ? file : "";
		bfree(file);
	}
	if (path.empty() || !os_file_exists(path.c_str()))
		return nullptr;

	obs_data_t *settings = obs_data_create();
	const bool image = config.mode == CoverMode::Image;
	if (image) {
		obs_data_set_string(settings, "file", path.c_str());
	} else {
		obs_data_set_string(settings, "local_file", path.c_str());
		obs_data_set_bool(settings, "is_local_file", true);
		obs_data_set_bool(settings, "looping", true);
		obs_data_set_bool(settings, "restart_on_activate", false);
		obs_data_set_bool(settings, "clear_on_media_end", false);
	}
	obs_source_t *source =
		obs_source_create_private(image ? "image_source" : "ffmpeg_source", "pbk-selection-cover", settings);
	obs_data_release(settings);
	if (source) {
		obs_source_set_muted(source, true);
		obs_source_set_audio_mixers(source, 0);
		obs_source_inc_showing(source); // also renders in the dock preview, independently of Program
	}
	return source;
}

void closeCover(CoverMedia &media)
{
	if (media.source) {
		obs_source_dec_showing(media.source);
		obs_source_release(media.source);
		media.source = nullptr;
	}
	media.attempted = false;
}

void updateCover(CoverMedia &media, const CoverConfig &config, const CoverFields &keys, float seconds)
{
	if (media.config != config) {
		closeCover(media);
		media.config = config;
	}
	if (std::exchange(media.requested, false)) {
		media.idleSeconds = 0;
		if (!media.attempted) {
			media.source = openCover(config, keys);
			media.attempted = true;
		}
	} else if (media.attempted && (media.idleSeconds += seconds) >= 0.5f) {
		closeCover(media);
	}
}

std::string areaKey(int i, const char *field)
{
	return std::string("name_") + (i == 0 ? "rect" : nameAreaDef(i).key) + "_" + field;
}

NormRect loadNameRect(obs_data_t *s, int i)
{
	return {obs_data_get_bool(s, areaKey(i, "set").c_str()), obs_data_get_double(s, areaKey(i, "x").c_str()),
		obs_data_get_double(s, areaKey(i, "y").c_str()), obs_data_get_double(s, areaKey(i, "w").c_str()),
		obs_data_get_double(s, areaKey(i, "h").c_str())};
}

void saveNameRect(obs_data_t *s, int i, const NormRect &r)
{
	obs_data_set_bool(s, areaKey(i, "set").c_str(), r.set);
	obs_data_set_double(s, areaKey(i, "x").c_str(), r.x);
	obs_data_set_double(s, areaKey(i, "y").c_str(), r.y);
	obs_data_set_double(s, areaKey(i, "w").c_str(), r.w);
	obs_data_set_double(s, areaKey(i, "h").c_str(), r.h);
}

void migrateNamePresets(obs_data_t *s)
{
	const auto version = obs_data_get_int(s, "name_defaults");
	if (version >= 2)
		return;
	// Seed the preview position once and apply new defaults only to saved copies of the old presets.
	if (version < 1 && !loadNameRect(s, 0).set)
		saveNameRect(s, 0, nameAreaDef(0).rect);
	for (int i = 0; i < kNameAreaCount; ++i) {
		const auto &area = nameAreaDef(i);
		const auto &old = area.previousRect;
		if (!old.set)
			continue;
		const auto saved = loadNameRect(s, i);
		constexpr double epsilon = 1e-6;
		if (saved.set && std::abs(saved.x - old.x) < epsilon && std::abs(saved.y - old.y) < epsilon &&
		    std::abs(saved.w - old.w) < epsilon && std::abs(saved.h - old.h) < epsilon)
			saveNameRect(s, i, area.rect);
	}
	obs_data_set_int(s, "name_defaults", 2);
}

struct GameView {
	obs_source_t *self = nullptr;
	std::string selfId;

	std::mutex mtx;
	GameViewInfo info;
	std::array<CoverConfig, 2> coverConfig;
	obs_source_t *raw = nullptr; // strong ref, registered as active child

	std::string resolvedFor; // input key the current `raw` was resolved for (graphics thread)
	std::array<CoverMedia, 2> covers;
	gs_texrender_t *rawTr = nullptr, *compTr = nullptr, *coverTr = nullptr;
	std::atomic<uint32_t> w{1920}, h{1080};
};

void loadInfo(GameViewInfo &i, obs_data_t *s)
{
	i.playerUuid = obs_data_get_string(s, "player_uuid");
	i.playerName = obs_data_get_string(s, "player_name");
	i.player2Uuid = obs_data_get_string(s, "player2_uuid");
	i.player2Name = obs_data_get_string(s, "player2_name");
	i.spectatorUuid = obs_data_get_string(s, "spectator_uuid");
	i.spectatorName = obs_data_get_string(s, "spectator_name");
	const char *view = obs_data_get_string(s, "view");
	i.feed = std::strcmp(view, "spectator") == 0 ? Feed::Spectator
		 : std::strcmp(view, "player2") == 0 ? Feed::Player2
						      : Feed::Player;
	i.nameRect = loadNameRect(s, 0);
	i.selectionRect = {obs_data_get_bool(s, "sel_rect_set"), obs_data_get_double(s, "sel_rect_x"),
			   obs_data_get_double(s, "sel_rect_y"), obs_data_get_double(s, "sel_rect_w"),
			   obs_data_get_double(s, "sel_rect_h")};
	for (int a = 1; a < kNameAreaCount; ++a) {
		auto k = static_cast<size_t>(a - 1);
		i.extraOn[k] = obs_data_get_bool(s, areaKey(a, "on").c_str());
		i.extra[k] = loadNameRect(s, a);
	}
	i.scope = std::strcmp(obs_data_get_string(s, "sel_scope"), "fixed") == 0 ? SelectionScope::Fixed
										   : SelectionScope::Full;
	i.audio = obs_data_get_bool(s, "audio_passthrough");
}

void saveInfo(const GameViewInfo &i, obs_data_t *s)
{
	obs_data_set_string(s, "player_uuid", i.playerUuid.c_str());
	obs_data_set_string(s, "player_name", i.playerName.c_str());
	obs_data_set_string(s, "player2_uuid", i.player2Uuid.c_str());
	obs_data_set_string(s, "player2_name", i.player2Name.c_str());
	obs_data_set_string(s, "spectator_uuid", i.spectatorUuid.c_str());
	obs_data_set_string(s, "spectator_name", i.spectatorName.c_str());
	obs_data_set_string(s, "view", feedKey(i.feed));
	saveNameRect(s, 0, i.nameRect);
	obs_data_set_bool(s, "sel_rect_set", i.selectionRect.set);
	obs_data_set_double(s, "sel_rect_x", i.selectionRect.x);
	obs_data_set_double(s, "sel_rect_y", i.selectionRect.y);
	obs_data_set_double(s, "sel_rect_w", i.selectionRect.w);
	obs_data_set_double(s, "sel_rect_h", i.selectionRect.h);
	for (int a = 1; a < kNameAreaCount; ++a) {
		auto k = static_cast<size_t>(a - 1);
		obs_data_set_bool(s, areaKey(a, "on").c_str(), i.extraOn[k]);
		saveNameRect(s, a, i.extra[k]);
	}
	obs_data_set_string(s, "sel_scope", i.scope == SelectionScope::Fixed ? "fixed" : "full");
	obs_data_set_bool(s, "audio_passthrough", i.audio);
}

void drawSolid(int x, int y, int w, int h)
{
	gs_effect_t *solid = obs_get_base_effect(OBS_EFFECT_SOLID);
	struct vec4 col;
	vec4_from_rgba(&col, kPanelRgba);
	gs_effect_set_vec4(gs_effect_get_param_by_name(solid, "color"), &col);
	gs_matrix_push();
	gs_matrix_translate3f(static_cast<float>(x), static_cast<float>(y), 0.0f);
	while (gs_effect_loop(solid, "Solid"))
		gs_draw_sprite(nullptr, 0, static_cast<uint32_t>(w), static_cast<uint32_t>(h));
	gs_matrix_pop();
}

// Makes a rectangle of the composite transparent: what is under the game frame in the scene shows
// there, never the game.
void clearRect(const PixelRect &r)
{
	gs_blend_function(GS_BLEND_ZERO, GS_BLEND_ZERO);
	drawSolid(r.x, r.y, r.w, r.h);
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
}

// Draws a texture stretched to a rectangle.
void drawTextureIn(gs_texture_t *tex, uint32_t tw, uint32_t th, const PixelRect &r)
{
	if (!tex || tw == 0 || th == 0)
		return;
	const double dw = r.w, dh = r.h, dx = r.x, dy = r.y;
	struct gs_rect sc = {r.x, r.y, r.w, r.h};
	gs_set_scissor_rect(&sc);
	gs_effect_t *def = obs_get_base_effect(OBS_EFFECT_DEFAULT);
	gs_effect_set_texture(gs_effect_get_param_by_name(def, "image"), tex);
	gs_matrix_push();
	gs_matrix_translate3f(static_cast<float>(dx), static_cast<float>(dy), 0.0f);
	while (gs_effect_loop(def, "Draw"))
		gs_draw_sprite(tex, 0, static_cast<uint32_t>(dw + 0.5), static_cast<uint32_t>(dh + 0.5));
	gs_matrix_pop();
	gs_set_scissor_rect(nullptr);
}

void drawCaption(TextureImage &card, const PixelRect &r, int frameH, double heightRatio = 1.0 / 24.0)
{
	gs_texture_t *t = card.texture();
	if (!t || card.width() == 0 || card.height() == 0)
		return;
	double h = std::min(r.h * 0.35, std::max(16.0, frameH * heightRatio));
	double w = h * card.width() / card.height();
	double maxW = r.w * 0.9;
	if (w > maxW) {
		h *= maxW / w;
		w = maxW;
	}
	PixelRect box{r.x + static_cast<int>((r.w - w) / 2), r.y + static_cast<int>((r.h - h) / 2),
		      std::max(1, static_cast<int>(w + 0.5)), std::max(1, static_cast<int>(h + 0.5))};
	drawTextureIn(t, card.width(), card.height(), box);
}

bool drawCoverMedia(obs_source_t *source, gs_texrender_t *&target, const PixelRect &r)
{
	if (!source)
		return false;
	const uint32_t w = obs_source_get_width(source), h = obs_source_get_height(source);
	if (!w || !h)
		return false;

	// Media sources can run their own color-conversion pass. Apply the clip only to the resulting texture.
	if (!target)
		target = gs_texrender_create(GS_BGRA, GS_ZS_NONE);
	if (!target)
		return false;
	gs_texrender_reset(target);
	if (!gs_texrender_begin(target, w, h))
		return false;
	struct vec4 clear;
	vec4_zero(&clear);
	gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
	gs_ortho(0.0f, float(w), 0.0f, float(h), -100.0f, 100.0f);
	obs_source_video_render(source);
	gs_texrender_end(target);
	gs_texture_t *tex = gs_texrender_get_texture(target);
	if (!tex)
		return false;

	const float scale = std::max(static_cast<float>(r.w) / w, static_cast<float>(r.h) / h);
	const float x = r.x + (r.w - w * scale) * 0.5f;
	const float y = r.y + (r.h - h * scale) * 0.5f;
	struct gs_rect clip = {r.x, r.y, r.w, r.h};
	gs_set_scissor_rect(&clip);
	gs_matrix_push();
	gs_matrix_translate3f(x, y, 0);
	gs_matrix_scale3f(scale, scale, 1);
	gs_effect_t *effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
	gs_effect_set_texture(gs_effect_get_param_by_name(effect, "image"), tex);
	while (gs_effect_loop(effect, "Draw"))
		gs_draw_sprite(tex, 0, w, h);
	gs_matrix_pop();
	gs_set_scissor_rect(nullptr);
	return true;
}

void drawSelectionCover(CoverMedia &media, gs_texrender_t *&target, const PixelRect &r, int frameH)
{
	media.requested = true;
	if (media.config.mode == CoverMode::Transparent) {
		clearRect(r);
		drawCaption(g_selCard, r, frameH);
		return;
	}
	// An opaque base protects the selection even if the file is missing, loading, or has alpha.
	drawSolid(r.x, r.y, r.w, r.h);
	const bool painted = drawCoverMedia(media.source, target, r);
	if (media.config.mode == CoverMode::BuiltIn)
		drawCaption(g_selCard, r, frameH, 0.13);
	else if (!painted)
		drawCaption(g_selCard, r, frameH);
}

const char *gvName(void *)
{
	return tl("公開用ゲーム映像（対戦配信）");
}

void gvUpdate(void *data, obs_data_t *settings)
{
	auto *v = static_cast<GameView *>(data);
	GameViewInfo info;
	loadInfo(info, settings);
	{
		std::lock_guard<std::mutex> lock(v->mtx);
		v->info = info;
		for (size_t i = 0; i < v->covers.size(); ++i)
			v->coverConfig[i] = coverConfig(settings, kCovers[i]);
	}
	Kit::get().manual.touch();
	// The lists follow a change of input without waiting for the timer.
	Kit::get().postToUi([] { SelectionService::get().refresh(); });
}

void *gvCreate(obs_data_t *settings, obs_source_t *source)
{
	auto *v = new GameView();
	v->self = source;
	v->selfId = uuidOf(source);
	migrateNamePresets(settings);
	gvUpdate(v, settings);
	return v;
}

void gvDestroy(void *data)
{
	auto *v = static_cast<GameView *>(data);
	Kit::get().checks.forget(v->selfId);
	for (auto &cover : v->covers)
		closeCover(cover);
	if (v->raw) {
		obs_source_remove_active_child(v->self, v->raw);
		obs_source_release(v->raw);
		v->raw = nullptr;
	}
	obs_enter_graphics();
	gs_texrender_destroy(v->rawTr);
	gs_texrender_destroy(v->compTr);
	gs_texrender_destroy(v->coverTr);
	obs_leave_graphics();
	delete v;
}

void gvDefaults(obs_data_t *s)
{
	obs_data_set_default_string(s, "view", "player");
	obs_data_set_default_string(s, "sel_scope", "full");
	for (const CoverFields &cover : kCovers)
		obs_data_set_default_string(s, cover.mode, "built_in");
	for (int a = 1; a < kNameAreaCount; ++a) {
		const NormRect &r = nameAreaDef(a).rect;
		obs_data_set_default_bool(s, areaKey(a, "on").c_str(), true);
		obs_data_set_default_bool(s, areaKey(a, "set").c_str(), true);
		obs_data_set_default_double(s, areaKey(a, "x").c_str(), r.x);
		obs_data_set_default_double(s, areaKey(a, "y").c_str(), r.y);
		obs_data_set_default_double(s, areaKey(a, "w").c_str(), r.w);
		obs_data_set_default_double(s, areaKey(a, "h").c_str(), r.h);
	}
	obs_data_set_default_bool(s, "audio_passthrough", true);
	obs_data_set_default_bool(s, "name_rect_set", false);
	obs_data_set_default_bool(s, "sel_rect_set", false);
}

uint32_t gvWidth(void *data)
{
	return static_cast<GameView *>(data)->w.load();
}

uint32_t gvHeight(void *data)
{
	return static_cast<GameView *>(data)->h.load();
}

// Graphics thread: resolve the raw source and restart media when the cover turns on.
void gvTick(void *data, float seconds)
{
	auto *v = static_cast<GameView *>(data);
	GameViewInfo info;
	std::array<CoverConfig, 2> covers;
	{
		std::lock_guard<std::mutex> lock(v->mtx);
		info = v->info;
		covers = v->coverConfig;
	}
	for (size_t i = 0; i < covers.size(); ++i)
		updateCover(v->covers[i], covers[i], kCovers[i], seconds);
	const std::string &wantUuid = info.feedUuid(info.feed);
	const std::string &wantName = info.feedName(info.feed);
	obs_source_t *cur = v->raw;
	bool keep = cur && !obs_source_removed(cur) && !wantUuid.empty() && uuidOf(cur) == wantUuid;
	if (!keep) {
		obs_source_t *next = nullptr;
		if (!wantUuid.empty() || !wantName.empty())
			next = findSource(wantUuid, wantName);
		if (next == v->self) {
			obs_source_release(next);
			next = nullptr;
		}
		if (next != cur || (cur && obs_source_removed(cur))) {
			if (cur) {
				obs_source_remove_active_child(v->self, cur);
				obs_source_release(cur);
			}
			if (next && !obs_source_add_active_child(v->self, next)) { // would create a loop
				obs_source_release(next);
				next = nullptr;
			}
			std::lock_guard<std::mutex> lock(v->mtx);
			v->raw = next;
		} else if (next) {
			obs_source_release(next);
		}
	}
	v->resolvedFor = wantUuid + "|" + wantName;
}

void gvEnumActive(void *data, obs_source_enum_proc_t cb, void *param)
{
	auto *v = static_cast<GameView *>(data);
	std::lock_guard<std::mutex> lock(v->mtx);
	if (v->raw)
		cb(v->self, v->raw, param);
}

bool gvAudioRender(void *data, uint64_t *ts_out, struct obs_source_audio_mix *out, uint32_t mixers, size_t channels,
		   size_t)
{
	auto *v = static_cast<GameView *>(data);
	obs_source_t *raw = nullptr;
	{
		std::lock_guard<std::mutex> lock(v->mtx);
		if (!v->info.audio || !v->raw)
			return false;
		raw = obs_source_get_ref(v->raw);
	}
	if (!raw)
		return false;
	bool ok = false;
	if (!obs_source_audio_pending(raw)) {
		uint64_t ts = obs_source_get_audio_timestamp(raw);
		if (ts) {
			struct obs_source_audio_mix child;
			obs_source_get_audio_mix(raw, &child);
			for (size_t mix = 0; mix < MAX_AUDIO_MIXES; ++mix) {
				if ((mixers & (1u << mix)) == 0)
					continue;
				for (size_t ch = 0; ch < channels; ++ch)
					std::memcpy(out->output[mix].data[ch], child.output[mix].data[ch],
						    AUDIO_OUTPUT_FRAMES * sizeof(float));
			}
			*ts_out = ts;
			ok = true;
		}
	}
	obs_source_release(raw);
	return ok;
}

void gvRender(void *data, gs_effect_t *)
{
	auto *v = static_cast<GameView *>(data);
	Kit &kit = Kit::get();
	const RenderOverride *ov = g_override;
	uint64_t gen = kit.manual.generation();
	ManualState st = ov ? ov->state : kit.manual.get();
	bool loaded = kit.collectionLoaded.load();

	GameViewInfo info;
	{
		std::lock_guard<std::mutex> lock(v->mtx);
		info = v->info;
	}
	obs_source_t *raw = v->raw;
	uint32_t rw = raw ? obs_source_get_width(raw) : 0, rh = raw ? obs_source_get_height(raw) : 0;
	bool valid = raw && rw > 0 && rh > 0 && obs_source_enabled(raw);
	if (valid) {
		v->w = rw;
		v->h = rh;
	}
	const int W = static_cast<int>(v->w.load()), H = static_cast<int>(v->h.load());

	RenderInputs in;
	in.state = st;
	if (!loaded)
		in.hold = true; // protect until the collection's saved state is applied
	in.inputValid = valid;
	in.width = W;
	in.height = H;
	in.nameRect = info.nameRect;
	for (int a = 1; a < kNameAreaCount; ++a)
		if (info.areaOn(a))
			in.extraNameRects.push_back(info.area(a));
	in.scope = ov && ov->scope ? *ov->scope : info.scope;
	in.selectionRect = info.selectionRect;
	RenderPlan plan = planRender(in);

	if (!v->compTr)
		v->compTr = gs_texrender_create(GS_BGRA, GS_ZS_NONE);
	if (!v->rawTr)
		v->rawTr = gs_texrender_create(GS_BGRA, GS_ZS_NONE);

	const bool prevSrgb = gs_framebuffer_srgb_enabled();
	gs_enable_framebuffer_srgb(false);
	gs_blend_state_push();

	// 1) Raw frame.
	gs_texture_t *rawTex = nullptr;
	if (valid) {
		gs_texrender_reset(v->rawTr);
		if (gs_texrender_begin(v->rawTr, rw, rh)) {
			struct vec4 clear;
			vec4_zero(&clear);
			gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
			gs_ortho(0.0f, float(rw), 0.0f, float(rh), -100.0f, 100.0f);
			gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
			obs_source_video_render(raw);
			gs_texrender_end(v->rawTr);
			rawTex = gs_texrender_get_texture(v->rawTr);
		}
	}
	// 2) Composite.
	gs_texrender_reset(v->compTr);
	if (gs_texrender_begin(v->compTr, W, H)) {
		struct vec4 clear;
		vec4_zero(&clear);
		clear.w = 1.0f;
		gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
		gs_ortho(0.0f, float(W), 0.0f, float(H), -100.0f, 100.0f);
		if (rawTex) {
			std::vector<const RenderLayer *> mosaics;
			for (const auto &l : plan.layers)
				if (l.kind == RenderLayer::Kind::Mosaic)
					mosaics.push_back(&l);
			gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
			gs_effect_t *eff = g_mosaic ? g_mosaic : obs_get_base_effect(OBS_EFFECT_DEFAULT);
			gs_effect_set_texture(gs_effect_get_param_by_name(eff, "image"), rawTex);
			if (g_mosaic) {
				struct vec2 size;
				vec2_set(&size, float(W), float(H));
				gs_effect_set_vec2(gs_effect_get_param_by_name(eff, "tex_size"), &size);
				// OBS validates every uniform even on the first, unmasked pass.
				struct vec4 empty;
				vec4_zero(&empty);
				gs_effect_set_vec4(gs_effect_get_param_by_name(eff, "mosaic_rect"), &empty);
				gs_effect_set_float(gs_effect_get_param_by_name(eff, "block"), 1.0f);
				gs_effect_set_float(gs_effect_get_param_by_name(eff, "enabled"), 0.0f);
			}
			while (gs_effect_loop(eff, "Draw"))
				gs_draw_sprite(rawTex, 0, static_cast<uint32_t>(W), static_cast<uint32_t>(H));
			// Each name area is drawn again through the mosaic, only inside its own rectangle.
			for (const RenderLayer *m : mosaics) {
				const PixelRect &r = m->rect;
				if (!g_mosaic) { // the effect failed to load: never show the name field
					drawSolid(r.x, r.y, r.w, r.h);
					continue;
				}
				gs_effect_set_texture(gs_effect_get_param_by_name(eff, "image"), rawTex);
				struct vec4 rect;
				vec4_set(&rect, float(r.x), float(r.y), float(r.w), float(r.h));
				gs_effect_set_vec4(gs_effect_get_param_by_name(eff, "mosaic_rect"), &rect);
				gs_effect_set_float(gs_effect_get_param_by_name(eff, "block"), float(mosaicBlockSize(r, H)));
				gs_effect_set_float(gs_effect_get_param_by_name(eff, "enabled"), 1.0f);
				gs_matrix_push();
				gs_matrix_translate3f(float(r.x), float(r.y), 0.0f);
				while (gs_effect_loop(eff, "Draw"))
					gs_draw_sprite_subregion(rawTex, 0, static_cast<uint32_t>(r.x), static_cast<uint32_t>(r.y),
								 static_cast<uint32_t>(r.w), static_cast<uint32_t>(r.h));
				gs_matrix_pop();
			}
		}
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
		for (const auto &l : plan.layers) {
			if (l.kind == RenderLayer::Kind::SelectionCover) {
				const bool fixed = in.scope == SelectionScope::Fixed && !plan.selectionRectUnset;
				drawSelectionCover(v->covers[fixed ? 1 : 0], v->coverTr, l.rect, H);
			} else if (l.kind == RenderLayer::Kind::FullCover) {
				clearRect(PixelRect{0, 0, W, H});
				drawCaption(l.caption == "input_lost" ? g_waitCard : g_hideCard, PixelRect{0, 0, W, H}, H);
			}
		}
		gs_texrender_end(v->compTr);
	}
	gs_blend_state_pop();

	// 3) Output.
	gs_texture_t *comp = gs_texrender_get_texture(v->compTr);
	if (comp) {
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
		gs_effect_t *def = obs_get_base_effect(OBS_EFFECT_DEFAULT);
		gs_effect_set_texture(gs_effect_get_param_by_name(def, "image"), comp);
		while (gs_effect_loop(def, "Draw"))
			gs_draw_sprite(comp, 0, static_cast<uint32_t>(W), static_cast<uint32_t>(H));
		gs_blend_state_pop();
	}
	gs_enable_framebuffer_srgb(prevSrgb);

	const std::string wantKey = info.feedUuid(info.feed) + "|" + info.feedName(info.feed);
	// A frame drawn before the next tick re-resolved a changed input is not reported.
	if (!ov && loaded && wantKey == v->resolvedFor) {
		RenderedReport r;
		r.generation = gen;
		r.state = st;
		r.inputValid = valid;
		r.nameRectUnset = plan.nameRectUnset;
		r.selectionRectUnset = plan.selectionRectUnset;
		r.selectionCoversName = plan.selectionCoversName;
		kit.checks.report(v->selfId, r);
	}
}

void addCoverProperties(obs_properties_t *props, const CoverFields &keys, const char *label)
{
	obs_properties_t *group = obs_properties_create();
	obs_property_t *mode = obs_properties_add_list(group, keys.mode, tl("表示する素材"), OBS_COMBO_TYPE_LIST,
						       OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(mode, tl("標準のループ動画"), "built_in");
	obs_property_list_add_string(mode, tl("画像ファイル"), "image");
	obs_property_list_add_string(mode, tl("動画ファイル（ループ）"), "video");
	obs_property_list_add_string(mode, tl("透明＋選択中の表示"), "transparent");
	obs_properties_add_path(group, keys.image, tl("カバー画像"), OBS_PATH_FILE,
				tl("画像 (*.png *.jpg *.jpeg *.bmp *.webp)"), nullptr);
	obs_properties_add_path(group, keys.video, tl("カバー動画"), OBS_PATH_FILE,
				tl("動画 (*.mp4 *.mov *.mkv *.webm *.m4v *.avi)"), nullptr);
	obs_property_set_modified_callback2(
		mode,
		[](void *data, obs_properties_t *properties, obs_property_t *, obs_data_t *settings) {
			const auto &fields = *static_cast<const CoverFields *>(data);
			const CoverMode selected = coverConfig(settings, fields).mode;
			obs_property_set_visible(obs_properties_get(properties, fields.image), selected == CoverMode::Image);
			obs_property_set_visible(obs_properties_get(properties, fields.video), selected == CoverMode::Video);
			return true;
		},
		const_cast<CoverFields *>(&keys));
	obs_properties_add_group(props, keys.group, label, OBS_GROUP_NORMAL, group);
}

obs_properties_t *gvProperties(void *)
{
	obs_properties_t *props = obs_properties_create();
	obs_properties_add_text(props, "help", tl("入力映像・名前モザイク・選択カバーは［設定・テスト］で設定します。"),
				OBS_TEXT_INFO);
	obs_property_t *view =
		obs_properties_add_list(props, "view", tl("配信に使う映像"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	for (Feed f : {Feed::Player, Feed::Player2, Feed::Spectator})
		obs_property_list_add_string(view, feedLabel(f), feedKey(f));
	obs_property_t *scope =
		obs_properties_add_list(props, "sel_scope", tl("隠す範囲"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(scope, tl("ゲーム枠全体"), "full");
	obs_property_list_add_string(scope, tl("技選択欄だけ"), "fixed");
	addCoverProperties(props, kCovers[0], tl("ゲーム枠全体のカバー"));
	addCoverProperties(props, kCovers[1], tl("技選択欄のカバー"));
	obs_properties_add_bool(props, "audio_passthrough", tl("元映像の音声をこのソースから出す"));
	return props;
}

} // namespace

void setRenderOverride(const RenderOverride *ov)
{
	g_override = ov;
}

void initCoverImages()
{
	g_selCard.set(theme::paintSelectionCaption(tl("選択中")));
	g_hideCard.set(theme::paintCaption(tl("ゲーム画面を隠しています")));
	g_waitCard.set(theme::paintCaption(tl("映像確認中")));
	char *path = obs_module_file("effects/pbk-mosaic.effect");
	obs_enter_graphics();
	if (path) {
		char *err = nullptr;
		g_mosaic = gs_effect_create_from_file(path, &err);
		if (!g_mosaic)
			blog(LOG_ERROR, "[obs-champions-battle-broadcast-kit] mosaic effect failed: %s (name field falls back to a solid cover)",
			     err ? err : "unknown");
		bfree(err);
	}
	obs_leave_graphics();
	bfree(path);
}

void releaseGameViewResources()
{
	obs_enter_graphics();
	gs_effect_destroy(g_mosaic);
	g_mosaic = nullptr;
	g_selCard.destroy();
	g_hideCard.destroy();
	g_waitCard.destroy();
	obs_leave_graphics();
}

GameViewInfo readGameView(obs_source_t *src)
{
	GameViewInfo i;
	obs_data_t *s = obs_source_get_settings(src);
	loadInfo(i, s);
	obs_data_release(s);
	return i;
}

void writeGameView(obs_source_t *src, const GameViewInfo &info)
{
	obs_data_t *s = obs_data_create();
	saveInfo(info, s);
	obs_source_update(src, s);
	obs_data_release(s);
}

obs_source_t *gameViewRawSource(obs_source_t *src)
{
	GameViewInfo i = readGameView(src);
	return findSource(i.feedUuid(i.feed), i.feedName(i.feed));
}

const char *feedKey(Feed f)
{
	return f == Feed::Player2 ? "player2" : f == Feed::Spectator ? "spectator" : "player";
}

const char *feedLabel(Feed f)
{
	return f == Feed::Player2 ? tl("右の選手の画面") : f == Feed::Spectator ? tl("観戦の画面") : tl("左の選手の画面（ゲームの映像）");
}

void registerGameViewSource()
{
	struct obs_source_info info = {};
	info.id = kGameViewId;
	info.type = OBS_SOURCE_TYPE_INPUT;
	// Composite sources provide audio through audio_render and must not set OBS_SOURCE_AUDIO.
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_COMPOSITE;
	info.get_name = gvName;
	info.create = gvCreate;
	info.destroy = gvDestroy;
	info.update = gvUpdate;
	info.get_defaults = gvDefaults;
	info.get_properties = gvProperties;
	info.get_width = gvWidth;
	info.get_height = gvHeight;
	info.video_tick = gvTick;
	info.video_render = gvRender;
	info.enum_active_sources = gvEnumActive;
	info.audio_render = gvAudioRender;
	info.icon_type = OBS_ICON_TYPE_GAME_CAPTURE;
	obs_register_source(&info);
}

} // namespace pbk
