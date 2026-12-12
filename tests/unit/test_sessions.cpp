#include "fixture.hpp"
#include "summary.hpp"
#include "testing.hpp"
#include "text.hpp"

using namespace pbk;

namespace {
void startBoth(Fx &fx, int64_t gapMs = 30000)
{
	auto s = fx.oc->start(OutputKind::Stream, false);
	fx.ss->insertSession(*s, "100勝", "100勝まで", std::string("battle"));
	fx.clock.advance(gapMs);
	auto r = fx.oc->start(OutputKind::Recording, true);
	fx.ss->insertSession(*r, "100勝", "100勝まで", std::string("battle"));
}
std::string manual(Fx &fx, const std::string &label = "見どころ")
{
	std::vector<PositionChoice> ch;
	for (auto &p : fx.oc->positionsNow())
		ch.push_back({p, true});
	return fx.ss->addMarker("manual", label, std::nullopt, json::Value::object(), ch);
}
struct FakePort : ChapterPort {
	bool avail = true, result = true;
	int calls = 0;
	bool available() override { return avail; }
	bool addChapter(const std::string &name) override
	{
		++calls;
		lastName = name;
		return result;
	}
	std::string lastName;
};
} // namespace

TEST("UT-09", "one press gives per-output elapsed times; pause excludes the recording")
{
	Fx fx;
	startBoth(fx); // stream at 0 s, recording at 30 s
	fx.clock.advance(90000); // t = 120 s
	auto pos = fx.oc->positionsNow();
	CHECK_EQ(pos.size(), size_t(2));
	CHECK_EQ(pos[0].elapsedMs, int64_t(120000));
	CHECK_EQ(pos[1].elapsedMs, int64_t(90000));
	std::string m1 = manual(fx);
	fx.clock.advance(30000); // 150 s
	fx.oc->pause();
	fx.clock.advance(10000); // 160 s
	pos = fx.oc->positionsNow();
	CHECK_EQ(pos.size(), size_t(1));
	CHECK_EQ(pos[0].elapsedMs, int64_t(160000));
	manual(fx);
	fx.clock.advance(20000); // 180 s
	fx.oc->unpause();
	fx.clock.advance(30000); // 210 s
	pos = fx.oc->positionsNow();
	CHECK_EQ(pos[0].elapsedMs, int64_t(210000));
	CHECK_EQ(pos[1].elapsedMs, int64_t(150000));
	manual(fx);
	auto se = fx.oc->stop(OutputKind::Stream);
	auto re = fx.oc->stop(OutputKind::Recording);
	fx.ss->endSession(*se);
	fx.ss->endSession(*re);
	CHECK(fx.oc->positionsNow().empty());
	CHECK(manual(fx).empty()); // nothing recorded after every output stopped
	CHECK_EQ(fx.count("SELECT count(*) FROM marker"), int64_t(3));
	CHECK_EQ(fx.count("SELECT count(*) FROM marker_position"), int64_t(5));
	CHECK_EQ(fx.count("SELECT count(DISTINCT marker_id) FROM marker_position WHERE marker_id='" + m1 + "'"), int64_t(1));
	CHECK_EQ(*re->durationMs, int64_t(150000)); // 180 s running - 30 s paused
	CHECK_EQ(*re->layout, std::string("single"));
	// A duplicate start notification for an active output does not create a session.
	auto s1 = fx.oc->start(OutputKind::Stream, false);
	CHECK(s1.has_value());
	CHECK(!fx.oc->start(OutputKind::Stream, false).has_value());
}

TEST("UT-15", "recording chapter is added once, only after a successful save of the same recording")
{
	FakePort port;
	CHECK(finishManualMarker(true, true, 5, 5, true, port) == ChapterOutcome::Added);
	CHECK_EQ(port.calls, 1);
	CHECK_EQ(port.lastName, std::string("見どころ"));
	port.result = false;
	CHECK(finishManualMarker(true, true, 5, 5, true, port) == ChapterOutcome::TimeOnly);
	CHECK_EQ(port.calls, 2);
	port.result = true;
	port.avail = false;
	CHECK(finishManualMarker(true, true, 5, 5, true, port) == ChapterOutcome::TimeOnly);
	CHECK_EQ(port.calls, 2);
	port.avail = true;
	CHECK(finishManualMarker(true, true, 5, 6, true, port) == ChapterOutcome::TimeOnly); // stop/split/pause meanwhile
	CHECK(finishManualMarker(true, true, 5, 5, false, port) == ChapterOutcome::TimeOnly);
	CHECK(finishManualMarker(false, true, 5, 5, true, port) == ChapterOutcome::NotApplicable); // DB failure
	CHECK(finishManualMarker(true, false, 5, 5, true, port) == ChapterOutcome::NotApplicable); // stream only
	CHECK_EQ(port.calls, 2);
	// The epoch changes on pause, split and stop.
	Fx fx;
	auto r = fx.oc->start(OutputKind::Recording, true);
	uint64_t e = fx.oc->recordingEpoch();
	fx.oc->fileChanged();
	CHECK(fx.oc->recordingEpoch() != e);
	e = fx.oc->recordingEpoch();
	fx.oc->pause();
	CHECK(fx.oc->recordingEpoch() != e);
	(void)r;
}

