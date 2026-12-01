#pragma once

#include <QString>
#include <memory>

class QWidget;
class QTemporaryDir;

namespace sn {
bool canPreview(const QString& filename);
void openPreview(QWidget& parent, const QString& source, const QString& displayName, std::shared_ptr<QTemporaryDir> storage);
}
