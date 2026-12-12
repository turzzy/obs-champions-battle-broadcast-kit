// Adopted items after v0.11: today's win/loss (A-25), result positions per output (A-26) and public X (A-28).
#include "fixture.hpp"
#include "hash.hpp"
#include "record.hpp"
#include "summary.hpp"
#include "testing.hpp"

#include <cstdio>

using namespace pbk;

namespace {

const std::string kSrc = "aaaaaaaa-0000-4000-8000-000000000001";
const std::string kOther = "aaaaaaaa-0000-4000-8000-000000000002";

int64_t posOf(const std::vector<MarkerEntry> &es, const std::string &markerId)
{
	for (const auto &e : es)
		if (e.markerId == markerId)
			return e.elapsedMs;
	return -1;
}

const MarkerEntry *entryOf(const std::vector<MarkerEntry> &es, const std::string &markerId)
{
	for (const auto &e : es)
		if (e.markerId == markerId)
			return &e;
	return nullptr;
}

} // namespace

TEST("A-25u", "today's record: 7-3, win 8-3, undo 7-3, loss 7-4; manual start only; survives midnight and restart")
{
	std::string path = testTmpDir() + "/pbk-record-" + newUuid() + ".sqlite3";
	{
		Fx fx(path);
		RecordStore rs(fx.db, fx.clock);
		// Before the first start nothing is counted.
		auto none = rs.add(kSrc, Outcome::Win, {});
		CHECK(!none.ok && !none.state.tallyId);
		CHECK_EQ(fx.count("SELECT count(*) FROM personal_result"), int64_t(0));
		CHECK(rs.startTally(kSrc).ok);
		for (int i = 0; i < 7; ++i)
			CHECK(rs.add(kSrc, Outcome::Win, {}).ok);
		for (int i = 0; i < 3; ++i)
			CHECK(rs.add(kSrc, Outcome::Loss, {}).ok);
		CHECK_EQ(rs.state(kSrc).text(), std::string("7勝 3敗"));
		auto w = rs.add(kSrc, Outcome::Win, {});
		CHECK(w.ok);
		CHECK_EQ(w.state.text(), std::string("8勝 3敗"));
		auto u = rs.undo(kSrc);
		CHECK(u.ok);
		CHECK_EQ(u.state.text(), std::string("7勝 3敗"));
		auto l = rs.add(kSrc, Outcome::Loss, {});
		CHECK_EQ(l.state.text(), std::string("7勝 4敗"));
		// The undone row stays (with its time), but is not counted.
		CHECK_EQ(fx.count("SELECT count(*) FROM personal_result"), int64_t(12));
		CHECK_EQ(fx.count("SELECT count(*) FROM personal_result WHERE undone_at_ms IS NOT NULL"), int64_t(1));
		// Another source has its own record.
		CHECK(!rs.state(kOther).tallyId);
		// Midnight does not start a new tally.
		fx.clock.advance(24LL * 3600 * 1000);
		CHECK_EQ(rs.state(kSrc).text(), std::string("7勝 4敗"));
	}
	{
		Fx fx(path); // OBS restart / next stream slot
		RecordStore rs(fx.db, fx.clock);
		RecordState s = rs.state(kSrc);
		CHECK_EQ(s.text(), std::string("7勝 4敗"));
		CHECK(s.undoAvailable);
		std::string oldTally = *s.tallyId;
		auto fresh = rs.startTally(kSrc);
		CHECK(fresh.ok);
		CHECK_EQ(fresh.state.text(), std::string("0勝 0敗"));
		CHECK(!fresh.state.undoAvailable);
		CHECK(*fresh.state.tallyId != oldTally);
		CHECK(!rs.undo(kSrc).ok); // nothing to undo in the new tally
		// The old tally is closed and kept for the summary.
		Db::Stmt st(fx.db, "SELECT ended_at_ms IS NOT NULL, (SELECT count(*) FROM personal_result WHERE tally_id=?) "
				   "FROM personal_tally WHERE tally_id=?");
		st.bind(1, oldTally).bind(2, oldTally);
		CHECK(st.step() && st.i64(0) == 1 && st.i64(1) == 12);
		CHECK_EQ(fx.count("SELECT count(*) FROM personal_tally WHERE ended_at_ms IS NULL"), int64_t(1));
	}
	for (const char *suffix : {"", "-wal", "-shm"})
		std::remove((path + suffix).c_str());
}

