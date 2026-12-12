#include "fixture.hpp"
#include "hash.hpp"
#include "legacy-config.hpp"
#include "record.hpp"
#include "testing.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace pbk;

namespace {

std::string tmpPath(const std::string &tag)
{
	return testTmpDir() + "/pbk-" + tag + "-" + newUuid() + ".sqlite3";
}

void cleanup(const std::string &p)
{
	for (const char *suffix : {"", "-wal", "-shm", ".v1.bak", ".v2.bak", ".v3.bak", ".v4.bak", ".v5.bak", ".v6.bak"})
		std::remove((p + suffix).c_str());
}

std::string fileHash(const std::string &p)
{
	std::ifstream f(p, std::ios::binary);
	std::stringstream ss;
	ss << f.rdbuf();
	return sha256Hex(ss.str());
}

// Assumed prototype layouts (see docs/実装メモ: the design does not list v1-v4 DDL).
std::string legacySql(int v)
{
	std::string ext = v >= 4 ? ", external_match_ref TEXT" : "";
	std::string shared = v >= 4 ? ", shared_chapter_label TEXT" : "";
	std::string kinds = v >= 2 ? "'start','increment','undo_increment','correct_score','external_score','swap'"
				   : "'start','increment','undo_increment','correct_score','swap'";
	std::string sql =
		"CREATE TABLE station(station_id TEXT PRIMARY KEY, current_match_id TEXT);"
		"CREATE TABLE match_draft(station_id TEXT PRIMARY KEY REFERENCES station(station_id), revision INTEGER NOT NULL DEFAULT 0,"
		" left_name TEXT NOT NULL DEFAULT '', right_name TEXT NOT NULL DEFAULT '', round_label TEXT NOT NULL DEFAULT '',"
		" format TEXT NOT NULL DEFAULT 'BO1', updated_at_ms INTEGER NOT NULL DEFAULT 0" + ext + ");"
		"CREATE TABLE match(match_id TEXT PRIMARY KEY, station_id TEXT NOT NULL REFERENCES station(station_id),"
		" revision INTEGER NOT NULL, name_a TEXT NOT NULL, name_b TEXT NOT NULL, round_label TEXT NOT NULL DEFAULT '',"
		" format TEXT NOT NULL, score_a INTEGER NOT NULL DEFAULT 0, score_b INTEGER NOT NULL DEFAULT 0,"
		" flipped INTEGER NOT NULL DEFAULT 0, started_at_ms INTEGER NOT NULL, closed_at_ms INTEGER" + ext + ");"
		"CREATE TABLE match_action(action_id INTEGER PRIMARY KEY, match_id TEXT NOT NULL REFERENCES match(match_id),"
		" revision INTEGER NOT NULL, kind TEXT NOT NULL CHECK(kind IN (" + kinds + ")), origin TEXT NOT NULL,"
		" before_json TEXT NOT NULL, after_json TEXT NOT NULL, participant TEXT,"
		" reverts_action_id INTEGER UNIQUE REFERENCES match_action(action_id), created_at_ms INTEGER NOT NULL,"
		" legacy_note TEXT DEFAULT 'x', UNIQUE(match_id, revision));"
		"CREATE INDEX match_action_by_kind ON match_action(kind);"
		"CREATE TABLE output_session(session_id TEXT PRIMARY KEY, kind TEXT NOT NULL, state TEXT NOT NULL,"
		" started_at_ms INTEGER NOT NULL, ended_at_ms INTEGER, duration_ms INTEGER,"
		" archive_offset_seconds INTEGER NOT NULL DEFAULT 0, program_title_snapshot TEXT NOT NULL DEFAULT '',"
		" conditions_snapshot TEXT NOT NULL DEFAULT '', initial_scene_role TEXT);"
		"CREATE TABLE marker(marker_id TEXT PRIMARY KEY, sequence INTEGER NOT NULL UNIQUE,"
		" kind TEXT NOT NULL CHECK(kind IN ('manual','match_start','scene_changed','score_changed','notification')),"
		" label TEXT NOT NULL, match_id TEXT REFERENCES match(match_id), created_at_ms INTEGER NOT NULL,"
		" details_json TEXT NOT NULL DEFAULT '{}'" + shared + ");"
		"CREATE TABLE marker_position(marker_id TEXT NOT NULL REFERENCES marker(marker_id),"
		" session_id TEXT NOT NULL REFERENCES output_session(session_id), elapsed_ms INTEGER NOT NULL,"
		" chapter_included INTEGER NOT NULL DEFAULT 1, chapter_label TEXT, PRIMARY KEY(marker_id, session_id));";
	if (v >= 2)
		sql += "CREATE TABLE external_request(request_id TEXT PRIMARY KEY, operation TEXT NOT NULL,"
		       " payload_hash TEXT NOT NULL, response_json TEXT NOT NULL, created_at_ms INTEGER NOT NULL);";
	sql += "INSERT INTO station VALUES('main','11111111-1111-4111-8111-111111111111');"
	       "INSERT INTO match_draft(station_id, revision, left_name, right_name, format) VALUES('main', 7, '次戦専用シロ', 'クロ', 'BO1');"
	       "INSERT INTO match(match_id, station_id, revision, name_a, name_b, round_label, format, score_a, score_b, flipped, started_at_ms)"
	       " VALUES('11111111-1111-4111-8111-111111111111','main',4,'アオ','ミドリ','準決勝','BO3',1,0,1,1000);"
	       "INSERT INTO match_action(action_id, match_id, revision, kind, origin, before_json, after_json, participant, reverts_action_id, created_at_ms) VALUES"
	       " (1,'11111111-1111-4111-8111-111111111111',1,'start','local','{}','{}',NULL,NULL,1000),"
	       " (2,'11111111-1111-4111-8111-111111111111',2,'increment','local','{}','{}','A',NULL,1001),"
	       " (3,'11111111-1111-4111-8111-111111111111',3,'undo_increment','local','{}','{}','A',2,1002),"
	       " (4,'11111111-1111-4111-8111-111111111111',4,'increment','local','{}','{}','A',NULL,1003);"
	       "INSERT INTO output_session(session_id, kind, state, started_at_ms, ended_at_ms, duration_ms) VALUES"
	       " ('s-rec','recording','ended',1000,9000,8000), ('s-str','stream','ended',1000,9000,8000);"
	       "INSERT INTO marker(marker_id, sequence, kind, label, created_at_ms) VALUES"
	       " ('m1',1,'manual','見どころ',2000), ('m2',2,'notification','通知',2500);"
	       "INSERT INTO marker_position VALUES('m1','s-rec',1000,1,'録画だけ'), ('m1','s-str',1000,1,NULL), ('m2','s-rec',1500,1,NULL);";
	sql += "PRAGMA user_version=" + std::to_string(v) + ";";
	return sql;
}

// A v0.10.1 / v0.11 database (version 5) with a card, history, markers, positions and labels.
std::string v5Sql()
{
	std::string sql = schemaV5Sql();
	sql += "INSERT INTO station(station_id, score_source, current_match_id) VALUES('main','local',NULL);"
	       "INSERT INTO match_draft(station_id, revision, left_name, right_name, round_label, format, updated_at_ms)"
	       " VALUES('main', 9, '次戦シロ', '次戦クロ', '決勝', 'BO3', 5000);"
	       "INSERT INTO match(match_id, station_id, revision, name_a, name_b, round_label, format, score_a, score_b, flipped,"
	       " external_match_ref, started_at_ms) VALUES('22222222-2222-4222-8222-222222222222','main',3,'アオ','ミドリ',"
	       "'準決勝','BO3',1,1,1,'ext-7',1000);"
	       "UPDATE station SET current_match_id='22222222-2222-4222-8222-222222222222';"
	       "INSERT INTO match_action(action_id, match_id, revision, kind, origin, before_json, after_json, participant, created_at_ms) VALUES"
	       " (1,'22222222-2222-4222-8222-222222222222',1,'start','local','{}','{}',NULL,1000),"
	       " (2,'22222222-2222-4222-8222-222222222222',2,'increment','local','{}','{}','A',1001),"
	       " (3,'22222222-2222-4222-8222-222222222222',3,'increment','local','{}','{}','B',1002);"
	       "INSERT INTO output_session(session_id, kind, state, started_at_ms, ended_at_ms, recording_layout, duration_ms,"
	       " archive_offset_seconds, program_title_snapshot) VALUES"
	       " ('s-rec','recording','ended',1000,9000,'single',8000,3,'100勝チャレンジ'), ('s-str','stream','ended',1000,9000,NULL,8000,0,'');"
	       "INSERT INTO marker(marker_id, sequence, kind, label, match_id, created_at_ms, shared_chapter_label, details_json) VALUES"
	       " ('m1',1,'manual','見どころ',NULL,2000,'共通名','{}'),"
	       " ('m2',2,'match_start','準決勝 アオ vs ミドリ','22222222-2222-4222-8222-222222222222',2100,NULL,'{\"round\":\"準決勝\"}'),"
	       " ('m3',3,'score_changed','得点','22222222-2222-4222-8222-222222222222',2200,NULL,'{}');"
	       "INSERT INTO marker_position VALUES('m1','s-rec',1000,1,'録画だけ'), ('m1','s-str',1000,1,NULL),"
	       " ('m2','s-rec',1100,1,NULL), ('m3','s-rec',1200,0,NULL);"
	       "PRAGMA user_version=5;";
	return sql;
}

// Everything a v5 database holds, as text (version 6 must keep it unchanged).
std::string v5Dump(Db &db)
{
	const std::pair<const char *, int> queries[] = {
		{"SELECT station_id, score_source, current_match_id FROM station", 3},
		{"SELECT station_id, revision, left_name, right_name, round_label, format, external_match_ref, updated_at_ms FROM match_draft", 8},
		{"SELECT match_id, revision, name_a, name_b, round_label, format, score_a, score_b, flipped, external_match_ref, started_at_ms, closed_at_ms FROM match", 12},
		{"SELECT action_id, match_id, revision, kind, origin, before_json, after_json, participant, reverts_action_id, created_at_ms FROM match_action ORDER BY action_id", 10},
		{"SELECT session_id, kind, state, started_at_ms, ended_at_ms, recording_layout, duration_ms, archive_offset_seconds, program_title_snapshot FROM output_session ORDER BY session_id", 9},
		{"SELECT marker_id, sequence, kind, label, match_id, created_at_ms, shared_chapter_label, details_json FROM marker ORDER BY sequence", 8},
		{"SELECT marker_id, session_id, elapsed_ms, chapter_included, chapter_label FROM marker_position ORDER BY marker_id, session_id", 5},
	};
	std::string out;
	for (const auto &[q, n] : queries) {
		Db::Stmt st(db, q);
		while (st.step()) {
			for (int i = 0; i < n; ++i)
				out += (st.isNull(i) ? std::string("NULL") : st.text(i)) + "|";
			out += "\n";
		}
		out += "--\n";
	}
	return out;
}

} // namespace

