#include "ConnectionWindow.hpp"
#include "client/network/ApiClient.hpp"

#include "launcher/LanFirewall.hpp"
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QTimer>
#include <QUrl>
#include <stdexcept>

namespace sn {
void ConnectionWindow::startServer(bool allowLan)
{
    if (starting_ || server_.process().state() != QProcess::NotRunning)
        return;
    if (allowLan && lanEndpoints(firstLanPort).isEmpty()) {
        status_->setText(tr("Chưa có địa chỉ IPv4 LAN. Kết nối Wi-Fi hoặc cắm cáp Ethernet rồi thử lại."));
        return;
    }
    if (allowLan && lanEndpoints(firstLanPort, true).isEmpty()) {
        status_->setText(tr("Windows đang dùng mạng Public hoặc mạng do tổ chức quản lý. Với Wi-Fi hoặc Ethernet tin cậy, hãy chọn hồ sơ Private trong Cài đặt mạng rồi nhấn Host LAN."));
        return;
    }
    try {
        const auto port = ServerProcess::availablePort(allowLan);
        starting_ = true;
        const auto launch = [this, allowLan, port](const QString& firewallError) {
            if (!firewallError.isEmpty()) {
                starting_ = false;
                status_->setText(firewallError);
                return;
            }
            try {
                const auto pin = server_.start(allowLan, port);
                const auto url = QStringLiteral("https://127.0.0.1:%1").arg(port);
                setServer(url, pin);
                status_->setText(tr("Đang kiểm tra máy chủ HTTPS…"));
                auto* readiness = new ApiClient(QUrl(url), pin, this);
                checkReadiness(readiness, allowLan ? port : 0, 25);
            } catch (const std::exception& error) {
                starting_ = false;
                status_->setText(QString::fromUtf8(error.what()));
            }
        };
        if (allowLan) {
            status_->setText(tr("Đang kiểm tra Firewall. Nếu Windows hỏi quyền, hãy chấp thuận để các máy cùng mạng Private có thể kết nối."));
            checkLanFirewall(port, this, launch);
        } else {
            launch({});
        }
    } catch (const std::exception& error) {
        starting_ = false;
        status_->setText(QString::fromUtf8(error.what()));
    }
}

void ConnectionWindow::checkReadiness(ApiClient* readiness, quint16 lanPort, int attempts)
{
    if (attempts == 0 || server_.process().state() == QProcess::NotRunning) {
        starting_ = false;
        readiness->deleteLater();
        server_.stop();
        status_->setText(tr("Máy chủ HTTPS chưa sẵn sàng. Hãy nhấn Host LAN hoặc Local Mode để thử lại."));
        return;
    }
    auto* request = readiness->send("GET", QStringLiteral("/api/v1/server/health"), {}, {},
                    [this, readiness, lanPort, attempts](int status, const QByteArray& bytes, const QString&) {
        if (status == 200) {
            starting_ = false;
            readiness->deleteLater();
            const auto health = QJsonDocument::fromJson(bytes).object();
            hostSessions_ = health.value("activeSessions").toInteger(-1);
            if (lanPort) {
                hostPort_ = lanPort;
                updateHostLan();
                hostMonitor_.start();
            } else {
                status_->setText(tr("Máy chủ cục bộ đã sẵn sàng.") + hostSessionSummary());
            }
        } else {
            QTimer::singleShot(200, readiness, [this, readiness, lanPort, attempts] {
                checkReadiness(readiness, lanPort, attempts - 1);
            });
        }
    });
    QTimer::singleShot(800, request, [request] { if (!request->isFinished()) request->abort(); });
}

void ConnectionWindow::updateHostLan()
{
    const auto addresses = lanEndpoints(hostPort_, true);
    if (addresses.isEmpty()) {
        if (reportedLanOffline_)
            return;
        reportedLanOffline_ = true;
        discovery_.stop();
        advertising_ = false;
        hostAddresses_.clear();
        status_->setText(tr("Máy chủ chưa có Wi-Fi hoặc Ethernet với hồ sơ Private. SecureNote tự khôi phục khi mạng Private hoạt động trở lại."));
        return;
    }
    reportedLanOffline_ = false;
    const bool wasAdvertising = advertising_;
    if (!advertising_)
        advertising_ = discovery_.advertise(hostPort_);
    if (addresses == hostAddresses_ && advertising_ == wasAdvertising)
        return;
    hostAddresses_ = addresses;
    status_->setText((advertising_
        ? tr("Host LAN đã sẵn sàng. Trên máy kia, nhấn Join LAN và đối chiếu fingerprint trên hai máy. Địa chỉ: %1").arg(addresses.join(", "))
        : tr("Các cổng khám phá LAN đều đang bận. Máy kia có thể nhập địa chỉ HTTPS hiển thị ở đây: %1").arg(addresses.join(", "))) + hostSessionSummary());
}
QString ConnectionWindow::hostSessionSummary() const
{
    return hostSessions_ < 0 ? QString{} : tr("\nPhiên còn hiệu lực: %1").arg(hostSessions_);
}

void ConnectionWindow::setServer(const QString& endpoint, const QByteArray& fingerprint)
{
    endpoint_->setText(endpoint);
    fingerprint_->setText(QString::fromLatin1(fingerprint.toHex()));
}
}
