#include "chat.hpp"
#include "i18n.hpp"

#include <algorithm>
#include <cctype>
#include <vector>

namespace pbk::chat {

namespace {

std::string trim(const std::string &s)
{
	size_t b = 0, e = s.size();
	while (b < e && std::isspace(static_cast<unsigned char>(s[b])))
		++b;
	while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1])))
		--e;
	return s.substr(b, e - b);
}

std::string lower(std::string s)
{
	std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
	return s;
}

bool isVideoId(const std::string &s)
{
	return s.size() == 11 && std::all_of(s.begin(), s.end(), [](unsigned char c) {
		       return std::isalnum(c) || c == '-' || c == '_';
	       });
}

bool isChannelName(const std::string &s, size_t maxLen)
{
	return !s.empty() && s.size() <= maxLen && std::all_of(s.begin(), s.end(), [](unsigned char c) {
		return std::isalnum(c) || c == '_' || c == '-';
	});
}

// The value of `key` in the query string, or empty.
std::string query(const std::string &q, const std::string &key)
{
	size_t pos = 0;
	while (pos <= q.size()) {
		size_t amp = q.find('&', pos);
		std::string part = q.substr(pos, amp == std::string::npos ? std::string::npos : amp - pos);
		if (part.compare(0, key.size() + 1, key + "=") == 0)
			return part.substr(key.size() + 1);
		if (amp == std::string::npos)
			break;
		pos = amp + 1;
	}
	return {};
}

// Path segments without empty ones.
std::vector<std::string> segments(const std::string &path)
{
	std::vector<std::string> out;
	size_t pos = 0;
	while (pos < path.size()) {
		size_t slash = path.find('/', pos);
		std::string seg = path.substr(pos, slash == std::string::npos ? std::string::npos : slash - pos);
		if (!seg.empty())
			out.push_back(seg);
		if (slash == std::string::npos)
			break;
		pos = slash + 1;
	}
	return out;
}

Target youtube(const std::string &id)
{
	return {Kind::YouTube, id, "https://www.youtube.com/live_chat?is_popout=1&v=" + id};
}

} // namespace

Target parse(const std::string &input)
{
	std::string s = trim(input);
	if (s.empty())
		return {};
	if (s[0] == '@' && isChannelName(s.substr(1), 100))
		return {Kind::YouTubeChannel, s, {}};
	std::string rest = s;
	std::string scheme;
	if (size_t p = rest.find("://"); p != std::string::npos) {
		scheme = lower(rest.substr(0, p));
		rest = rest.substr(p + 3);
	}
	if (!scheme.empty() && scheme != "http" && scheme != "https")
		return {Kind::Invalid, {}, {}};
	size_t pathAt = rest.find_first_of("/?#");
	std::string host = lower(rest.substr(0, pathAt));
	std::string tail = pathAt == std::string::npos ? std::string() : rest.substr(pathAt);
	std::string frag;
	if (size_t h = tail.find('#'); h != std::string::npos) {
		frag = tail.substr(h);
		tail = tail.substr(0, h);
	}
	std::string path = tail, q;
	if (size_t qm = tail.find('?'); qm != std::string::npos) {
		path = tail.substr(0, qm);
		q = tail.substr(qm + 1);
	}
	// A host name with a dot, or a comment viewer on this computer (localhost with a port).
	const std::string hostName = host.substr(0, host.find(':'));
	if (hostName.find('.') == std::string::npos && hostName != "localhost")
		return {Kind::Invalid, {}, {}};
	auto is = [&](const char *d) { return host == d || host == std::string("www.") + d || host == std::string("m.") + d; };
	const auto seg = segments(path);

	if (is("youtube.com") || host == "studio.youtube.com" || host == "music.youtube.com") {
		const std::string v = query(q, "v");
		if (isVideoId(v))
			return youtube(v);
		// youtube.com/live/ID, /shorts/ID, /embed/ID; studio.youtube.com/video/ID/livestreaming
		if (seg.size() >= 2 && (seg[0] == "live" || seg[0] == "shorts" || seg[0] == "embed" || seg[0] == "video") &&
		    isVideoId(seg[1]))
			return youtube(seg[1]);
		if (!seg.empty() && seg[0].size() > 1 && seg[0][0] == '@')
			return {Kind::YouTubeChannel, seg[0], {}};
		if (seg.size() >= 2 && (seg[0] == "channel" || seg[0] == "c" || seg[0] == "user"))
			return {Kind::YouTubeChannel, seg[1], {}};
		return {Kind::Invalid, {}, {}};
	}
	if (host == "youtu.be") {
		if (!seg.empty() && isVideoId(seg[0]))
			return youtube(seg[0]);
		return {Kind::Invalid, {}, {}};
	}
	if (is("twitch.tv")) {
		// twitch.tv/NAME, twitch.tv/popout/NAME/chat
		std::string name = seg.size() >= 2 && seg[0] == "popout" ? seg[1] : !seg.empty() ? seg[0] : std::string();
		name = lower(name);
		static const char *const kNotChannels[] = {"videos", "directory", "settings", "downloads", "p", "search",
							   "subscriptions", "inventory", "wallet", "drops", "moderator"};
		const bool reserved = std::any_of(std::begin(kNotChannels), std::end(kNotChannels),
						  [&](const char *r) { return name == r; });
		if (isChannelName(name, 25) && !reserved)
			return {Kind::Twitch, name, "https://www.twitch.tv/popout/" + name + "/chat?popout="};
		return {Kind::Invalid, {}, {}};
	}
	if (is("kick.com")) {
		std::string name = seg.size() >= 2 && seg[0] == "popout" ? seg[1] : !seg.empty() ? seg[0] : std::string();
		name = lower(name);
		if (isChannelName(name, 25) && name != "categories" && name != "browse")
			return {Kind::Kick, name, "https://kick.com/popout/" + name + "/chat"};
		return {Kind::Invalid, {}, {}};
	}
	// Any other page (ツイキャス's display URL, comment viewers such as わんコメ on localhost).
	return {Kind::Page, {}, (scheme.empty() ? std::string("https") : scheme) + "://" + rest};
}

