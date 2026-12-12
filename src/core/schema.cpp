#include "schema.hpp"
#include "i18n.hpp"

#include "db.hpp"

#include <set>
#include <vector>

namespace pbk {

namespace {

const char *kV5 = R"SQL(
CREATE TABLE IF NOT EXISTS station(
  station_id TEXT PRIMARY KEY,
  score_source TEXT NOT NULL DEFAULT 'local' CHECK(score_source IN ('local','external')),
  current_match_id TEXT REFERENCES match(match_id)
);
CREATE TABLE IF NOT EXISTS match_draft(
  station_id TEXT PRIMARY KEY REFERENCES station(station_id),
  revision INTEGER NOT NULL DEFAULT 0,
  left_name TEXT NOT NULL DEFAULT '',
  right_name TEXT NOT NULL DEFAULT '',
  round_label TEXT NOT NULL DEFAULT '',
  format TEXT NOT NULL DEFAULT 'BO1' CHECK(format IN ('BO1','BO3')),
  external_match_ref TEXT,
  updated_at_ms INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS match(
  match_id TEXT PRIMARY KEY,
  station_id TEXT NOT NULL REFERENCES station(station_id),
  revision INTEGER NOT NULL DEFAULT 1,
  name_a TEXT NOT NULL,
  name_b TEXT NOT NULL,
  round_label TEXT NOT NULL DEFAULT '',
  format TEXT NOT NULL CHECK(format IN ('BO1','BO3')),
  score_a INTEGER NOT NULL DEFAULT 0 CHECK(score_a >= 0),
  score_b INTEGER NOT NULL DEFAULT 0 CHECK(score_b >= 0),
  flipped INTEGER NOT NULL DEFAULT 0 CHECK(flipped IN (0,1)),
  external_match_ref TEXT,
  started_at_ms INTEGER NOT NULL,
  closed_at_ms INTEGER
);
CREATE TABLE IF NOT EXISTS match_action(
  action_id INTEGER PRIMARY KEY,
  match_id TEXT NOT NULL REFERENCES match(match_id),
  revision INTEGER NOT NULL,
  kind TEXT NOT NULL CHECK(kind IN ('start','increment','undo_increment','correct_score','external_score','swap','score_source_changed')),
  origin TEXT NOT NULL CHECK(origin IN ('local','external')),
  before_json TEXT NOT NULL,
  after_json TEXT NOT NULL,
  participant TEXT CHECK(participant IN ('A','B')),
  reverts_action_id INTEGER UNIQUE REFERENCES match_action(action_id),
  created_at_ms INTEGER NOT NULL,
  UNIQUE(match_id, revision)
);
CREATE TABLE IF NOT EXISTS output_session(
  session_id TEXT PRIMARY KEY,
  kind TEXT NOT NULL CHECK(kind IN ('stream','recording')),
  state TEXT NOT NULL CHECK(state IN ('active','ended','interrupted')),
  started_at_ms INTEGER NOT NULL,
  ended_at_ms INTEGER,
  recording_layout TEXT CHECK(recording_layout IN ('unknown','single','split')),
  duration_ms INTEGER,
  archive_offset_seconds INTEGER NOT NULL DEFAULT 0,
  program_title_snapshot TEXT NOT NULL DEFAULT '',
  conditions_snapshot TEXT NOT NULL DEFAULT '',
  initial_scene_role TEXT
);
CREATE UNIQUE INDEX IF NOT EXISTS output_session_one_active ON output_session(kind) WHERE state='active';
CREATE TABLE IF NOT EXISTS marker(
  marker_id TEXT PRIMARY KEY,
  sequence INTEGER NOT NULL UNIQUE,
  kind TEXT NOT NULL,
  label TEXT NOT NULL,
  match_id TEXT REFERENCES match(match_id),
  created_at_ms INTEGER NOT NULL,
  shared_chapter_label TEXT,
  details_json TEXT NOT NULL DEFAULT '{}'
);
CREATE TABLE IF NOT EXISTS marker_position(
  marker_id TEXT NOT NULL REFERENCES marker(marker_id),
  session_id TEXT NOT NULL REFERENCES output_session(session_id),
  elapsed_ms INTEGER NOT NULL CHECK(elapsed_ms >= 0),
  chapter_included INTEGER NOT NULL DEFAULT 1 CHECK(chapter_included IN (0,1)),
  chapter_label TEXT,
  PRIMARY KEY(marker_id, session_id)
);
CREATE TABLE IF NOT EXISTS external_request(
  request_id TEXT PRIMARY KEY,
  operation TEXT NOT NULL,
  payload_hash TEXT NOT NULL,
  response_json TEXT NOT NULL,
  created_at_ms INTEGER NOT NULL
);
)SQL";

// Version 6 (adopted items after v0.11): today's win/loss tally per result source. The positions of a result
// live in marker / marker_position (kind 'personal_result'); the public X handles are columns (kColumnAdds).
// Version 7: a result can be a draw (personal_result is rebuilt with the wider CHECK).
const char *kV6 = R"SQL(
CREATE TABLE IF NOT EXISTS personal_tally(
  tally_id TEXT PRIMARY KEY,
  source_uuid TEXT NOT NULL,
  started_at_ms INTEGER NOT NULL,
  ended_at_ms INTEGER
);
CREATE UNIQUE INDEX IF NOT EXISTS personal_tally_one_open ON personal_tally(source_uuid) WHERE ended_at_ms IS NULL;
CREATE TABLE IF NOT EXISTS personal_result(
  result_id TEXT PRIMARY KEY,
  tally_id TEXT NOT NULL REFERENCES personal_tally(tally_id),
  seq INTEGER NOT NULL CHECK(seq >= 1),
  outcome TEXT NOT NULL CHECK(outcome IN ('win','loss','draw')),
  created_at_ms INTEGER NOT NULL,
  undone_at_ms INTEGER,
  marker_id TEXT REFERENCES marker(marker_id),
  UNIQUE(tally_id, seq)
);
)SQL";

const std::vector<std::string> kTables = {"station",	     "match_draft", "match",	      "match_action",
					  "output_session",  "marker",	    "marker_position", "external_request",
					  "personal_tally", "personal_result"};

struct ColumnAdd {
	const char *table;
	const char *column;
	const char *definition;
};

// Columns added after the prototype versions. ADD COLUMN keeps existing rows.
const ColumnAdd kColumnAdds[] = {
	{"station", "score_source", "TEXT NOT NULL DEFAULT 'local' CHECK(score_source IN ('local','external'))"},
	{"station", "current_match_id", "TEXT"},
	{"match_draft", "external_match_ref", "TEXT"},
	{"match_draft", "updated_at_ms", "INTEGER NOT NULL DEFAULT 0"},
	{"match", "external_match_ref", "TEXT"},
	{"match", "flipped", "INTEGER NOT NULL DEFAULT 0"},
	{"match", "closed_at_ms", "INTEGER"},
	{"output_session", "recording_layout", "TEXT CHECK(recording_layout IN ('unknown','single','split'))"},
	{"output_session", "duration_ms", "INTEGER"},
	{"output_session", "archive_offset_seconds", "INTEGER NOT NULL DEFAULT 0"},
	{"output_session", "program_title_snapshot", "TEXT NOT NULL DEFAULT ''"},
	{"output_session", "conditions_snapshot", "TEXT NOT NULL DEFAULT ''"},
	{"output_session", "initial_scene_role", "TEXT"},
	{"marker", "shared_chapter_label", "TEXT"},
	{"marker", "details_json", "TEXT NOT NULL DEFAULT '{}'"},
	{"marker_position", "chapter_included", "INTEGER NOT NULL DEFAULT 1"},
	{"marker_position", "chapter_label", "TEXT"},
	// v6: public X handles of the players, NULL when none was sent (older rows stay NULL).
	{"match_draft", "left_x", "TEXT"},
	{"match_draft", "right_x", "TEXT"},
	{"match", "x_a", "TEXT"},
	{"match", "x_b", "TEXT"},
};

std::string v5TableSql(const std::string &table)
{
	std::string all = std::string(kV5) + kV6;
	std::string key = "CREATE TABLE IF NOT EXISTS " + table + "(";
	size_t a = all.find(key);
	size_t b = all.find(");", a);
	return all.substr(a, b + 2 - a);
}

struct ColInfo {
	std::string name, type;
	bool notnull;
	std::optional<std::string> dflt;
};

std::vector<ColInfo> columns(Db &db, const std::string &table)
{
	std::vector<ColInfo> out;
	Db::Stmt st(db, "SELECT name, type, \"notnull\", dflt_value FROM pragma_table_info(?)");
	st.bind(1, table);
	while (st.step())
		out.push_back({st.text(0), st.text(1), st.i64(2) != 0, st.optText(3)});
	return out;
}

// Re-creates a table with the current definition, keeping rows, legacy columns and indexes.
void rebuildTable(Db &db, const std::string &table)
{
	const std::string tmp = table + "__v5new";
	std::vector<std::string> indexSql;
	{
		Db::Stmt st(db, "SELECT sql FROM sqlite_master WHERE type='index' AND tbl_name=? AND sql IS NOT NULL");
		st.bind(1, table);
		while (st.step())
			indexSql.push_back(st.text(0));
	}
	std::string ddl = v5TableSql(table);
	ddl.replace(ddl.find("IF NOT EXISTS " + table + "("), std::string("IF NOT EXISTS " + table + "(").size(),
		    "IF NOT EXISTS " + tmp + "(");
	db.exec(ddl);
	std::set<std::string> newCols;
	for (const auto &c : columns(db, tmp))
		newCols.insert(c.name);
	std::string common;
	for (const auto &c : columns(db, table)) {
		if (!newCols.count(c.name)) {
			std::string def = "\"" + c.name + "\" " + c.type;
			if (c.dflt)
				def += " DEFAULT " + *c.dflt;
			db.exec("ALTER TABLE " + tmp + " ADD COLUMN " + def);
		}
		if (!common.empty())
			common += ",";
		common += "\"" + c.name + "\"";
	}
	db.exec("INSERT INTO " + tmp + "(" + common + ") SELECT " + common + " FROM " + table);
	db.exec("DROP TABLE " + table);
	db.exec("ALTER TABLE " + tmp + " RENAME TO " + table);
	for (const auto &sql : indexSql)
		db.exec(sql);
}

bool checkMissesKinds(const std::string &sql, const std::vector<std::string> &kinds, const char *column = "kind")
{
	if (sql.find("CHECK") == std::string::npos && sql.find("check") == std::string::npos)
		return false;
	size_t pos = sql.find(column);
	if (pos == std::string::npos)
		return false;
	for (const auto &k : kinds)
		if (sql.find("'" + k + "'") == std::string::npos)
			return true;
	return false;
}

void seedRows(Db &db)
{
	db.exec("INSERT OR IGNORE INTO station(station_id, score_source) VALUES('main','local')");
	db.exec("INSERT OR IGNORE INTO match_draft(station_id) VALUES('main')");
}

void migrate(Db &db, int from)
{
	db.exec("PRAGMA foreign_keys=OFF");
	try {
		db.exec("BEGIN IMMEDIATE");
		for (const auto &t : kTables)
			if (!db.tableExists(t))
				db.exec(v5TableSql(t));
		for (const auto &add : kColumnAdds)
			if (!db.columnExists(add.table, add.column))
				db.exec(std::string("ALTER TABLE ") + add.table + " ADD COLUMN " + add.column + " " +
					add.definition);
		db.exec("UPDATE output_session SET recording_layout='unknown' WHERE kind='recording' AND recording_layout IS NULL");
		if (checkMissesKinds(db.tableSql("match_action"),
				     {"start", "increment", "undo_increment", "correct_score", "external_score", "swap",
				      "score_source_changed"}))
			rebuildTable(db, "match_action");
		if (checkMissesKinds(db.tableSql("marker"), {"manual", "match_start", "scene_changed", "score_changed"}))
			rebuildTable(db, "marker");
		if (checkMissesKinds(db.tableSql("personal_result"), {"win", "loss", "draw"}, "outcome"))
			rebuildTable(db, "personal_result"); // v7: draws
		db.exec("CREATE UNIQUE INDEX IF NOT EXISTS output_session_one_active ON output_session(kind) WHERE state='active'");
		db.exec("CREATE UNIQUE INDEX IF NOT EXISTS personal_tally_one_open ON personal_tally(source_uuid) WHERE ended_at_ms IS NULL");
		// Legacy notification markers of the prototypes are never chapter candidates (v5 rows are kept as they are).
		if (from < 5)
			db.exec("UPDATE marker_position SET chapter_included=0 WHERE marker_id IN (SELECT marker_id FROM marker "
				"WHERE kind NOT IN ('manual','match_start','scene_changed','score_changed'))");
		seedRows(db);
		{
			Db::Stmt fk(db, "PRAGMA foreign_key_check");
			if (fk.step())
				throw DbError("foreign key check failed in table " + fk.text(0));
		}
		db.exec("PRAGMA user_version=" + std::to_string(kSchemaVersion));
		if (db.failCommit && db.failCommit("migrate"))
			throw DbError("injected migration failure");
		db.exec("COMMIT");
	} catch (...) {
		try {
			db.exec("ROLLBACK");
		} catch (...) {
		}
		db.exec("PRAGMA foreign_keys=ON");
		throw;
	}
	db.exec("PRAGMA foreign_keys=ON");
}

} // namespace

