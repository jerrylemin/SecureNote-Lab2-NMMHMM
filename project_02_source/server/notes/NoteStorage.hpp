#pragma once
#include <QByteArray>
#include <QByteArrayView>
#include <QString>
#include <QList>

namespace sn {
struct NoteDraft {
    QString id;
    QByteArray ownerKey;
    QByteArray metadata;
    qint64 size;
};

struct NoteEntry {
    QString id;
    QByteArray ownerKey;
    QByteArray metadata;
    qint64 size;
};

class NoteStorage {
public:
    NoteStorage(QString database, QString directory, qint64 limitMiB = 1024);
    void create(const QString& owner, const NoteDraft& draft);
    qint64 writeChunk(const QString& owner, const QString& id, qint64 offset, QByteArrayView bytes);
    QByteArray readChunk(const QString& owner, const QString& id, qint64 offset);
    QByteArray readSharedChunk(const QString& authorizedId, qint64 offset);
    QList<NoteEntry> list(const QString& owner, bool trash = false);
    void rename(const QString& owner, const QString& id, QByteArrayView metadata);
    void purge(const QString& owner, const QString& id);
    void restore(const QString& owner, const QString& id);
    void markDeleted(const QString& owner, const QString& id);

private:
    void recoverPurges();
    void recoverFiles();
    QByteArray read(const QString& id, qint64 offset, qint64 expected);
    QString path(const QString& id, bool staging) const;
    QString database_;
    QString directory_;
    qint64 maxEncryptedSize_;
};
}
