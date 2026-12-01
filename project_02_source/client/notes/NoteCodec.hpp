#pragma once

#include <QByteArray>
#include <QString>

namespace sn {
struct NoteMetadata {
    QString name;
    QString folder;
};

QByteArray noteContext(const QString& id);
QByteArray sealMetadata(QByteArrayView key, const QString& id, const QString& name,
                        const QString& folder = {});
NoteMetadata readMetadata(QByteArrayView key, const QString& id, QByteArrayView metadata);
QString openMetadata(QByteArrayView key, const QString& id, QByteArrayView metadata);
}
