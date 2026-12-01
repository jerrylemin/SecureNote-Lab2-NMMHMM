#pragma once

#include <QByteArrayView>
#include <QImage>
#include <QString>

namespace sn {
QImage decodeWindowsImage(const QString& filename);
QImage decodeWindowsImage(QByteArrayView bytes);
}