TEST("UT-10", "chapter offset, exclusions, same-second merge and YouTube checks")
{
	SessionRow s;
	s.kind = "stream";
	s.durationMs = 70000;
	s.offsetSeconds = -30;
	std::vector<MarkerEntry> es;
	int64_t seq = 1;
	for (int64_t ms : {20000, 30000, 30900, 40000, 50000, 70000}) {
		MarkerEntry e;
		e.markerId = "m" + std::to_string(seq);
		e.sequence = seq++;
		e.kind = "manual";
		e.label = "L" + std::to_string(ms / 1000);
		e.elapsedMs = ms;
		e.included = true;
		es.push_back(e);
	}
	auto r = buildSummary(s, es);
	CHECK(!r.isMemo);
	CHECK_EQ(r.lines.size(), size_t(3));
	CHECK_EQ(r.lines[0], std::string("00:00 配信開始 / L30 / L30"));
	CHECK_EQ(r.lines[1], std::string("00:10 L40"));
	CHECK_EQ(r.lines[2], std::string("00:20 L50"));
	CHECK_EQ(r.candidates[0].excludedReason, std::string("補正後の時刻が0未満"));
	CHECK_EQ(r.candidates[5].excludedReason, std::string("補正後の動画長を超えています"));
	CHECK_EQ(r.candidates[0].elapsedMs, int64_t(20000)); // original time kept
	// Last chapter 9 s -> memo.
	SessionRow s2 = s;
	s2.durationMs = 59000;
	CHECK(buildSummary(s2, es).isMemo);
	// Two lines -> memo.
	std::vector<MarkerEntry> two(es.begin() + 3, es.begin() + 4);
	CHECK(buildSummary(s, two).isMemo);
	// Unknown length -> memo.
	SessionRow s3 = s;
	s3.durationMs.reset();
	auto r3 = buildSummary(s3, es);
	CHECK(r3.isMemo);
	CHECK(r3.chapterText.find("時刻メモ") == 0);
	// Hour format.
	CHECK_EQ(text::formatVideoTime(3600 + 62), std::string("01:01:02"));
	CHECK_EQ(text::formatVideoTime(59 * 60 + 59), std::string("59:59"));
}

