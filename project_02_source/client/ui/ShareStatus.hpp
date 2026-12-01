#pragma once

#include <QWidget>

namespace sn {
class ApiClient;
void showShares(QWidget& window, ApiClient& api, bool incoming, const QString& vault);
}
