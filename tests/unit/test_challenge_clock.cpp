// Challenge clock (A-27, built in): total-hours display, wall-clock based counting, saved state.
#include "challenge-clock.hpp"
#include "testing.hpp"

using namespace pbk;

TEST("A-27u", "challenge clock: 23:59:59 then 24:00:00, pause/resume/reset/set, survives a restart, bad input refused")
{
	CHECK_EQ(formatClock(0), std::string("0:00:00"));
	CHECK_EQ(formatClock((23 * 3600 + 59 * 60 + 59) * 1000LL), std::string("23:59:59"));
	CHECK_EQ(formatClock(24 * 3600 * 1000LL), std::string("24:00:00"));
	CHECK_EQ(formatClock((123 * 3600 + 4 * 60 + 5) * 1000LL + 999), std::string("123:04:05"));
	CHECK_EQ(formatClock(-5), std::string("0:00:00"));
	CHECK_EQ(formatClock(kClockMaxMs + 10000), std::string("9999:59:59"));

	const int64_t t0 = 1'800'000'000'000LL; // some wall time
	ChallengeClock c;
	CHECK_EQ(c.elapsedMs(t0), 0LL);
	c.start(t0);
	CHECK_EQ(formatClock(c.elapsedMs(t0 + 5'000)), std::string("0:00:05"));
	// Counting follows the wall clock: a day later (OBS closed, PC asleep) it shows 24 hours more.
	CHECK_EQ(formatClock(c.elapsedMs(t0 + 86'400'000 + 5'000)), std::string("24:00:05"));
	c.pause(t0 + 10'000);
	CHECK_EQ(c.elapsedMs(t0 + 99'000), 10'000LL); // stopped: no counting
	c.start(t0 + 100'000);
	CHECK_EQ(c.elapsedMs(t0 + 101'000), 11'000LL); // resumes from where it paused
	c.start(t0 + 102'000);                         // start while running changes nothing
	CHECK_EQ(c.elapsedMs(t0 + 102'000), 12'000LL);
	c.set(t0 + 102'000, (23 * 3600 + 59 * 60 + 55) * 1000LL); // set while running keeps running
	CHECK(c.running);
	CHECK_EQ(formatClock(c.elapsedMs(t0 + 106'000)), std::string("23:59:59"));
	CHECK_EQ(formatClock(c.elapsedMs(t0 + 107'000)), std::string("24:00:00"));
	// The system time set back never gives a negative time.
	CHECK_EQ(c.elapsedMs(c.startWallMs - 60'000), 0LL);

	// Saved and loaded (OBS restart or crash): still running from the same start.
	auto loaded = ChallengeClock::fromJson(c.toJson());
	CHECK(loaded.has_value());
	CHECK(loaded && loaded->running && loaded->startWallMs == c.startWallMs);
	CHECK(loaded && loaded->elapsedMs(t0 + 107'000) == c.elapsedMs(t0 + 107'000));
	c.pause(t0 + 107'000);
	auto stopped = ChallengeClock::fromJson(c.toJson());
	CHECK(stopped && !stopped->running && stopped->heldMs == c.heldMs);
	CHECK(!ChallengeClock::fromJson(""));
	CHECK(!ChallengeClock::fromJson("{\"version\":2}"));
	CHECK(!ChallengeClock::fromJson("not json"));

	c.reset();
	CHECK(!c.running);
	CHECK_EQ(c.elapsedMs(t0 + 200'000), 0LL);
	c.set(t0, -1);
	CHECK_EQ(c.elapsedMs(t0), 0LL);

	// Typing the time to set.
	CHECK(parseClock("23:59:55") == std::optional<int64_t>((23 * 3600 + 59 * 60 + 55) * 1000LL));
	CHECK(parseClock(" 100:00 ") == std::optional<int64_t>(100 * 3600 * 1000LL));
	CHECK(parseClock("0:00:00") == std::optional<int64_t>(0));
	CHECK(!parseClock("1:60:00"));
	CHECK(!parseClock("1:00:60"));
	CHECK(!parseClock("10000:00:00"));
	CHECK(!parseClock("-1:00:00"));
	CHECK(!parseClock("abc"));
	CHECK(!parseClock(""));
}
