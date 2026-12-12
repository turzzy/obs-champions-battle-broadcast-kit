// Today's win/loss record of a personal stream (adopted items ① and ③, DB version 6; draws from version 7).
// One open tally per result source; every result keeps the positions of the outputs that were running.
#pragma once

#include "tournament.hpp"

#include <cstdint>
#include <optional>
#include <map>
#include <string>
#include <vector>

namespace pbk {

class Db;
class Clock;

// Draw: Pokémon Champions ends ranked and casual battles in a draw when the battle time runs out.
enum class Outcome { Win, Loss, Draw };
const char *outcomeKey(Outcome o);   // "win" / "loss" / "draw"
const char *outcomeLabel(Outcome o); // "勝ち" / "負け" / "引き分け"

struct RecordState {
	std::optional<std::string> tallyId; // nullopt until the first 「本日の集計を開始」
	int64_t startedAtMs = 0;
	int wins = 0, losses = 0, draws = 0;
	bool undoAvailable = false;
	std::string text() const; // "7勝 3敗", with draws "7勝 3敗 1分"
};

struct RecordResult {
	bool ok = false;
	std::string message;      // short dock text
	RecordState state;        // committed state (unchanged on failure)
	std::string markerId;     // "" when no output was running
	std::vector<PositionInput> positions;
};

// A valid result as listed by the summary of one output session.
struct SessionResult {
	std::string markerId;
	std::string outcome; // "win" / "loss" / "draw"
	int64_t elapsedMs = 0;
	int winsAfter = 0, lossesAfter = 0, drawsAfter = 0; // record of its tally right after this result
};

class RecordStore {
public:
	RecordStore(Db &db, Clock &clock);

	RecordState state(const std::string &sourceUuid);
	// Closes the open tally of that source (if any) and opens a new one at 0-0.
	RecordResult startTally(const std::string &sourceUuid);
	std::map<std::string, RecordState> startTallies(const std::vector<std::string> &sourceUuids);
	// Saves the result and its positions in one transaction. Needs an open tally.
	RecordResult add(const std::string &sourceUuid, Outcome outcome, const std::vector<PositionInput> &positions);
	// Marks the latest valid result of the open tally as undone. Its positions stay as they were.
	RecordResult undo(const std::string &sourceUuid);
	// Manual correction (「勝敗を直す」): makes the open tally read wins-losses-draws (0..kMaxManual each; draws < 0
	// keeps the draws as they are), in one
	// transaction. The difference is kept as results without positions (more: added at the end; fewer: the latest
	// valid results of that outcome are marked undone), so the running record of the summary stays consistent.
	// Opens a tally first when none is open.
	RecordResult set(const std::string &sourceUuid, int wins, int losses, int draws = -1);
	static constexpr int kMaxManual = 9999;

	std::vector<SessionResult> resultsForSession(const std::string &sessionId);

private:
	RecordState read(const std::string &sourceUuid);
	Db &db_;
	Clock &clock_;
};

} // namespace pbk
