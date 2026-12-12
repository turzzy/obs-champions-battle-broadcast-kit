// Chapter candidates, description draft and the staff CSV for one output session.
#pragma once

#include "record.hpp"
#include "sessions.hpp"

#include <string>
#include <vector>

namespace pbk {

struct ChapterCandidate {
	std::string markerId;
	int64_t sequence = 0;
	std::string kind;
	std::string originalLabel;
	std::optional<std::string> sharedLabel;
	std::optional<std::string> chapterLabel;
	std::string resolvedLabel;
	int64_t elapsedMs = 0;  // OBS based, before the archive offset
	int64_t adjustedMs = 0; // after the archive offset
	bool included = false;
	bool publicKind = false; // score markers are log-only
	std::string excludedReason;
};

struct SummaryResult {
	std::vector<ChapterCandidate> candidates;
	std::vector<std::string> lines;
	bool hasTimestamps = false; // at least one marker beyond the automatic session-start label
	bool isMemo = false;      // not valid as YouTube chapters
	std::string memoReason;
	std::string scopeNote;    // e.g. 連結版用
	std::string chapterText;  // copy target
	std::string descriptionText;
};

// Battle timestamps of one video for the description (personal streams): pressing 勝ち / 負け / 引き分け ends a
// battle, so battle 1 runs from the start of the video to the first result and battle n from result n-1 to
// result n. "00:00 1戦目 勝ち（1勝0敗）" ..., and "エンディング" when the video goes on 10 s or more after the last
// result. Results outside the video (after the archive offset) are left out.
struct BattleText {
	std::vector<std::string> lines;
	std::string text;        // copy target (lines, one per row)
	bool chaptersOk = false; // also valid as YouTube chapters (3+ lines, each 10 s or longer, length known)
	std::string note;        // why not, or which results were left out
};
BattleText buildBattleText(const SessionRow &session, const std::vector<SessionResult> &results);
std::string recordShortText(int wins, int losses, int draws); // "1勝0敗", with draws "1勝1敗1分"

std::string resolveLabel(const MarkerEntry &e);
bool isPublicMarkerKind(const std::string &kind);

SummaryResult buildSummary(const SessionRow &session, const std::vector<MarkerEntry> &entries);
std::string buildCsv(const std::vector<MarkerEntry> &entries);

} // namespace pbk
