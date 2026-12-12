#include "record.hpp"
#include "i18n.hpp"

#include "clock.hpp"
#include "db.hpp"
#include "hash.hpp"

namespace pbk {

const char *outcomeKey(Outcome o)
{
	return o == Outcome::Win ? "win" : o == Outcome::Loss ? "loss" : "draw";
}

const char *outcomeLabel(Outcome o)
{
	return o == Outcome::Win ? tl("勝ち") : o == Outcome::Loss ? tl("負け") : tl("引き分け");
}

namespace {
const char *labelOfKey(const std::string &key)
{
	return key == "win" ? tl("勝ち") : key == "loss" ? tl("負け") : tl("引き分け");
}
} // namespace

std::string RecordState::text() const
{
	// A half-width space between the two halves ("7勝 3敗" / "7W 3L") reads more easily.
	// Draws only once there is one ("7勝 3敗 1分" / "7W 3L 1D").
	std::string t = std::to_string(wins) + tl("勝") + " " + std::to_string(losses) + tl("敗");
	if (draws > 0)
		t += " " + std::to_string(draws) + tl("分");
	return t;
}

RecordStore::RecordStore(Db &db, Clock &clock) : db_(db), clock_(clock) {}

RecordState RecordStore::read(const std::string &sourceUuid)
{
	RecordState s;
	Db::Stmt t(db_, "SELECT tally_id, started_at_ms FROM personal_tally WHERE source_uuid=? AND ended_at_ms IS NULL");
	t.bind(1, sourceUuid);
	if (!t.step())
		return s;
	s.tallyId = t.text(0);
	s.startedAtMs = t.i64(1);
	Db::Stmt c(db_, "SELECT COALESCE(SUM(outcome='win'),0), COALESCE(SUM(outcome='loss'),0), "
			"COALESCE(SUM(outcome='draw'),0) FROM personal_result WHERE tally_id=? AND undone_at_ms IS NULL");
	c.bind(1, *s.tallyId);
	if (c.step()) {
		s.wins = static_cast<int>(c.i64(0));
		s.losses = static_cast<int>(c.i64(1));
		s.draws = static_cast<int>(c.i64(2));
	}
	s.undoAvailable = s.wins + s.losses + s.draws > 0;
	return s;
}

RecordState RecordStore::state(const std::string &sourceUuid)
{
	return read(sourceUuid);
}

namespace {
RecordResult failed(RecordState s, std::string msg)
{
	RecordResult r;
	r.ok = false;
	r.message = std::move(msg);
	r.state = std::move(s);
	return r;
}
} // namespace

RecordResult RecordStore::startTally(const std::string &sourceUuid)
{
	RecordState before;
	try {
		before = read(sourceUuid);
		RecordResult r;
		r.state = startTallies({sourceUuid}).at(sourceUuid);
		r.ok = true;
		r.message = tl("本日の集計を開始しました ") + r.state.text();
		return r;
	} catch (const std::exception &e) {
		return failed(before, std::string(tl("集計を開始できませんでした（")) + e.what() + tl("）"));
	}
}

std::map<std::string, RecordState> RecordStore::startTallies(const std::vector<std::string> &sourceUuids)
{
	Db::Tx tx(db_, "startTally");
	const int64_t now = clock_.wallMs();
	Db::Stmt close(db_, "UPDATE personal_tally SET ended_at_ms=? WHERE source_uuid=? AND ended_at_ms IS NULL");
	Db::Stmt open(db_, "INSERT INTO personal_tally(tally_id, source_uuid, started_at_ms) VALUES(?,?,?)");
	std::map<std::string, RecordState> states;
	for (const auto &uuid : sourceUuids) {
		auto [it, added] = states.try_emplace(uuid);
		if (!added)
			continue;
		close.reset();
		close.bind(1, now).bind(2, uuid).run();
		const std::string id = newUuid();
		open.reset();
		open.bind(1, id).bind(2, uuid).bind(3, now).run();
		it->second.tallyId = id;
		it->second.startedAtMs = now;
	}
	tx.commit();
	return states;
}

RecordResult RecordStore::add(const std::string &sourceUuid, Outcome outcome, const std::vector<PositionInput> &positions)
{
	RecordState before;
	try {
		before = read(sourceUuid);
		if (!before.tallyId)
			return failed(before, tl("先に「本日の集計を開始」を押してください"));
		Db::Tx tx(db_, "recordResult");
		int64_t now = clock_.wallMs();
		RecordResult r;
		std::optional<std::string> markerId;
		if (!positions.empty()) {
			markerId = newUuid();
			int64_t seq = 1;
			{
				Db::Stmt st(db_, "SELECT COALESCE(MAX(sequence),0)+1 FROM marker");
				if (st.step())
					seq = st.i64(0);
			}
			{
				Db::Stmt st(db_, "INSERT INTO marker(marker_id, sequence, kind, label, created_at_ms, details_json) "
						 "VALUES(?,?, 'personal_result', ?,?,?)");
				std::string details = std::string("{\"outcome\":\"") + outcomeKey(outcome) + "\",\"tallyId\":\"" +
						      *before.tallyId + "\"}";
				st.bind(1, *markerId).bind(2, seq).bind(3, outcomeLabel(outcome)).bind(4, now).bind(5, details);
				st.run();
			}
			// The summary generates numbered headings from these positions.
			Db::Stmt pos(db_, "INSERT INTO marker_position(marker_id, session_id, elapsed_ms, chapter_included) "
					  "VALUES(?,?,?,0)");
			for (const auto &p : positions) {
				pos.reset();
				pos.bind(1, *markerId).bind(2, p.sessionId).bind(3, p.elapsedMs < 0 ? int64_t(0) : p.elapsedMs);
				pos.run();
			}
		}
		int64_t seq = 1;
		{
			Db::Stmt st(db_, "SELECT COALESCE(MAX(seq),0)+1 FROM personal_result WHERE tally_id=?");
			st.bind(1, *before.tallyId);
			if (st.step())
				seq = st.i64(0);
		}
		{
			Db::Stmt st(db_, "INSERT INTO personal_result(result_id, tally_id, seq, outcome, created_at_ms, marker_id) "
					 "VALUES(?,?,?,?,?,?)");
			st.bind(1, newUuid()).bind(2, *before.tallyId).bind(3, seq).bind(4, outcomeKey(outcome)).bind(5, now);
			st.bind(6, markerId);
			st.run();
		}
		r.state = read(sourceUuid);
		tx.commit();
		r.ok = true;
		r.markerId = markerId.value_or("");
		r.positions = positions;
		r.message = std::string(outcomeLabel(outcome)) + " " + r.state.text();
		return r;
	} catch (const std::exception &e) {
		return failed(before, std::string(tl("勝敗を保存できませんでした（")) + e.what() + tl("）"));
	}
}

RecordResult RecordStore::undo(const std::string &sourceUuid)
{
	RecordState before;
	try {
		before = read(sourceUuid);
		if (!before.tallyId || !before.undoAvailable)
			return failed(before, tl("戻せる勝敗がありません"));
		Db::Tx tx(db_, "undoResult");
		std::string resultId, outcome;
		{
			Db::Stmt st(db_, "SELECT result_id, outcome FROM personal_result WHERE tally_id=? AND undone_at_ms IS NULL "
					 "ORDER BY seq DESC LIMIT 1");
			st.bind(1, *before.tallyId);
			if (!st.step())
				return failed(before, tl("戻せる勝敗がありません"));
			resultId = st.text(0);
			outcome = st.text(1);
		}
		{
			Db::Stmt st(db_, "UPDATE personal_result SET undone_at_ms=? WHERE result_id=?");
			st.bind(1, clock_.wallMs()).bind(2, resultId);
			st.run();
		}
		RecordResult r;
		r.state = read(sourceUuid);
		tx.commit();
		r.ok = true;
		r.message = std::string(tl("直前の")) + labelOfKey(outcome) + tl("を戻しました ") + r.state.text();
		return r;
	} catch (const std::exception &e) {
		return failed(before, std::string(tl("戻せませんでした（")) + e.what() + tl("）"));
	}
}

RecordResult RecordStore::set(const std::string &sourceUuid, int wins, int losses, int draws)
{
	RecordState before;
	try {
		before = read(sourceUuid);
		if (draws < 0)
			draws = before.tallyId ? before.draws : 0;
		if (wins < 0 || losses < 0 || wins > kMaxManual || losses > kMaxManual || draws > kMaxManual)
			return failed(before, tl("勝ち・負け・引き分けは0〜9999で入れてください")); // kMaxManual
		if (before.tallyId && before.wins == wins && before.losses == losses && before.draws == draws) {
			RecordResult r;
			r.ok = true;
			r.state = before;
			r.message = tl("勝敗は変わっていません ") + before.text();
			return r;
		}
		Db::Tx tx(db_, "setRecord");
		int64_t now = clock_.wallMs();
		std::string tallyId;
		if (before.tallyId) {
			tallyId = *before.tallyId;
		} else {
			tallyId = newUuid();
			Db::Stmt st(db_, "INSERT INTO personal_tally(tally_id, source_uuid, started_at_ms) VALUES(?,?,?)");
			st.bind(1, tallyId).bind(2, sourceUuid).bind(3, now);
			st.run();
		}
		auto adjust = [&](const char *outcome, int have, int want) {
			if (want > have) {
				int64_t seq = 1;
				{
					Db::Stmt st(db_, "SELECT COALESCE(MAX(seq),0)+1 FROM personal_result WHERE tally_id=?");
					st.bind(1, tallyId);
					if (st.step())
						seq = st.i64(0);
				}
				Db::Stmt ins(db_, "INSERT INTO personal_result(result_id, tally_id, seq, outcome, created_at_ms) "
						  "VALUES(?,?,?,?,?)");
				for (int i = 0; i < want - have; ++i) {
					ins.reset();
					ins.bind(1, newUuid()).bind(2, tallyId).bind(3, seq + i).bind(4, std::string(outcome)).bind(5, now);
					ins.run();
				}
			} else if (want < have) {
				Db::Stmt st(db_, "UPDATE personal_result SET undone_at_ms=? WHERE result_id IN ("
						 "SELECT result_id FROM personal_result WHERE tally_id=? AND outcome=? AND undone_at_ms IS NULL "
						 "ORDER BY seq DESC LIMIT ?)");
				st.bind(1, now).bind(2, tallyId).bind(3, std::string(outcome)).bind(4, int64_t(have - want));
				st.run();
			}
		};
		adjust("win", before.wins, wins);
		adjust("loss", before.losses, losses);
		adjust("draw", before.draws, draws);
		RecordResult r;
		r.state = read(sourceUuid);
		tx.commit();
		r.ok = true;
		r.message = tl("勝敗を直しました ") + r.state.text();
		return r;
	} catch (const std::exception &e) {
		return failed(before, std::string(tl("勝敗を直せませんでした（")) + e.what() + tl("）"));
	}
}

std::vector<SessionResult> RecordStore::resultsForSession(const std::string &sessionId)
{
	std::vector<SessionResult> out;
	Db::Stmt st(db_, "SELECT pr.marker_id, pr.outcome, mp.elapsed_ms, "
			 "(SELECT COUNT(*) FROM personal_result x WHERE x.tally_id=pr.tally_id AND x.undone_at_ms IS NULL "
			 " AND x.outcome='win' AND x.seq<=pr.seq), "
			 "(SELECT COUNT(*) FROM personal_result x WHERE x.tally_id=pr.tally_id AND x.undone_at_ms IS NULL "
			 " AND x.outcome='loss' AND x.seq<=pr.seq), "
			 "(SELECT COUNT(*) FROM personal_result x WHERE x.tally_id=pr.tally_id AND x.undone_at_ms IS NULL "
			 " AND x.outcome='draw' AND x.seq<=pr.seq) "
			 "FROM personal_result pr JOIN marker_position mp ON mp.marker_id=pr.marker_id "
			 "WHERE mp.session_id=? AND pr.undone_at_ms IS NULL ORDER BY mp.elapsed_ms, pr.seq");
	st.bind(1, sessionId);
	while (st.step()) {
		SessionResult r;
		r.markerId = st.text(0);
		r.outcome = st.text(1);
		r.elapsedMs = st.i64(2);
		r.winsAfter = static_cast<int>(st.i64(3));
		r.lossesAfter = static_cast<int>(st.i64(4));
		r.drawsAfter = static_cast<int>(st.i64(5));
		out.push_back(r);
	}
	return out;
}

} // namespace pbk
