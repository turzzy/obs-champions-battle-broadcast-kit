#include "chat-source.hpp"
#include "../core/i18n.hpp"

#include "obs-util.hpp"

#include <obs-module.h>

#include <QString>

#include <algorithm>
#include <mutex>

namespace pbk {

namespace {

constexpr int kDefaultW = 280, kDefaultH = 886, kDefaultFont = 20;

struct ChatSource {
	obs_source_t *self = nullptr;
	obs_source_t *browser = nullptr; // private child; null when obs-browser is missing
	std::mutex mtx;
	std::string input;
	chat::Target target;
	int w = kDefaultW, h = kDefaultH, font = kDefaultFont;
};

void applyToBrowser(ChatSource *c)
{
	if (!c->browser)
		return;
	obs_data_t *b = obs_data_create();
	obs_data_set_bool(b, "is_local_file", false);
	obs_data_set_string(b, "url", c->target.url.empty() ? "about:blank" : c->target.url.c_str());
	obs_data_set_int(b, "width", c->w);
	obs_data_set_int(b, "height", c->h);
	obs_data_set_string(b, "css", chat::css(c->target.kind, c->font).c_str());
	obs_data_set_bool(b, "shutdown", false);
	obs_data_set_bool(b, "restart_when_active", false);
	obs_data_set_bool(b, "reroute_audio", true); // chat pages make no sound for the stream
	obs_source_update(c->browser, b);
	obs_data_release(b);
}

void readSettings(ChatSource *c, obs_data_t *s)
{
	std::lock_guard<std::mutex> lock(c->mtx);
	c->input = obs_data_get_string(s, "url");
	c->target = chat::parse(c->input);
	c->w = static_cast<int>(std::clamp<long long>(obs_data_get_int(s, "width"), 80, 3840));
	c->h = static_cast<int>(std::clamp<long long>(obs_data_get_int(s, "height"), 80, 3840));
	c->font = static_cast<int>(std::clamp<long long>(obs_data_get_int(s, "font_size"), 10, 64));
}

void writeChatInput(obs_source_t *src, const std::string &input)
{
	obs_data_t *settings = obs_data_create();
	obs_data_set_string(settings, "url", input.c_str());
	obs_source_update(src, settings);
	obs_data_release(settings);
	// The browser update follows on the next video tick. Read the values now for the dock.
	if (auto *c = static_cast<ChatSource *>(obs_obj_get_data(src))) {
		settings = obs_source_get_settings(src);
		readSettings(c, settings);
		obs_data_release(settings);
	}
}

void *chatCreate(obs_data_t *settings, obs_source_t *source)
{
	auto *c = new ChatSource();
	c->self = source;
	readSettings(c, settings);
	obs_data_t *b = obs_data_create();
	c->browser = obs_source_create_private("browser_source", "pbk-chat-browser", b);
	obs_data_release(b);
	if (c->browser) {
		applyToBrowser(c);
		obs_source_add_active_child(source, c->browser);
	}
	return c;
}

void chatDestroy(void *data)
{
	auto *c = static_cast<ChatSource *>(data);
	if (c->browser) {
		obs_source_remove_active_child(c->self, c->browser);
		obs_source_release(c->browser);
	}
	delete c;
}

void chatUpdate(void *data, obs_data_t *settings)
{
	auto *c = static_cast<ChatSource *>(data);
	readSettings(c, settings);
	applyToBrowser(c);
}

void chatDefaults(obs_data_t *s)
{
	obs_data_set_default_string(s, "url", "");
	obs_data_set_default_int(s, "width", kDefaultW);
	obs_data_set_default_int(s, "height", kDefaultH);
	obs_data_set_default_int(s, "font_size", kDefaultFont);
}

uint32_t chatWidth(void *data)
{
	return static_cast<uint32_t>(static_cast<ChatSource *>(data)->w);
}

uint32_t chatHeight(void *data)
{
	return static_cast<uint32_t>(static_cast<ChatSource *>(data)->h);
}

void chatRender(void *data, gs_effect_t *)
{
	auto *c = static_cast<ChatSource *>(data);
	if (c->browser && !c->target.url.empty())
		obs_source_video_render(c->browser);
}

void chatEnumActive(void *data, obs_source_enum_proc_t cb, void *param)
{
	auto *c = static_cast<ChatSource *>(data);
	if (c->browser)
		cb(c->self, c->browser, param);
}

void reloadBrowser(obs_source_t *browser)
{
	obs_properties_t *pp = obs_source_properties(browser);
	if (obs_property_t *btn = pp ? obs_properties_get(pp, "refreshnocache") : nullptr)
		obs_property_button_clicked(btn, browser);
	obs_properties_destroy(pp);
}

obs_properties_t *chatProperties(void *data)
{
	auto *c = static_cast<ChatSource *>(data);
	obs_properties_t *p = obs_properties_create();
	obs_properties_add_text(
		p, "help",
		tl("YouTube は配信 URL、Twitch・Kick はチャンネル URL を指定します。ツイキャス、ニコニコ生放送、TikTok などはコメント表示用 URL を使います。"),
		OBS_TEXT_INFO);
	obs_properties_add_text(p, "url", tl("配信やチャンネルの URL"), OBS_TEXT_DEFAULT);
	if (c) {
		std::lock_guard<std::mutex> lock(c->mtx);
		obs_properties_add_text(p, "state", chatStateText(c->target, c->browser != nullptr).c_str(), OBS_TEXT_INFO);
	}
	obs_properties_add_int(p, "font_size", tl("文字の大きさ"), 10, 64, 1);
	obs_properties_add_int(p, "width", tl("幅"), 80, 3840, 1);
	obs_properties_add_int(p, "height", tl("高さ"), 80, 3840, 1);
	obs_properties_add_button(p, "reload", tl("読み直す"), [](obs_properties_t *, obs_property_t *, void *d) {
		auto *cs = static_cast<ChatSource *>(d);
		if (cs && cs->browser)
			reloadBrowser(cs->browser);
		return false;
	});
	return p;
}

} // namespace

std::string chatStateText(const chat::Target &t, bool browserOk)
{
	if (!browserOk)
		return tl("OBS のブラウザ（obs-browser）が使えないため表示できません");
	switch (t.kind) {
	case chat::Kind::None:
		return tl("URL がまだありません");
	case chat::Kind::YouTube:
		return QString(tl("YouTube 配信 %1 のチャットを表示します。配信開始時に自動で読み直します。"))
			.arg(QString::fromStdString(t.id))
			.toStdString();
	case chat::Kind::YouTubeChannel:
		return tl("YouTube は配信 URL（youtube.com/watch?v=… または youtu.be/…）を入力してください。");
	case chat::Kind::Twitch:
	case chat::Kind::Kick:
		return QString(tl("%1 のチャンネル「%2」のチャットを表示します。次回の配信でも同じ URL を使えます。"))
			.arg(QString::fromStdString(chat::serviceLabel(t.kind)), QString::fromStdString(t.id))
			.toStdString();
	case chat::Kind::Page:
		return tl("指定したコメント表示用ページを表示します。");
	case chat::Kind::Invalid:
		break;
	}
	return tl("対応する配信 URL、チャンネル URL、またはコメント表示用 URL を入力してください。");
}

std::vector<ChatInfo> chatSources()
{
	std::vector<ChatInfo> out;
	for (const SourceRef &r : sourcesOfType(kChatId)) {
		obs_source_t *src = findSource(r.uuid, r.name);
		if (!src)
			continue;
		if (auto *c = static_cast<ChatSource *>(obs_obj_get_data(src))) {
			std::lock_guard<std::mutex> lock(c->mtx);
			ChatInfo i;
			i.sourceName = r.name;
			i.input = c->input;
			i.kind = c->target.kind;
			i.url = c->target.url;
			i.browserOk = c->browser != nullptr;
			i.state = chatStateText(c->target, i.browserOk);
			out.push_back(std::move(i));
		}
		obs_source_release(src);
	}
	return out;
}

std::string setChatInput(const std::string &input)
{
	auto all = sourcesOfType(kChatId);
	if (all.empty())
		return tl("OBS の［ソース］→［＋］から［コメント欄（対戦配信）］を追加してください。");
	for (const SourceRef &r : all) {
		obs_source_t *src = findSource(r.uuid, r.name);
		if (!src)
			continue;
		writeChatInput(src, input);
		obs_source_release(src);
	}
	auto now = chatSources();
	return now.empty() ? std::string() : now.front().state;
}

void refreshChats()
{
	for (const SourceRef &r : sourcesOfType(kChatId)) {
		obs_source_t *src = findSource(r.uuid, r.name);
		if (!src)
			continue;
		if (auto *c = static_cast<ChatSource *>(obs_obj_get_data(src)); c && c->browser && !c->target.url.empty())
			reloadBrowser(c->browser);
		obs_source_release(src);
	}
}

void registerChatSource()
{
	struct obs_source_info info = {};
	info.id = kChatId;
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
	info.get_name = [](void *) { return tl("コメント欄（対戦配信）"); };
	info.create = chatCreate;
	info.destroy = chatDestroy;
	info.update = chatUpdate;
	info.get_defaults = chatDefaults;
	info.get_width = chatWidth;
	info.get_height = chatHeight;
	info.video_render = chatRender;
	info.enum_active_sources = chatEnumActive;
	info.get_properties = chatProperties;
	info.icon_type = OBS_ICON_TYPE_BROWSER;
	obs_register_source(&info);
}

} // namespace pbk
