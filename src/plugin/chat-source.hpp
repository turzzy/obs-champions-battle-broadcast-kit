// コメント欄（対戦配信）（pbk_chat, FB-43）: shows a stream's chat from the URL the streamer pastes. It wraps OBS's own
// browser (obs-browser) as a private child: YouTube / Twitch / Kick get their chat page with a style for the stream,
// any other page (ツイキャス's display URL, わんコメ and other comment viewers) is shown as it is.
#pragma once

#include "../core/chat.hpp"

#include <obs.h>

#include <string>
#include <vector>

namespace pbk {

constexpr const char *kChatId = "pbk_chat";

void registerChatSource();

struct ChatInfo {
	std::string sourceName;
	std::string input;   // what was pasted
	chat::Kind kind = chat::Kind::None;
	std::string url;     // what the browser opens
	std::string state;   // for the dock
	bool browserOk = true;
};

// UI thread.
std::vector<ChatInfo> chatSources();
// Puts `input` into every comment view (normally there is one). Returns what it now shows, for the dock.
std::string setChatInput(const std::string &input);
// Reloads the pages: when the stream starts, a YouTube chat opened before the broadcast went live shows
// "unavailable" until it is loaded again.
void refreshChats();
std::string chatStateText(const chat::Target &t, bool browserOk);

} // namespace pbk
