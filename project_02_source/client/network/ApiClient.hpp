#pragma once
#include <QByteArray>
#include <QNetworkAccessManager>
#include <QUrl>
#include <QTimer>
#include <QStringList>
#include <functional>
#include <memory>
#include <utility>

namespace sn {
class Discovery;

class ApiClient : public QObject {
public:
    using Finished = std::function<void(int status, QByteArray body, QString error)>;
    ApiClient(QUrl endpoint, QByteArray fingerprint, QObject* parent = nullptr);
    ~ApiClient() override;
    QNetworkReply* send(const QByteArray& method, const QString& path, const QByteArray& body,
              const QByteArray& type, Finished finished, QObject* receiver = nullptr, quint64 flow = 0);
    const QUrl& endpoint() const { return endpoint_; }
    const QByteArray& fingerprint() const { return fingerprint_; }
    const QStringList& activity() const { return activity_; }
    void restoreSession(QByteArrayView refresh, Finished finished);
    void onRefresh(std::function<void(QByteArrayView)> handler) { changed_ = std::move(handler); }
    void enableLanRecovery();
    void setTokens(QByteArray access, QByteArray refresh);

private:
    void recoverLan();

    QUrl endpoint_;
    QByteArray fingerprint_;
    QByteArray accessToken_;
    QByteArray refreshToken_;
    QTimer refreshTimer_;
    QTimer heartbeatTimer_;
    std::function<void(QByteArrayView)> changed_;
    quint64 tokenRevision_ = 0;
    QStringList activity_;
    QNetworkAccessManager network_;
    std::unique_ptr<Discovery> lanDiscovery_;
    QTimer recoveryCooldown_;
    bool recovering_ = false;
};
}
