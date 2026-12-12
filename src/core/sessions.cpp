#include "sessions.hpp"
#include "i18n.hpp"

#include "clock.hpp"
#include "db.hpp"
#include "hash.hpp"
#include "text.hpp"

namespace pbk {

const char *outputKindName(OutputKind k)
{
	return k == OutputKind::Stream ? "stream" : "recording";
}

OutputClock::OutputClock(Clock &clock) : clock_(clock) {}

std::optional<SessionStartInfo> OutputClock::start(OutputKind kind, bool splitTrackable)
{
	std::lock_guard<std::mutex> lock(mtx_);
	auto &slot = kind == OutputKind::Stream ? stream_ : recording_;
	if (slot)
		return std::nullopt;
	Active a;
	a.id = newUuid();
	a.startMono = clock_.monoMs();
	a.trackable = splitTrackable;
	slot = a;
	if (kind == OutputKind::Recording)
		++recEpoch_;
	return SessionStartInfo{a.id, kind, clock_.wallMs(), splitTrackable};
}

std::optional<SessionEndInfo> OutputClock::stop(OutputKind kind)
{
	std::lock_guard<std::mutex> lock(mtx_);
	auto &slot = kind == OutputKind::Stream ? stream_ : recording_;
	if (!slot)
		return std::nullopt;
	int64_t now = clock_.monoMs();
	SessionEndInfo e;
	e.sessionId = slot->id;
	e.kind = kind;
	e.endedAtMs = clock_.wallMs();
	int64_t paused = slot->pausedTotal + (slot->pausedAt ? now - *slot->pausedAt : 0);
	e.durationMs = now - slot->startMono - paused;
	if (kind == OutputKind::Recording) {
		e.layout = !slot->trackable ? "unknown" : (slot->split ? "split" : "single");
		++recEpoch_;
	}
	slot.reset();
	return e;
}

bool OutputClock::pause()
{
	std::lock_guard<std::mutex> lock(mtx_);
	if (!recording_ || recording_->pausedAt)
		return false;
	recording_->pausedAt = clock_.monoMs();
	++recEpoch_;
	return true;
}

bool OutputClock::unpause()
{
	std::lock_guard<std::mutex> lock(mtx_);
	if (!recording_ || !recording_->pausedAt)
		return false;
	recording_->pausedTotal += clock_.monoMs() - *recording_->pausedAt;
	recording_->pausedAt.reset();
	++recEpoch_;
	return true;
}

bool OutputClock::fileChanged()
{
	std::lock_guard<std::mutex> lock(mtx_);
	if (!recording_)
		return false;
	recording_->split = true;
	++recEpoch_;
	return true;
}

std::vector<PositionInput> OutputClock::positionsNow() const
{
	std::lock_guard<std::mutex> lock(mtx_);
	std::vector<PositionInput> out;
	int64_t now = clock_.monoMs();
	if (stream_)
		out.push_back({stream_->id, now - stream_->startMono});
	if (recording_ && !recording_->pausedAt)
		out.push_back({recording_->id, now - recording_->startMono - recording_->pausedTotal});
	return out;
}

uint64_t OutputClock::recordingEpoch() const
{
	std::lock_guard<std::mutex> lock(mtx_);
	return recEpoch_;
}

bool OutputClock::recordingRunning() const
{
	std::lock_guard<std::mutex> lock(mtx_);
	return recording_ && !recording_->pausedAt;
}

bool OutputClock::anyRunning() const
{
	std::lock_guard<std::mutex> lock(mtx_);
	return stream_ || (recording_ && !recording_->pausedAt);
}

std::optional<std::string> OutputClock::activeSessionId(OutputKind kind) const
{
	std::lock_guard<std::mutex> lock(mtx_);
	const auto &slot = kind == OutputKind::Stream ? stream_ : recording_;
	if (!slot)
		return std::nullopt;
	return slot->id;
}

SessionStore::SessionStore(Db &db, Clock &clock) : db_(db), clock_(clock) {}

int SessionStore::markInterrupted()
{
	Db::Tx tx(db_, "markInterrupted");
	Db::Stmt st(db_, "UPDATE output_session SET state='interrupted' WHERE state='active'");
	st.run();
	Db::Stmt n(db_, "SELECT changes()");
	n.step();
	int changed = static_cast<int>(n.i64(0));
	tx.commit();
	return changed;
}

void SessionStore::insertSession(const SessionStartInfo &s, const std::string &title, const std::string &conditions,
				 const std::optional<std::string> &initialRole)
{
	Db::Tx tx(db_, "insertSession");
	Db::Stmt st(db_, "INSERT INTO output_session(session_id, kind, state, started_at_ms, recording_layout, "
			 "program_title_snapshot, conditions_snapshot, initial_scene_role) VALUES(?,?, 'active', ?,?,?,?,?)");
	std::optional<std::string> layout;
	if (s.kind == OutputKind::Recording)
		layout = "unknown";
	st.bind(1, s.sessionId).bind(2, outputKindName(s.kind)).bind(3, s.startedAtMs).bind(4, layout);
	st.bind(5, title).bind(6, conditions).bind(7, initialRole);
	st.run();
	tx.commit();
}

void SessionStore::endSession(const SessionEndInfo &e)
{
	Db::Tx tx(db_, "endSession");
	Db::Stmt st(db_, "UPDATE output_session SET state='ended', ended_at_ms=?, duration_ms=?, "
			 "recording_layout=COALESCE(?, recording_layout) WHERE session_id=?");
	st.bind(1, e.endedAtMs).bind(2, e.durationMs).bind(3, e.layout).bind(4, e.sessionId);
	st.run();
	tx.commit();
}

std::string SessionStore::addMarker(const std::string &kind, const std::string &label,
				    const std::optional<std::string> &matchId, const json::Value &details,
				    const std::vector<PositionChoice> &positions)
{
	if (positions.empty())
		return {};
	Db::Tx tx(db_, "addMarker");
	std::string id = newUuid();
	int64_t seq = 1;
	{
		Db::Stmt st(db_, "SELECT COALESCE(MAX(sequence),0)+1 FROM marker");
		if (st.step())
			seq = st.i64(0);
	}
	{
		Db::Stmt st(db_, "INSERT INTO marker(marker_id, sequence, kind, label, match_id, created_at_ms, details_json) "
				 "VALUES(?,?,?,?,?,?,?)");
		st.bind(1, id).bind(2, seq).bind(3, kind).bind(4, text::truncateWithEllipsis(label, text::kMaxMarkerLabelCodepoints));
		st.bind(5, matchId).bind(6, clock_.wallMs()).bind(7, details.dump());
		st.run();
	}
	Db::Stmt pos(db_, "INSERT INTO marker_position(marker_id, session_id, elapsed_ms, chapter_included) VALUES(?,?,?,?)");
	for (const auto &p : positions) {
		pos.reset();
		pos.bind(1, id).bind(2, p.position.sessionId).bind(3, p.position.elapsedMs < 0 ? int64_t(0) : p.position.elapsedMs);
		pos.bind(4, p.included);
		pos.run();
	}
	tx.commit();
	return id;
}

std::string SessionStore::addSceneMarker(const std::string &role, const std::string &label,
					 const std::vector<PositionInput> &positions)
{
	std::vector<PositionChoice> choices;
	for (const auto &p : positions) {
		bool include = false;
		if (role == "battle") {
			auto s = session(p.sessionId);
			bool startedElsewhere = s && s->initialSceneRole.value_or("") != "battle";
			Db::Stmt st(db_, "SELECT 1 FROM marker_position mp JOIN marker m ON m.marker_id=mp.marker_id "
					 "WHERE mp.session_id=? AND m.kind='scene_changed' AND json_extract(m.details_json,'$.role')='battle'");
			st.bind(1, p.sessionId);
			include = startedElsewhere && !st.step();
		}
		choices.push_back({p, include});
	}
	json::Value d = json::Value::object();
	d.set("role", role);
	return addMarker("scene_changed", label, std::nullopt, d, choices);
}

namespace {
SessionRow readSession(const Db::Stmt &st)
{
	SessionRow r;
	r.sessionId = st.text(0);
	r.kind = st.text(1);
	r.state = st.text(2);
	r.startedAtMs = st.i64(3);
	r.endedAtMs = st.optI64(4);
	r.layout = st.optText(5);
	r.durationMs = st.optI64(6);
	r.offsetSeconds = st.i64(7);
	r.titleSnapshot = st.text(8);
	r.conditionsSnapshot = st.text(9);
	r.initialSceneRole = st.optText(10);
	return r;
}
const char *kSessionCols = "session_id, kind, state, started_at_ms, ended_at_ms, recording_layout, duration_ms, "
			   "archive_offset_seconds, program_title_snapshot, conditions_snapshot, initial_scene_role";
} // namespace

std::vector<SessionRow> SessionStore::listSessions()
{
	std::vector<SessionRow> out;
	Db::Stmt st(db_, std::string("SELECT ") + kSessionCols + " FROM output_session ORDER BY started_at_ms DESC");
	while (st.step())
		out.push_back(readSession(st));
	return out;
}

std::optional<SessionRow> SessionStore::session(const std::string &id)
{
	Db::Stmt st(db_, std::string("SELECT ") + kSessionCols + " FROM output_session WHERE session_id=?");
	st.bind(1, id);
	if (!st.step())
		return std::nullopt;
	return readSession(st);
}

std::vector<MarkerEntry> SessionStore::entries(const std::string &sessionId)
{
	std::vector<MarkerEntry> out;
	Db::Stmt st(db_, "SELECT m.marker_id, m.sequence, m.kind, m.label, m.match_id, m.created_at_ms, m.shared_chapter_label, "
			 "m.details_json, mp.elapsed_ms, mp.chapter_included, mp.chapter_label, pr.undone_at_ms IS NOT NULL "
			 "FROM marker_position mp JOIN marker m ON m.marker_id=mp.marker_id "
			 "LEFT JOIN personal_result pr ON pr.marker_id=m.marker_id WHERE mp.session_id=? "
			 "ORDER BY mp.elapsed_ms, m.sequence");
	st.bind(1, sessionId);
	while (st.step()) {
		MarkerEntry e;
		e.markerId = st.text(0);
		e.sequence = st.i64(1);
		e.kind = st.text(2);
		e.label = st.text(3);
		e.matchId = st.optText(4);
		e.createdAtMs = st.i64(5);
		e.sharedLabel = st.optText(6);
		e.detailsJson = st.text(7);
		e.elapsedMs = st.i64(8);
		e.included = st.i64(9) != 0;
		e.chapterLabel = st.optText(10);
		e.undone = st.i64(11) != 0;
		out.push_back(std::move(e));
	}
	return out;
}

void SessionStore::setOffset(const std::string &sessionId, int64_t seconds)
{
	Db::Tx tx(db_, "setOffset");
	Db::Stmt st(db_, "UPDATE output_session SET archive_offset_seconds=? WHERE session_id=?");
	st.bind(1, seconds).bind(2, sessionId);
	st.run();
	tx.commit();
}

void SessionStore::setIncluded(const std::string &markerId, const std::string &sessionId, bool included)
{
	Db::Tx tx(db_, "setIncluded");
	Db::Stmt st(db_, "UPDATE marker_position SET chapter_included=? WHERE marker_id=? AND session_id=?");
	st.bind(1, included).bind(2, markerId).bind(3, sessionId);
	st.run();
	tx.commit();
}

namespace {
std::optional<std::string> normalizedLabel(const std::optional<std::string> &label)
{
	if (!label)
		return std::nullopt;
	std::string t = text::trim(*label);
	if (t.empty())
		return std::nullopt; // empty edit returns to the inherited label
	return text::truncateWithEllipsis(t, text::kMaxMarkerLabelCodepoints);
}
} // namespace

void SessionStore::setChapterLabel(const std::string &markerId, const std::string &sessionId,
				   const std::optional<std::string> &label)
{
	Db::Tx tx(db_, "setChapterLabel");
	Db::Stmt st(db_, "UPDATE marker_position SET chapter_label=? WHERE marker_id=? AND session_id=?");
	st.bind(1, normalizedLabel(label)).bind(2, markerId).bind(3, sessionId);
	st.run();
	tx.commit();
}

void SessionStore::setSharedLabel(const std::string &markerId, const std::optional<std::string> &label)
{
	Db::Tx tx(db_, "setSharedLabel");
	Db::Stmt st(db_, "UPDATE marker SET shared_chapter_label=? WHERE marker_id=?");
	st.bind(1, normalizedLabel(label)).bind(2, markerId);
	st.run();
	tx.commit();
}

void SessionStore::clearVideoAdjustments(const std::string &sessionId)
{
	Db::Tx tx(db_, "clearVideoAdjustments");
	Db::Stmt session(db_, "UPDATE output_session SET archive_offset_seconds=0 WHERE session_id=?");
	session.bind(1, sessionId).run();
	Db::Stmt chapters(db_, "UPDATE marker_position SET chapter_label=NULL WHERE session_id=? AND chapter_label IS NOT NULL");
	chapters.bind(1, sessionId).run();
	tx.commit();
}

ChapterOutcome finishManualMarker(bool dbOk, bool hadRecording, uint64_t capturedEpoch, uint64_t currentEpoch,
				  bool recordingRunning, ChapterPort &port)
{
	if (!dbOk || !hadRecording)
		return ChapterOutcome::NotApplicable;
	if (!port.available() || capturedEpoch != currentEpoch || !recordingRunning)
		return ChapterOutcome::TimeOnly;
	return port.addChapter(tl("見どころ")) ? ChapterOutcome::Added : ChapterOutcome::TimeOnly;
}

} // namespace pbk