TEST("IT-10u", "prototype DB versions 1-4 migrate to 6 keeping cards, history, times and labels")
{
	for (int v = 1; v <= 4; ++v) {
		std::string p = tmpPath("mig" + std::to_string(v));
		{
			Db raw;
			raw.open(p, nullptr);
			raw.exec(legacySql(v));
		}
		{
			Fx fx(p);
			CHECK(fx.schema.result == SchemaStatus::Result::Migrated);
			CHECK_EQ(fx.schema.fromVersion, v);
			CHECK_EQ(fx.db.userVersion(), kSchemaVersion);
			auto s = fx.ts->load();
			CHECK(s.current && s.current->nameA == "アオ" && s.current->scoreA == 1 && s.current->flipped);
			CHECK_EQ(s.current->revision, int64_t(4));
			CHECK(!s.current->externalRef);
			CHECK_EQ(s.scoreSource, std::string("local"));
			CHECK_EQ(s.draft.fields.left, std::string("次戦専用シロ"));
			CHECK_EQ(s.draft.revision, int64_t(7));
			CHECK(s.undoAvailable); // action 4 is an un-reverted increment
			CHECK_EQ(fx.count("SELECT reverts_action_id FROM match_action WHERE action_id=3"), int64_t(2));
			CHECK_EQ(fx.count("SELECT count(*) FROM match_action WHERE legacy_note='x'"), int64_t(4));
			CHECK_EQ(fx.count("SELECT count(*) FROM sqlite_master WHERE name='match_action_by_kind'"), int64_t(1));
			CHECK_EQ(fx.count("SELECT count(*) FROM output_session WHERE kind='recording' AND recording_layout='unknown'"), int64_t(1));
			CHECK_EQ(fx.count("SELECT count(*) FROM output_session WHERE kind='stream' AND recording_layout IS NULL"), int64_t(1));
			CHECK_EQ(fx.count("SELECT chapter_included FROM marker_position WHERE marker_id='m2'"), int64_t(0));
			auto e = fx.ss->entries("s-rec");
			CHECK_EQ(e.size(), size_t(2));
			CHECK_EQ(e[0].chapterLabel.value_or(""), std::string("録画だけ"));
			// New kinds are accepted after the table was rebuilt.
			auto sw = fx.ts->setScoreSource("local", "external", s.current->matchId, 4);
			CHECK(sw.ok());
			CHECK_EQ(fx.count("PRAGMA foreign_keys"), int64_t(1));
			// Undo is still linked to the same increment.
			CHECK_EQ(fx.count("SELECT count(*) FROM match_action WHERE kind='score_source_changed'"), int64_t(1));
		}
		{
			Fx again(p);
			CHECK(again.schema.result == SchemaStatus::Result::Current);
		}
		cleanup(p);
	}
}

