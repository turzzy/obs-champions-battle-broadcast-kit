#include "tournament.hpp"
#include "i18n.hpp"

#include "clock.hpp"
#include "db.hpp"
#include "hash.hpp"
#include "text.hpp"

namespace pbk {

const char *errCode(Err e)
{
	switch (e) {
	case Err::None:
		return "";
	case Err::InvalidRequest:
		return "invalid_request";
	case Err::UnknownStation:
		return "unknown_station";
	case Err::ScoreSourceMismatch:
		return "score_source_mismatch";
	case Err::DraftConflict:
		return "draft_conflict";
	case Err::MatchConflict:
		return "match_conflict";
	case Err::RequestIdConflict:
		return "request_id_conflict";
	case Err::StorageUnavailable:
		return "storage_unavailable";
	case Err::NoCurrentMatch:
		return "no_current_match";
	case Err::SetComplete:
		return "set_complete";
	case Err::NothingToUndo:
		return "nothing_to_undo";
	case Err::Validation:
		return "validation";
	}
	return "unknown";
}

std::string errMessage(Err e)
{
	switch (e) {
	case Err::None:
		return "";
	case Err::InvalidRequest:
		return tl("要求の形式または値が正しくありません");
	case Err::UnknownStation:
		return tl("卓IDが違います（初版は main のみ）");
	case Err::ScoreSourceMismatch:
		return tl("現在の採点元では得点を変更できません");
	case Err::DraftConflict:
		return tl("次戦の下書きが更新されています。内容を確認してください");
	case Err::MatchConflict:
		return tl("対戦カードまたは版が古くなっています。最新の状態を確認してください");
	case Err::RequestIdConflict:
		return tl("同じ requestId が別の内容で使われています");
	case Err::StorageUnavailable:
		return tl("保存できませんでした");
	case Err::NoCurrentMatch:
		return tl("放送中の対戦がありません");
	case Err::SetComplete:
		return tl("セット終了後は加点できません。訂正または次の試合を開始してください");
	case Err::NothingToUndo:
		return tl("取り消せる加点がありません。必要なら「得点を訂正」を使ってください");
	case Err::Validation:
		return tl("入力内容を確認してください");
	}
	return "";
}

bool MatchRow::complete() const
{
	int w = text::winsNeeded(format);
	return scoreA >= w || scoreB >= w;
}

json::Value MatchRow::toPublicJson() const
{
	json::Value v = json::Value::object();
	v.set("matchId", matchId);
	v.set("stationId", stationId);
	v.set("revision", static_cast<long long>(revision));
	v.set("sidesSwapped", flipped);
	v.set("leftName", leftName());
	v.set("rightName", rightName());
	v.set("leftScore", leftScore());
	v.set("rightScore", rightScore());
	v.set("externalMatchRef", externalRef ? json::Value(*externalRef) : json::Value());
	// Only the sides that have a public X carry the item (API version 1 stays compatible).
	if (leftX())
		v.set("leftX", *leftX());
	if (rightX())
		v.set("rightX", *rightX());
	v.set("round", round);
	v.set("format", format);
	v.set("status", complete() ? "complete" : "inProgress");
	return v;
}

DraftFields dropXOfRenamedSides(const DraftFields &before, DraftFields after)
{
	if (text::trim(after.left) != text::trim(before.left))
		after.leftX.reset();
	if (text::trim(after.right) != text::trim(before.right))
		after.rightX.reset();
	return after;
}

DraftFields swapDraftSides(DraftFields f)
{
	std::swap(f.left, f.right);
	std::swap(f.leftX, f.rightX);
	return f;
}

json::Value scoreJson(const MatchRow &m)
{
	json::Value v = json::Value::object();
	v.set("scoreA", m.scoreA);
	v.set("scoreB", m.scoreB);
	v.set("flipped", m.flipped);
	return v;
}

namespace {

json::Value publicScore(const MatchRow &m)
{
	json::Value v = json::Value::object();
	v.set("left", m.leftScore());
	v.set("right", m.rightScore());
	return v;
}

std::string errorResponse(Err e, const std::string &message, const char *ctxKey = nullptr,
			  json::Value ctx = json::Value())
{
	json::Value r = json::Value::object();
	r.set("ok", false);
	json::Value err = json::Value::object();
	err.set("code", errCode(e));
	err.set("message", message.empty() ? errMessage(e) : message);
	r.set("error", err);
	if (ctxKey)
		r.set(ctxKey, std::move(ctx));
	return r.dump();
}

bool validScores(const std::string &format, int a, int b)
{
	int w = text::winsNeeded(format);
	if (a < 0 || b < 0 || a > w || b > w)
		return false;
	return !(a == w && b == w);
}

} // namespace

TournamentStore::TournamentStore(Db &db, Clock &clock) : db_(db), clock_(clock) {}

OpResult TournamentStore::fail(Err e, std::string msg)
{
	OpResult r;
	r.err = e;
	r.message = msg.empty() ? errMessage(e) : std::move(msg);
	try {
		r.state = readState();
	} catch (...) {
	}
	return r;
}

Draft TournamentStore::readDraft()
{
	Db::Stmt st(db_, "SELECT revision, left_name, right_name, round_label, format, external_match_ref, updated_at_ms, "
			 "left_x, right_x FROM match_draft WHERE station_id=?");
	st.bind(1, kStationId);
	Draft d;
	if (st.step()) {
		d.revision = st.i64(0);
		d.fields.left = st.text(1);
		d.fields.right = st.text(2);
		d.fields.round = st.text(3);
		d.fields.format = st.text(4);
		d.fields.externalRef = st.optText(5);
		d.updatedAtMs = st.i64(6);
		d.fields.leftX = st.optText(7);
		d.fields.rightX = st.optText(8);
	}
	return d;
}

std::optional<MatchRow> TournamentStore::readMatch(const std::string &matchId)
{
	Db::Stmt st(db_, "SELECT match_id, station_id, revision, name_a, name_b, round_label, format, score_a, score_b, "
			 "flipped, external_match_ref, started_at_ms, closed_at_ms, x_a, x_b FROM match WHERE match_id=?");
	st.bind(1, matchId);
	if (!st.step())
		return std::nullopt;
	MatchRow m;
	m.matchId = st.text(0);
	m.stationId = st.text(1);
	m.revision = st.i64(2);
	m.nameA = st.text(3);
	m.nameB = st.text(4);
	m.round = st.text(5);
	m.format = st.text(6);
	m.scoreA = static_cast<int>(st.i64(7));
	m.scoreB = static_cast<int>(st.i64(8));
	m.flipped = st.i64(9) != 0;
	m.externalRef = st.optText(10);
	m.startedAtMs = st.i64(11);
	m.closedAtMs = st.optI64(12);
	m.xA = st.optText(13);
	m.xB = st.optText(14);
	return m;
}

std::string TournamentStore::readScoreSource()
{
	Db::Stmt st(db_, "SELECT score_source FROM station WHERE station_id=?");
	st.bind(1, kStationId);
	return st.step() ? st.text(0) : std::string("local");
}

std::optional<std::string> TournamentStore::readCurrentMatchId()
{
	Db::Stmt st(db_, "SELECT current_match_id FROM station WHERE station_id=?");
	st.bind(1, kStationId);
	if (!st.step())
		return std::nullopt;
	return st.optText(0);
}

bool TournamentStore::undoAvailable(const std::string &matchId)
{
	Db::Stmt st(db_, "SELECT action_id, kind, reverts_action_id FROM match_action WHERE match_id=? ORDER BY revision DESC");
	st.bind(1, matchId);
	std::vector<int64_t> reverted;
	while (st.step()) {
		std::string kind = st.text(1);
		if (kind == "swap")
			continue;
		if (kind == "undo_increment") {
			if (auto r = st.optI64(2))
				reverted.push_back(*r);
			continue;
		}
		if (kind == "increment") {
			bool done = false;
			for (auto r : reverted)
				done = done || r == st.i64(0);
			if (done)
				continue;
			return true;
		}
		return false; // start, correct_score, external_score, score_source_changed end the undo chain
	}
	return false;
}

StationState TournamentStore::readState()
{
	StationState s;
	s.scoreSource = readScoreSource();
	if (auto id = readCurrentMatchId())
		s.current = readMatch(*id);
	s.draft = readDraft();
	s.undoAvailable = s.current && s.scoreSource == "local" && undoAvailable(s.current->matchId);
	return s;
}

StationState TournamentStore::load()
{
	return readState();
}

json::Value TournamentStore::currentMatchJson(const StationState &s) const
{
	return s.current ? s.current->toPublicJson() : json::Value();
}

std::vector<json::Value> TournamentStore::actionsFor(const std::string &matchId)
{
	std::vector<json::Value> out;
	Db::Stmt st(db_, "SELECT action_id, revision, kind, origin, before_json, after_json, participant, reverts_action_id "
			 "FROM match_action WHERE match_id=? ORDER BY revision");
	st.bind(1, matchId);
	while (st.step()) {
		json::Value v = json::Value::object();
		v.set("actionId", static_cast<long long>(st.i64(0)));
		v.set("revision", static_cast<long long>(st.i64(1)));
		v.set("kind", st.text(2));
		v.set("origin", st.text(3));
		v.set("before", json::Value::parse(st.text(4)).value_or(json::Value()));
		v.set("after", json::Value::parse(st.text(5)).value_or(json::Value()));
		v.set("participant", st.optText(6));
		v.set("reverts", st.isNull(7) ? json::Value() : json::Value(static_cast<long long>(st.i64(7))));
		out.push_back(std::move(v));
	}
	return out;
}

int64_t TournamentStore::insertAction(const MatchRow &m, const std::string &kind, const std::string &origin,
				      const json::Value &before, const json::Value &after,
				      const std::optional<std::string> &participant, const std::optional<int64_t> &reverts)
{
	Db::Stmt st(db_, "INSERT INTO match_action(match_id, revision, kind, origin, before_json, after_json, participant, "
			 "reverts_action_id, created_at_ms) VALUES(?,?,?,?,?,?,?,?,?)");
	st.bind(1, m.matchId)
		.bind(2, m.revision)
		.bind(3, kind)
		.bind(4, origin)
		.bind(5, before.dump())
		.bind(6, after.dump())
		.bind(7, participant)
		.bind(8, reverts)
		.bind(9, clock_.wallMs());
	st.run();
	Db::Stmt id(db_, "SELECT last_insert_rowid()");
	id.step();
	return id.i64(0);
}

void TournamentStore::writeMatchScore(const MatchRow &m)
{
	Db::Stmt st(db_, "UPDATE match SET revision=?, score_a=?, score_b=?, flipped=? WHERE match_id=?");
	st.bind(1, m.revision).bind(2, m.scoreA).bind(3, m.scoreB).bind(4, m.flipped).bind(5, m.matchId);
	st.run();
}

std::string TournamentStore::insertMarker(const std::string &kind, const std::string &label,
					  const std::optional<std::string> &matchId, const json::Value &details,
					  const std::vector<PositionInput> &positions, bool chapterIncluded)
{
	if (positions.empty())
		return {};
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
		st.bind(1, id).bind(2, seq).bind(3, kind).bind(4, label).bind(5, matchId).bind(6, clock_.wallMs()).bind(7, details.dump());
		st.run();
	}
	Db::Stmt pos(db_, "INSERT INTO marker_position(marker_id, session_id, elapsed_ms, chapter_included) VALUES(?,?,?,?)");
	for (const auto &p : positions) {
		pos.reset();
		pos.bind(1, id).bind(2, p.sessionId).bind(3, p.elapsedMs < 0 ? int64_t(0) : p.elapsedMs).bind(4, chapterIncluded);
		pos.run();
	}
	return id;
}