std::string serviceLabel(Kind k)
{
	switch (k) {
	case Kind::YouTube:
	case Kind::YouTubeChannel:
		return "YouTube";
	case Kind::Twitch:
		return "Twitch";
	case Kind::Kick:
		return "Kick";
	case Kind::Page:
		return tl("表示用のページ");
	default:
		return {};
	}
}

std::string css(Kind k, int fontPx)
{
	const std::string fs = std::to_string(std::clamp(fontPx, 10, 64)) + "px";
	const std::string base = "html, body { background: rgba(0, 0, 0, 0) !important; margin: 0; overflow: hidden; }\n"
				 "::-webkit-scrollbar { display: none !important; }\n";
	switch (k) {
	case Kind::YouTube:
		return base +
		       "yt-live-chat-app, yt-live-chat-renderer, #item-list, #items, #item-scroller, #contents "
		       "{ background: transparent !important; }\n"
		       "yt-live-chat-header-renderer, yt-live-chat-message-input-renderer, #input-panel, #ticker, "
		       "yt-live-chat-banner-manager, #panel-pages, yt-live-chat-viewer-engagement-message-renderer "
		       "{ display: none !important; }\n"
		       "yt-live-chat-text-message-renderer { box-sizing: border-box; max-width: 100%; min-width: 0; "
		       "font-size: " + fs + " !important; padding: 2px 12px 2px 8px !important; }\n"
		       "yt-live-chat-text-message-renderer #content { flex: 1 1 0%; min-width: 0 !important; }\n"
		       "yt-live-chat-text-message-renderer #message, yt-live-chat-text-message-renderer #message a, "
		       "yt-live-chat-text-message-renderer #author-name { "
		       "max-width: 100%; white-space: normal !important; overflow-wrap: anywhere !important; "
		       "word-break: normal !important; line-height: 1.25 !important; }\n"
		       "yt-live-chat-text-message-renderer #message { color: #F4F7FC !important; font-size: " + fs +
		       " !important; text-shadow: 0 0 3px #000, 0 0 3px #000; }\n"
		       "yt-live-chat-text-message-renderer #author-name { color: #9DD3F7 !important; font-size: " + fs +
		       " !important; text-shadow: 0 0 3px #000; }\n"
		       "#item-scroller { overflow: hidden !important; }\n";
	case Kind::Twitch:
		return base +
		       ".chat-room, .chat-room__content, .chat-list--default, .chat-scrollable-area__message-container, "
		       ".tw-root--theme-dark, .tw-root--theme-light, #root { background: transparent !important; }\n"
		       // Everything in the chat room but the message list: leaderboard, pinned and highlighted cards, input.
		       ".stream-chat-header, .chat-room__content > :not(.chat-list--default):not(.chat-room__viewer-card), "
		       ".chat-input, .community-highlight-stack__card, .chat-paused-footer { display: none !important; }\n"
		       ".chat-line__message, .chat-line__message * { font-size: " + fs + " !important; }\n"
		       ".text-fragment { color: #F4F7FC !important; text-shadow: 0 0 3px #000, 0 0 3px #000; }\n";
	case Kind::Kick:
		// Kick's classes are generated; only the ids are stable. Hidden: the header (active chatters), the leaderboard
		// and pinned message above the list, the footer (input, chat state) and the scroll button below it.
		return base +
		       "#channel-chatroom, #channel-chatroom div:has(> #chatroom-messages), #chatroom-messages "
		       "{ background: transparent !important; }\n"
		       "#channel-chatroom .contents > div:first-child:not(:has(#chatroom-messages)), "
		       "#channel-chatroom div:has(+ div > #chatroom-messages), #channel-chatroom div:has(+ #chatroom-messages), "
		       "#chatroom-footer, #chatroom-messages ~ div { display: none !important; }\n"
		       "#chatroom-messages { overflow: hidden !important; color: #F4F7FC !important; "
		       "text-shadow: 0 0 3px #000, 0 0 3px #000; }\n"
		       "#chatroom-messages, #chatroom-messages * { font-size: " + fs + " !important; line-height: 1.35 !important; }\n";
	default:
		return {};
	}
}

} // namespace pbk::chat