TEST("UT-11", "label precedence, shared edit applies to both outputs, CSV safety and public scope")
{
	Fx fx;
	startBoth(fx);
	fx.clock.advance(90000);
	std::string id = manual(fx, "見どころ");
	auto sessions = fx.ss->listSessions();
	std::string rec = sessions[0].kind == "recording" ? sessions[0].sessionId : sessions[1].sessionId;
	std::string str = sessions[0].kind == "stream" ? sessions[0].sessionId : sessions[1].sessionId;
	fx.ss->setSharedLabel(id, std::string("昇格戦"));
	fx.ss->setChapterLabel(id, rec, std::string("録画だけ"));
	auto er = fx.ss->entries(rec), es = fx.ss->entries(str);
	CHECK_EQ(resolveLabel(er[0]), std::string("録画だけ"));
	CHECK_EQ(resolveLabel(es[0]), std::string("昇格戦"));
	fx.ss->setChapterLabel(id, rec, std::string("  ")); // empty -> inherit
	CHECK_EQ(resolveLabel(fx.ss->entries(rec)[0]), std::string("昇格戦"));
	fx.ss->setChapterLabel(id, rec, std::string("録画だけ"));
	fx.ss->setChapterLabel(id, str, std::string("配信だけ"));
	fx.ss->setOffset(rec, -10);
	fx.ss->setOffset(str, 30);
	fx.ss->setIncluded(id, rec, false);
	fx.ss->clearVideoAdjustments(rec);
	CHECK_EQ(fx.ss->session(rec)->offsetSeconds, int64_t(0));
	CHECK_EQ(fx.ss->session(str)->offsetSeconds, int64_t(30));
	CHECK_EQ(resolveLabel(fx.ss->entries(rec)[0]), std::string("昇格戦"));
	CHECK_EQ(resolveLabel(fx.ss->entries(str)[0]), std::string("配信だけ"));
	CHECK(!fx.ss->entries(rec)[0].included);
	fx.ss->setIncluded(id, rec, true);
	fx.ss->setChapterLabel(id, str, std::nullopt);
	fx.ss->setOffset(str, 0);
	fx.ss->setSharedLabel(id, std::nullopt);
	CHECK_EQ(resolveLabel(fx.ss->entries(rec)[0]), std::string("見どころ"));
	// CSV with comma, quote and formula prefix.
	fx.ss->setSharedLabel(id, std::string("=HYPERLINK(\"x\"),a"));
	// Score correction and draft name.
	auto m = *fx.start("アオ", "ミドリ", "準決勝", "BO3").current;
	fx.ts->correctScore(m.matchId, 1, 1, 0, fx.oc->positionsNow());
	auto s = fx.ts->load();
	fx.ts->saveDraft(s.draft.revision, fx.fields("次戦専用シロ", "クロ"));
	auto entries = fx.ss->entries(str);
	std::string csv = buildCsv(entries);
	CHECK(csv.find("\"'=HYPERLINK(\"\"x\"\"),a\"") != std::string::npos);
	CHECK(csv.find(",correct_score,") != std::string::npos); // score operations keep their kind
	CHECK(csv.find(",0-0,1-0") != std::string::npos);
	// Every CSV row keeps 6 columns when parsed back (quoted commas excluded).
	size_t lines = 0;
	for (size_t p = 0; (p = csv.find("\r\n", p)) != std::string::npos; p += 2)
		++lines;
	CHECK_EQ(lines, entries.size() + 1);
	auto sess = *fx.ss->session(str);
	sess.durationMs = 300000;
	auto sum = buildSummary(sess, entries);
	CHECK(sum.descriptionText.find("得点訂正") == std::string::npos);
	CHECK(sum.descriptionText.find("次戦専用シロ") == std::string::npos);
	CHECK(sum.descriptionText.find("準決勝 アオ vs ミドリ") != std::string::npos);
	CHECK(sum.descriptionText.find("100勝まで") != std::string::npos);
	CHECK(sum.chapterText.find("1-0") == std::string::npos);
}

TEST("UT-14", "long match titles are truncated for the label but kept in full in the card details")
{
	std::string n;
	for (int i = 0; i < 64; ++i)
		n += "名";
	std::string label = text::matchStartLabel(n, n, n);
	CHECK_EQ(text::codepointCount(label), size_t(120));
	CHECK(label.size() >= 3 && label.substr(label.size() - 3) == "…");
	Fx fx;
	auto st = fx.oc->start(OutputKind::Stream, false);
	fx.ss->insertSession(*st, "", "", std::nullopt);
	fx.clock.advance(5000);
	auto s = fx.ts->load();
	auto res = fx.ts->startNextMatch(s.draft.revision, fx.fields(n, n, n, "BO3"), fx.oc->positionsNow());
	CHECK(res.ok());
	auto e = fx.ss->entries(st->sessionId);
	CHECK_EQ(e.size(), size_t(1));
	CHECK_EQ(e[0].label, label);
	auto d = json::Value::parse(e[0].detailsJson);
	CHECK_EQ(d->str("leftName"), n);
	CHECK_EQ(d->str("round"), n);
	fx.ss->setSharedLabel(e[0].markerId, std::string("共通"));
	fx.ss->setChapterLabel(e[0].markerId, st->sessionId, std::string("例外"));
	CHECK_EQ(resolveLabel(fx.ss->entries(st->sessionId)[0]), std::string("例外"));
	fx.ss->setChapterLabel(e[0].markerId, st->sessionId, std::string(""));
	CHECK_EQ(resolveLabel(fx.ss->entries(st->sessionId)[0]), std::string("共通"));
	CHECK_EQ(fx.ss->entries(st->sessionId)[0].label, label);
}

