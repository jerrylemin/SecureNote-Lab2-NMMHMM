#include "QueryValues.hpp"
#include <stdexcept>

namespace sn {
namespace {
void check(int actual, int expected = SQLITE_OK)
{
    if (actual != expected)
        throw std::runtime_error("Database statement failed");
}
}

void bindText(sqlite3_stmt* query, int index, const QString& text)
{
    const auto bytes = text.toUtf8();
    check(sqlite3_bind_text64(query, index, bytes.constData(), bytes.size(), SQLITE_TRANSIENT, SQLITE_UTF8));
}

void bindBlob(sqlite3_stmt* query, int index, QByteArrayView blob)
{
    check(sqlite3_bind_blob64(query, index, blob.data(), blob.size(), SQLITE_TRANSIENT));
}

void bindTime(sqlite3_stmt* query, int index, qint64 time)
{
    check(sqlite3_bind_int64(query, index, time));
}

void finish(sqlite3_stmt* query)
{
    check(sqlite3_step(query), SQLITE_DONE);
}

QString readText(sqlite3_stmt* query, int index)
{
    return QString::fromUtf8(reinterpret_cast<const char*>(sqlite3_column_text(query, index)),
                             sqlite3_column_bytes(query, index));
}
}
