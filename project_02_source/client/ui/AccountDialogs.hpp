#pragma once

#include <QWidget>

namespace sn {
class ApiClient;
void changeAccountPassword(QWidget& window, ApiClient& api);
void manageSessions(QWidget& window, ApiClient& api);
}
