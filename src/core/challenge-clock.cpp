#include "challenge-clock.hpp"

#include "json.hpp"

#include <algorithm>
#include <cstdio>
#include <regex>

namespace pbk {

int64_t ChallengeClock::elapsedMs(int64_t now) const
{
	int64_t e = running ? now - startWallMs : heldMs;
	return std::clamp<int64_t>(e, 0, kClockMaxMs);
}

void ChallengeClock::start(int64_t now)
{
	if (running)
		return;
	startWallMs = now - heldMs;
	running = true;
}

void ChallengeClock::pause(int64_t now)
{
	if (!running)
		return;
	heldMs = elapsedMs(now);
	running = false;
}

void ChallengeClock::reset()
{
	running = false;
	startWallMs = 0;
	heldMs = 0;
}

void ChallengeClock::set(int64_t now, int64_t elapsed)
{
	elapsed = std::clamp<int64_t>(elapsed, 0, kClockMaxMs);
	if (running)
		startWallMs = now - elapsed;
	else
		heldMs = elapsed;
}

std::string ChallengeClock::toJson() const
{
	json::Value v = json::Value::object();
	v.set("version", 1);
	v.set("running", running);
	v.set("startWallMs", static_cast<long long>(startWallMs));
	v.set("heldMs", static_cast<long long>(heldMs));
	return v.dump(true);
}

std::optional<ChallengeClock> ChallengeClock::fromJson(const std::string &text)
{
	auto v = json::Value::parse(text);
	if (!v || !v->isObject() || v->integer("version") != 1)
		return std::nullopt;
	ChallengeClock c;
	c.running = v->boolean("running");
	c.startWallMs = v->integer("startWallMs");
	c.heldMs = std::clamp<int64_t>(v->integer("heldMs"), 0, kClockMaxMs);
	return c;
}

std::string formatClock(int64_t ms)
{
	ms = std::clamp<int64_t>(ms, 0, kClockMaxMs);
	int64_t s = ms / 1000;
	char buf[32];
	std::snprintf(buf, sizeof buf, "%lld:%02lld:%02lld", static_cast<long long>(s / 3600),
		      static_cast<long long>(s / 60 % 60), static_cast<long long>(s % 60));
	return buf;
}

std::optional<int64_t> parseClock(const std::string &text)
{
	static const std::regex re(R"(^\s*(\d{1,4}):([0-5]\d)(?::([0-5]\d))?\s*$)");
	std::smatch m;
	if (!std::regex_match(text, m, re))
		return std::nullopt;
	int64_t h = std::stoll(m[1].str()), mi = std::stoll(m[2].str()), s = m[3].matched ? std::stoll(m[3].str()) : 0;
	return ((h * 60 + mi) * 60 + s) * 1000;
}

} // namespace pbk