TEST("RESET-R", "new stream restarts every selected tally together and archives the old results")
{
	Fx fx;
	RecordStore rs(fx.db, fx.clock);
	CHECK(rs.startTally(kSrc).ok);
	CHECK(rs.startTally(kOther).ok);
	CHECK(rs.add(kSrc, Outcome::Win, {}).ok);
	CHECK(rs.add(kOther, Outcome::Draw, {}).ok);
	fx.db.failCommit = [](const std::string &op) { return op == "startTally"; };
	bool failed = false;
	try {
		rs.startTallies({kSrc, kOther});
	} catch (const std::exception &) {
		failed = true;
	}
	CHECK(failed);
	CHECK_EQ(rs.state(kSrc).wins, 1);
	CHECK_EQ(rs.state(kOther).draws, 1);
	fx.db.failCommit = nullptr;
	auto states = rs.startTallies({kSrc, kOther});
	CHECK_EQ(states.size(), size_t(2));
	CHECK(states.at(kSrc).tallyId && states.at(kSrc).wins == 0);
	CHECK(states.at(kOther).tallyId && states.at(kOther).draws == 0);
	CHECK_EQ(fx.count("SELECT count(*) FROM personal_tally WHERE ended_at_ms IS NOT NULL"), int64_t(2));
	CHECK_EQ(fx.count("SELECT count(*) FROM personal_result"), int64_t(2));
}