TEST("IT-10f", "newer or unknown DBs and failed migrations leave the original untouched")
{
	std::string p = tmpPath("newer");
	{
		Db raw;
		raw.open(p, nullptr);
		raw.exec("CREATE TABLE future(x); PRAGMA user_version=8;");
	}
	std::string h = fileHash(p);
	{
		Fx fx(p);
		CHECK(fx.schema.result == SchemaStatus::Result::NewerVersion);
	}
	CHECK_EQ(fileHash(p), h);
	cleanup(p);

	std::string q = tmpPath("unknown");
	{
		Db raw;
		raw.open(q, nullptr);
		raw.exec("CREATE TABLE something(x);");
	}
	{
		Fx fx(q);
		CHECK(fx.schema.result == SchemaStatus::Result::UnknownLayout);
	}
	cleanup(q);

	std::string r = tmpPath("fail");
	{
		Db raw;
		raw.open(r, nullptr);
		raw.exec(legacySql(3));
	}
	{
		Db db;
		db.open(r, nullptr);
		db.failCommit = [](const std::string &op) { return op == "migrate"; };
		auto st = ensureSchema(db, r);
		CHECK(st.result == SchemaStatus::Result::MigrationFailed);
		CHECK_EQ(db.userVersion(), 3);
		CHECK(!db.columnExists("station", "score_source"));
		Db::Stmt c(db, "SELECT count(*) FROM match_action");
		c.step();
		CHECK_EQ(c.i64(0), int64_t(4));
	}
	cleanup(r);
}