void TournamentStore::recordScoreMarker(const MatchRow &before, const MatchRow &after, const std::string &operation,
					const std::string &label, const std::vector<PositionInput> &positions)
{
	json::Value d = json::Value::object();
	d.set("operation", operation);
	d.set("before", publicScore(before));
	d.set("after", publicScore(after));
	insertMarker("score_changed", text::truncateWithEllipsis(label, text::kMaxMarkerLabelCodepoints), after.matchId, d,
		     positions, false);
}

std::optional<std::string> TournamentStore::lookupRequest(const std::string &requestId, const std::string &operation,
							  const std::string &hash, bool &conflict)
{
	conflict = false;
	Db::Stmt st(db_, "SELECT operation, payload_hash, response_json FROM external_request WHERE request_id=?");
	st.bind(1, requestId);
	if (!st.step())
		return std::nullopt;
	if (st.text(0) == operation && st.text(1) == hash)
		return st.text(2);
	conflict = true;
	return std::nullopt;
}

void TournamentStore::storeRequest(const std::string &requestId, const std::string &operation, const std::string &hash,
				   const std::string &response)
{
	Db::Stmt st(db_, "INSERT INTO external_request(request_id, operation, payload_hash, response_json, created_at_ms) "
			 "VALUES(?,?,?,?,?)");
	st.bind(1, requestId).bind(2, operation).bind(3, hash).bind(4, response).bind(5, clock_.wallMs());
	st.run();
}

