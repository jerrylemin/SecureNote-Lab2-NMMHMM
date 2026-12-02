#include "telemetry/Trace.hpp"
#include "Shares.hpp"
#include "crypto/AesGcm.hpp"

#include "server/database/Database.hpp"
#include "server/database/QueryValues.hpp"
#include "server/security/Password.hpp"
#include <QCryptographicHash>
#include <QDateTime>
#include <QUuid>
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace sn {
namespace {
QByteArray hashCapability(QByteArrayView value)
{
    if (value.size() != 32)
        throw std::invalid_argument("Invalid share capability");
    return QCryptographicHash::hash(value, QCryptographicHash::Sha256);
}

bool canonicalId(const QString& text)
{
    const auto id = QUuid::fromString(text);
    return !id.isNull() && id.toString(QUuid::WithoutBraces) == text;
}

QByteArray readBlob(sqlite3_stmt* query, int column)
{
    return QByteArray(static_cast<const char*>(sqlite3_column_blob(query, column)),
                      sqlite3_column_bytes(query, column));
}

void requireShareRow(sqlite3_stmt* query)
{
    const int result = sqlite3_step(query);
    if (result == SQLITE_DONE)
        throw std::invalid_argument("Share is unavailable");
    if (result != SQLITE_ROW)
        throw std::runtime_error("Could not query share");
}
}

Shares::Shares(QString database, QByteArray pepper)
    : database_(std::move(database)), pepper_(std::move(pepper))
{
    if (pepper_.size() != 32)
        throw std::invalid_argument("Invalid server pepper");
}

void Shares::create(const QString& owner, const ShareDraft& draft)
{
    trace::Scope observed(trace::Step::CreateLink);
    if (!canonicalId(draft.id) || !canonicalId(draft.noteId)
        || (!draft.recipient.isEmpty() && !canonicalId(draft.recipient))
        || draft.envelope.size() < 48 || draft.envelope.size() > 1024
        || draft.expiresAt <= QDateTime::currentSecsSinceEpoch() || draft.accessLimit < 1
        || draft.password.size() > 1024)
        throw std::invalid_argument("Invalid share configuration");

    const auto passwordHash = draft.password.empty() ? QByteArray{} : hashPassword(draft.password, pepper_);
    Database database(database_);
    auto query = database.prepare(
        "INSERT INTO shares(id, note_id, recipient_id, capability_hash, envelope, password_hash, expires_at, remaining) "
        "SELECT ?1, id, NULLIF(?2,''), ?3, ?4, NULLIF(?5,''), ?6, ?7 FROM notes WHERE id=?8 AND owner_id=?9 "
        "AND complete=1 AND deleted_at IS NULL RETURNING id");
    bindText(query.get(), 1, draft.id);
    bindText(query.get(), 2, draft.recipient);
    bindBlob(query.get(), 3, hashCapability(draft.capability));
    bindBlob(query.get(), 4, draft.envelope);
    bindText(query.get(), 5, QString::fromLatin1(passwordHash));
    bindTime(query.get(), 6, draft.expiresAt);
    bindTime(query.get(), 7, draft.accessLimit);
    bindText(query.get(), 8, draft.noteId);
    bindText(query.get(), 9, owner);
    requireShareRow(query.get());
    finish(query.get());
}

ShareGrant Shares::redeem(const QString& id, QByteArrayView capability, const QString& user,
                          QByteArrayView password, qint64 now)
{
    trace::Scope observed(trace::Step::RedeemLink);
    const auto hash = hashCapability(capability);
    Database database(database_);
    auto query = database.prepare(
        "SELECT s.password_hash, s.note_id, s.envelope, n.encrypted_metadata, n.file_size, s.expires_at, n.owner_id "
        "FROM shares s JOIN notes n ON n.id=s.note_id WHERE s.id=?1 AND s.capability_hash=?2 "
        "AND (s.recipient_id IS NULL OR s.recipient_id=?3) AND s.expires_at>?4 AND s.remaining>0 "
        "AND s.revoked=0 AND n.deleted_at IS NULL AND n.complete=1");
    bindText(query.get(), 1, id);
    bindBlob(query.get(), 2, hash);
    bindText(query.get(), 3, user);
    bindTime(query.get(), 4, now);
    requireShareRow(query.get());

    const auto passwordHash = readText(query.get(), 0).toLatin1();
    ShareGrant grant{readText(query.get(), 1), readBlob(query.get(), 2), readBlob(query.get(), 3),
                     sqlite3_column_int64(query.get(), 4), sqlite3_column_int64(query.get(), 5), randomBytes(32), readText(query.get(), 6)};
    query.reset();
    if (!passwordHash.isEmpty() && (password.empty() || !verifyPassword(password, pepper_, passwordHash)))
        throw std::invalid_argument("Share is unavailable");

    // Giảm lượt và lưu ticket trong cùng transaction. Đồng hồ máy chủ quyết định quyền tải.
    const auto time = (std::max)(now, QDateTime::currentSecsSinceEpoch());
    database.execute("BEGIN IMMEDIATE;");
    auto consume = database.prepare(
        "UPDATE shares SET remaining=remaining-1 WHERE id=?1 AND capability_hash=?2 "
        "AND (recipient_id IS NULL OR recipient_id=?3) AND expires_at>?4 AND remaining>0 AND revoked=0 "
        "AND EXISTS(SELECT 1 FROM notes WHERE notes.id=shares.note_id AND deleted_at IS NULL AND complete=1) "
        "RETURNING id");
    bindText(consume.get(), 1, id);
    bindBlob(consume.get(), 2, hash);
    bindText(consume.get(), 3, user);
    bindTime(consume.get(), 4, time);
    requireShareRow(consume.get());
    finish(consume.get());
    auto cleanup = database.prepare("DELETE FROM downloads WHERE expires_at<=?1");
    bindTime(cleanup.get(), 1, time);
    finish(cleanup.get());
    auto ticket = database.prepare("INSERT INTO downloads VALUES(?1, ?2, ?3, ?4)");
    bindBlob(ticket.get(), 1, hashCapability(grant.ticket));
    bindText(ticket.get(), 2, id);
    bindText(ticket.get(), 3, user);
    bindTime(ticket.get(), 4, (std::min)(grant.expiresAt, time + 3600));
    finish(ticket.get());
    database.execute("COMMIT;");
    return grant;
}

QString Shares::authorizeDownload(QByteArrayView ticket, const QString& user)
{
    trace::Scope observed(trace::Step::CheckDownload);
    Database database(database_);
    auto query = database.prepare(
        "SELECT n.id FROM downloads d JOIN shares s ON d.share_id=s.id JOIN notes n ON n.id=s.note_id "
        "WHERE d.ticket_hash=?1 AND d.user_id=?2 AND d.expires_at>?3 AND s.expires_at>?3 "
        "AND s.revoked=0 AND n.deleted_at IS NULL AND n.complete=1");
    bindBlob(query.get(), 1, hashCapability(ticket));
    bindText(query.get(), 2, user);
    bindTime(query.get(), 3, QDateTime::currentSecsSinceEpoch());
    requireShareRow(query.get());
    return readText(query.get(), 0);
}

QList<ShareStatus> Shares::list(const QString& user, bool incoming)
{
    Database database(database_);
    const auto sql = incoming
        ? "SELECT s.id,n.id,u.username,s.expires_at,s.remaining,s.revoked FROM shares s "
          "JOIN notes n ON n.id=s.note_id JOIN users u ON u.id=n.owner_id "
          "WHERE s.recipient_id=?1 AND n.deleted_at IS NULL ORDER BY s.rowid DESC LIMIT 500"
        : "SELECT s.id,n.id,u.username,s.expires_at,s.remaining,s.revoked FROM shares s "
          "JOIN notes n ON n.id=s.note_id LEFT JOIN users u ON u.id=s.recipient_id "
          "WHERE n.owner_id=?1 ORDER BY s.rowid DESC LIMIT 500";
    auto query = database.prepare(sql);
    bindText(query.get(), 1, user);
    QList<ShareStatus> rows;
    int result;
    while ((result = sqlite3_step(query.get())) == SQLITE_ROW) {
        rows.append(ShareStatus{readText(query.get(), 0), readText(query.get(), 1), readText(query.get(), 2),
                                sqlite3_column_int64(query.get(), 3), sqlite3_column_int64(query.get(), 4),
                                sqlite3_column_int(query.get(), 5) != 0});
    }
    if (result != SQLITE_DONE)
        throw std::runtime_error("Could not list shares");
    return rows;
}

void Shares::remove(const QString& owner, const QString& id)
{
    Database database(database_);
    auto query = database.prepare("DELETE FROM shares WHERE id=?1 AND note_id IN "
                                  "(SELECT id FROM notes WHERE owner_id=?2) RETURNING id");
    bindText(query.get(), 1, id);
    bindText(query.get(), 2, owner);
    requireShareRow(query.get());
    finish(query.get());
}

void Shares::revoke(const QString& owner, const QString& id)
{
    trace::Scope observed(trace::Step::RevokeLink);
    Database database(database_);
    auto query = database.prepare("UPDATE shares SET revoked=1 WHERE id=?1 AND note_id IN "
                                  "(SELECT id FROM notes WHERE owner_id=?2) RETURNING id");
    bindText(query.get(), 1, id);
    bindText(query.get(), 2, owner);
    requireShareRow(query.get());
    finish(query.get());
}
}
