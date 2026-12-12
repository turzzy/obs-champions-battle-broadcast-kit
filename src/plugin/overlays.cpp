#include "overlays.hpp"
#include "../core/i18n.hpp"

#include "kit.hpp"
#include "obs-util.hpp"
#include "theme.hpp"

#include <obs-module.h>
#include <util/platform.h>

#include <QImageReader>
#include <QTime>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <mutex>
#include <set>

namespace pbk {

namespace {

enum class OverlayKind { Scoreboard, Title, Counter, Record, Clock };
enum class ClockDisplay { Elapsed, LocalTime };

constexpr char kClockDisplayKey[] = "clock_display";
constexpr char kClockElapsed[] = "elapsed";
constexpr char kClockLocalTime[] = "local_time";

struct Overlay {
	OverlayKind kind;
	obs_source_t *self = nullptr;
	TextureImage image;
	std::atomic<uint32_t> w{1}, h{1};
	std::mutex mtx;
	std::string title, conditions, counterName;
	int counterValue = 0;
	std::atomic<ClockDisplay> clockDisplay{ClockDisplay::Elapsed};
	std::string shown; // Clock: the text painted last
	theme::Style style;
	std::string styleImagePath; // background image of `style` (loaded again only when the path changes)
};

std::mutex g_regMtx;
std::set<Overlay *> g_overlays;

std::mutex g_clockMtx;
ChallengeClock g_clock;
std::string g_clockPath;

int64_t nowWallMs()
{
	using namespace std::chrono;
	return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

std::string displayedClockText(const Overlay &overlay)
{
	if (overlay.clockDisplay.load() == ClockDisplay::LocalTime)
		return QTime::currentTime().toString(QStringLiteral("HH:mm:ss")).toStdString();
	return challengeClockText();
}

void repaint(Overlay *o)
{
	int w = static_cast<int>(o->w.load()), h = static_cast<int>(o->h.load());
	theme::Style st;
	{
		std::lock_guard<std::mutex> lock(o->mtx);
		st = o->style;
	}
	QImage img;
	switch (o->kind) {
	case OverlayKind::Scoreboard:
		img = theme::paintScoreboard(Kit::get().station(), w, h, st);
		break;
	case OverlayKind::Title: {
		std::lock_guard<std::mutex> lock(o->mtx);
		img = theme::paintTitle(QString::fromStdString(o->title), QString::fromStdString(o->conditions), w, h, st);
		break;
	}
	case OverlayKind::Counter: {
		std::lock_guard<std::mutex> lock(o->mtx);
		img = theme::paintCounter(QString::fromStdString(o->counterName), o->counterValue, w, h, st);
		break;
	}
	case OverlayKind::Record: {
		// Before the first 「本日の集計を開始」 (or before the DB answered) the source shows 0勝0敗.
		auto s = Kit::get().recordState(uuidOf(o->self));
		img = theme::paintRecord(QString::fromStdString(s ? s->text() : std::string(tl("0勝 0敗"))), w, h, st);
		break;
	}
	case OverlayKind::Clock: {
		std::string t = displayedClockText(*o);
		{
			std::lock_guard<std::mutex> lock(o->mtx);
			o->shown = t;
		}
		img = theme::paintRecord(QString::fromStdString(t), w, h, st);
		break;
	}
	}
	o->image.set(img);
}

// ---- 見た目 (font, colours, background, border) in every part's properties

const char *defaultFace()
{
#if defined(__APPLE__)
	return "Hiragino Sans";
#elif defined(_WIN32)
	return "Yu Gothic UI";
#else
	return "Noto Sans CJK JP";
#endif
}

// OBS stores colours as 0xAABBGGRR.
long long obsColor(const QColor &c)
{
	return (static_cast<long long>(c.alpha()) << 24) | (c.blue() << 16) | (c.green() << 8) | c.red();
}

QColor qtColor(long long v, bool opaque)
{
	const auto u = static_cast<uint32_t>(v);
	return QColor(u & 0xFF, (u >> 8) & 0xFF, (u >> 16) & 0xFF, opaque ? 255 : (u >> 24) & 0xFF);
}

void styleDefaults(obs_data_t *s)
{
	const theme::Style d;
	obs_data_t *f = obs_data_create();
	obs_data_set_string(f, "face", defaultFace());
	obs_data_set_string(f, "style", "Regular");
	obs_data_set_int(f, "size", 48);
	obs_data_set_int(f, "flags", 0);
	obs_data_set_default_obj(s, "style_font", f);
	obs_data_release(f);
	obs_data_t *nf = obs_data_create();
	obs_data_set_string(nf, "face", d.numberFace.toUtf8().constData());
	obs_data_set_string(nf, "style", theme::defaultNumberStyle().toUtf8().constData());
	obs_data_set_int(nf, "size", 48);
	obs_data_set_int(nf, "flags", OBS_FONT_BOLD | OBS_FONT_ITALIC);
	obs_data_set_default_obj(s, "style_number_font", nf);
	obs_data_release(nf);
	obs_data_set_default_bool(s, "style_shadow", d.shadow);
	obs_data_set_default_int(s, "style_scale", d.scalePercent);
	obs_data_set_default_int(s, "style_text_color", obsColor(d.text));
	obs_data_set_default_int(s, "style_sub_color", obsColor(d.sub));
	obs_data_set_default_int(s, "style_value_color", obsColor(d.value));
	obs_data_set_default_bool(s, "style_number_italic", d.numberItalic);
	obs_data_set_default_int(s, "style_edge_color", obsColor(d.edge));
	obs_data_set_default_int(s, "style_edge_width", d.edgeWidth);
	obs_data_set_default_int(s, "style_bg_color", obsColor(d.background));
	obs_data_set_default_int(s, "style_bg_color2", obsColor(d.background2));
	obs_data_set_default_int(s, "style_right_color", obsColor(d.rightBackground));
	obs_data_set_default_int(s, "style_right_color2", obsColor(d.rightBackground2));
	obs_data_set_default_bool(s, "style_stripe", d.stripe);
	obs_data_set_default_string(s, "style_bg_image", "");
	obs_data_set_default_int(s, "style_border_color", obsColor(d.border));
	obs_data_set_default_int(s, "style_border_width", d.borderWidth);
	obs_data_set_default_int(s, "style_radius", d.radius);
}

// Which text colours a part uses; kSides: the match card's two halves.
enum StyleColors { kText = 1, kSub = 2, kValue = 4, kSides = 8 };

// Weight of the number font from the style the font picker shows ("Heavy Italic", "W6", "Bold" ...).
int weightOf(const QString &style, bool boldFlag)
{
	const QString x = style.toLower();
	if (x.contains("black") || x.contains("heavy") || x.contains("w8") || x.contains("w9") || x.contains("extrabold"))
		return 900;
	if (x.contains("bold") || x.contains("w6") || x.contains("w7"))
		return 700;
	if (x.contains("medium") || x.contains("demi") || x.contains("semi") || x.contains("w5"))
		return 600;
	return boldFlag ? 700 : 400;
}

void addStyleProps(obs_properties_t *p, int colors)
{
	obs_properties_t *g = obs_properties_create();
	obs_properties_add_text(
		g, "style_help",
		tl("文字サイズはソースの高さに連動します。［文字の大きさ］で調整し、［既定値］で初期設定に戻せます。"),
		OBS_TEXT_INFO);
	obs_properties_add_font(g, "style_font", tl("フォント"));
	obs_properties_add_int_slider(g, "style_scale", tl("文字の大きさ（%）"), 50, 200, 5);
	if (colors & kText)
		obs_properties_add_color(g, "style_text_color", tl("文字の色"));
	if (colors & kSub)
		obs_properties_add_color(g, "style_sub_color", tl("補助の文字の色"));
	if (colors & kValue) {
		obs_properties_add_font(g, "style_number_font", tl("数字のフォント"));
		obs_properties_add_color(g, "style_value_color", tl("数字の色"));
		obs_properties_add_bool(g, "style_number_italic", tl("数字を斜体にする"));
		obs_properties_add_bool(g, "style_shadow", tl("数字に影を付ける"));
	}
	obs_properties_add_int(g, "style_edge_width", tl("文字の縁取りの太さ（0で縁取りなし）"), 0, 20, 1);
	obs_properties_add_color_alpha(g, "style_edge_color", tl("文字の縁取りの色"));
	obs_properties_add_color_alpha(g, "style_bg_color",
				       colors & kSides ? tl("左の選手の背景の色（左端）") : tl("背景の色（左端）"));
	obs_properties_add_color_alpha(g, "style_bg_color2",
				       colors & kSides ? tl("左の選手の背景の色（中央側）")
						       : tl("背景の色（右端。左端と同じなら単色、両方を透明にすると文字だけ）"));
	if (colors & kSides) {
		obs_properties_add_color_alpha(g, "style_right_color", tl("右の選手の背景の色（右端）"));
		obs_properties_add_color_alpha(g, "style_right_color2", tl("右の選手の背景の色（中央側）"));
	}
	obs_properties_add_bool(g, "style_stripe", tl("斜めの光の帯"));
	obs_properties_add_path(g, "style_bg_image", tl("背景画像（任意）"), OBS_PATH_FILE,
				tl("画像 (*.png *.jpg *.jpeg *.bmp *.gif *.webp)"), nullptr);
	obs_properties_add_int(g, "style_border_width", tl("枠の太さ（0で枠なし）"), 0, 40, 1);
	obs_properties_add_color_alpha(g, "style_border_color", tl("枠の色"));
	obs_properties_add_int(g, "style_radius", tl("角の丸み"), 0, 200, 1);
	obs_properties_add_group(p, "style", tl("見た目"), OBS_GROUP_NORMAL, g);
}

// Reads the look from the settings; the background image is loaded again only when its path changed.
void readStyle(Overlay *o, obs_data_t *s)
{
	theme::Style st;
	obs_data_t *f = obs_data_get_obj(s, "style_font");
	if (f) {
		st.face = QString::fromUtf8(obs_data_get_string(f, "face"));
		const long long flags = obs_data_get_int(f, "flags");
		st.bold = (flags & OBS_FONT_BOLD) != 0;
		st.italic = (flags & OBS_FONT_ITALIC) != 0;
		obs_data_release(f);
	}
	st.scalePercent = static_cast<int>(std::clamp<long long>(obs_data_get_int(s, "style_scale"), 50, 200));
	st.text = qtColor(obs_data_get_int(s, "style_text_color"), true);
	st.sub = qtColor(obs_data_get_int(s, "style_sub_color"), true);
	st.value = qtColor(obs_data_get_int(s, "style_value_color"), true);
	st.numberItalic = obs_data_get_bool(s, "style_number_italic");
	if (obs_data_t *nf = obs_data_get_obj(s, "style_number_font")) {
		st.numberFace = QString::fromUtf8(obs_data_get_string(nf, "face"));
		st.numberWeight = weightOf(QString::fromUtf8(obs_data_get_string(nf, "style")),
					   (obs_data_get_int(nf, "flags") & OBS_FONT_BOLD) != 0);
		if (obs_data_get_int(nf, "flags") & OBS_FONT_ITALIC)
			st.numberItalic = true;
		obs_data_release(nf);
	}
	st.shadow = obs_data_get_bool(s, "style_shadow");
	st.background2 = qtColor(obs_data_get_int(s, "style_bg_color2"), false);
	st.rightBackground = qtColor(obs_data_get_int(s, "style_right_color"), false);
	st.rightBackground2 = qtColor(obs_data_get_int(s, "style_right_color2"), false);
	st.stripe = obs_data_get_bool(s, "style_stripe");
	st.edge = qtColor(obs_data_get_int(s, "style_edge_color"), false);
	st.edgeWidth = static_cast<int>(std::clamp<long long>(obs_data_get_int(s, "style_edge_width"), 0, 20));
	st.background = qtColor(obs_data_get_int(s, "style_bg_color"), false);
	st.border = qtColor(obs_data_get_int(s, "style_border_color"), false);
	st.borderWidth = static_cast<int>(std::clamp<long long>(obs_data_get_int(s, "style_border_width"), 0, 40));
	st.radius = static_cast<int>(std::clamp<long long>(obs_data_get_int(s, "style_radius"), 0, 200));
	const std::string path = obs_data_get_string(s, "style_bg_image");
	std::lock_guard<std::mutex> lock(o->mtx);
	if (path == o->styleImagePath) {
		st.backgroundImage = o->style.backgroundImage;
	} else if (!path.empty()) {
		QImageReader r(QString::fromStdString(path));
		r.setAutoTransform(true);
		st.backgroundImage = r.read();
		if (st.backgroundImage.isNull())
			blog(LOG_WARNING, "[obs-champions-battle-broadcast-kit] background image could not be read: %s",
			     r.errorString().toUtf8().constData());
	}
	o->styleImagePath = path;
	o->style = st;
}

// Every frame: the clock repaints only when the shown second changes.
void ovTick(void *data, float)
{
	auto *o = static_cast<Overlay *>(data);
	if (o->kind != OverlayKind::Clock)
		return;
	std::string t = displayedClockText(*o);
	{
		std::lock_guard<std::mutex> lock(o->mtx);
		if (t == o->shown)
			return;
	}
	repaint(o);
}

void ovUpdate(void *data, obs_data_t *s)
{
	auto *o = static_cast<Overlay *>(data);
	o->w = static_cast<uint32_t>(std::clamp<long long>(obs_data_get_int(s, "width"), 16, 7680));
	o->h = static_cast<uint32_t>(std::clamp<long long>(obs_data_get_int(s, "height"), 16, 4320));
	if (o->kind == OverlayKind::Clock)
		o->clockDisplay = std::strcmp(obs_data_get_string(s, kClockDisplayKey), kClockLocalTime) == 0
					  ? ClockDisplay::LocalTime
					  : ClockDisplay::Elapsed;
	{
		std::lock_guard<std::mutex> lock(o->mtx);
		o->title = obs_data_get_string(s, "title");
		o->conditions = obs_data_get_string(s, "conditions");
		o->counterName = obs_data_get_string(s, "counter_name");
		long long v = obs_data_get_int(s, "counter_value");
		o->counterValue = counterValueValid(v) ? static_cast<int>(v) : 0;
	}
	readStyle(o, s);
	repaint(o);
}

template<OverlayKind K> void *ovCreate(obs_data_t *s, obs_source_t *src)
{
	auto *o = new Overlay();
	o->kind = K;
	o->self = src;
	ovUpdate(o, s);
	if (K == OverlayKind::Record)
		Kit::get().loadRecord(uuidOf(src));
	std::lock_guard<std::mutex> lock(g_regMtx);
	g_overlays.insert(o);
	return o;
}

void ovDestroy(void *data)
{
	auto *o = static_cast<Overlay *>(data);
	{
		std::lock_guard<std::mutex> lock(g_regMtx);
		g_overlays.erase(o);
	}
	obs_enter_graphics();
	o->image.destroy();
	obs_leave_graphics();
	delete o;
}

uint32_t ovWidth(void *data)
{
	return static_cast<Overlay *>(data)->w.load();
}

uint32_t ovHeight(void *data)
{
	return static_cast<Overlay *>(data)->h.load();
}

void ovRender(void *data, gs_effect_t *)
{
	auto *o = static_cast<Overlay *>(data);
	gs_texture_t *tex = o->image.texture();
	if (!tex)
		return;
	const bool prevSrgb = gs_framebuffer_srgb_enabled();
	gs_enable_framebuffer_srgb(false);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	gs_effect_t *def = obs_get_base_effect(OBS_EFFECT_DEFAULT);
	gs_effect_set_texture(gs_effect_get_param_by_name(def, "image"), tex);
	while (gs_effect_loop(def, "Draw"))
		gs_draw_sprite(tex, 0, o->w.load(), o->h.load());
	gs_blend_state_pop();
	gs_enable_framebuffer_srgb(prevSrgb);
}

void scoreDefaults(obs_data_t *s)
{
	styleDefaults(s);
	obs_data_set_default_int(s, "width", 1872);
	obs_data_set_default_int(s, "height", 72);
}

void titleDefaults(obs_data_t *s)
{
	styleDefaults(s);
	obs_data_set_default_int(s, "width", 1544);
	obs_data_set_default_int(s, "height", 64);
}

void counterDefaults(obs_data_t *s)
{
	styleDefaults(s);
	obs_data_set_default_int(s, "width", kDefaultCounterWidth);
	obs_data_set_default_int(s, "height", 64);
	obs_data_set_default_string(s, "counter_name", tl("カウンター"));
	obs_data_set_default_int(s, "counter_value", 0);
}

void clockDefaults(obs_data_t *s)
{
	styleDefaults(s);
	obs_data_set_default_string(s, kClockDisplayKey, kClockElapsed);
	obs_data_set_default_int(s, "width", kDefaultClockWidth);
	obs_data_set_default_int(s, "height", 64);
}

obs_properties_t *clockProps(void *)
{
	obs_properties_t *p = obs_properties_create();
	obs_property_t *display = obs_properties_add_list(p, kClockDisplayKey, tl("表示モード"), OBS_COMBO_TYPE_LIST,
							  OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(display, tl("RTAタイマー（経過時間）"), kClockElapsed);
	obs_property_list_add_string(display, tl("時計（現在時刻）"), kClockLocalTime);
	obs_properties_add_text(p, "help",
				tl("経過時間は［個人配信］で操作します。時計は PC の現在時刻を24時間表示します。"),
				OBS_TEXT_INFO);
	obs_properties_add_int(p, "width", tl("幅"), 16, 7680, 1);
	obs_properties_add_int(p, "height", tl("高さ"), 16, 4320, 1);
	addStyleProps(p, kValue);
	return p;
}

void recordDefaults(obs_data_t *s)
{
	styleDefaults(s);
	obs_data_set_default_int(s, "width", kDefaultRecordWidth);
	obs_data_set_default_int(s, "height", 64);
}

obs_properties_t *recordProps(void *)
{
	obs_properties_t *p = obs_properties_create();
	obs_properties_add_text(p, "help", tl("勝敗は［個人配信］またはホットキーで記録・訂正できます。"),
				OBS_TEXT_INFO);
	obs_properties_add_int(p, "width", tl("幅"), 16, 7680, 1);
	obs_properties_add_int(p, "height", tl("高さ"), 16, 4320, 1);
	addStyleProps(p, kValue);
	return p;
}

void addSize(obs_properties_t *p)
{
	obs_properties_add_int(p, "width", tl("幅"), 16, 7680, 1);
	obs_properties_add_int(p, "height", tl("高さ"), 16, 4320, 1);
}

obs_properties_t *scoreProps(void *)
{
	obs_properties_t *p = obs_properties_create();
	obs_properties_add_text(p, "help", tl("［大会運営］で開始した試合を表示します。"), OBS_TEXT_INFO);
	addSize(p);
	addStyleProps(p, kText | kSub | kValue | kSides);
	return p;
}

obs_properties_t *titleProps(void *)
{
	obs_properties_t *p = obs_properties_create();
	obs_properties_add_text(p, "title", tl("企画名"), OBS_TEXT_DEFAULT);
	obs_properties_add_text(p, "conditions", tl("条件文"), OBS_TEXT_DEFAULT);
	addSize(p);
	addStyleProps(p, kText | kSub);
	return p;
}

obs_properties_t *counterProps(void *)
{
	obs_properties_t *p = obs_properties_create();
	obs_properties_add_text(p, "counter_name", tl("カウンター名"), OBS_TEXT_DEFAULT);
	obs_properties_add_int(p, "counter_value", tl("値"), 0, kCounterMax, 1);
	addSize(p);
	addStyleProps(p, kSub | kValue);
	return p;
}

void registerOne(const char *id, const char *(*name)(void *), void *(*create)(obs_data_t *, obs_source_t *),
		 void (*defaults)(obs_data_t *), obs_properties_t *(*props)(void *))
{
	struct obs_source_info info = {};
	info.id = id;
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
	info.get_name = name;
	info.create = create;
	info.destroy = ovDestroy;
	info.update = ovUpdate;
	info.get_defaults = defaults;
	info.get_properties = props;
	info.get_width = ovWidth;
	info.get_height = ovHeight;
	info.video_render = ovRender;
	info.video_tick = ovTick;
	info.icon_type = OBS_ICON_TYPE_TEXT;
	obs_register_source(&info);
}

} // namespace

void registerOverlaySources()
{
	registerOne(
		kScoreboardId, [](void *) { return tl("対戦カード（対戦配信）"); }, ovCreate<OverlayKind::Scoreboard>,
		scoreDefaults, scoreProps);
	registerOne(
		kTitleId, [](void *) { return tl("企画名・条件（対戦配信）"); }, ovCreate<OverlayKind::Title>, titleDefaults,
		titleProps);
	registerOne(
		kCounterId, [](void *) { return tl("カウンター（対戦配信）"); }, ovCreate<OverlayKind::Counter>,
		counterDefaults, counterProps);
	registerOne(
		kRecordId, [](void *) { return tl("今日の勝敗（対戦配信）"); }, ovCreate<OverlayKind::Record>,
		recordDefaults, recordProps);
	registerOne(
		kClockId, [](void *) { return tl("RTAタイマー（対戦配信）"); }, ovCreate<OverlayKind::Clock>, clockDefaults,
		clockProps);
}

void loadChallengeClock()
{
	char *path = obs_module_config_path("challenge-clock.json");
	std::lock_guard<std::mutex> lock(g_clockMtx);
	g_clockPath = path ? path : "";
	bfree(path);
	g_clock = ChallengeClock();
	if (g_clockPath.empty())
		return;
	char *text = os_quick_read_utf8_file(g_clockPath.c_str());
	if (text) {
		if (auto c = ChallengeClock::fromJson(text))
			g_clock = *c;
		else
			blog(LOG_WARNING, "[obs-champions-battle-broadcast-kit] challenge clock file unreadable; starting stopped at 0");
		bfree(text);
	}
}

ChallengeClock challengeClock()
{
	std::lock_guard<std::mutex> lock(g_clockMtx);
	return g_clock;
}

std::string challengeClockText()
{
	std::lock_guard<std::mutex> lock(g_clockMtx);
	return formatClock(g_clock.elapsedMs(nowWallMs()));
}

bool changeChallengeClock(const std::function<void(ChallengeClock &, int64_t)> &change)
{
	bool saved = false;
	{
		std::lock_guard<std::mutex> lock(g_clockMtx);
		change(g_clock, nowWallMs());
		if (!g_clockPath.empty()) {
			char *dir = obs_module_config_path("");
			if (dir)
				os_mkdirs(dir);
			bfree(dir);
			std::string json = g_clock.toJson();
			saved = os_quick_write_utf8_file_safe(g_clockPath.c_str(), json.c_str(), json.size(), false, "tmp",
							      nullptr);
		}
	}
	std::lock_guard<std::mutex> lock(g_regMtx);
	for (Overlay *o : g_overlays)
		if (o->kind == OverlayKind::Clock && o->clockDisplay.load() == ClockDisplay::Elapsed)
			repaint(o);
	return saved;
}

void refreshRecords()
{
	std::lock_guard<std::mutex> lock(g_regMtx);
	for (Overlay *o : g_overlays)
		if (o->kind == OverlayKind::Record)
			repaint(o);
}

void refreshScoreboards()
{
	std::lock_guard<std::mutex> lock(g_regMtx);
	for (Overlay *o : g_overlays)
		if (o->kind == OverlayKind::Scoreboard)
			repaint(o);
}

CounterInfo readCounter(obs_source_t *src)
{
	CounterInfo c;
	obs_data_t *s = obs_source_get_settings(src);
	c.name = obs_data_get_string(s, "counter_name");
	long long v = obs_data_get_int(s, "counter_value");
	c.value = counterValueValid(v) ? static_cast<int>(v) : 0;
	obs_data_release(s);
	return c;
}

void writeCounter(obs_source_t *src, const CounterInfo &c)
{
	obs_data_t *s = obs_data_create();
	obs_data_set_string(s, "counter_name", c.name.c_str());
	obs_data_set_int(s, "counter_value", c.value);
	obs_source_update(src, s);
	obs_data_release(s);
}

TitleInfo readTitle(obs_source_t *src)
{
	TitleInfo t;
	obs_data_t *s = obs_source_get_settings(src);
	t.title = obs_data_get_string(s, "title");
	t.conditions = obs_data_get_string(s, "conditions");
	obs_data_release(s);
	return t;
}

void writeTitle(obs_source_t *src, const TitleInfo &t)
{
	obs_data_t *s = obs_data_create();
	obs_data_set_string(s, "title", t.title.c_str());
	obs_data_set_string(s, "conditions", t.conditions.c_str());
	obs_source_update(src, s);
	obs_data_release(s);
}

} // namespace pbk
