#pragma once
#include <QByteArray>
#include <QString>
#include <QList>

namespace sn {
struct Credentials {
    QString username;
    QByteArray password;
};

struct Tokens {
    QByteArray access;
    QByteArray refresh;
};

struct PublicIdentity {
    QString id;
    QByteArray agreement;
    QByteArray signing;
};

struct SessionInfo {
    QString id;
    qint64 expiresAt;
    bool current;
};

class Accounts {
public:
    Accounts(QString database, QByteArray pepper, QByteArray signingKey);
    QString registerUser(const Credentials& credentials, QByteArrayView agreement, QByteArrayView signing);
    Tokens login(const Credentials& credentials);
    Tokens refresh(QByteArrayView refreshToken);
    QString authenticate(QByteArrayView accessToken);
    PublicIdentity identity(const QString& username);
    qint64 activeSessionCount();
    QList<SessionInfo> sessions(QByteArrayView access);
    void revokeSession(QByteArrayView access, const QString& session);
    void changePassword(QByteArrayView access, QByteArrayView previous, QByteArrayView replacement);
    void logout(QByteArrayView accessToken);

private:
    QString database_;
    QByteArray pepper_;
    QByteArray signingKey_;
};
}
