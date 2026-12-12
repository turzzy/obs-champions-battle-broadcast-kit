#include "fixture.hpp"
#include "hash.hpp"
#include "testing.hpp"
#include "text.hpp"

#include <cstdlib>

using namespace pbk;

TEST("UT-06", "paste rows: 2/4 columns, CRLF, invalid shapes keep values")
{
	auto r = text::parsePasteRow("アオ\tミドリ");
	CHECK(r.kind == text::PasteRow::Kind::Names);
	CHECK_EQ(r.cells[1], std::string("ミドリ"));
	r = text::parsePasteRow("アオ\tミドリ\t準決勝\tBO3\r\n");
	CHECK(r.kind == text::PasteRow::Kind::Full);
	CHECK_EQ(r.cells[2], std::string("準決勝"));
	CHECK_EQ(r.cells[3], std::string("BO3"));
	CHECK(text::parsePasteRow("a\tb\tc").kind == text::PasteRow::Kind::Error);
	CHECK(text::parsePasteRow("a\tb\tc\tBO1\te").kind == text::PasteRow::Kind::Error);
	CHECK(text::parsePasteRow("a\tb\nc\td").kind == text::PasteRow::Kind::Error);
	CHECK(text::parsePasteRow("a\tb\t\tBO5").kind == text::PasteRow::Kind::Error);
	CHECK(text::parsePasteRow("アオ").kind == text::PasteRow::Kind::Single);
	CHECK(text::parsePasteRow("アオ\tミドリ\n").kind == text::PasteRow::Kind::Names);

	// Empty draft can be saved; publishing requires names; 64 code points ok, 65 rejected.
	Fx fx;
	auto s = fx.ts->load();
	auto saved = fx.ts->saveDraft(s.draft.revision, fx.fields("", "", "", "BO3"));
	CHECK(saved.ok());
	auto bad = fx.ts->startNextMatch(saved.state.draft.revision, fx.fields("", "ミドリ"), {});
	CHECK(bad.err == Err::Validation);
	std::string n64, n65;
	for (int i = 0; i < 64; ++i)
		n64 += "あ";
	n65 = n64 + "あ";
	auto tooLong = fx.ts->startNextMatch(saved.state.draft.revision, fx.fields(n65, "ミドリ"), {});
	CHECK(tooLong.err == Err::Validation);
	auto ok = fx.ts->startNextMatch(saved.state.draft.revision, fx.fields(n64, "ミドリ"), {});
	CHECK(ok.ok());
	CHECK(ok.state.current && ok.state.current->nameA == n64);
}

TEST("UT-07", "BO3 increment, swap, undo from same player, set end, correction, BO1 checks")
{
	Fx fx;
	auto s = fx.start("アオ", "ミドリ", "準決勝", "BO3");
	auto m = *s.current;
	CHECK_EQ(m.revision, int64_t(1));
	auto r = fx.ts->increment(Side::Left, m.matchId, 1, {});
	CHECK(r.ok() && r.state.current->scoreA == 1 && r.state.current->revision == 2);
	r = fx.ts->swapSides(m.matchId, 2);
	CHECK(r.ok() && r.state.current->leftName() == "ミドリ" && r.state.current->rightScore() == 1);
	CHECK(r.state.undoAvailable);
	r = fx.ts->undoIncrement(m.matchId, 3, {});
	CHECK(r.ok());
	CHECK_EQ(r.state.current->scoreA, 0); // same player (アオ = A) after the swap
	CHECK_EQ(r.state.current->revision, int64_t(4));
	CHECK(!r.state.undoAvailable);
	// アオ is now on the right.
	r = fx.ts->increment(Side::Right, m.matchId, 4, {});
	r = fx.ts->increment(Side::Right, m.matchId, 5, {});
	CHECK(r.state.current->complete());
	CHECK(r.state.current->toPublicJson().str("status") == "complete");
	auto blocked = fx.ts->increment(Side::Left, m.matchId, 6, {});
	CHECK(blocked.err == Err::SetComplete);
	CHECK_EQ(blocked.state.current->revision, int64_t(6));
	auto corr = fx.ts->correctScore(m.matchId, 6, 0, 1, {}); // left ミドリ 0, right アオ 1
	CHECK(corr.ok() && !corr.state.current->complete() && corr.state.current->scoreA == 1);
	CHECK(!corr.state.undoAvailable); // a direct correction ends the undo chain
	auto both = fx.ts->correctScore(m.matchId, 7, 2, 2, {});
	CHECK(both.err == Err::Validation);
	auto over = fx.ts->correctScore(m.matchId, 7, 3, 0, {});
	CHECK(over.err == Err::Validation);

	// BO1
	auto s2 = fx.start("シロ", "クロ", "決勝", "BO1");
	auto m2 = *s2.current;
	CHECK(m2.matchId != m.matchId);
	CHECK(m2.scoreA == 0 && m2.scoreB == 0);
	r = fx.ts->increment(Side::Left, m2.matchId, 1, {});
	CHECK(r.state.current->complete());
	CHECK(fx.ts->increment(Side::Right, m2.matchId, 2, {}).err == Err::SetComplete);
	CHECK(fx.ts->correctScore(m2.matchId, 2, 1, 1, {}).err == Err::Validation);
	// Previous card closed.
	CHECK_EQ(fx.count("SELECT count(*) FROM match WHERE closed_at_ms IS NOT NULL"), int64_t(1));
}

