// Output sessions (stream / recording), their clocks and time markers.
#pragma once

#include "json.hpp"
#include "tournament.hpp"

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace pbk {

class Db;
class Clock;

enum class OutputKind { Stream, Recording };
const char *outputKindName(OutputKind k);

struct SessionStartInfo {
	std::string sessionId;
	OutputKind kind = OutputKind::Stream;
	int64_t startedAtMs = 0;
	bool splitTrackable = false;
};

struct SessionEndInfo {
	std::string sessionId;
	OutputKind kind = OutputKind::Stream;
	int64_t endedAtMs = 0;
	std::optional<int64_t> durationMs;
	std::optional<std::string> layout; // recordings only
};

// In-memory monotonic clocks for the outputs that are running right now. Thread-safe.
class OutputClock {
public:
	explicit OutputClock(Clock &clock);
	// nullopt when that output already has an active session (duplicate start / reconnect).
	std::optional<SessionStartInfo> start(OutputKind kind, bool splitTrackable);
	std::optional<SessionEndInfo> stop(OutputKind kind);
	bool pause();
	bool unpause();
	bool fileChanged();
	std::vector<PositionInput> positionsNow() const;
	// Changes whenever the recording starts, stops, pauses, resumes or changes file.
	uint64_t recordingEpoch() const;
	bool recordingRunning() const;
	bool anyRunning() const;
	std::optional<std::string> activeSessionId(OutputKind kind) const;

private:
	struct Active {
		std::string id;
		int64_t startMono = 0;
		int64_t pausedTotal = 0;
		std::optional<int64_t> pausedAt;
		bool trackable = false;
		bool split = false;
	};
	Clock &clock_;
	mutable std::mutex mtx_;
	std::optional<Active> stream_, recording_;
	uint64_t recEpoch_ = 1;
};

struct SessionRow {
	std::string sessionId, kind, state;
	int64_t startedAtMs = 0;
	std::optional<int64_t> endedAtMs;
	std::optional<std::string> layout;
	std::optional<int64_t> durationMs;
	int64_t offsetSeconds = 0;
	std::string titleSnapshot, conditionsSnapshot;
	std::optional<std::string> initialSceneRole;
};

struct MarkerEntry {
	std::string markerId;
	int64_t sequence = 0;
	std::string kind, label;
	std::optional<std::string> matchId;
	int64_t createdAtMs = 0;
	std::optional<std::string> sharedLabel;
	std::string detailsJson;
	int64_t elapsedMs = 0;
	bool included = false;
	std::optional<std::string> chapterLabel;
	bool undone = false; // a personal_result marker whose result was undone (kept, but not listed)
};

struct PositionChoice {
	PositionInput position;
	bool included = true;
};

class SessionStore {
public:
	SessionStore(Db &db, Clock &clock);
	// Startup: sessions left active by a crash become "interrupted".
	int markInterrupted();
	void insertSession(const SessionStartInfo &s, const std::string &title, const std::string &conditions,
			   const std::optional<std::string> &initialRole);
	void endSession(const SessionEndInfo &e);
	// Inserts one marker and its positions in one transaction; returns the marker id ("" when no position).
	std::string addMarker(const std::string &kind, const std::string &label, const std::optional<std::string> &matchId,
			      const json::Value &details, const std::vector<PositionChoice> &positions);
	// Scene change marker: chapter is pre-selected only for the first switch to "battle" in a session
	// that started on another scene.
	std::string addSceneMarker(const std::string &role, const std::string &label,
				   const std::vector<PositionInput> &positions);

	std::vector<SessionRow> listSessions();
	std::optional<SessionRow> session(const std::string &id);
	std::vector<MarkerEntry> entries(const std::string &sessionId);

	void setOffset(const std::string &sessionId, int64_t seconds);
	void setIncluded(const std::string &markerId, const std::string &sessionId, bool included);
	void setChapterLabel(const std::string &markerId, const std::string &sessionId, const std::optional<std::string> &label);
	void setSharedLabel(const std::string &markerId, const std::optional<std::string> &label);
	void clearVideoAdjustments(const std::string &sessionId);

private:
	Db &db_;
	Clock &clock_;
};

// Decides whether the recording chapter API is called after a manual marker was saved.
struct ChapterPort {
	virtual ~ChapterPort() = default;
	virtual bool available() = 0;
	virtual bool addChapter(const std::string &name) = 0;
};

enum class ChapterOutcome { NotApplicable, Added, TimeOnly };
// dbOk: marker committed; hadRecording: the marker has a recording position.
ChapterOutcome finishManualMarker(bool dbOk, bool hadRecording, uint64_t capturedEpoch, uint64_t currentEpoch,
				  bool recordingRunning, ChapterPort &port);

} // namespace pbk
