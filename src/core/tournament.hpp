// Tournament station state: draft, current card, scores, history and external requests.
// All writes run on one worker; each operation is a single SQLite transaction.
#pragma once

#include "json.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace pbk {

class Db;
class Clock;

constexpr const char *kStationId = "main";

enum class Err {
	None,
	InvalidRequest,
	UnknownStation,
	ScoreSourceMismatch,
	DraftConflict,
	MatchConflict,
	RequestIdConflict,
	StorageUnavailable,
	// Local-only outcomes
	NoCurrentMatch,
	SetComplete,
	NothingToUndo,
	Validation,
};

const char *errCode(Err e);
std::string errMessage(Err e);

struct DraftFields {
	std::string left, right, round;
	std::string format = "BO1";
	std::optional<std::string> externalRef;
	// Public X handles sent by the tournament side (v6). They belong to the player on that side.
	std::optional<std::string> leftX, rightX;
	bool operator==(const DraftFields &o) const
	{
		return left == o.left && right == o.right && round == o.round && format == o.format &&
		       externalRef == o.externalRef && leftX == o.leftX && rightX == o.rightX;
	}
	bool operator!=(const DraftFields &o) const { return !(*this == o); }
	bool isEmpty() const
	{
		return left.empty() && right.empty() && round.empty() && format == "BO1" && !externalRef && !leftX && !rightX;
	}
};

struct Draft {
	DraftFields fields;
	int64_t revision = 0;
	int64_t updatedAtMs = 0;
};

struct MatchRow {
	std::string matchId, stationId;
	int64_t revision = 1;
	std::string nameA, nameB, round, format = "BO1";
	int scoreA = 0, scoreB = 0;
	bool flipped = false;
	std::optional<std::string> externalRef;
	std::optional<std::string> xA, xB; // public X of player A / B as published with the card
	int64_t startedAtMs = 0;
	std::optional<int64_t> closedAtMs;

	std::string leftName() const { return flipped ? nameB : nameA; }
	std::string rightName() const { return flipped ? nameA : nameB; }
	int leftScore() const { return flipped ? scoreB : scoreA; }
	int rightScore() const { return flipped ? scoreA : scoreB; }
	const std::optional<std::string> &leftX() const { return flipped ? xB : xA; }
	const std::optional<std::string> &rightX() const { return flipped ? xA : xB; }
	bool complete() const;
	json::Value toPublicJson() const; // currentMatch shape (schemaVersion 1)
};

struct StationState {
	std::string scoreSource = "local";
	std::optional<MatchRow> current;
	Draft draft;
	bool undoAvailable = false;
};

struct PositionInput {
	std::string sessionId;
	int64_t elapsedMs = 0;
};

enum class Side { Left, Right };

struct OpResult {
	Err err = Err::None;
	std::string message;
	StationState state;          // committed state after the operation (or unchanged state on error)
	bool matchChanged = false;   // emit MatchChanged after commit
	bool draftChanged = false;
	std::string markerId;        // marker created with the operation, if any
	std::string responseJson;    // vendor response (external operations)
	bool replayed = false;       // stored response returned for a resent request
	bool ok() const { return err == Err::None; }
};

struct ExternalNextMatch {
	std::string requestId; // normalized UUID
	std::string payloadHash;
	DraftFields fields;
	std::optional<int64_t> expectedDraftRevision;
};

struct ExternalScore {
	std::string requestId;
	std::string payloadHash;
	std::string matchId;
	int64_t expectedRevision = 0;
	int leftScore = 0, rightScore = 0;
};

class TournamentStore {
public:
	TournamentStore(Db &db, Clock &clock);

	StationState load();

	// Local draft autosave. Same values do not advance the revision.
	OpResult saveDraft(int64_t expectedRevision, const DraftFields &fields);
	OpResult resetForNewStream(int64_t expectedDraftRevision, const std::optional<std::string> &expectedMatchId,
				   const std::optional<int64_t> &expectedMatchRevision);
	// Publishes the working values as the new current card in one transaction.
	OpResult startNextMatch(int64_t expectedDraftRevision, const DraftFields &fields,
				const std::vector<PositionInput> &positions);
	OpResult increment(Side side, const std::string &matchId, int64_t expectedRevision,
			   const std::vector<PositionInput> &positions);
	OpResult undoIncrement(const std::string &matchId, int64_t expectedRevision,
			       const std::vector<PositionInput> &positions);
	OpResult correctScore(const std::string &matchId, int64_t expectedRevision, int left, int right,
			      const std::vector<PositionInput> &positions);
	OpResult swapSides(const std::string &matchId, int64_t expectedRevision);
	OpResult setScoreSource(const std::string &expectedSource, const std::string &newSource,
				const std::optional<std::string> &expectedMatchId,
				const std::optional<int64_t> &expectedRevision);

	// External (obs-websocket) operations. Resent requests return the stored response.
	OpResult externalSetNextMatch(const ExternalNextMatch &req);
	OpResult externalSetScore(const ExternalScore &req, const std::vector<PositionInput> &positions);

	json::Value currentMatchJson(const StationState &s) const;
	std::vector<json::Value> actionsFor(const std::string &matchId);

private:
	Draft readDraft();
	std::optional<MatchRow> readMatch(const std::string &matchId);
	std::string readScoreSource();
	std::optional<std::string> readCurrentMatchId();
	bool undoAvailable(const std::string &matchId);
	StationState readState();
	void closeMatch(const std::string &matchId, int64_t now);
	void resetDraft(int64_t nextRevision, int64_t now);
	int64_t insertAction(const MatchRow &m, const std::string &kind, const std::string &origin,
			     const json::Value &before, const json::Value &after, const std::optional<std::string> &participant,
			     const std::optional<int64_t> &reverts);
	void writeMatchScore(const MatchRow &m);
	std::string insertMarker(const std::string &kind, const std::string &label,
				 const std::optional<std::string> &matchId, const json::Value &details,
				 const std::vector<PositionInput> &positions, bool chapterIncluded);
	void recordScoreMarker(const MatchRow &before, const MatchRow &after, const std::string &operation,
			       const std::string &label, const std::vector<PositionInput> &positions);
	OpResult fail(Err e, std::string msg = {});
	std::optional<std::string> lookupRequest(const std::string &requestId, const std::string &operation,
						 const std::string &hash, bool &conflict);
	void storeRequest(const std::string &requestId, const std::string &operation, const std::string &hash,
			  const std::string &response);

	Db &db_;
	Clock &clock_;
};

json::Value scoreJson(const MatchRow &m);

// Public X in the local draft (v6). A side whose name was rewritten loses its X: it belonged to the player
// the tournament side sent. Swapping the draft sides moves each X with its name.
DraftFields dropXOfRenamedSides(const DraftFields &before, DraftFields after);
DraftFields swapDraftSides(DraftFields f);

} // namespace pbk
