#pragma once
#include <QByteArray>
#include <QString>

namespace sn {
QByteArray ensureTlsIdentity(const QString& certificate, const QString& privateKey);
}