TEST("A-26u", "one input saves the result with every running output position; undo, pause, failure and next slot")
{
	Fx fx;
	RecordStore rs(fx.db, fx.clock);
	CHECK(rs.startTally(kSrc).ok);
	// Stream starts at 0 s, the recording at 30 s, the win is pressed at 120 s.
	auto st = fx.oc->start(OutputKind::Stream, false);
	fx.ss->insertSession(*st, "", "", std::nullopt);
	fx.clock.advance(30000);
	auto rec = fx.oc->start(OutputKind::Recording, true);
	fx.ss->insertSession(*rec, "", "", std::nullopt);
	fx.clock.advance(90000);
	auto win = rs.add(kSrc, Outcome::Win, fx.oc->positionsNow());
	CHECK(win.ok && !win.markerId.empty());
	CHECK_EQ(posOf(fx.ss->entries(st->sessionId), win.markerId), int64_t(120000));
	CHECK_EQ(posOf(fx.ss->entries(rec->sessionId), win.markerId), int64_t(90000));
	// Saved result positions generate headings even with the legacy chapter flag set to 0.
	CHECK_EQ(fx.count("SELECT count(*) FROM marker_position WHERE chapter_included=1"), int64_t(0));
	auto streamSummary = buildSummary(*fx.ss->session(st->sessionId), fx.ss->entries(st->sessionId));
	CHECK(streamSummary.hasTimestamps);
	CHECK((streamSummary.lines == std::vector<std::string>{"00:00 配信開始", "02:00 1戦目"}));
	auto listed = rs.resultsForSession(st->sessionId);
	CHECK(listed.size() == 1 && listed[0].outcome == "win" && listed[0].winsAfter == 1);

	// Undo keeps the original position but removes the game from the valid list and the summary.
	fx.clock.advance(5000);
	CHECK(rs.undo(kSrc).ok);
	auto es = fx.ss->entries(rec->sessionId);
	const MarkerEntry *e = entryOf(es, win.markerId);
	CHECK(e && e->undone && e->elapsedMs == 90000);
	CHECK(rs.resultsForSession(st->sessionId).empty());
	auto sessionRow = fx.ss->session(rec->sessionId);
	SummaryResult sum = buildSummary(*sessionRow, es);
	CHECK(!sum.hasTimestamps);
	for (const auto &c : sum.candidates)
		CHECK(c.markerId != win.markerId);
	CHECK(buildCsv(es).find("result_win") == std::string::npos);
	// Undo did not create a new game.
	CHECK_EQ(fx.count("SELECT count(*) FROM marker WHERE kind='personal_result'"), int64_t(1));

	// Loss while the recording is paused: the stream position only.
	CHECK(fx.oc->pause());
	fx.clock.advance(10000);
	auto loss = rs.add(kSrc, Outcome::Loss, fx.oc->positionsNow());
	CHECK(loss.ok);
	CHECK_EQ(loss.positions.size(), size_t(1));
	CHECK_EQ(posOf(fx.ss->entries(st->sessionId), loss.markerId), int64_t(135000));
	CHECK_EQ(posOf(fx.ss->entries(rec->sessionId), loss.markerId), int64_t(-1));
	CHECK(fx.oc->unpause());

	// A failed save keeps the previous record and leaves no partial rows; the retry counts once.
	int64_t results = fx.count("SELECT count(*) FROM personal_result");
	int64_t markers = fx.count("SELECT count(*) FROM marker");
	int64_t positions = fx.count("SELECT count(*) FROM marker_position");
	fx.db.failCommit = [](const std::string &op) { return op == "recordResult"; };
	auto bad = rs.add(kSrc, Outcome::Win, fx.oc->positionsNow());
	CHECK(!bad.ok);
	CHECK_EQ(bad.state.text(), std::string("0勝 1敗"));
	CHECK_EQ(fx.count("SELECT count(*) FROM personal_result"), results);
	CHECK_EQ(fx.count("SELECT count(*) FROM marker"), markers);
	CHECK_EQ(fx.count("SELECT count(*) FROM marker_position"), positions);
	fx.db.failCommit = nullptr;
	auto retry = rs.add(kSrc, Outcome::Win, fx.oc->positionsNow());
	CHECK(retry.ok);
	CHECK_EQ(retry.state.text(), std::string("1勝 1敗"));
	CHECK_EQ(fx.count("SELECT count(*) FROM personal_result"), results + 1);
	CHECK_EQ(fx.count("SELECT count(*) FROM marker_position"), positions + 2);
	fx.clock.advance(1000);
	fx.ss->addMarker("manual", "見どころ", std::nullopt, json::Value::object(),
			 {{PositionInput{st->sessionId, 136000}, true}});
	streamSummary = buildSummary(*fx.ss->session(st->sessionId), fx.ss->entries(st->sessionId));
	CHECK((streamSummary.lines == std::vector<std::string>{
		"00:00 配信開始", "02:15 1戦目 / 2戦目", "02:16 見どころ"}));

	// With no output running only the record changes.
	fx.ss->endSession(*fx.oc->stop(OutputKind::Stream));
	fx.ss->endSession(*fx.oc->stop(OutputKind::Recording));
	auto quiet = rs.add(kSrc, Outcome::Win, fx.oc->positionsNow());
	CHECK(quiet.ok && quiet.markerId.empty());
	CHECK_EQ(quiet.state.text(), std::string("2勝 1敗"));
	CHECK_EQ(fx.count("SELECT count(*) FROM personal_result WHERE marker_id IS NULL"), int64_t(1));

	// Next slot: same tally, positions on the new stream's own clock.
	fx.clock.advance(600000);
	auto st2 = fx.oc->start(OutputKind::Stream, false);
	fx.ss->insertSession(*st2, "", "", std::nullopt);
	fx.clock.advance(45000);
	auto next = rs.add(kSrc, Outcome::Loss, fx.oc->positionsNow());
	CHECK_EQ(next.state.text(), std::string("2勝 2敗"));
	auto inNew = rs.resultsForSession(st2->sessionId);
	CHECK(inNew.size() == 1 && inNew[0].elapsedMs == 45000 && inNew[0].lossesAfter == 2 && inNew[0].winsAfter == 2);
	auto nextSummary = buildSummary(*fx.ss->session(st2->sessionId), fx.ss->entries(st2->sessionId));
	CHECK((nextSummary.lines == std::vector<std::string>{"00:00 配信開始", "00:45 1戦目"}));
	auto inOld = rs.resultsForSession(st->sessionId);
	CHECK_EQ(inOld.size(), size_t(2)); // the undone win is not listed
	CHECK(inOld.size() == 2 && inOld[0].outcome == "loss" && inOld[1].outcome == "win");
}

