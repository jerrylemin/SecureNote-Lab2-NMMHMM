#include "server/application/OperatorActivity.hpp"
#include "telemetry/Trace.hpp"
#include "Accounts.hpp"
#include "crypto/AesGcm.hpp"
#include "server/database/Database.hpp"
#include "server/database/QueryValues.hpp"
#include "server/security/AccessToken.hpp"
#include "server/security/Password.hpp"

#include <QCryptographicHash>
#include <QDateTime>
#include <QRegularExpression>
#include <QUuid>
#include <stdexcept>
#include <utility>

namespace sn {
namespace {
constexpr qint64 accessLifetime = 300;
constexpr qint64 refreshLifetime = 14 * 86400;

QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
qint64 now() { return QDateTime::currentSecsSinceEpoch(); }

QByteArray newRefresh()
{
    return randomBytes(32).toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}

QByteArray refreshHash(QByteArrayView token)
{
    if (token.size() != 43)
        throw std::invalid_argument("Invalid refresh token");
    return QCryptographicHash::hash(token, QCryptographicHash::Sha256);
}

void checkInput(const Credentials& credentials)
{
    static const QRegularExpression username(QStringLiteral("\\A[a-z0-9_.-]{3,48}\\z"));
    if (!username.match(credentials.username).hasMatch()
        || credentials.password.size() < 12 || credentials.password.size() > 1024)
        throw std::invalid_argument("Invalid username or password length");
}
}

Accounts::Accounts(QString database, QByteArray pepper, QByteArray signingKey)
    : database_(std::move(database)), pepper_(std::move(pepper)), signingKey_(std::move(signingKey))
{
    if (pepper_.size() != 32 || signingKey_.size() != 32)
        throw std::invalid_argument("Invalid server authentication keys");
}

QString Accounts::registerUser(const Credentials& credentials, QByteArrayView agreement, QByteArrayView signing)
{
    trace::Scope observed(trace::Step::Register);
    checkInput(credentials);
    if (agreement.size() != 32 || signing.size() != 32)
        throw std::invalid_argument("Invalid identity keys");
    const auto id = newId();
    const auto hash = hashPassword(credentials.password, pepper_);
    Database database(database_);
    auto query = database.prepare("INSERT INTO users VALUES (?1, ?2, ?3, ?4, ?5)");
    bindText(query.get(), 1, id);
    bindText(query.get(), 2, credentials.username);
    bindText(query.get(), 3, QString::fromLatin1(hash));
    bindBlob(query.get(), 4, agreement);
    bindBlob(query.get(), 5, signing);
    const int result = sqlite3_step(query.get());
    if (result == SQLITE_CONSTRAINT)
        throw std::invalid_argument("Username is unavailable");
    if (result != SQLITE_DONE)
        throw std::runtime_error("Could not register user");
    telemetry::Activity::identify(id);
    return id;
}

Tokens Accounts::login(const Credentials& credentials)
{
    trace::Scope observed(trace::Step::Login);
    checkInput(credentials);
    Database database(database_);
    auto user = database.prepare("SELECT id, password_hash FROM users WHERE username = ?1");
    bindText(user.get(), 1, credentials.username);
    const int result = sqlite3_step(user.get());
    if (result == SQLITE_DONE) {
        hashPassword(credentials.password, pepper_);
        throw std::invalid_argument("Invalid credentials");
    }
    if (result != SQLITE_ROW)
        throw std::runtime_error("Could not read user");
    const auto id = readText(user.get(), 0);
    const auto hash = readText(user.get(), 1).toLatin1();
    user.reset();
    if (!verifyPassword(credentials.password, pepper_, hash))
        throw std::invalid_argument("Invalid credentials");

    const auto session = newId();
    const auto refresh = newRefresh();
    const auto time = now();
    auto query = database.prepare("INSERT INTO sessions SELECT ?1, id, ?3, ?4 FROM users "
                                  "WHERE id=?2 AND password_hash=?5 RETURNING id");
    bindText(query.get(), 1, session);
    bindText(query.get(), 2, id);
    bindBlob(query.get(), 3, refreshHash(refresh));
    bindTime(query.get(), 4, time + refreshLifetime);
    bindText(query.get(), 5, QString::fromLatin1(hash));
    if (sqlite3_step(query.get()) != SQLITE_ROW)
        throw std::invalid_argument("Credentials changed during login");
    finish(query.get());
    const auto access = issueAccessToken({id, session, time + accessLifetime}, signingKey_);
    telemetry::Activity::identify(id);
    telemetry::Activity::presence(id, session, true);
    return {access, refresh};
}

Tokens Accounts::refresh(QByteArrayView old)
{
    const auto refresh = newRefresh();
    const auto time = now();
    Database database(database_);
    // Một câu UPDATE bảo đảm token cũ chỉ có thể đổi một lần, kể cả hai request đồng thời.
    auto query = database.prepare("UPDATE sessions SET refresh_hash = ?1 "
                                  "WHERE refresh_hash = ?2 AND expires_at > ?3 RETURNING user_id, id");
    bindBlob(query.get(), 1, refreshHash(refresh));
    bindBlob(query.get(), 2, refreshHash(old));
    bindTime(query.get(), 3, time);
    const int result = sqlite3_step(query.get());
    if (result == SQLITE_DONE)
        throw std::invalid_argument("Invalid or expired refresh token");
    if (result != SQLITE_ROW)
        throw std::runtime_error("Could not rotate refresh token");
    const auto id = readText(query.get(), 0);
    const auto session = readText(query.get(), 1);
    const auto access = issueAccessToken({id, session, time + accessLifetime}, signingKey_);
    finish(query.get());
    telemetry::Activity::identify(id);
    telemetry::Activity::presence(id, session, true);
    return {access, refresh};
}

QString Accounts::authenticate(QByteArrayView access)
{
    trace::Scope observed(trace::Step::Authenticate);
    const auto time = now();
    const auto claims = verifyAccessToken(access, signingKey_, time);
    Database database(database_);
    auto query = database.prepare("SELECT 1 FROM sessions WHERE id = ?1 AND user_id = ?2 AND expires_at > ?3");
    bindText(query.get(), 1, claims.sessionId);
    bindText(query.get(), 2, claims.userId);
    bindTime(query.get(), 3, time);
    if (sqlite3_step(query.get()) != SQLITE_ROW)
        throw std::invalid_argument("Invalid or revoked session");
    telemetry::Activity::identify(claims.userId);
    telemetry::Activity::presence(claims.userId, claims.sessionId, true);
    return claims.userId;
}

PublicIdentity Accounts::identity(const QString& username)
{
    Database database(database_);
    auto query = database.prepare("SELECT id, agreement_key, signing_key FROM users WHERE username=?1");
    bindText(query.get(), 1, username);
    const int result = sqlite3_step(query.get());
    if (result == SQLITE_DONE)
        throw std::invalid_argument("User is unavailable");
    if (result != SQLITE_ROW)
        throw std::runtime_error("Could not query identity");
    const auto blob = [&query](int column) {
        return QByteArray(static_cast<const char*>(sqlite3_column_blob(query.get(), column)),
                          sqlite3_column_bytes(query.get(), column));
    };
    return {readText(query.get(), 0), blob(1), blob(2)};
}

qint64 Accounts::activeSessionCount()
{
    Database database(database_);
    auto query = database.prepare("SELECT count(*) FROM sessions WHERE expires_at>?1");
    bindTime(query.get(), 1, now());
    if (sqlite3_step(query.get()) != SQLITE_ROW)
        throw std::runtime_error("Could not count active sessions");
    return sqlite3_column_int64(query.get(), 0);
}

QList<SessionInfo> Accounts::sessions(QByteArrayView access)
{
    const auto user = authenticate(access);
    const auto current = verifyAccessToken(access, signingKey_, now()).sessionId;
    Database database(database_);
    auto query = database.prepare("SELECT id, expires_at FROM sessions WHERE user_id=?1 AND expires_at>?2 "
                                  "ORDER BY expires_at DESC LIMIT 100");
    bindText(query.get(), 1, user);
    bindTime(query.get(), 2, now());
    QList<SessionInfo> rows;
    int result;
    while ((result = sqlite3_step(query.get())) == SQLITE_ROW) {
        const auto session = readText(query.get(), 0);
        rows.append(SessionInfo{session, sqlite3_column_int64(query.get(), 1), session == current});
    }
    if (result != SQLITE_DONE)
        throw std::runtime_error("Could not read sessions");
    return rows;
}

void Accounts::revokeSession(QByteArrayView access, const QString& session)
{
    const auto user = authenticate(access);
    Database database(database_);
    auto query = database.prepare("DELETE FROM sessions WHERE user_id=?1 AND id=?2 RETURNING id");
    bindText(query.get(), 1, user);
    bindText(query.get(), 2, session);
    if (sqlite3_step(query.get()) != SQLITE_ROW)
        throw std::invalid_argument("Session is unavailable");
    finish(query.get());
}

void Accounts::changePassword(QByteArrayView access, QByteArrayView previous, QByteArrayView replacement)
{
    if (replacement.size() < 12 || replacement.size() > 1024)
        throw std::invalid_argument("Invalid new password");
    const auto id = authenticate(access);
    Database database(database_);
    auto query = database.prepare("SELECT password_hash FROM users WHERE id=?1");
    bindText(query.get(), 1, id);
    if (sqlite3_step(query.get()) != SQLITE_ROW)
        throw std::invalid_argument("Cannot read account");
    const auto original = readText(query.get(), 0);
    query.reset();
    if (!verifyPassword(previous, pepper_, original.toLatin1()))
        throw std::invalid_argument("Invalid credentials");
    const auto hash = hashPassword(replacement, pepper_);

    database.execute("BEGIN IMMEDIATE;");
    auto update = database.prepare("UPDATE users SET password_hash=?1 WHERE id=?2 AND password_hash=?3 RETURNING id");
    bindText(update.get(), 1, QString::fromLatin1(hash));
    bindText(update.get(), 2, id);
    bindText(update.get(), 3, original);
    if (sqlite3_step(update.get()) != SQLITE_ROW)
        throw std::invalid_argument("Password changed concurrently");
    finish(update.get());
    auto revoke = database.prepare("DELETE FROM sessions WHERE user_id=?1");
    bindText(revoke.get(), 1, id);
    finish(revoke.get());
    database.execute("COMMIT;");
}

void Accounts::logout(QByteArrayView access)
{
    const auto claims = verifyAccessToken(access, signingKey_, now());
    Database database(database_);
    auto query = database.prepare("DELETE FROM sessions WHERE id = ?1 AND user_id = ?2");
    bindText(query.get(), 1, claims.sessionId);
    bindText(query.get(), 2, claims.userId);
    finish(query.get());
    telemetry::Activity::identify(claims.userId);
    telemetry::Activity::presence(claims.userId, claims.sessionId, false);
}
}
