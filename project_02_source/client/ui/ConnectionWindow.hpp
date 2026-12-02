#pragma once

#include <QWidget>
#include <QByteArray>
#include "launcher/ServerProcess.hpp"
#include "discovery/Discovery.hpp"

class QAction;
class QCheckBox;
class QLineEdit;
class QLabel;
class QPushButton;

namespace sn {
class ApiClient;

class ConnectionWindow : public QWidget {
public:
    ConnectionWindow();
    ~ConnectionWindow() override;
    void startServer(bool allowLan);
    void setServer(const QString& endpoint, const QByteArray& fingerprint);

private:
    void checkReadiness(ApiClient* readiness, QString online, int attempts);
    QString vaultPath(const QByteArray& pin, const QString& username) const;
    QByteArray verifiedPin() const;
    void manageVault(bool restore);
    void authenticate(bool registering, bool restoring = false, QString registrationPassword = {});
    void registerAccount();
    QString credentialsPath() const;
    void forgetCredentials();
    void openNotes(const QString& vault);
    void enableAuthentication(bool enabled);

    QLineEdit* endpoint_;
    QLineEdit* fingerprint_;
    QLineEdit* username_;
    QLineEdit* password_;
    QCheckBox* rememberCredentials_;
    QLabel* status_;
    QPushButton* register_;
    QPushButton* login_;
    QPushButton* shared_;
    QAction* resume_;
    ServerProcess server_;
    Discovery discovery_;
    ApiClient* client_ = nullptr;
};
}