TEST("FB-26u", "manual correction: set 58-20 and back down, no positions, summary totals follow, failure leaves nothing")
{
	Fx fx;
	RecordStore rs(fx.db, fx.clock);
	// No tally yet: the correction opens one at the given record.
	auto first = rs.set(kSrc, 58, 20);
	CHECK(first.ok && first.state.tallyId);
	CHECK_EQ(first.state.text(), std::string("58勝 20敗"));
	CHECK(first.markerId.empty());
	CHECK_EQ(fx.count("SELECT count(*) FROM marker"), int64_t(0)); // no positions, never a summary entry
	CHECK_EQ(fx.count("SELECT count(*) FROM personal_tally"), int64_t(1));
	// A game after the correction counts on top of it; the running record of the summary includes it.
	auto st = fx.oc->start(OutputKind::Stream, false);
	fx.ss->insertSession(*st, "", "", std::nullopt);
	fx.clock.advance(60000);
	auto win = rs.add(kSrc, Outcome::Win, fx.oc->positionsNow());
	CHECK_EQ(win.state.text(), std::string("59勝 20敗"));
	auto listed = rs.resultsForSession(st->sessionId);
	CHECK(listed.size() == 1 && listed[0].winsAfter == 59 && listed[0].lossesAfter == 20);
	// Lower: the latest results of that outcome are undone (the real win first), the rows stay.
	auto down = rs.set(kSrc, 57, 21);
	CHECK(down.ok);
	CHECK_EQ(down.state.text(), std::string("57勝 21敗"));
	CHECK(rs.resultsForSession(st->sessionId).empty()); // the pressed win was the latest: undone
	CHECK_EQ(fx.count("SELECT count(*) FROM personal_result WHERE undone_at_ms IS NOT NULL"), int64_t(2));
	// Same tally (no new one), and 直前を戻す still works on top.
	CHECK_EQ(fx.count("SELECT count(*) FROM personal_tally"), int64_t(1));
	CHECK(down.state.tallyId == first.state.tallyId);
	CHECK_EQ(rs.undo(kSrc).state.text(), std::string("57勝 20敗"));
	// Unchanged and out of range.
	auto same = rs.set(kSrc, 57, 20);
	CHECK(same.ok && same.state.text() == "57勝 20敗");
	int64_t rows = fx.count("SELECT count(*) FROM personal_result");
	CHECK(!rs.set(kSrc, -1, 0).ok);
	CHECK(!rs.set(kSrc, 0, RecordStore::kMaxManual + 1).ok);
	CHECK_EQ(fx.count("SELECT count(*) FROM personal_result"), rows);
	// Down to 0-0.
	CHECK_EQ(rs.set(kSrc, 0, 0).state.text(), std::string("0勝 0敗"));
	CHECK(!rs.state(kSrc).undoAvailable);
	// A failed save keeps the previous record and leaves no partial rows.
	rows = fx.count("SELECT count(*) FROM personal_result");
	fx.db.failCommit = [](const std::string &op) { return op == "setRecord"; };
	auto bad = rs.set(kSrc, 10, 5);
	CHECK(!bad.ok);
	CHECK_EQ(bad.state.text(), std::string("0勝 0敗"));
	fx.db.failCommit = nullptr;
	CHECK_EQ(fx.count("SELECT count(*) FROM personal_result"), rows);
	CHECK_EQ(rs.state(kSrc).text(), std::string("0勝 0敗"));
	// Another source is untouched.
	CHECK(!rs.state(kOther).tallyId);
}