TEST("UT-08", "external SetScore idempotency: replay, id conflict, stale revision, same score")
{
	Fx fx;
	auto s = fx.start("アオ", "ミドリ", "準決勝", "BO3");
	auto m = *s.current;
	auto r = fx.ts->setScoreSource("local", "external", m.matchId, m.revision);
	CHECK(r.ok() && r.matchChanged && r.state.current->revision == 2);
	ExternalScore req;
	req.requestId = newUuid();
	req.payloadHash = "h1";
	req.matchId = m.matchId;
	req.expectedRevision = 2;
	req.leftScore = 1;
	req.rightScore = 0;
	auto first = fx.ts->externalSetScore(req, {});
	CHECK(first.ok() && first.matchChanged);
	int64_t actions = fx.count("SELECT count(*) FROM match_action");
	auto again = fx.ts->externalSetScore(req, {});
	CHECK(again.replayed && !again.matchChanged);
	CHECK_EQ(again.responseJson, first.responseJson);
	CHECK_EQ(fx.count("SELECT count(*) FROM match_action"), actions);
	ExternalScore diff = req;
	diff.payloadHash = "h2";
	diff.leftScore = 2;
	auto conflict = fx.ts->externalSetScore(diff, {});
	CHECK(conflict.err == Err::RequestIdConflict);
	ExternalScore stale = req;
	stale.requestId = newUuid();
	stale.payloadHash = "h3";
	stale.rightScore = 1; // revision 2 is stale now (3)
	auto st = fx.ts->externalSetScore(stale, {});
	CHECK(st.err == Err::MatchConflict);
	CHECK(json::Value::parse(st.responseJson)->find("currentMatch")->integer("revision") == 3);
	ExternalScore same = req;
	same.requestId = newUuid();
	same.payloadHash = "h4";
	same.expectedRevision = 3;
	auto sameRes = fx.ts->externalSetScore(same, {});
	CHECK(sameRes.ok() && !sameRes.matchChanged);
	CHECK_EQ(sameRes.state.current->revision, int64_t(3));
	CHECK_EQ(fx.count("SELECT count(*) FROM match_action"), actions);
}

