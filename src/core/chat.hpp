// コメント欄（FB-43）: what to show for the URL (or name) a streamer pastes. OBS-independent.
// YouTube and Twitch / Kick have their own chat pages; anything else (ツイキャス's display URL, わんコメ and other comment
// viewers' overlay URLs) is shown as it is.
#pragma once

#include <string>

namespace pbk::chat {

enum class Kind {
	None,           // nothing entered
	YouTube,        // one broadcast (its video ID)
	YouTubeChannel, // a channel (@handle / channel ID): the broadcast is not known from it
	Twitch,         // a channel: the same chat every time
	Kick,           // a channel: the same chat every time
	Page,           // an http(s) page shown as it is
	Invalid,
};

struct Target {
	Kind kind = Kind::None;
	std::string id;  // video ID / channel name / @handle
	std::string url; // what the browser opens (empty for None, YouTubeChannel, Invalid)
};

Target parse(const std::string &input);

// Service name for the dock ("YouTube", "Twitch", "Kick", "表示用のページ"); empty for None / Invalid.
std::string serviceLabel(Kind k);

// Style put over the chat page: transparent background, header and input hidden, text size `fontPx`. Empty for
// Page (those pages are made for OBS already).
std::string css(Kind k, int fontPx);

} // namespace pbk::chat
