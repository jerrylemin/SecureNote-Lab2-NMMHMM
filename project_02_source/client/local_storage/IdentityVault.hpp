#pragma once
#include <QByteArray>
#include <QByteArrayView>
#include <QString>

namespace sn {
void storeLocalSecret(const QString& path, QByteArrayView secret);
QByteArray loadLocalSecret(const QString& path);
void storeIdentity(const QString& path, QByteArrayView identity);
QByteArray loadIdentity(const QString& path);
}
