#pragma once
#include <QByteArrayView>
#include <QString>
#include <sqlite3.h>

namespace sn {
void bindText(sqlite3_stmt* query, int index, const QString& text);
void bindBlob(sqlite3_stmt* query, int index, QByteArrayView blob);
void bindTime(sqlite3_stmt* query, int index, qint64 time);
void finish(sqlite3_stmt* query);
QString readText(sqlite3_stmt* query, int index);
}
