#pragma once

#include <QString>
#include <memory>

struct sqlite3;
struct sqlite3_stmt;

namespace sn {
struct CloseDatabase { void operator()(sqlite3* database) const noexcept; };
struct FinalizeQuery { void operator()(sqlite3_stmt* query) const noexcept; };

using Query = std::unique_ptr<sqlite3_stmt, FinalizeQuery>;

class Database {
public:
    explicit Database(const QString& file);
    Query prepare(const char* sql);
    void execute(const char* sql);

private:
    void migrate();
    std::unique_ptr<sqlite3, CloseDatabase> database_;
};
}
