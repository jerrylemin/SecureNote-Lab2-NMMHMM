#include "telemetry/Trace.hpp"
#include "NoteStorage.hpp"
#include "server/database/Database.hpp"
#include "server/database/QueryValues.hpp"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QUuid>
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace sn {
namespace {
constexpr qint64 transferChunkSize = 1024 * 1024;

void validateId(const QString& text)
{
    const auto id = QUuid::fromString(text);
    if (id.isNull() || id.toString(QUuid::WithoutBraces) != text)
        throw std::invalid_argument("Invalid note identifier");
}

qint64 expectedSize(Database& database, const QString& owner, const QString& id, bool requireComplete)
{
    auto query = database.prepare("SELECT file_size FROM notes WHERE owner_id=?1 AND id=?2 "
                                  "AND complete>=?3 AND deleted_at IS NULL");
    bindText(query.get(), 1, owner);
    bindText(query.get(), 2, id);
    bindTime(query.get(), 3, requireComplete);
    if (sqlite3_step(query.get()) != SQLITE_ROW)
        throw std::invalid_argument("Note is unavailable");
    return sqlite3_column_int64(query.get(), 0);
}
}

NoteStorage::NoteStorage(QString database, QString directory, qint64 limitMiB)
    : database_(std::move(database)), directory_(std::move(directory)), maxEncryptedSize_(0)
{
    if (limitMiB < 1 || limitMiB > 1024)
        throw std::invalid_argument("Upload limit must be between 1 and 1024 MiB");
    maxEncryptedSize_ = limitMiB * (transferChunkSize + 16) + 32;
    if (directory_.isEmpty() || !QDir().mkpath(directory_))
        throw std::runtime_error("Could not create encrypted storage");
    recoverPurges();
    recoverFiles();
}

void NoteStorage::create(const QString& owner, const NoteDraft& draft)
{
    validateId(draft.id);
    if (draft.ownerKey.size() != 80 || draft.metadata.size() < 28 || draft.metadata.size() > 16384
        || draft.size < 32 || draft.size > maxEncryptedSize_)
        throw std::invalid_argument("Invalid encrypted note");
    Database database(database_);
    auto query = database.prepare("INSERT INTO notes(id, owner_id, owner_key, encrypted_metadata, file_size) "
                                  "VALUES (?1, ?2, ?3, ?4, ?5)");
    bindText(query.get(), 1, draft.id);
    bindText(query.get(), 2, owner);
    bindBlob(query.get(), 3, draft.ownerKey);
    bindBlob(query.get(), 4, draft.metadata);
    bindTime(query.get(), 5, draft.size);
    const int result = sqlite3_step(query.get());
    if (result == SQLITE_CONSTRAINT)
        throw std::invalid_argument("Could not reserve this note identifier");
    if (result != SQLITE_DONE)
        throw std::runtime_error("Could not create note");
}

QString NoteStorage::path(const QString& id, bool staging) const
{
    validateId(id);
    return QDir(directory_).filePath(id + (staging ? QStringLiteral(".partial") : QStringLiteral(".snf")));
}

qint64 NoteStorage::writeChunk(const QString& owner, const QString& id, qint64 offset, QByteArrayView bytes, bool* complete)
{
    trace::Scope observed(trace::Step::Store);
    const auto staging = path(id, true);
    const auto finalName = path(id, false);
    QLockFile lock(staging + QStringLiteral(".lock"));
    if (!lock.tryLock())
        throw std::runtime_error("Another request is updating this file");
    Database database(database_);
    const auto expected = expectedSize(database, owner, id, false);
    if (offset < 0 || offset > expected || bytes.empty() || bytes.size() > transferChunkSize
        || bytes.size() > expected - offset)
        throw std::invalid_argument("Invalid chunk range");

    const bool published = QFileInfo::exists(finalName);
    QFile file(published ? finalName : staging);
    if (!file.open(published ? QIODevice::ReadOnly : QIODevice::ReadWrite) || offset > file.size())
        throw std::invalid_argument("Chunk offset is unavailable");
    if (offset < file.size()) {
        if (bytes.size() > file.size() - offset || !file.seek(offset) || QByteArrayView(file.read(bytes.size())) != bytes)
            throw std::invalid_argument("Chunk conflicts with stored ciphertext");
    } else if (!published) {
        if (!file.seek(offset) || file.write(bytes.data(), bytes.size()) != bytes.size() || !file.flush()) {
            file.resize(offset);
            throw std::runtime_error("Could not store ciphertext");
        }
    }
    const auto received = file.size();
    file.close();
    if (received == expected) {
        // Nếu server dừng sau rename, request lặp có thể xác nhận đúng byte và hoàn tất SQLite.
        if (!published && !QFile::rename(staging, finalName))
            throw std::runtime_error("Could not publish encrypted file");
        auto publish = database.prepare("UPDATE notes SET complete=1 WHERE id=?1");
        bindText(publish.get(), 1, id);
        finish(publish.get());
    }
    if (complete)
        *complete = received == expected;
    return received;
}

QByteArray NoteStorage::readChunk(const QString& owner, const QString& id, qint64 offset, bool* complete)
{
    Database database(database_);
    return read(id, offset, expectedSize(database, owner, id, true), complete);
}

QByteArray NoteStorage::readSharedChunk(const QString& authorizedId, qint64 offset, bool* complete)
{
    Database database(database_);
    auto query = database.prepare("SELECT file_size FROM notes WHERE id=?1 AND complete=1 AND deleted_at IS NULL");
    bindText(query.get(), 1, authorizedId);
    if (sqlite3_step(query.get()) != SQLITE_ROW)
        throw std::invalid_argument("Note is unavailable");
    return read(authorizedId, offset, sqlite3_column_int64(query.get(), 0), complete);
}

QByteArray NoteStorage::read(const QString& id, qint64 offset, qint64 expected, bool* complete)
{
    trace::Scope observed(trace::Step::Load);
    if (offset < 0 || offset >= expected)
        throw std::invalid_argument("Invalid chunk offset");
    QFile file(path(id, false));
    const auto size = std::min(transferChunkSize, expected - offset);
    if (!file.open(QIODevice::ReadOnly) || file.size() != expected || !file.seek(offset))
        throw std::runtime_error("Encrypted file is unavailable");
    auto chunk = file.read(size);
    if (chunk.size() != size)
        throw std::runtime_error("Could not read encrypted file");
    if (complete)
        *complete = offset + size == expected;
    return chunk;
}

QList<NoteEntry> NoteStorage::list(const QString& owner, bool trash)
{
    Database database(database_);
    auto query = database.prepare("SELECT id, owner_key, encrypted_metadata, file_size FROM notes "
                                  "WHERE owner_id=?1 AND complete=1 AND (deleted_at IS NOT NULL)=?2 ORDER BY rowid DESC "
                                  "LIMIT 1000");
    bindText(query.get(), 1, owner);
    bindTime(query.get(), 2, trash);
    QList<NoteEntry> entries;
    int result;
    while ((result = sqlite3_step(query.get())) == SQLITE_ROW) {
        const auto blob = [&query](int column) {
            return QByteArray(static_cast<const char*>(sqlite3_column_blob(query.get(), column)),
                              sqlite3_column_bytes(query.get(), column));
        };
        entries.append(NoteEntry{readText(query.get(), 0), blob(1), blob(2), sqlite3_column_int64(query.get(), 3)});
    }
    if (result != SQLITE_DONE)
        throw std::runtime_error("Could not list notes");
    return entries;
}

void NoteStorage::rename(const QString& owner, const QString& id, QByteArrayView metadata)
{
    validateId(id);
    if (metadata.size() < 28 || metadata.size() > 16384)
        throw std::invalid_argument("Invalid encrypted metadata");
    Database database(database_);
    auto query = database.prepare("UPDATE notes SET encrypted_metadata=?1 WHERE id=?2 AND owner_id=?3 "
                                  "AND complete=1 AND deleted_at IS NULL RETURNING id");
    bindBlob(query.get(), 1, metadata);
    bindText(query.get(), 2, id);
    bindText(query.get(), 3, owner);
    if (sqlite3_step(query.get()) != SQLITE_ROW)
        throw std::invalid_argument("Note is unavailable");
    finish(query.get());
}

void NoteStorage::restore(const QString& owner, const QString& id)
{
    const auto file = path(id, true);
    QLockFile lock(file + QStringLiteral(".lock"));
    if (!lock.tryLock())
        throw std::runtime_error("Another request is updating this file");
    Database database(database_);
    auto query = database.prepare("UPDATE notes SET deleted_at=NULL WHERE owner_id=?1 AND id=?2 "
                                  "AND complete=1 AND deleted_at IS NOT NULL RETURNING id");
    bindText(query.get(), 1, owner);
    bindText(query.get(), 2, id);
    if (sqlite3_step(query.get()) != SQLITE_ROW)
        throw std::invalid_argument("Note is unavailable");
    finish(query.get());
}

void NoteStorage::purge(const QString& owner, const QString& id)
{
    const auto filename = path(id, false);
    const auto tombstone = filename + QStringLiteral(".purge");
    QLockFile lock(path(id, true) + QStringLiteral(".lock"));
    if (!lock.tryLock())
        throw std::runtime_error("Another request is updating this file");

    Database database(database_);
    database.execute("BEGIN IMMEDIATE;");
    auto note = database.prepare("DELETE FROM notes WHERE id=?1 AND owner_id=?2 AND complete=1 "
                                 "AND deleted_at IS NOT NULL RETURNING id");
    bindText(note.get(), 1, id);
    bindText(note.get(), 2, owner);
    if (sqlite3_step(note.get()) != SQLITE_ROW)
        throw std::invalid_argument("Note is unavailable");
    finish(note.get());
    if (QFileInfo::exists(filename) && !QFile::rename(filename, tombstone))
        throw std::runtime_error("Could not prepare encrypted file for deletion");

    try {
        database.execute("COMMIT;");
    } catch (...) {
        QFile::rename(tombstone, filename);
        throw;
    }
    // Khi gặp lỗi xóa sau commit, lần khởi động tiếp theo xử lý tên trung gian.
    QFile::remove(tombstone);
}

void NoteStorage::markDeleted(const QString& owner, const QString& id)
{
    const auto file = path(id, true);
    QLockFile lock(file + QStringLiteral(".lock"));
    if (!lock.tryLock())
        throw std::runtime_error("Another request is updating this file");
    Database database(database_);
    auto query = database.prepare("UPDATE notes SET deleted_at=?1 WHERE owner_id=?2 AND id=?3 "
                                  "AND complete=1 AND deleted_at IS NULL RETURNING id");
    bindTime(query.get(), 1, QDateTime::currentSecsSinceEpoch());
    bindText(query.get(), 2, owner);
    bindText(query.get(), 3, id);
    if (sqlite3_step(query.get()) != SQLITE_ROW)
        throw std::invalid_argument("Note is unavailable");
    finish(query.get());
}
}
