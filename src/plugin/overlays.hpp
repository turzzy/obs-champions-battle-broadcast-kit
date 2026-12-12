// Overlay sources: tournament scoreboard, program title / conditions and the named counter.
#pragma once

#include "../core/challenge-clock.hpp"

#include <obs.h>

#include <functional>
#include <optional>
#include <string>

namespace pbk {

constexpr int kDefaultClockWidth = 220;
constexpr int kDefaultCounterWidth = 260;
constexpr int kDefaultRecordWidth = 200;

void registerOverlaySources();
// Repaints every scoreboard from the committed station state (any thread).
void refreshScoreboards();
// Repaints every 今日の勝敗 source from the committed record cache (any thread).
void refreshRecords();

struct CounterInfo {
	std::string name;
	int value = 0;
};
CounterInfo readCounter(obs_source_t *src);
// Writes name/value to the source settings (saved with the scene collection).
void writeCounter(obs_source_t *src, const CounterInfo &c);

struct TitleInfo {
	std::string title, conditions;
};
TitleInfo readTitle(obs_source_t *src);
void writeTitle(obs_source_t *src, const TitleInfo &t);

// RTAタイマー (A-27): one clock for the whole plugin, kept in the plugin's config folder (not in a scene collection),
// so every clock source shows the same time and the state survives a crash.
void loadChallengeClock(); // module load
ChallengeClock challengeClock();
std::string challengeClockText();
// Applies `change` at the current wall time, saves the file and repaints. False when the file could not be written
// (the change still applies until OBS closes).
bool changeChallengeClock(const std::function<void(ChallengeClock &, int64_t nowWallMs)> &change);

} // namespace pbk
