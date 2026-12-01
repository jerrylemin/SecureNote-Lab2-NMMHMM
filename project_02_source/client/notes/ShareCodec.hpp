#pragma once

#include <QByteArray>
#include <QString>
#include <QUrl>

namespace sn {
struct ShareLink {
    QString id;
    QByteArray capability;
    QByteArray secret;
};

QString makeShareLink(const QUrl& endpoint, const ShareLink& link);
ShareLink parseShareLink(const QUrl& endpoint, const QString& text);
QByteArray wrapPublicShare(const ShareLink& link, const QString& note, QByteArrayView key);
QByteArray unwrapPublicShare(const ShareLink& link, const QString& note, QByteArrayView envelope);
QByteArray wrapPrivateShare(const QString& share, const QString& note, QByteArrayView recipient,
                            QByteArrayView seed, QByteArrayView key);
QByteArray unwrapPrivateShare(const QString& share, const QString& note, QByteArrayView recipient,
                              QByteArrayView envelope, QByteArrayView verifiedSenderKey);
}