OpResult TournamentStore::saveDraft(int64_t expectedRevision, const DraftFields &fields)
{
	try {
		Db::Tx tx(db_, "saveDraft");
		Draft d = readDraft();
		if (d.revision != expectedRevision)
			return fail(Err::DraftConflict);
		OpResult r;
		if (d.fields == fields) {
			r.state = readState();
			return r;
		}
		Db::Stmt st(db_, "UPDATE match_draft SET revision=?, left_name=?, right_name=?, round_label=?, format=?, "
				 "external_match_ref=?, updated_at_ms=?, left_x=?, right_x=? WHERE station_id=?");
		st.bind(1, d.revision + 1)
			.bind(2, fields.left)
			.bind(3, fields.right)
			.bind(4, fields.round)
			.bind(5, fields.format)
			.bind(6, fields.externalRef)
			.bind(7, clock_.wallMs())
			.bind(8, fields.leftX)
			.bind(9, fields.rightX)
			.bind(10, kStationId);
		st.run();
		r.state = readState();
		r.draftChanged = true;
		tx.commit();
		return r;
	} catch (const std::exception &e) {
		return fail(Err::StorageUnavailable, std::string(errMessage(Err::StorageUnavailable)) + tl("（") + e.what() + tl("）"));
	}
}

void TournamentStore::closeMatch(const std::string &matchId, int64_t now)
{
	Db::Stmt st(db_, "UPDATE match SET closed_at_ms=? WHERE match_id=? AND closed_at_ms IS NULL");
	st.bind(1, now).bind(2, matchId).run();
}