TEST("A-15", "score source hand-over keeps card, rejects old versions and requests")
{
	Fx fx;
	auto m = *fx.start("アオ", "ミドリ", "準決勝", "BO3").current;
	fx.ts->setScoreSource("local", "external", m.matchId, 1);
	ExternalScore a;
	a.requestId = newUuid();
	a.payloadHash = "a";
	a.matchId = m.matchId;
	a.expectedRevision = 2;
	a.leftScore = 1;
	auto ra = fx.ts->externalSetScore(a, {}); // 1-0, revision 3; response lost
	CHECK(ra.ok());
	auto toLocal = fx.ts->setScoreSource("external", "local", m.matchId, 3);
	CHECK(toLocal.ok() && toLocal.state.current->revision == 4);
	CHECK(!toLocal.state.undoAvailable); // undo does not cross a hand-over
	auto inc = fx.ts->increment(Side::Right, m.matchId, 4, {});
	CHECK(inc.ok() && inc.state.current->leftScore() == 1 && inc.state.current->rightScore() == 1);
	// Resent request with the same id: original response only.
	auto resent = fx.ts->externalSetScore(a, {});
	CHECK(resent.replayed && resent.responseJson == ra.responseJson);
	// New id while the dock scores.
	ExternalScore b = a;
	b.requestId = newUuid();
	b.payloadHash = "b";
	CHECK(fx.ts->externalSetScore(b, {}).err == Err::ScoreSourceMismatch);
	auto back = fx.ts->setScoreSource("local", "external", m.matchId, 5);
	CHECK(back.ok() && back.state.current->revision == 6);
	// Delayed request made before the hand-over (old revision) is rejected.
	ExternalScore late = a;
	late.requestId = newUuid();
	late.payloadHash = "late";
	late.expectedRevision = 3;
	auto lr = fx.ts->externalSetScore(late, {});
	CHECK(lr.err == Err::MatchConflict);
	auto cur = fx.ts->load();
	CHECK(cur.current->leftScore() == 1 && cur.current->rightScore() == 1);
	CHECK_EQ(cur.current->matchId, m.matchId);
	// No match_start markers were created by hand-overs.
	CHECK_EQ(fx.count("SELECT count(*) FROM marker WHERE kind='match_start'"), int64_t(0));
	// Failed save of a hand-over keeps source and revision.
	fx.db.failCommit = [](const std::string &op) { return op == "setScoreSource"; };
	auto failed = fx.ts->setScoreSource("external", "local", m.matchId, 6);
	CHECK(failed.err == Err::StorageUnavailable);
	CHECK_EQ(failed.state.scoreSource, std::string("external"));
	CHECK_EQ(failed.state.current->revision, int64_t(6));
}

TEST("UT-13", "vendor validation errors leave the state unchanged")
{
	Fx fx;
	fx.start("アオ", "ミドリ");
	auto before = fx.ts->load();
	auto code = [&](const std::string &type, const std::string &json) {
		auto out = fx.api->handle(type, json, {});
		auto v = json::Value::parse(out.responseJson);
		const json::Value *e = v ? v->find("error") : nullptr;
		return e ? e->str("code") : std::string("ok");
	};
	CHECK_EQ(code("GetCurrentMatch", R"({"schemaVersion":1,"stationId":"side"})"), std::string("unknown_station"));
	CHECK_EQ(code("GetCurrentMatch", R"({"schemaVersion":2,"stationId":"main"})"), std::string("invalid_request"));
	std::string mid = before.current->matchId;
	CHECK_EQ(code("SetScore", R"({"schemaVersion":1,"stationId":"main","requestId":")" + newUuid() +
					  R"(","matchId":")" + mid + R"(","expectedRevision":1,"leftScore":-1,"rightScore":0})"),
		 std::string("invalid_request"));
	// Non-empty draft without a version.
	auto s = fx.ts->load();
	fx.ts->saveDraft(s.draft.revision, fx.fields("次戦専用シロ", ""));
	CHECK_EQ(code("SetNextMatch", R"({"schemaVersion":1,"stationId":"main","requestId":")" + newUuid() +
					      R"(","leftName":"シロ","rightName":"クロ"})"),
		 std::string("draft_conflict"));
	CHECK_EQ(code("SetScore", R"({"schemaVersion":1,"stationId":"main","requestId":")" + newUuid() +
					  R"(","matchId":")" + mid + R"(","expectedRevision":1,"leftScore":1,"rightScore":0})"),
		 std::string("score_source_mismatch"));
	auto after = fx.ts->load();
	CHECK_EQ(after.current->revision, before.current->revision);
	CHECK_EQ(after.current->scoreA, 0);
	CHECK_EQ(after.draft.fields.left, std::string("次戦専用シロ"));
}

