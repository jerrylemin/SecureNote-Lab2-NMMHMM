#pragma once
#include <QByteArray>
#include <QByteArrayView>
#include <QString>
#include <QList>

namespace sn {
struct ShareDraft {
    QString id;
    QString noteId;
    QString recipient;
    QByteArrayView capability;
    QByteArrayView envelope;
    QByteArrayView password;
    qint64 expiresAt;
    qint64 accessLimit;
};

struct ShareGrant {
    QString noteId;
    QByteArray envelope;
    QByteArray metadata;
    qint64 size;
    qint64 expiresAt;
    QByteArray ticket;
    QString ownerId;
};

struct ShareStatus {
    QString id;
    QString noteId;
    QString peer;
    qint64 expiresAt;
    qint64 remaining;
    bool revoked;
};

class Shares {
public:
    Shares(QString database, QByteArray pepper);
    void create(const QString& owner, const ShareDraft& draft);
    ShareGrant redeem(const QString& id, QByteArrayView capability, const QString& user,
                      QByteArrayView password, qint64 now);
    QString authorizeDownload(QByteArrayView ticket, const QString& user);
    QList<ShareStatus> list(const QString& user, bool incoming);
    void remove(const QString& owner, const QString& id);
    void revoke(const QString& owner, const QString& id);

private:
    QString database_;
    QByteArray pepper_;
};
}