void TournamentStore::resetDraft(int64_t nextRevision, int64_t now)
{
	Db::Stmt st(db_, "UPDATE match_draft SET revision=?, left_name='', right_name='', round_label='', "
			 "format='BO1', external_match_ref=NULL, left_x=NULL, right_x=NULL, updated_at_ms=? WHERE station_id=?");
	st.bind(1, nextRevision).bind(2, now).bind(3, kStationId).run();
}

OpResult TournamentStore::resetForNewStream(int64_t expectedDraftRevision, const std::optional<std::string> &expectedMatchId,
					   const std::optional<int64_t> &expectedMatchRevision)
{
	try {
		Db::Tx tx(db_, "resetTournament");
		const StationState before = readState();
		if (before.draft.revision != expectedDraftRevision)
			return fail(Err::DraftConflict);
		if (const auto &match = before.current) {
			if (match->matchId != expectedMatchId || match->revision != expectedMatchRevision)
				return fail(Err::MatchConflict);
		} else if (expectedMatchId) {
			return fail(Err::MatchConflict);
		}
		const int64_t now = clock_.wallMs();
		if (before.current)
			closeMatch(before.current->matchId, now);
		Db::Stmt st(db_, "UPDATE station SET current_match_id=NULL, score_source='local' WHERE station_id=?");
		st.bind(1, kStationId).run();
		resetDraft(before.draft.revision + 1, now);
		OpResult result;
		result.state = readState();
		result.matchChanged = before.current.has_value() || before.scoreSource != result.state.scoreSource;
		result.draftChanged = true;
		tx.commit();
		return result;
	} catch (const std::exception &e) {
		return fail(Err::StorageUnavailable, std::string(errMessage(Err::StorageUnavailable)) + tl("（") + e.what() + tl("）"));
	}
}