TEST("IT-05u", "vendor wire format matches the design examples")
{
	Fx fx;
	auto empty = json::Value::parse(fx.api->handle("GetCurrentMatch", R"({"schemaVersion":1,"stationId":"main"})", {}).responseJson);
	CHECK(empty->boolean("ok"));
	CHECK(empty->find("currentMatch")->isNull());
	CHECK_EQ(empty->str("scoreSource"), std::string("local"));
	std::string req = R"({"schemaVersion":1,"stationId":"main","requestId":"f0147cb5-dcaa-4460-bb41-966533c8f8e8",)"
			  R"("leftName":"アオ","rightName":"ミドリ","externalMatchRef":"winter-cup/main/SF-1","round":"準決勝","format":"BO3"})";
	auto out = fx.api->handle("SetNextMatch", req, {});
	auto v = json::Value::parse(out.responseJson);
	CHECK(v->boolean("ok"));
	CHECK_EQ(v->integer("draftRevision"), int64_t(1));
	CHECK(out.draftChanged);
	// Resend: same response, no new revision.
	auto again = fx.api->handle("SetNextMatch", req, {});
	CHECK_EQ(again.responseJson, out.responseJson);
	CHECK(!again.draftChanged);
	// Same id, different payload.
	std::string req2 = req;
	req2.replace(req2.find("SF-1"), 4, "SF-2");
	CHECK(json::Value::parse(fx.api->handle("SetNextMatch", req2, {}).responseJson)->find("error")->str("code") ==
	      "request_id_conflict");
	// The draft body is never part of GetCurrentMatch.
	auto cur = fx.api->handle("GetCurrentMatch", R"({"schemaVersion":1,"stationId":"main"})", {}).responseJson;
	CHECK(cur.find("アオ") == std::string::npos);
	// Publish locally, keeping the external reference.
	auto st = fx.ts->load();
	auto started = fx.ts->startNextMatch(st.draft.revision, st.draft.fields, {});
	CHECK(started.ok());
	auto pub = started.state.current->toPublicJson();
	CHECK_EQ(pub.str("externalMatchRef"), std::string("winter-cup/main/SF-1"));
	CHECK_EQ(pub.str("status"), std::string("inProgress"));
	CHECK(!pub.boolean("sidesSwapped"));
	auto ev = VendorApi::matchChangedEvent(started.state);
	CHECK_EQ(ev.integer("schemaVersion"), int64_t(1));
	CHECK_EQ(ev.str("stationId"), std::string("main"));
	CHECK(ev.find("currentMatch")->str("leftName") == "アオ");
	CHECK(ev.find("draft") == nullptr);
	// Field order of currentMatch follows the documented example.
	std::string keys;
	for (auto &kv : pub.members())
		keys += kv.first + ",";
	CHECK_EQ(keys, std::string("matchId,stationId,revision,sidesSwapped,leftName,rightName,leftScore,rightScore,"
				   "externalMatchRef,round,format,status,"));
	// Swap keeps the external reference and marks sidesSwapped.
	auto sw = fx.ts->swapSides(started.state.current->matchId, 1);
	CHECK(sw.state.current->toPublicJson().boolean("sidesSwapped"));
	CHECK_EQ(sw.state.current->toPublicJson().str("externalMatchRef"), std::string("winter-cup/main/SF-1"));
}

TEST("IT-04u", "draft autosave revisions, conflicts and start consuming the draft once")
{
	Fx fx;
	auto s = fx.ts->load();
	CHECK_EQ(s.draft.revision, int64_t(0));
	auto a = fx.ts->saveDraft(0, fx.fields("アオ", ""));
	CHECK(a.ok() && a.state.draft.revision == 1);
	auto same = fx.ts->saveDraft(1, fx.fields("アオ", ""));
	CHECK(same.ok() && same.state.draft.revision == 1); // same values do not advance
	// External save wins first: local save with the old version conflicts.
	auto ext = fx.api->handle("SetNextMatch",
				  R"({"schemaVersion":1,"stationId":"main","requestId":")" + newUuid() +
					  R"(","expectedDraftRevision":1,"leftName":"シロ","rightName":"クロ","format":"BO1"})",
				  {});
	CHECK(json::Value::parse(ext.responseJson)->boolean("ok"));
	auto conflict = fx.ts->saveDraft(1, fx.fields("アオ", "ミドリ"));
	CHECK(conflict.err == Err::DraftConflict);
	CHECK_EQ(conflict.state.draft.fields.left, std::string("シロ"));
	// Start with stale base version is refused and nothing is published.
	auto refused = fx.ts->startNextMatch(1, fx.fields("アオ", "ミドリ"), {});
	CHECK(refused.err == Err::DraftConflict);
	CHECK(!refused.state.current);
	// Start with the current version publishes once and empties the draft.
	auto ok = fx.ts->startNextMatch(2, fx.fields("アオ", "ミドリ", "準決勝", "BO3"), {});
	CHECK(ok.ok());
	CHECK(ok.state.draft.fields.isEmpty());
	CHECK_EQ(ok.state.draft.revision, int64_t(3));
	// A late autosave that still carries the consumed version cannot revive the old names.
	auto late = fx.ts->saveDraft(2, fx.fields("アオ", "ミドリ"));
	CHECK(late.err == Err::DraftConflict);
	CHECK(fx.ts->load().draft.fields.isEmpty());
	CHECK_EQ(fx.count("SELECT count(*) FROM match"), int64_t(1));
	CHECK_EQ(fx.count("SELECT count(*) FROM match_action WHERE kind='start'"), int64_t(1));
}

