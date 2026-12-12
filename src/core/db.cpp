#include "db.hpp"

#include <sqlite3.h>

namespace pbk {

Db::~Db()
{
	close();
}

bool Db::open(const std::string &path, std::string *error)
{
	close();
	int rc = sqlite3_open_v2(path.c_str(), &db_, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
				 nullptr);
	if (rc != SQLITE_OK) {
		if (error)
			*error = db_ ? sqlite3_errmsg(db_) : "sqlite3_open_v2 failed";
		close();
		return false;
	}
	sqlite3_busy_timeout(db_, 2000);
	try {
		exec("PRAGMA foreign_keys=ON");
	} catch (const DbError &e) {
		if (error)
			*error = e.what();
		close();
		return false;
	}
	return true;
}

void Db::close()
{
	if (db_) {
		sqlite3_close_v2(db_);
		db_ = nullptr;
	}
}

void Db::throwError(const std::string &what) const
{
	throw DbError(what + ": " + (db_ ? sqlite3_errmsg(db_) : "database not open"));
}

void Db::exec(const std::string &sql)
{
	if (!db_)
		throw DbError("database not open");
	char *err = nullptr;
	if (sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &err) != SQLITE_OK) {
		std::string msg = err ? err : "sqlite3_exec failed";
		sqlite3_free(err);
		throw DbError(msg + " [" + sql.substr(0, 80) + "]");
	}
}

int Db::userVersion()
{
	Stmt st(*this, "PRAGMA user_version");
	return st.step() ? static_cast<int>(st.i64(0)) : 0;
}

bool Db::tableExists(const std::string &name)
{
	Stmt st(*this, "SELECT 1 FROM sqlite_master WHERE type='table' AND name=?");
	st.bind(1, name);
	return st.step();
}

bool Db::columnExists(const std::string &table, const std::string &column)
{
	Stmt st(*this, "SELECT 1 FROM pragma_table_info(?) WHERE name=?");
	st.bind(1, table).bind(2, column);
	return st.step();
}

std::string Db::tableSql(const std::string &name)
{
	Stmt st(*this, "SELECT sql FROM sqlite_master WHERE type='table' AND name=?");
	st.bind(1, name);
	return st.step() ? st.text(0) : std::string();
}

Db::Stmt::Stmt(Db &db, const std::string &sql) : db_(db)
{
	if (!db.raw())
		throw DbError("database not open");
	if (sqlite3_prepare_v2(db.raw(), sql.c_str(), -1, &st_, nullptr) != SQLITE_OK)
		db.throwError("prepare failed [" + sql.substr(0, 80) + "]");
}

Db::Stmt::~Stmt()
{
	sqlite3_finalize(st_);
}

Db::Stmt &Db::Stmt::bind(int idx, int64_t v)
{
	sqlite3_bind_int64(st_, idx, v);
	return *this;
}

Db::Stmt &Db::Stmt::bind(int idx, const std::string &v)
{
	sqlite3_bind_text(st_, idx, v.data(), static_cast<int>(v.size()), SQLITE_TRANSIENT);
	return *this;
}

Db::Stmt &Db::Stmt::bind(int idx, const std::optional<std::string> &v)
{
	return v ? bind(idx, *v) : bindNull(idx);
}

Db::Stmt &Db::Stmt::bind(int idx, const std::optional<int64_t> &v)
{
	return v ? bind(idx, *v) : bindNull(idx);
}

Db::Stmt &Db::Stmt::bindNull(int idx)
{
	sqlite3_bind_null(st_, idx);
	return *this;
}

bool Db::Stmt::step()
{
	int rc = sqlite3_step(st_);
	if (rc == SQLITE_ROW)
		return true;
	if (rc == SQLITE_DONE)
		return false;
	db_.throwError("step failed");
}

void Db::Stmt::run()
{
	while (step()) {
	}
}

void Db::Stmt::reset()
{
	sqlite3_reset(st_);
	sqlite3_clear_bindings(st_);
}

int64_t Db::Stmt::i64(int col) const
{
	return sqlite3_column_int64(st_, col);
}

std::string Db::Stmt::text(int col) const
{
	const unsigned char *t = sqlite3_column_text(st_, col);
	if (!t)
		return {};
	return std::string(reinterpret_cast<const char *>(t), static_cast<size_t>(sqlite3_column_bytes(st_, col)));
}

bool Db::Stmt::isNull(int col) const
{
	return sqlite3_column_type(st_, col) == SQLITE_NULL;
}

std::optional<std::string> Db::Stmt::optText(int col) const
{
	if (isNull(col))
		return std::nullopt;
	return text(col);
}

std::optional<int64_t> Db::Stmt::optI64(int col) const
{
	if (isNull(col))
		return std::nullopt;
	return i64(col);
}

Db::Tx::Tx(Db &db, std::string op) : db_(db), op_(std::move(op))
{
	db_.exec("BEGIN IMMEDIATE");
}

Db::Tx::~Tx()
{
	if (!done_) {
		try {
			db_.exec("ROLLBACK");
		} catch (...) {
		}
	}
}

void Db::Tx::commit()
{
	if (db_.failCommit && db_.failCommit(op_))
		throw DbError("injected commit failure for " + op_);
	db_.exec("COMMIT");
	done_ = true;
}

} // namespace pbk