OpResult TournamentStore::startNextMatch(int64_t expectedDraftRevision, const DraftFields &in,
					 const std::vector<PositionInput> &positions)
{
	DraftFields f = in;
	f.left = text::trim(f.left);
	f.right = text::trim(f.right);
	f.round = text::trim(f.round);
	auto fmt = text::normalizeFormat(f.format);
	auto le = text::validateLabel(f.left, true), re = text::validateLabel(f.right, true),
	     ro = text::validateLabel(f.round, false);
	if (le != text::FieldError::None)
		return fail(Err::Validation, std::string(tl("左の選手名：")) + text::fieldErrorMessage(le));
	if (re != text::FieldError::None)
		return fail(Err::Validation, std::string(tl("右の選手名：")) + text::fieldErrorMessage(re));
	if (ro != text::FieldError::None)
		return fail(Err::Validation, std::string(tl("ラウンド：")) + text::fieldErrorMessage(ro));
	if (!fmt)
		return fail(Err::Validation, tl("試合形式は BO1 または BO3 です"));
	f.format = *fmt;
	for (auto *x : {&f.leftX, &f.rightX}) {
		if (!*x)
			continue;
		std::string t = text::trim(**x);
		if (t.empty()) {
			x->reset(); // blank means no X
			continue;
		}
		auto xe = text::validateLabel(t, false);
		if (xe != text::FieldError::None)
			return fail(Err::Validation, std::string(x == &f.leftX ? tl("左のX：") : tl("右のX：")) + text::fieldErrorMessage(xe));
		*x = t;
	}
	try {
		Db::Tx tx(db_, "startNextMatch");
		Draft d = readDraft();
		if (d.revision != expectedDraftRevision)
			return fail(Err::DraftConflict);
		int64_t now = clock_.wallMs();
		if (auto old = readCurrentMatchId())
			closeMatch(*old, now);
		MatchRow m;
		m.matchId = newUuid();
		m.stationId = kStationId;
		m.revision = 1;
		m.nameA = f.left;
		m.nameB = f.right;
		m.round = f.round;
		m.format = f.format;
		m.externalRef = f.externalRef;
		m.xA = f.leftX;
		m.xB = f.rightX;
		m.startedAtMs = now;
		{
			Db::Stmt st(db_, "INSERT INTO match(match_id, station_id, revision, name_a, name_b, round_label, format, "
					 "external_match_ref, started_at_ms, x_a, x_b) VALUES(?,?,?,?,?,?,?,?,?,?,?)");
			st.bind(1, m.matchId).bind(2, m.stationId).bind(3, m.revision).bind(4, m.nameA).bind(5, m.nameB);
			st.bind(6, m.round).bind(7, m.format).bind(8, m.externalRef).bind(9, now).bind(10, m.xA).bind(11, m.xB);
			st.run();
		}
		{
			Db::Stmt st(db_, "UPDATE station SET current_match_id=? WHERE station_id=?");
			st.bind(1, m.matchId).bind(2, kStationId);
			st.run();
		}
		insertAction(m, "start", "local", json::Value::object(), scoreJson(m), std::nullopt, std::nullopt);
		json::Value details = json::Value::object();
		details.set("matchId", m.matchId);
		details.set("round", m.round);
		details.set("format", m.format);
		details.set("leftName", m.nameA);
		details.set("rightName", m.nameB);
		OpResult r;
		r.markerId = insertMarker("match_start", text::matchStartLabel(m.round, m.nameA, m.nameB), m.matchId, details,
					  positions, true);
		resetDraft(d.revision + 1, now);
		r.state = readState();
		r.matchChanged = true;
		r.draftChanged = true;
		tx.commit();
		return r;
	} catch (const std::exception &e) {
		return fail(Err::StorageUnavailable, std::string(errMessage(Err::StorageUnavailable)) + tl("（") + e.what() + tl("）"));
	}
}

OpResult TournamentStore::increment(Side side, const std::string &matchId, int64_t expectedRevision,
				    const std::vector<PositionInput> &positions)
{
	try {
		Db::Tx tx(db_, "increment");
		if (readScoreSource() != "local")
			return fail(Err::ScoreSourceMismatch, tl("大会ソフトで採点中です"));
		auto curId = readCurrentMatchId();
		if (!curId)
			return fail(Err::NoCurrentMatch);
		auto cur = readMatch(*curId);
		if (!cur || cur->matchId != matchId || cur->revision != expectedRevision)
			return fail(Err::MatchConflict);
		if (cur->complete())
			return fail(Err::SetComplete);
		MatchRow after = *cur;
		bool toA = (side == Side::Left) == !cur->flipped;
		(toA ? after.scoreA : after.scoreB) += 1;
		after.revision += 1;
		writeMatchScore(after);
		insertAction(after, "increment", "local", scoreJson(*cur), scoreJson(after), std::string(toA ? "A" : "B"),
			     std::nullopt);
		recordScoreMarker(*cur, after, "increment", std::string(tl("加点 ")) + (toA ? after.nameA : after.nameB), positions);
		OpResult r;
		r.state = readState();
		r.matchChanged = true;
		tx.commit();
		return r;
	} catch (const std::exception &e) {
		return fail(Err::StorageUnavailable, std::string(errMessage(Err::StorageUnavailable)) + tl("（") + e.what() + tl("）"));
	}
}

