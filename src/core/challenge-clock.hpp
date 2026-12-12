// Challenge clock (A-27): a count-up timer for long streams, shown in total hours (25:03:07, not "1 day").
// It follows the wall clock, so it keeps counting while OBS is closed, the PC sleeps or the stream slot changes.
#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace pbk {

struct ChallengeClock {
	bool running = false;
	int64_t startWallMs = 0; // while running: the wall time at which the clock read 0
	int64_t heldMs = 0;      // while stopped: the time shown

	// Never negative (the system time may be set back).
	int64_t elapsedMs(int64_t nowWallMs) const;
	void start(int64_t nowWallMs);  // from the time shown (0 or where it was paused)
	void pause(int64_t nowWallMs);
	void reset();                   // stopped at 0
	void set(int64_t nowWallMs, int64_t elapsedMs); // keeps running or stopped

	std::string toJson() const;
	// Missing or broken files give nothing (the caller starts from a stopped 0).
	static std::optional<ChallengeClock> fromJson(const std::string &text);
};

constexpr int64_t kClockMaxMs = 9999LL * 3600 * 1000 + 59 * 60 * 1000 + 59 * 1000; // 9999:59:59

// "H:MM:SS" with total hours (0:00:05, 24:00:00, 123:04:05).
std::string formatClock(int64_t elapsedMs);
// Accepts "H:MM:SS" and "H:MM" (hours 0-9999, minutes and seconds 0-59). Spaces around are ignored.
std::optional<int64_t> parseClock(const std::string &text);

} // namespace pbk
