#include "ConnectionWindow.hpp"
#include "client/network/ApiClient.hpp"

#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkInterface>
#include <QTimer>
#include <QUrl>
#include <stdexcept>

namespace sn {
void ConnectionWindow::startServer(bool allowLan)
{
    try {
        bool confirmed = true;
        const auto port = allowLan ? QInputDialog::getInt(this, tr("Máy chủ LAN"), tr("Cổng HTTPS"),
                                                          8443, 1024, 65535, 1, &confirmed) : 8443;
        if (!confirmed)
            return;
        const auto pin = server_.start(allowLan, static_cast<quint16>(port));
        const auto url = QStringLiteral("https://127.0.0.1:%1").arg(port);
        setServer(url, pin);
        QStringList addresses;
        if (allowLan) {
            for (const auto& address : QNetworkInterface::allAddresses()) {
                if (address.protocol() == QAbstractSocket::IPv4Protocol && !address.isLoopback())
                    addresses.append(QStringLiteral("https://%1:%2").arg(address.toString()).arg(port));
            }
        }
        if (!addresses.isEmpty())
            setServer(addresses.first(), pin);
        QString online = allowLan ? tr("Máy chủ LAN đang lắng nghe. Địa chỉ: %1").arg(addresses.join(", "))
                                  : tr("Máy chủ cục bộ đã sẵn sàng.");
        if (allowLan && !discovery_.advertise(static_cast<quint16>(port)))
            online = tr("Máy chủ đang lắng nghe. UDP không khả dụng. Địa chỉ nhập thủ công: %1").arg(addresses.join(", "));
        status_->setText(tr("Đang kiểm tra máy chủ HTTPS…"));
        auto* readiness = new ApiClient(QUrl(url), pin, this);
        checkReadiness(readiness, online, 25);
    } catch (const std::exception& error) {
        status_->setText(QObject::tr(error.what()));
    }
}

void ConnectionWindow::checkReadiness(ApiClient* readiness, QString online, int attempts)
{
    if (attempts == 0 || server_.process().state() == QProcess::NotRunning) {
        readiness->deleteLater();
        status_->setText(tr("Không nhận được phản hồi HTTPS hợp lệ. Kiểm tra cổng và chứng chỉ."));
        return;
    }
    readiness->send("GET", QStringLiteral("/api/v1/server/health"), {}, {},
                    [this, readiness, online, attempts](int status, const QByteArray& body, const QString&) {
        if (status == 200) {
            readiness->deleteLater();
            const auto server = QJsonDocument::fromJson(body).object();
            auto message = server.value("name").toString() + " · " + online;
            if (server.value("activeSessions").isDouble())
                message += tr("\nPhiên còn hiệu lực: %1").arg(server.value("activeSessions").toInteger());
            status_->setText(message);
        } else {
            QTimer::singleShot(200, readiness, [this, readiness, online, attempts] {
                checkReadiness(readiness, online, attempts - 1);
            });
        }
    });
}

void ConnectionWindow::setServer(const QString& endpoint, const QByteArray& fingerprint)
{
    endpoint_->setText(endpoint);
    fingerprint_->setText(QString::fromLatin1(fingerprint.toHex()));
}
}