OpResult TournamentStore::undoIncrement(const std::string &matchId, int64_t expectedRevision,
					const std::vector<PositionInput> &positions)
{
	try {
		Db::Tx tx(db_, "undoIncrement");
		if (readScoreSource() != "local")
			return fail(Err::ScoreSourceMismatch, tl("大会ソフトで採点中です"));
		auto curId = readCurrentMatchId();
		if (!curId)
			return fail(Err::NoCurrentMatch);
		auto cur = readMatch(*curId);
		if (!cur || cur->matchId != matchId || cur->revision != expectedRevision)
			return fail(Err::MatchConflict);
		std::optional<int64_t> target;
		std::string participant;
		{
			Db::Stmt st(db_, "SELECT action_id, kind, participant, reverts_action_id FROM match_action "
					 "WHERE match_id=? ORDER BY revision DESC");
			st.bind(1, matchId);
			std::vector<int64_t> reverted;
			while (st.step()) {
				std::string kind = st.text(1);
				if (kind == "swap")
					continue;
				if (kind == "undo_increment") {
					if (auto rv = st.optI64(3))
						reverted.push_back(*rv);
					continue;
				}
				if (kind == "increment") {
					bool done = false;
					for (auto rv : reverted)
						done = done || rv == st.i64(0);
					if (done)
						continue;
					target = st.i64(0);
					participant = st.text(2);
					}
				break;
			}
		}
		if (!target)
			return fail(Err::NothingToUndo);
		MatchRow after = *cur;
		int &score = participant == "A" ? after.scoreA : after.scoreB;
		if (score <= 0)
			return fail(Err::NothingToUndo);
		score -= 1;
		after.revision += 1;
		writeMatchScore(after);
		insertAction(after, "undo_increment", "local", scoreJson(*cur), scoreJson(after), participant, target);
		recordScoreMarker(*cur, after, "undo_increment",
				  std::string(tl("加点取消 ")) + (participant == "A" ? after.nameA : after.nameB), positions);
		OpResult r;
		r.state = readState();
		r.matchChanged = true;
		tx.commit();
		return r;
	} catch (const std::exception &e) {
		return fail(Err::StorageUnavailable, std::string(errMessage(Err::StorageUnavailable)) + tl("（") + e.what() + tl("）"));
	}
}

OpResult TournamentStore::correctScore(const std::string &matchId, int64_t expectedRevision, int left, int right,
				       const std::vector<PositionInput> &positions)
{
	try {
		Db::Tx tx(db_, "correctScore");
		if (readScoreSource() != "local")
			return fail(Err::ScoreSourceMismatch, tl("大会ソフトで採点中です"));
		auto curId = readCurrentMatchId();
		if (!curId)
			return fail(Err::NoCurrentMatch);
		auto cur = readMatch(*curId);
		if (!cur || cur->matchId != matchId || cur->revision != expectedRevision)
			return fail(Err::MatchConflict, tl("対戦カードが切り替わっています。現在のカードを確認してください"));
		if (!validScores(cur->format, left, right))
			return fail(Err::Validation, cur->format == "BO3"
							     ? tl("BO3の得点は0〜2で、両者同時に2にはできません")
							     : tl("BO1の得点は0〜1で、両者同時に1にはできません"));
		if (cur->leftScore() == left && cur->rightScore() == right) {
			OpResult r;
			r.state = readState();
			return r;
		}
		MatchRow after = *cur;
		after.scoreA = cur->flipped ? right : left;
		after.scoreB = cur->flipped ? left : right;
		after.revision += 1;
		writeMatchScore(after);
		insertAction(after, "correct_score", "local", scoreJson(*cur), scoreJson(after), std::nullopt, std::nullopt);
		recordScoreMarker(*cur, after, "correct_score", tl("得点訂正"), positions);
		OpResult r;
		r.state = readState();
		r.matchChanged = true;
		tx.commit();
		return r;
	} catch (const std::exception &e) {
		return fail(Err::StorageUnavailable, std::string(errMessage(Err::StorageUnavailable)) + tl("（") + e.what() + tl("）"));
	}
}