// Fixture generator for the OBS integration test IT-10: writes v1-v4 prototype databases (and one
// "newer" v8 database) into $PBK_LEGACY_OUT. Does nothing when the variable is not set.
TEST("FIXTURE-legacy-db", "write legacy database copies for IT-10 when PBK_LEGACY_OUT is set")
{
	const char *out = std::getenv("PBK_LEGACY_OUT");
	if (!out || !*out)
		return;
	std::error_code ec;
	std::filesystem::create_directories(out, ec);
	for (int v = 1; v <= 4; ++v) {
		std::string p = std::string(out) + "/legacy-v" + std::to_string(v) + ".sqlite3";
		std::remove(p.c_str());
		Db raw;
		CHECK(raw.open(p, nullptr));
		raw.exec(legacySql(v));
	}
	{
		std::string p5 = std::string(out) + "/legacy-v5.sqlite3";
		std::remove(p5.c_str());
		Db raw5;
		CHECK(raw5.open(p5, nullptr));
		raw5.exec(v5Sql());
	}
	std::string p = std::string(out) + "/newer-v8.sqlite3";
	std::remove(p.c_str());
	Db raw;
	CHECK(raw.open(p, nullptr));
	raw.exec("CREATE TABLE future(x INTEGER); PRAGMA user_version=8;");
}