TEST("A-07", "stream and recording started 30 s apart get different times for the same events")
{
	Fx fx;
	startBoth(fx);
	fx.clock.advance(10000); // 40 s
	auto m = *fx.ts->startNextMatch(0, fx.fields("アオ", "ミドリ", "準決勝", "BO3"), fx.oc->positionsNow()).state.current;
	fx.clock.advance(80000); // 120 s
	manual(fx);
	fx.ts->correctScore(m.matchId, 1, 1, 0, fx.oc->positionsNow());
	fx.clock.advance(60000);
	auto se = fx.oc->stop(OutputKind::Stream);
	auto re = fx.oc->stop(OutputKind::Recording);
	fx.ss->endSession(*se);
	fx.ss->endSession(*re);
	auto ss = *fx.ss->session(se->sessionId);
	auto rs = *fx.ss->session(re->sessionId);
	auto a = buildSummary(ss, fx.ss->entries(se->sessionId));
	auto b = buildSummary(rs, fx.ss->entries(re->sessionId));
	CHECK_EQ(a.lines[1], std::string("00:40 準決勝 アオ vs ミドリ"));
	CHECK_EQ(b.lines[1], std::string("00:10 準決勝 アオ vs ミドリ"));
	CHECK_EQ(a.lines[2], std::string("02:00 見どころ"));
	CHECK_EQ(b.lines[2], std::string("01:30 見どころ"));
	CHECK(buildCsv(fx.ss->entries(re->sessionId)).find("correct_score") != std::string::npos);
	CHECK(a.descriptionText.find("1-0") == std::string::npos);
	// Offset keeps the original OBS time.
	fx.ss->setOffset(re->sessionId, -30);
	auto b2 = buildSummary(*fx.ss->session(re->sessionId), fx.ss->entries(re->sessionId));
	CHECK_EQ(b2.lines[1], std::string("01:00 見どころ"));
	CHECK_EQ(b2.candidates[1].elapsedMs, int64_t(90000));
}

TEST("A-17", "split recording keeps one session and cumulative time; untracked recording is a memo")
{
	Fx fx;
	auto s = fx.oc->start(OutputKind::Stream, false);
	fx.ss->insertSession(*s, "", "", std::nullopt);
	auto r = fx.oc->start(OutputKind::Recording, true);
	fx.ss->insertSession(*r, "", "", std::nullopt);
	fx.clock.advance(60 * 60000);
	fx.oc->fileChanged();
	fx.oc->fileChanged(); // duplicate notification
	fx.oc->pause();
	fx.clock.advance(2 * 60000);
	fx.oc->unpause();
	fx.clock.advance(5 * 60000);
	auto pos = fx.oc->positionsNow();
	CHECK_EQ(pos[0].elapsedMs, int64_t(67 * 60000));
	CHECK_EQ(pos[1].elapsedMs, int64_t(65 * 60000));
	manual(fx);
	fx.clock.advance(60000);
	auto re = fx.oc->stop(OutputKind::Recording);
	fx.ss->endSession(*re);
	CHECK_EQ(*re->layout, std::string("split"));
	CHECK_EQ(fx.count("SELECT count(*) FROM output_session WHERE kind='recording'"), int64_t(1));
	auto sum = buildSummary(*fx.ss->session(re->sessionId), fx.ss->entries(re->sessionId));
	CHECK(sum.scopeNote.find("連結") != std::string::npos);
	CHECK_EQ(sum.lines[1], std::string("01:05:00 見どころ"));
	// Untracked output.
	auto r2 = fx.oc->start(OutputKind::Recording, false);
	fx.ss->insertSession(*r2, "", "", std::nullopt);
	fx.clock.advance(1000);
	auto re2 = fx.oc->stop(OutputKind::Recording);
	fx.ss->endSession(*re2);
	CHECK_EQ(*re2->layout, std::string("unknown"));
	auto sum2 = buildSummary(*fx.ss->session(re2->sessionId), {});
	CHECK(sum2.isMemo);
	CHECK(sum2.memoReason.find("分割状況未確認") != std::string::npos);
}

TEST("A-12", "scene markers: first switch to battle is a chapter; interrupted sessions after restart")
{
	Fx fx;
	auto s = fx.oc->start(OutputKind::Stream, false);
	fx.ss->insertSession(*s, "", "", std::string("break"));
	fx.clock.advance(15000);
	fx.ss->addSceneMarker("battle", "対戦開始", fx.oc->positionsNow());
	fx.clock.advance(15000);
	fx.ss->addSceneMarker("break", "休憩", fx.oc->positionsNow());
	fx.clock.advance(15000);
	fx.ss->addSceneMarker("battle", "対戦開始", fx.oc->positionsNow());
	auto e = fx.ss->entries(s->sessionId);
	CHECK(e[0].included);
	CHECK(!e[1].included);
	CHECK(!e[2].included);
	CHECK_EQ(fx.ss->markInterrupted(), 1);
	CHECK_EQ(fx.ss->session(s->sessionId)->state, std::string("interrupted"));
}