OpResult TournamentStore::swapSides(const std::string &matchId, int64_t expectedRevision)
{
	try {
		Db::Tx tx(db_, "swapSides");
		auto curId = readCurrentMatchId();
		if (!curId)
			return fail(Err::NoCurrentMatch);
		auto cur = readMatch(*curId);
		if (!cur || cur->matchId != matchId || cur->revision != expectedRevision)
			return fail(Err::MatchConflict);
		MatchRow after = *cur;
		after.flipped = !after.flipped;
		after.revision += 1;
		writeMatchScore(after);
		insertAction(after, "swap", "local", scoreJson(*cur), scoreJson(after), std::nullopt, std::nullopt);
		OpResult r;
		r.state = readState();
		r.matchChanged = true;
		tx.commit();
		return r;
	} catch (const std::exception &e) {
		return fail(Err::StorageUnavailable, std::string(errMessage(Err::StorageUnavailable)) + tl("（") + e.what() + tl("）"));
	}
}

OpResult TournamentStore::setScoreSource(const std::string &expectedSource, const std::string &newSource,
					 const std::optional<std::string> &expectedMatchId,
					 const std::optional<int64_t> &expectedRevision)
{
	if (newSource != "local" && newSource != "external")
		return fail(Err::Validation, tl("採点元の値が正しくありません"));
	try {
		Db::Tx tx(db_, "setScoreSource");
		std::string sc = readScoreSource();
		if (sc != expectedSource)
			return fail(Err::MatchConflict, tl("採点元が別の操作で変更されています"));
		OpResult r;
		if (sc == newSource) {
			r.state = readState();
			return r;
		}
		std::optional<MatchRow> cur;
		if (auto id = readCurrentMatchId())
			cur = readMatch(*id);
		if (cur) {
			if (!expectedMatchId || *expectedMatchId != cur->matchId || !expectedRevision ||
			    *expectedRevision != cur->revision)
				return fail(Err::MatchConflict);
			MatchRow after = *cur;
			after.revision += 1;
			writeMatchScore(after);
			json::Value before = scoreJson(*cur), aft = scoreJson(after);
			before.set("scoreSource", sc);
			aft.set("scoreSource", newSource);
			insertAction(after, "score_source_changed", "local", before, aft, std::nullopt, std::nullopt);
		}
		Db::Stmt st(db_, "UPDATE station SET score_source=? WHERE station_id=?");
		st.bind(1, newSource).bind(2, kStationId);
		st.run();
		r.state = readState();
		r.matchChanged = cur.has_value();
		tx.commit();
		return r;
	} catch (const std::exception &e) {
		return fail(Err::StorageUnavailable, std::string(errMessage(Err::StorageUnavailable)) + tl("（") + e.what() + tl("）"));
	}
}

