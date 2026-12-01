#pragma once
#include <QByteArrayView>
#include <QString>

namespace sn {
void backupVault(const QString& vault, const QString& destination, QByteArrayView password);
void restoreVault(const QString& source, const QString& vault, QByteArrayView password);
}