TEST("DR-01u", "draws: counted apart, shown only once there is one, undo, manual correction and the session summary")
{
	Fx fx;
	RecordStore rs(fx.db, fx.clock);
	CHECK(rs.startTally(kSrc).ok);
	CHECK(rs.add(kSrc, Outcome::Win, {}).ok);
	CHECK(rs.add(kSrc, Outcome::Loss, {}).ok);
	CHECK_EQ(rs.state(kSrc).text(), std::string("1勝 1敗")); // no draws: as before
	auto d = rs.add(kSrc, Outcome::Draw, {});
	CHECK(d.ok && d.state.draws == 1 && d.state.wins == 1 && d.state.losses == 1);
	CHECK_EQ(d.state.text(), std::string("1勝 1敗 1分"));
	CHECK_EQ(d.message, std::string("引き分け 1勝 1敗 1分"));
	CHECK_EQ(fx.count("SELECT count(*) FROM personal_result WHERE outcome='draw'"), int64_t(1));
	auto u = rs.undo(kSrc);
	CHECK(u.ok && u.state.text() == "1勝 1敗");
	CHECK(u.message.find("引き分け") != std::string::npos);
	// Manual correction: W-L keeps the draws, W-L-D sets them.
	CHECK(rs.add(kSrc, Outcome::Draw, {}).ok);
	CHECK_EQ(rs.set(kSrc, 5, 2).state.text(), std::string("5勝 2敗 1分"));
	CHECK_EQ(rs.set(kSrc, 5, 2, 3).state.text(), std::string("5勝 2敗 3分"));
	CHECK_EQ(rs.set(kSrc, 5, 2, 0).state.text(), std::string("5勝 2敗"));
	CHECK(!rs.set(kSrc, 0, 0, RecordStore::kMaxManual + 1).ok);
	CHECK_EQ(rs.state(kSrc).text(), std::string("5勝 2敗"));
	// A draw while streaming keeps its position; the summary's running record counts draws.
	auto st = fx.oc->start(OutputKind::Stream, false);
	fx.ss->insertSession(*st, "", "", std::nullopt);
	fx.clock.advance(5000);
	auto dr = rs.add(kSrc, Outcome::Draw, fx.oc->positionsNow());
	CHECK(dr.ok && !dr.markerId.empty());
	auto listed = rs.resultsForSession(st->sessionId);
	CHECK(listed.size() == 1 && listed[0].outcome == "draw" && listed[0].winsAfter == 5 && listed[0].lossesAfter == 2 &&
	      listed[0].drawsAfter == 1);
}

