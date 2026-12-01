#pragma once

#include <QImage>
#include <QString>

namespace sn {
QImage renderPdfPage(const QString& file, unsigned index);
}