OpResult TournamentStore::externalSetNextMatch(const ExternalNextMatch &req)
{
	const std::string op = "SetNextMatch";
	try {
		Db::Tx tx(db_, op);
		bool conflict = false;
		if (auto stored = lookupRequest(req.requestId, op, req.payloadHash, conflict)) {
			OpResult r;
			r.replayed = true;
			r.responseJson = *stored;
			r.state = readState();
			return r;
		}
		if (conflict) {
			OpResult r = fail(Err::RequestIdConflict);
			r.responseJson = errorResponse(Err::RequestIdConflict, {});
			return r;
		}
		Draft d = readDraft();
		bool ok = req.expectedDraftRevision ? *req.expectedDraftRevision == d.revision : d.fields.isEmpty();
		if (!ok) {
			OpResult r = fail(Err::DraftConflict);
			r.responseJson = errorResponse(Err::DraftConflict, {}, "draftRevision", static_cast<long long>(d.revision));
			return r;
		}
		OpResult r;
		int64_t rev = d.revision;
		if (d.fields != req.fields) {
			rev = d.revision + 1;
			Db::Stmt st(db_, "UPDATE match_draft SET revision=?, left_name=?, right_name=?, round_label=?, format=?, "
					 "external_match_ref=?, updated_at_ms=?, left_x=?, right_x=? WHERE station_id=?");
			st.bind(1, rev)
				.bind(2, req.fields.left)
				.bind(3, req.fields.right)
				.bind(4, req.fields.round)
				.bind(5, req.fields.format)
				.bind(6, req.fields.externalRef)
				.bind(7, clock_.wallMs())
				.bind(8, req.fields.leftX)
				.bind(9, req.fields.rightX)
				.bind(10, kStationId);
			st.run();
			r.draftChanged = true;
		}
		json::Value resp = json::Value::object();
		resp.set("ok", true);
		resp.set("draftRevision", static_cast<long long>(rev));
		r.responseJson = resp.dump();
		storeRequest(req.requestId, op, req.payloadHash, r.responseJson);
		r.state = readState();
		tx.commit();
		return r;
	} catch (const std::exception &e) {
		OpResult r = fail(Err::StorageUnavailable, std::string(errMessage(Err::StorageUnavailable)) + tl("（") + e.what() + tl("）"));
		r.draftChanged = false;
		r.responseJson = errorResponse(Err::StorageUnavailable, {});
		return r;
	}
}

OpResult TournamentStore::externalSetScore(const ExternalScore &req, const std::vector<PositionInput> &positions)
{
	const std::string op = "SetScore";
	try {
		Db::Tx tx(db_, op);
		bool conflict = false;
		if (auto stored = lookupRequest(req.requestId, op, req.payloadHash, conflict)) {
			OpResult r;
			r.replayed = true;
			r.responseJson = *stored;
			r.state = readState();
			return r;
		}
		if (conflict) {
			OpResult r = fail(Err::RequestIdConflict);
			r.responseJson = errorResponse(Err::RequestIdConflict, {});
			return r;
		}
		std::string sc = readScoreSource();
		if (sc != "external") {
			OpResult r = fail(Err::ScoreSourceMismatch);
			r.responseJson = errorResponse(Err::ScoreSourceMismatch, {}, "scoreSource", sc);
			return r;
		}
		std::optional<MatchRow> cur;
		if (auto id = readCurrentMatchId())
			cur = readMatch(*id);
		if (!cur || cur->matchId != req.matchId || cur->revision != req.expectedRevision) {
			OpResult r = fail(Err::MatchConflict);
			r.responseJson = errorResponse(Err::MatchConflict, {}, "currentMatch",
						       cur ? cur->toPublicJson() : json::Value());
			return r;
		}
		if (!validScores(cur->format, req.leftScore, req.rightScore)) {
			OpResult r = fail(Err::InvalidRequest);
			r.responseJson = errorResponse(Err::InvalidRequest, tl("得点が試合形式の範囲外です"), "currentMatch",
						       cur->toPublicJson());
			return r;
		}
		OpResult r;
		MatchRow after = *cur;
		if (cur->leftScore() != req.leftScore || cur->rightScore() != req.rightScore) {
			after.scoreA = cur->flipped ? req.rightScore : req.leftScore;
			after.scoreB = cur->flipped ? req.leftScore : req.rightScore;
			after.revision += 1;
			writeMatchScore(after);
			insertAction(after, "external_score", "external", scoreJson(*cur), scoreJson(after), std::nullopt,
				     std::nullopt);
			recordScoreMarker(*cur, after, "external_score", tl("外部の得点更新"), positions);
			r.matchChanged = true;
		}
		json::Value resp = json::Value::object();
		resp.set("ok", true);
		resp.set("currentMatch", after.toPublicJson());
		r.responseJson = resp.dump();
		storeRequest(req.requestId, op, req.payloadHash, r.responseJson);
		r.state = readState();
		tx.commit();
		return r;
	} catch (const std::exception &e) {
		OpResult r = fail(Err::StorageUnavailable, std::string(errMessage(Err::StorageUnavailable)) + tl("（") + e.what() + tl("）"));
		r.matchChanged = false;
		r.responseJson = errorResponse(Err::StorageUnavailable, {});
		return r;
	}
}

} // namespace pbk