TEST("IT-08u", "commit failure keeps the previous card, version and draft; retry commits once")
{
	Fx fx;
	auto m1 = *fx.start("アオ", "ミドリ", "準決勝", "BO3").current;
	auto s = fx.ts->load();
	fx.ts->saveDraft(s.draft.revision, fx.fields("シロ", "クロ", "決勝", "BO1"));
	s = fx.ts->load();
	fx.db.failCommit = [](const std::string &op) { return op == "startNextMatch"; };
	auto failed = fx.ts->startNextMatch(s.draft.revision, s.draft.fields, {});
	CHECK(failed.err == Err::StorageUnavailable);
	CHECK(!failed.matchChanged);
	CHECK_EQ(failed.state.current->matchId, m1.matchId);
	CHECK_EQ(failed.state.draft.fields.left, std::string("シロ"));
	fx.db.failCommit = nullptr;
	auto retry = fx.ts->startNextMatch(s.draft.revision, s.draft.fields, {});
	CHECK(retry.ok());
	CHECK_EQ(fx.count("SELECT count(*) FROM match"), int64_t(2));
	CHECK_EQ(fx.count("SELECT count(*) FROM match_action WHERE kind='start'"), int64_t(2));
}

TEST("RESET-T", "new stream closes the match and resets the draft and scoring without discarding results")
{
	Fx fx;
	auto m = *fx.start("アオ", "ミドリ", "準決勝", "BO3").current;
	CHECK(fx.ts->increment(Side::Left, m.matchId, m.revision, {}).ok());
	auto s = fx.ts->load();
	CHECK(fx.ts->setScoreSource("local", "external", m.matchId, s.current->revision).ok());
	CHECK(fx.ts->saveDraft(s.draft.revision, fx.fields("シロ", "クロ", "決勝", "BO3")).ok());
	s = fx.ts->load();
	auto stale = fx.ts->resetForNewStream(s.draft.revision, m.matchId, m.revision);
	CHECK(stale.err == Err::MatchConflict);
	fx.db.failCommit = [](const std::string &op) { return op == "resetTournament"; };
	auto failed = fx.ts->resetForNewStream(s.draft.revision, m.matchId, s.current->revision);
	CHECK(failed.err == Err::StorageUnavailable);
	CHECK(fx.ts->load().current.has_value());
	CHECK_EQ(fx.ts->load().draft.fields.left, std::string("シロ"));
	fx.db.failCommit = nullptr;
	auto reset = fx.ts->resetForNewStream(s.draft.revision, m.matchId, s.current->revision);
	CHECK(reset.ok() && reset.matchChanged && reset.draftChanged);
	CHECK(!reset.state.current && reset.state.draft.fields.isEmpty());
	CHECK_EQ(reset.state.scoreSource, std::string("local"));
	CHECK_EQ(fx.count("SELECT count(*) FROM match WHERE closed_at_ms IS NOT NULL AND score_a=1"), int64_t(1));
	CHECK_EQ(fx.count("SELECT count(*) FROM match_action WHERE kind='increment'"), int64_t(1));
}

TEST("T-06", "restart restores current card, score and saved draft from the file")
{
	std::string path = testTmpDir() + "/pbk-restore-" + newUuid() + ".sqlite3";
	std::string matchId;
	{
		Fx fx(path);
		auto m = *fx.start("アオ", "ミドリ", "準決勝", "BO3").current;
		matchId = m.matchId;
		fx.ts->increment(Side::Left, m.matchId, 1, {});
		auto s = fx.ts->load();
		fx.ts->saveDraft(s.draft.revision, fx.fields("シロ", "クロ", "決勝", "BO1"));
	}
	{
		Fx fx(path);
		CHECK(fx.schema.result == SchemaStatus::Result::Current);
		auto s = fx.ts->load();
		CHECK(s.current && s.current->matchId == matchId && s.current->scoreA == 1);
		CHECK_EQ(s.draft.fields.left, std::string("シロ"));
		CHECK_EQ(s.scoreSource, std::string("local"));
	}
	std::remove(path.c_str());
	std::remove((path + "-wal").c_str());
	std::remove((path + "-shm").c_str());
}
