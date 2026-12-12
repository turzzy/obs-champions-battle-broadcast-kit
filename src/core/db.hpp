// Thin RAII wrapper around SQLite used by the single writer worker.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>

struct sqlite3;
struct sqlite3_stmt;

namespace pbk {

struct DbError : std::runtime_error {
	using std::runtime_error::runtime_error;
};

class Db {
public:
	Db() = default;
	~Db();
	Db(const Db &) = delete;
	Db &operator=(const Db &) = delete;

	bool open(const std::string &path, std::string *error);
	void close();
	bool isOpen() const { return db_ != nullptr; }
	sqlite3 *raw() const { return db_; }

	void exec(const std::string &sql);
	int userVersion();
	bool tableExists(const std::string &name);
	bool columnExists(const std::string &table, const std::string &column);
	std::string tableSql(const std::string &name);

	class Stmt {
	public:
		Stmt(Db &db, const std::string &sql);
		~Stmt();
		Stmt(const Stmt &) = delete;
		Stmt &operator=(const Stmt &) = delete;
		Stmt &bind(int idx, int64_t v);
		Stmt &bind(int idx, int v) { return bind(idx, static_cast<int64_t>(v)); }
		Stmt &bind(int idx, bool v) { return bind(idx, static_cast<int64_t>(v ? 1 : 0)); }
		Stmt &bind(int idx, const std::string &v);
		Stmt &bind(int idx, const char *v) { return bind(idx, std::string(v)); }
		Stmt &bind(int idx, const std::optional<std::string> &v);
		Stmt &bind(int idx, const std::optional<int64_t> &v);
		Stmt &bindNull(int idx);
		bool step(); // true while a row is available
		void run();  // step until done
		void reset();
		int64_t i64(int col) const;
		std::string text(int col) const;
		bool isNull(int col) const;
		std::optional<std::string> optText(int col) const;
		std::optional<int64_t> optI64(int col) const;

	private:
		Db &db_;
		sqlite3_stmt *st_ = nullptr;
	};

	// BEGIN IMMEDIATE ... COMMIT. Destructor rolls back unless committed.
	class Tx {
	public:
		Tx(Db &db, std::string op);
		~Tx();
		void commit();

	private:
		Db &db_;
		std::string op_;
		bool done_ = false;
	};

	// Test hook: when it returns true for an operation name, that commit fails.
	std::function<bool(const std::string &op)> failCommit;

	[[noreturn]] void throwError(const std::string &what) const;

private:
	sqlite3 *db_ = nullptr;
};

} // namespace pbk