const char *schemaV5Sql()
{
	return kV5;
}

SchemaStatus ensureSchema(Db &db, const std::string &dbPath)
{
	SchemaStatus st;
	try {
		int v = db.userVersion();
		st.fromVersion = v;
		bool hasTables = false;
		{
			Db::Stmt s(db, "SELECT count(*) FROM sqlite_master WHERE type='table'");
			hasTables = s.step() && s.i64(0) > 0;
		}
		if (v > kSchemaVersion) {
			st.result = SchemaStatus::Result::NewerVersion;
			st.message = tl("このDBは新しい版（") + std::to_string(v) + tl("）で作成されています。上書きせずに停止しました。");
			return st;
		}
		if (v == 0 && hasTables) {
			st.result = SchemaStatus::Result::UnknownLayout;
			st.message = tl("版情報のないDBです。上書きせずに停止しました。");
			return st;
		}
		if (v == 0) {
			db.exec("PRAGMA journal_mode=WAL");
			db.exec("BEGIN IMMEDIATE");
			db.exec(kV5);
			db.exec(kV6);
			for (const auto &add : kColumnAdds)
				if (!db.columnExists(add.table, add.column))
					db.exec(std::string("ALTER TABLE ") + add.table + " ADD COLUMN " + add.column + " " +
						add.definition);
			seedRows(db);
			db.exec("PRAGMA user_version=" + std::to_string(kSchemaVersion));
			db.exec("COMMIT");
			st.result = SchemaStatus::Result::Created;
			return st;
		}
		if (v < kSchemaVersion) {
			if (!dbPath.empty() && dbPath != ":memory:") {
				st.backupPath = dbPath + ".v" + std::to_string(v) + ".bak";
				Db::Stmt b(db, "VACUUM INTO ?");
				b.bind(1, st.backupPath);
				try {
					b.run();
				} catch (const DbError &) {
					st.backupPath.clear(); // an older backup may already exist; the migration is transactional
				}
			}
			try {
				migrate(db, v);
			} catch (const std::exception &e) {
				st.result = SchemaStatus::Result::MigrationFailed;
				st.message = std::string(tl("DBの移行に失敗しました（元のデータは変更していません）：")) + e.what();
				return st;
			}
			db.exec("PRAGMA journal_mode=WAL");
			st.result = SchemaStatus::Result::Migrated;
			return st;
		}
		db.exec("PRAGMA journal_mode=WAL");
		seedRows(db);
		st.result = SchemaStatus::Result::Current;
		return st;
	} catch (const std::exception &e) {
		st.result = SchemaStatus::Result::MigrationFailed;
		st.message = std::string(tl("DBを開けませんでした：")) + e.what();
		return st;
	}
}

} // namespace pbk
