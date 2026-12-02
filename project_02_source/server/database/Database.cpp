#include "telemetry/Trace.hpp"
#include "Database.hpp"

#include <sqlite3.h>
#include <stdexcept>

namespace sn {
void CloseDatabase::operator()(sqlite3* database) const noexcept { sqlite3_close_v2(database); }
void FinalizeQuery::operator()(sqlite3_stmt* query) const noexcept { sqlite3_finalize(query); }

Database::Database(const QString& file)
{
    sqlite3* handle = nullptr;
    const auto name = file.toUtf8();
    const int result = sqlite3_open_v2(name.constData(), &handle,
                                      SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
                                      nullptr);
    database_.reset(handle);
    if (result != SQLITE_OK || sqlite3_busy_timeout(handle, 5000) != SQLITE_OK)
        throw std::runtime_error("Could not open SecureNote database");
    execute("PRAGMA foreign_keys=ON;");
    auto version = prepare("PRAGMA user_version;");
    if (sqlite3_step(version.get()) != SQLITE_ROW)
        throw std::runtime_error("Could not read database version");
    const int current = sqlite3_column_int(version.get(), 0);
    version.reset();
    if (current < 3) {
        execute("PRAGMA journal_mode=WAL;");
        migrate();
    } else if (current != 3) {
        throw std::runtime_error("This database requires a different SecureNote version");
    }
}

Query Database::prepare(const char* sql)
{
    trace::Scope observed(trace::Step::Database);
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(database_.get(), sql, -1, &statement, nullptr) != SQLITE_OK)
        throw std::runtime_error("Could not prepare database operation");
    return Query(statement);
}

void Database::execute(const char* sql)
{
    trace::Scope observed(trace::Step::Database);
    if (sqlite3_exec(database_.get(), sql, nullptr, nullptr, nullptr) != SQLITE_OK)
        throw std::runtime_error("Database operation failed");
}

void Database::migrate()
{
    execute("BEGIN IMMEDIATE;");
    try {
        auto version = prepare("PRAGMA user_version;");
        if (sqlite3_step(version.get()) != SQLITE_ROW)
            throw std::runtime_error("Could not read database version");
        const int current = sqlite3_column_int(version.get(), 0);
        version.reset();
        if (current > 3)
            throw std::runtime_error("This database requires a newer SecureNote");
        if (current == 0) {
            execute(R"sql(
                CREATE TABLE users (
                    id TEXT PRIMARY KEY,
                    username TEXT NOT NULL UNIQUE,
                    password_hash TEXT NOT NULL,
                    agreement_key BLOB NOT NULL CHECK(length(agreement_key) = 32),
                    signing_key BLOB NOT NULL CHECK(length(signing_key) = 32)
                ) STRICT;
                CREATE TABLE sessions (
                    id TEXT PRIMARY KEY,
                    user_id TEXT NOT NULL REFERENCES users(id) ON DELETE CASCADE,
                    refresh_hash BLOB NOT NULL UNIQUE CHECK(length(refresh_hash) = 32),
                    expires_at INTEGER NOT NULL
                ) STRICT;
                CREATE INDEX sessions_user ON sessions(user_id);
                PRAGMA user_version = 1;
            )sql");
        }
        if (current < 2) {
            execute(R"sql(
                CREATE TABLE notes (
                    id TEXT PRIMARY KEY,
                    owner_id TEXT NOT NULL REFERENCES users(id) ON DELETE CASCADE,
                    owner_key BLOB NOT NULL CHECK(length(owner_key) = 80),
                    encrypted_metadata BLOB NOT NULL,
                    file_size INTEGER NOT NULL CHECK(file_size >= 32),
                    complete INTEGER NOT NULL DEFAULT 0 CHECK(complete IN (0,1)),
                    deleted_at INTEGER
                ) STRICT;
                CREATE INDEX notes_owner ON notes(owner_id, complete, deleted_at);
                CREATE TABLE shares (
                    id TEXT PRIMARY KEY,
                    note_id TEXT NOT NULL REFERENCES notes(id) ON DELETE CASCADE,
                    recipient_id TEXT REFERENCES users(id) ON DELETE CASCADE,
                    capability_hash BLOB NOT NULL UNIQUE CHECK(length(capability_hash) = 32),
                    envelope BLOB NOT NULL,
                    password_hash TEXT,
                    expires_at INTEGER NOT NULL,
                    remaining INTEGER NOT NULL CHECK(remaining >= 0),
                    revoked INTEGER NOT NULL DEFAULT 0 CHECK(revoked IN (0,1))
                ) STRICT;
                CREATE INDEX shares_note ON shares(note_id);
                CREATE INDEX shares_recipient ON shares(recipient_id, revoked, expires_at);
                PRAGMA user_version = 2;
            )sql");
        }
        if (current < 3) {
            execute(R"sql(
                CREATE TABLE downloads (
                    ticket_hash BLOB PRIMARY KEY CHECK(length(ticket_hash) = 32),
                    share_id TEXT NOT NULL REFERENCES shares(id) ON DELETE CASCADE,
                    user_id TEXT NOT NULL,
                    expires_at INTEGER NOT NULL
                ) STRICT;
                CREATE INDEX downloads_expiry ON downloads(expires_at);
                PRAGMA user_version = 3;
            )sql");
        }
        execute("COMMIT;");
    } catch (...) {
        sqlite3_exec(database_.get(), "ROLLBACK;", nullptr, nullptr, nullptr);
        throw;
    }
}
}