TEST("A-28m", "version 5 (v0.10.1 / v0.11) migrates to the current version with cards, markers and positions unchanged; X columns empty")
{
	std::string p = tmpPath("v5");
	std::string before;
	{
		Db raw;
		raw.open(p, nullptr);
		raw.exec(v5Sql());
		before = v5Dump(raw);
	}
	{
		Fx fx(p);
		CHECK(fx.schema.result == SchemaStatus::Result::Migrated);
		CHECK_EQ(fx.schema.fromVersion, 5);
		CHECK_EQ(fx.db.userVersion(), kSchemaVersion);
		CHECK_EQ(v5Dump(fx.db), before);
		CHECK(fx.db.tableExists("personal_tally") && fx.db.tableExists("personal_result"));
		CHECK_EQ(fx.count("SELECT count(*) FROM match WHERE x_a IS NULL AND x_b IS NULL"), int64_t(1));
		CHECK_EQ(fx.count("SELECT count(*) FROM match_draft WHERE left_x IS NULL AND right_x IS NULL"), int64_t(1));
		CHECK_EQ(fx.count("SELECT chapter_included FROM marker_position WHERE marker_id='m3'"), int64_t(0));
		auto s = fx.ts->load();
		CHECK(s.current && s.current->leftName() == "ミドリ" && !s.current->leftX() && !s.current->rightX());
		auto j = s.current->toPublicJson();
		CHECK(!j.find("leftX") && !j.find("rightX"));
		CHECK_EQ(s.draft.fields.left, std::string("次戦シロ"));
		CHECK(!s.draft.fields.leftX && !s.draft.fields.rightX);
		CHECK(std::ifstream(p + ".v5.bak").good());
		CHECK_EQ(fx.count("PRAGMA foreign_keys"), int64_t(1));
	}
	{
		Fx again(p);
		CHECK(again.schema.result == SchemaStatus::Result::Current);
	}
	cleanup(p);

	// A failed migration rolls back to version 5 with nothing added.
	std::string r = tmpPath("v5fail");
	{
		Db raw;
		raw.open(r, nullptr);
		raw.exec(v5Sql());
	}
	{
		Db db;
		db.open(r, nullptr);
		db.failCommit = [](const std::string &op) { return op == "migrate"; };
		auto st = ensureSchema(db, r);
		CHECK(st.result == SchemaStatus::Result::MigrationFailed);
		CHECK_EQ(db.userVersion(), 5);
		CHECK(!db.tableExists("personal_tally") && !db.tableExists("personal_result"));
		CHECK(!db.columnExists("match", "x_a") && !db.columnExists("match_draft", "left_x"));
		CHECK_EQ(v5Dump(db), before);
	}
	cleanup(r);
}

TEST("DR-01m", "version 6 migrates to 7: today's results stay, and a draw can be saved")
{
	std::string p = tmpPath("v6");
	{
		Fx fx(p); // the current layout, then personal_result as version 6 had it
	}
	{
		Db raw;
		raw.open(p, nullptr);
		raw.exec("DROP TABLE personal_result;"
			 "CREATE TABLE personal_result(result_id TEXT PRIMARY KEY, tally_id TEXT NOT NULL REFERENCES personal_tally(tally_id),"
			 " seq INTEGER NOT NULL CHECK(seq >= 1), outcome TEXT NOT NULL CHECK(outcome IN ('win','loss')),"
			 " created_at_ms INTEGER NOT NULL, undone_at_ms INTEGER, marker_id TEXT REFERENCES marker(marker_id),"
			 " UNIQUE(tally_id, seq));"
			 "INSERT INTO personal_tally(tally_id, source_uuid, started_at_ms) VALUES('t1','src',1000);"
			 "INSERT INTO personal_result(result_id, tally_id, seq, outcome, created_at_ms, undone_at_ms) VALUES"
			 " ('r1','t1',1,'win',1100,NULL), ('r2','t1',2,'loss',1200,NULL), ('r3','t1',3,'win',1300,1400);"
			 "PRAGMA user_version=6;");
		bool refused = false;
		try {
			raw.exec("INSERT INTO personal_result(result_id, tally_id, seq, outcome, created_at_ms) VALUES('x','t1',9,'draw',1)");
		} catch (const std::exception &) {
			refused = true;
		}
		CHECK(refused); // version 6 has no draws
	}
	{
		Fx fx(p);
		CHECK(fx.schema.result == SchemaStatus::Result::Migrated);
		CHECK_EQ(fx.schema.fromVersion, 6);
		CHECK_EQ(fx.db.userVersion(), 7);
		CHECK(std::ifstream(p + ".v6.bak").good());
		CHECK_EQ(fx.count("SELECT count(*) FROM personal_result"), int64_t(3));
		CHECK_EQ(fx.count("SELECT count(*) FROM personal_result WHERE undone_at_ms IS NOT NULL"), int64_t(1));
		RecordStore rs(fx.db, fx.clock);
		CHECK_EQ(rs.state("src").text(), std::string("1勝 1敗"));
		auto d = rs.add("src", Outcome::Draw, {});
		CHECK(d.ok);
		CHECK_EQ(d.state.text(), std::string("1勝 1敗 1分"));
		CHECK_EQ(fx.count("PRAGMA foreign_keys"), int64_t(1));
	}
	{
		Fx again(p);
		CHECK(again.schema.result == SchemaStatus::Result::Current);
	}
	cleanup(p);
}

