#include "testing.hpp"
#include "chat.hpp"

using namespace pbk::chat;

TEST("FB-43u", "comment view: the chat page for a pasted broadcast or channel URL, other pages as they are")
{
	const std::string v = "https://www.youtube.com/live_chat?is_popout=1&v=dQw4w9WgXcQ";
	for (const char *in : {"https://www.youtube.com/watch?v=dQw4w9WgXcQ", "youtube.com/watch?feature=share&v=dQw4w9WgXcQ&t=5",
			       "https://youtu.be/dQw4w9WgXcQ?si=abc", "https://www.youtube.com/live/dQw4w9WgXcQ?feature=shared",
			       "https://m.youtube.com/watch?v=dQw4w9WgXcQ", "https://studio.youtube.com/video/dQw4w9WgXcQ/livestreaming",
			       "  https://www.youtube.com/live_chat?is_popout=1&v=dQw4w9WgXcQ  "}) {
		Target t = parse(in);
		CHECK(t.kind == Kind::YouTube);
		CHECK_EQ(t.id, std::string("dQw4w9WgXcQ"));
		CHECK_EQ(t.url, v);
	}
	CHECK(parse("https://www.youtube.com/@pokemon_ch").kind == Kind::YouTubeChannel);
	CHECK_EQ(parse("https://www.youtube.com/@pokemon_ch/streams").id, std::string("@pokemon_ch"));
	CHECK(parse("@pokemon_ch").kind == Kind::YouTubeChannel);
	CHECK(parse("https://www.youtube.com/channel/UCabcdefghijklmnopqrstuv").kind == Kind::YouTubeChannel);
	CHECK(parse("https://www.youtube.com/watch?v=short").kind == Kind::Invalid);

	Target tw = parse("https://www.twitch.tv/Some_Streamer");
	CHECK(tw.kind == Kind::Twitch);
	CHECK_EQ(tw.url, std::string("https://www.twitch.tv/popout/some_streamer/chat?popout="));
	CHECK_EQ(parse("twitch.tv/popout/some_streamer/chat").url, tw.url);
	CHECK(parse("https://www.twitch.tv/videos/123456").kind == Kind::Invalid);
	Target k = parse("https://kick.com/someone");
	CHECK(k.kind == Kind::Kick);
	CHECK_EQ(k.url, std::string("https://kick.com/popout/someone/chat"));

	Target page = parse("http://localhost:11180/templates/preset/basic/");
	CHECK(page.kind == Kind::Page);
	CHECK_EQ(page.url, std::string("http://localhost:11180/templates/preset/basic/"));
	CHECK_EQ(parse("twitcasting.tv/someone/comment").url, std::string("https://twitcasting.tv/someone/comment"));
	CHECK(parse("").kind == Kind::None);
	CHECK(parse("file:///etc/passwd").kind == Kind::Invalid);
	CHECK(parse("javascript:alert(1)").kind == Kind::Invalid);
	CHECK(parse("hello").kind == Kind::Invalid);

	CHECK(css(Kind::YouTube, 20).find("font-size: 20px") != std::string::npos);
	CHECK(css(Kind::YouTube, 20).find("yt-live-chat-message-input-renderer") != std::string::npos);
	CHECK(css(Kind::YouTube, 20).find("#content { flex: 1 1 0%; min-width: 0") != std::string::npos);
	CHECK(css(Kind::YouTube, 20).find("overflow-wrap: anywhere") != std::string::npos);
	CHECK(css(Kind::Twitch, 99).find("font-size: 64px") != std::string::npos); // clamped
	CHECK(css(Kind::Page, 20).empty());
	// Checked against the real pages (2026-12-11): Twitch hides all but the message list, Kick goes by its ids.
	CHECK(css(Kind::Twitch, 20).find(".chat-room__content > :not(.chat-list--default)") != std::string::npos);
	CHECK(css(Kind::Kick, 20).find("#chatroom-footer") != std::string::npos);
	CHECK(css(Kind::Kick, 20).find("#channel-chatroom") != std::string::npos);
	CHECK_EQ(serviceLabel(Kind::Twitch), std::string("Twitch"));
}