TEST("A-28u", "public X: optional, one side only, follows the player on swap and never carries over")
{
	Fx fx;
	auto send = [&](const std::string &extra) {
		std::string req = R"({"schemaVersion":1,"stationId":"main","requestId":")" + newUuid() +
				  R"(","leftName":"シロ","rightName":"クロ","round":"準決勝","format":"BO3")" + extra + "}";
		auto st = fx.ts->load();
		if (!st.draft.fields.isEmpty())
			req.insert(req.size() - 1, ",\"expectedDraftRevision\":" + std::to_string(st.draft.revision));
		return fx.api->handle("SetNextMatch", req, {});
	};
	auto publish = [&] {
		auto st = fx.ts->load();
		return fx.ts->startNextMatch(st.draft.revision, st.draft.fields, {});
	};
	// Omitted: the card publishes without any X item.
	CHECK(json::Value::parse(send("").responseJson)->boolean("ok"));
	auto r0 = publish();
	CHECK(r0.ok());
	auto j0 = r0.state.current->toPublicJson();
	CHECK(!j0.find("leftX") && !j0.find("rightX"));

	// Right side only; a blank left X means none.
	CHECK(json::Value::parse(send(R"(,"leftX":"  ","rightX":" @kuro_tcg ")").responseJson)->boolean("ok"));
	auto d1 = fx.ts->load().draft.fields;
	CHECK(!d1.leftX && d1.rightX.value_or("") == "@kuro_tcg");
	auto r1 = publish();
	auto j1 = r1.state.current->toPublicJson();
	CHECK(!j1.find("leftX"));
	CHECK_EQ(j1.str("rightX"), std::string("@kuro_tcg"));
	CHECK(r1.state.current->xB.value_or("") == "@kuro_tcg" && !r1.state.current->xA);
	// The published draft is empty again: no X waits for the next card.
	auto after = fx.ts->load().draft.fields;
	CHECK(!after.leftX && !after.rightX);

	// Swapping the published sides moves the X with the player.
	auto sw = fx.ts->swapSides(r1.state.current->matchId, r1.state.current->revision);
	CHECK(sw.ok());
	auto j2 = sw.state.current->toPublicJson();
	CHECK_EQ(j2.str("leftName"), std::string("クロ"));
	CHECK_EQ(j2.str("leftX"), std::string("@kuro_tcg"));
	CHECK(!j2.find("rightX"));
	CHECK_EQ(VendorApi::matchChangedEvent(sw.state).find("currentMatch")->str("leftX"), std::string("@kuro_tcg"));

	// Next card without X: nothing carried over from the previous card or the same name.
	CHECK(json::Value::parse(send("").responseJson)->boolean("ok"));
	auto r3 = publish();
	auto j3 = r3.state.current->toPublicJson();
	CHECK(!j3.find("leftX") && !j3.find("rightX"));

	// One-line checks as for names; a rejected request leaves the draft unchanged.
	auto before = fx.ts->load().draft;
	auto bad = json::Value::parse(send(R"(,"leftX":"@a\nb")").responseJson);
	CHECK(bad->find("error") && bad->find("error")->str("code") == "invalid_request");
	auto bad2 = json::Value::parse(send(R"(,"rightX":12)").responseJson);
	CHECK(bad2->find("error") && bad2->find("error")->str("code") == "invalid_request");
	CHECK_EQ(fx.ts->load().draft.revision, before.revision);

	// A resend with the same id but another X is a different payload.
	std::string id = newUuid();
	std::string base = R"({"schemaVersion":1,"stationId":"main","requestId":")" + id +
			   R"(","leftName":"アオ","rightName":"ミドリ","leftX":"@ao"})";
	CHECK(json::Value::parse(fx.api->handle("SetNextMatch", base, {}).responseJson)->boolean("ok"));
	std::string changed = base;
	changed.replace(changed.find("@ao"), 3, "@aa");
	CHECK_EQ(json::Value::parse(fx.api->handle("SetNextMatch", changed, {}).responseJson)->find("error")->str("code"),
		 std::string("request_id_conflict"));
	// Local draft save keeps X with the side; publishing validates it like a name.
	auto d = fx.ts->load().draft;
	DraftFields f = d.fields;
	CHECK(f.leftX.value_or("") == "@ao");
	f.rightX = std::string("@mi\tdori");
	auto saved = fx.ts->saveDraft(d.revision, f);
	CHECK(saved.ok());
	auto pub = fx.ts->startNextMatch(saved.state.draft.revision, f, {});
	CHECK(pub.err == Err::Validation);
	CHECK_EQ(fx.ts->load().current->nameA, std::string("シロ")); // the card on air is unchanged
}