TEST("RN-01u", "rename: the old folder is copied once into the new one, never over a database already there")
{
	namespace fs = std::filesystem;
	const fs::path base = fs::u8path(testTmpDir()) / fs::u8path("pbk-rename-" + newUuid());
	const fs::path oldDir = base / "pokemon-broadcast-kit", newDir = base / "obs-champions-battle-broadcast-kit";
	auto put = [](const fs::path &p, const std::string &text) {
		fs::create_directories(p.parent_path());
		std::ofstream(p, std::ios::binary) << text;
	};
	auto get = [](const fs::path &p) {
		std::ifstream in(p, std::ios::binary);
		std::stringstream ss;
		ss << in.rdbuf();
		return ss.str();
	};
	// No old folder: nothing happens.
	LegacyCopy r = copyLegacyConfig(oldDir.u8string(), newDir.u8string(), "broadcast-kit.sqlite3");
	CHECK(!r.copied && r.files == 0 && r.error.empty());
	CHECK(!fs::exists(newDir));
	// The old folder (database with its journal, the RTA timer, a subfolder) is copied as is; the old one stays.
	put(oldDir / "broadcast-kit.sqlite3", "old-db");
	put(oldDir / "broadcast-kit.sqlite3-wal", "old-wal");
	put(oldDir / "challenge-clock.json", "{\"running\":true}");
	put(oldDir / "images" / "カバー.png", "png");
	r = copyLegacyConfig(oldDir.u8string(), newDir.u8string(), "broadcast-kit.sqlite3");
	CHECK(r.copied && r.error.empty());
	CHECK_EQ(r.files, 4);
	CHECK_EQ(get(newDir / "broadcast-kit.sqlite3"), std::string("old-db"));
	CHECK_EQ(get(newDir / "broadcast-kit.sqlite3-wal"), std::string("old-wal"));
	CHECK_EQ(get(newDir / "images" / "カバー.png"), std::string("png"));
	CHECK(fs::exists(oldDir / "broadcast-kit.sqlite3"));
	// Once the new folder has a database, later starts copy nothing, even after the old one changed.
	put(newDir / "broadcast-kit.sqlite3", "new-db");
	put(oldDir / "broadcast-kit.sqlite3", "old-db-2");
	r = copyLegacyConfig(oldDir.u8string(), newDir.u8string(), "broadcast-kit.sqlite3");
	CHECK(!r.copied && r.files == 0);
	CHECK_EQ(get(newDir / "broadcast-kit.sqlite3"), std::string("new-db"));
	// A file already in the new folder (no database yet) is kept, the rest is copied.
	fs::remove(newDir / "broadcast-kit.sqlite3");
	put(newDir / "challenge-clock.json", "{\"running\":false}");
	r = copyLegacyConfig(oldDir.u8string(), newDir.u8string(), "broadcast-kit.sqlite3");
	CHECK(r.copied);
	CHECK_EQ(get(newDir / "challenge-clock.json"), std::string("{\"running\":false}"));
	CHECK_EQ(get(newDir / "broadcast-kit.sqlite3"), std::string("old-db-2"));
	std::error_code ec;
	fs::remove_all(base, ec);
}
