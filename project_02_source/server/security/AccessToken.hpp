#pragma once
#include <QByteArray>
#include <QByteArrayView>
#include <QString>

namespace sn {
struct AccessClaims {
    QString userId;
    QString sessionId;
    qint64 expiresAt;
};

QByteArray issueAccessToken(const AccessClaims& claims, QByteArrayView signingKey);
AccessClaims verifyAccessToken(QByteArrayView token, QByteArrayView signingKey, qint64 now);
}