TEST("A-28d", "draft edits: a rewritten name drops its X, swapping moves X with the name")
{
	DraftFields sent;
	sent.left = "シロ";
	sent.right = "クロ";
	sent.leftX = std::string("@shiro");
	sent.rightX = std::string("@kuro");
	DraftFields typed = sent;
	typed.right = "クロ２";
	DraftFields kept = dropXOfRenamedSides(sent, typed);
	CHECK(kept.leftX.value_or("") == "@shiro" && !kept.rightX);
	DraftFields spaced = sent;
	spaced.left = " シロ ";
	CHECK(dropXOfRenamedSides(sent, spaced).leftX.has_value());
	DraftFields sw = swapDraftSides(sent);
	CHECK(sw.left == "クロ" && sw.leftX.value_or("") == "@kuro" && sw.right == "シロ" && sw.rightX.value_or("") == "@shiro");
	// After the swap the same names keep their X.
	DraftFields both = dropXOfRenamedSides(sw, sw);
	CHECK(both.leftX && both.rightX);
}

TEST("BT-01u", "battle timestamps: a result ends a battle, the first starts at 0:00, an ending after the last, offset and chapter conditions")
{
	auto res = [](const char *o, int64_t ms, int w, int l, int d) {
		SessionResult r;
		r.outcome = o;
		r.elapsedMs = ms;
		r.winsAfter = w;
		r.lossesAfter = l;
		r.drawsAfter = d;
		return r;
	};
	SessionRow s;
	s.kind = "stream";
	s.durationMs = 3000000; // 50:00
	// Out of order on purpose: sorted by time.
	std::vector<SessionResult> rs = {res("loss", 1500500, 1, 1, 0), res("win", 754000, 1, 0, 0),
					 res("draw", 2290000, 1, 1, 1)};
	BattleText b = buildBattleText(s, rs);
	CHECK_EQ(b.text, std::string("00:00 1戦目 勝ち（1勝0敗）\n"
				     "12:34 2戦目 負け（1勝1敗）\n"
				     "25:00 3戦目 引き分け（1勝1敗1分）\n"
				     "38:10 エンディング\n"));
	CHECK(b.chaptersOk);
	CHECK_EQ(b.note, std::string());
	// The video ends within 10 s of the last result: no ending line, and the last battle runs to the end.
	s.durationMs = 2295000;
	b = buildBattleText(s, rs);
	CHECK_EQ(b.lines.size(), size_t(3));
	CHECK(b.chaptersOk);
	// The archive offset moves every time; a result outside the video is left out and said so.
	s.durationMs = 3000000;
	s.offsetSeconds = -760; // the first result is at -6 s
	b = buildBattleText(s, rs);
	CHECK_EQ(b.lines.size(), size_t(3));
	CHECK_EQ(b.lines[0], std::string("00:00 1戦目 負け（1勝1敗）"));
	CHECK_EQ(b.lines[1], std::string("12:20 2戦目 引き分け（1勝1敗1分）"));
	CHECK(b.note.find("動画の外になった勝敗 1件") != std::string::npos);
	s.offsetSeconds = -2300;
	b = buildBattleText(s, rs);
	CHECK(b.lines.empty() && b.text.empty());
	CHECK(b.note.find("動画の外になった勝敗 3件") != std::string::npos);
	// Fewer than 3 lines: still copyable as a time list, but not valid as chapters.
	s.offsetSeconds = 0;
	b = buildBattleText(s, {res("win", 600000, 1, 0, 0)});
	CHECK_EQ(b.text, std::string("00:00 1戦目 勝ち（1勝0敗）\n10:00 エンディング\n"));
	CHECK(!b.chaptersOk);
	CHECK(b.note.find("3行未満") != std::string::npos);
	// Length unknown (still streaming): no ending line, not chapters.
	s.durationMs.reset();
	b = buildBattleText(s, rs);
	CHECK_EQ(b.lines.size(), size_t(3));
	CHECK(!b.chaptersOk);
	// No result: nothing to copy.
	b = buildBattleText(s, {});
	CHECK(b.lines.empty() && b.text.empty());
	CHECK_EQ(recordShortText(3, 2, 0), std::string("3勝2敗"));
}
