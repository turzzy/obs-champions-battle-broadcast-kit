#pragma once

#include <string>

namespace pbk {

class Db;

constexpr int kSchemaVersion = 7;

struct SchemaStatus {
	enum class Result { Created, Current, Migrated, NewerVersion, UnknownLayout, MigrationFailed };
	Result result = Result::Current;
	int fromVersion = 0;
	std::string message;
	std::string backupPath;
	bool ok() const { return result == Result::Created || result == Result::Current || result == Result::Migrated; }
};

// Creates a v6 database or migrates versions 1-5 inside one transaction.
// Newer or unrecognised databases are left untouched.
SchemaStatus ensureSchema(Db &db, const std::string &dbPath);

// The v5 DDL, exposed for tests that build legacy fixtures.
const char *schemaV5Sql();

} // namespace pbk
