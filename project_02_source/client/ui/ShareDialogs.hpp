#pragma once

#include <QJsonObject>
#include <QWidget>
#include <functional>

namespace sn {
class ApiClient;
void shareNote(QWidget& window, ApiClient& api, const QString& vault, const QJsonObject& note);
void openShare(QWidget& window, ApiClient& api, const QString& vault);
void revokeShare(QWidget& window, ApiClient& api);
void showIdentityFingerprint(QWidget& window, const QString& vault);
}
