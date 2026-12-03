#include "discovery/Discovery.hpp"
#include <QNetworkProxy>
#include "telemetry/Trace.hpp"
#include "telemetry/DashboardProtocol.hpp"
#include <QUuid>
#include <QElapsedTimer>
#include <QVariant>
#include "ApiClient.hpp"

#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <sodium.h>
#include <memory>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslError>
#include <stdexcept>
#include <utility>

namespace sn {
namespace {
bool matchesPin(const QSslCertificate& peer, const QByteArray& pin)
{
    const auto now = QDateTime::currentDateTimeUtc();
    return !peer.isNull() && !peer.isBlacklisted() && peer.effectiveDate() <= now
        && peer.expiryDate() > now && peer.digest(QCryptographicHash::Sha256) == pin;
}

bool pinReplacesTrust(const QSslError& error)
{
    switch (error.error()) {
    case QSslError::SelfSignedCertificate:
    case QSslError::CertificateUntrusted:
    case QSslError::UnableToGetLocalIssuerCertificate:
    case QSslError::UnableToVerifyFirstCertificate:
    case QSslError::HostNameMismatch:
        return true;
    default:
        return false;
    }
}
}

ApiClient::ApiClient(QUrl endpoint, QByteArray fingerprint, QObject* parent)
    : QObject(parent), endpoint_(std::move(endpoint)), fingerprint_(std::move(fingerprint))
{
    if (!endpoint_.isValid() || endpoint_.scheme() != QStringLiteral("https")
        || endpoint_.host().isEmpty() || !endpoint_.userInfo().isEmpty()
        || endpoint_.hasFragment() || endpoint_.hasQuery() || fingerprint_.size() != 32)
        throw std::invalid_argument("A verified HTTPS endpoint and SHA-256 fingerprint are required");

    recoveryCooldown_.setSingleShot(true);
    recoveryCooldown_.setInterval(5000);
    refreshTimer_.setSingleShot(true);
    refreshTimer_.setInterval(4 * 60 * 1000);
    connect(&refreshTimer_, &QTimer::timeout, this, [this] {
        restoreSession(refreshToken_, [](int, const QByteArray&, const QString&) {});
    });

    heartbeatTimer_.setInterval(15000);
    connect(&heartbeatTimer_, &QTimer::timeout, this, [this] {
        send("POST", QString::fromLatin1(telemetry::heartbeatPath), "{}", "application/json",
             [](int, const QByteArray&, const QString&) {});
    });

    connect(&network_, &QNetworkAccessManager::sslErrors, this, [this](QNetworkReply* reply,
                                                                        const QList<QSslError>& errors) {
        // Chỉ thay thế xác thực CA/tên máy bằng pin SHA-256 đã được xác nhận từ nguồn độc lập.
        if (!matchesPin(reply->sslConfiguration().peerCertificate(), fingerprint_))
            return;
        for (const auto& error : errors) {
            if (!pinReplacesTrust(error))
                return;
        }
        reply->ignoreSslErrors(errors);
    });
    connect(&network_, &QNetworkAccessManager::encrypted, this, [this](QNetworkReply* reply) {
        const trace::Flow flow(reply->property("dashboardFlow").toULongLong());
        trace::Scope observed(trace::Step::PinCheck);
        if (!matchesPin(reply->sslConfiguration().peerCertificate(), fingerprint_)) {
            observed.failed();
            reply->abort();
        }
    });
}

QNetworkReply* ApiClient::send(const QByteArray& method, const QString& path, const QByteArray& body,
                     const QByteArray& type, Finished finished, QObject* receiver, quint64 flow)
{
    auto target = endpoint_;
    const QUrl resource(path);
    if (resource.isRelative() && resource.path().startsWith(QStringLiteral("/api/v1/")) && !resource.hasFragment()) {
        target.setPath(resource.path());
        target.setQuery(resource.query(QUrl::FullyEncoded), QUrl::StrictMode);
    } else {
        throw std::invalid_argument("Invalid service path");
    }
    QNetworkRequest request(target);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(30000);
    auto ssl = QSslConfiguration::defaultConfiguration();
    ssl.setProtocol(QSsl::TlsV1_2OrLater);
    request.setSslConfiguration(ssl);
    if (!accessToken_.isEmpty())
        request.setRawHeader("authorization", "Bearer " + accessToken_);
    if (!type.isEmpty())
        request.setRawHeader("content-type", type);

    const bool recipient = resource.path() == QStringLiteral("/api/v1/shares/redeem")
        || resource.path() == QStringLiteral("/api/v1/shares/chunk");
    if (!flow)
        flow = trace::newFlow();
    const trace::Flow traceContext(flow);
    static const auto clientId = QUuid::createUuid().toByteArray(QUuid::Id128);
    const bool heartbeat = resource.path() == QString::fromLatin1(telemetry::heartbeatPath);
    if (!heartbeat) {
        const auto correlation = clientId + '-' + QByteArray::number(flow);
        request.setRawHeader(telemetry::correlationHeader, correlation);
        const auto stages = trace::takeClientSteps(flow);
        if (!stages.isEmpty() && !accessToken_.isEmpty())
            request.setRawHeader(telemetry::clientStepsHeader, stages);
        QString activity;
        const auto apiPath = resource.path();
        if (apiPath == QStringLiteral("/api/v1/notes") && method == "POST")
            activity = tr("Tải tệp lên");
        else if (apiPath == QStringLiteral("/api/v1/notes/chunk"))
            activity = method == "GET" ? tr("Tải tệp về") : tr("Tải tệp lên");
        else if (recipient)
            activity = tr("Tải ghi chú được chia sẻ");
        else if (apiPath == QStringLiteral("/api/v1/shares/create"))
            activity = tr("Chia sẻ ghi chú");
        else if (apiPath == QStringLiteral("/api/v1/notes/metadata"))
            activity = tr("Cập nhật ghi chú");
        else if (apiPath == QStringLiteral("/api/v1/notes/restore"))
            activity = tr("Khôi phục ghi chú");
        else if (method == "DELETE")
            activity = tr("Xóa ghi chú");
        trace::identifyFlow(flow, activity, QString::fromLatin1(correlation));
    }
    const bool observed = !heartbeat && trace::subscribed();
    QElapsedTimer elapsed;
    if (observed) {
        request.setRawHeader(trace::requestHeader, "1");
        elapsed.start();
        trace::record(recipient ? trace::Step::RecipientRequest : trace::Step::Request, trace::State::Running);
    }
    auto* reply = network_.sendCustomRequest(request, method, body);
    reply->setProperty("dashboardFlow", QVariant::fromValue(flow));
    const auto route = resource.path();
    constexpr qint64 block = 1024 * 1024;
    const qint64 limit = method == "GET" && route == QStringLiteral("/api/v1/notes") ? 24 * block : block;
    auto buffered = std::make_shared<QByteArray>();
    reply->setReadBufferSize(block);
    const auto collect = [reply, buffered, limit] {
        if (buffered->size() <= limit && reply->isOpen())
            buffered->append(reply->read(limit + 1 - buffered->size()));
        return buffered->size() <= limit;
    };
    connect(reply, &QNetworkReply::readyRead, this, [reply, collect] {
        if (!collect())
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, method, route, collect, buffered, observed, recipient, elapsed, flow, guard = QPointer<QObject>(receiver ? receiver : this),
             finished = std::move(finished)] {
        const trace::Flow context(flow);
        const bool withinLimit = collect();
        const auto status = withinLimit ? reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() : 0;
        if (observed) {
            if (status && matchesPin(reply->sslConfiguration().peerCertificate(), fingerprint_))
                trace::receive(reply->rawHeader(trace::responseHeader));
            trace::record(recipient ? trace::Step::RecipientResponse : trace::Step::Response, status >= 200 && status < 300
                && reply->error() == QNetworkReply::NoError ? trace::State::Success : trace::State::Failure,
                elapsed.elapsed());
        }
        if (activity_.size() == 50)
            activity_.removeFirst();
        activity_.append(QStringLiteral("%1  %2 %3  %4").arg(QDateTime::currentDateTime().toString("HH:mm:ss"),
                          QString::fromLatin1(method), route, status ? QString::number(status) : tr("Lỗi mạng")));
        if (!status && lanDiscovery_ && reply->error() != QNetworkReply::NoError)
            recoverLan();
        const auto message = reply->property("pinRejected").toBool()
            ? tr("Fingerprint TLS không khớp hoặc chứng chỉ không hợp lệ. Đối chiếu lại với máy chủ.")
            : !status && lanDiscovery_ && reply->error() != QNetworkReply::NoError
            ? tr("Mất kết nối LAN. SecureNote đang tìm lại máy chủ đã xác minh. Kiểm tra Wi-Fi hoặc Ethernet và thử lại thao tác.")
            : !withinLimit ? tr("Phản hồi vượt giới hạn kích thước.")
            : reply->error() == QNetworkReply::NoError ? QString{} : reply->errorString();
        auto data = withinLimit ? std::move(*buffered) : QByteArray{};
        reply->deleteLater();
        if (guard)
            finished(reply->error() != QNetworkReply::NoError && status == 200 ? 0 : status,
                     std::move(data), message);
    });
    return reply;
}

void ApiClient::enableLanRecovery()
{
    network_.setProxy(QNetworkProxy::NoProxy);
    lanDiscovery_ = std::make_unique<Discovery>();
}

void ApiClient::recoverLan()
{
    if (recovering_ || recoveryCooldown_.isActive())
        return;
    recovering_ = true;
    lanDiscovery_->find([this](const QStringList& endpoints) {
        QStringList candidates = endpoints;
        candidates.removeAll(endpoint_.toString());
        if (candidates.isEmpty()) {
            recovering_ = false;
            recoveryCooldown_.start();
            return;
        }
        auto remaining = std::make_shared<qsizetype>(candidates.size());
        auto found = std::make_shared<bool>(false);
        for (const auto& address : candidates) {
            auto* probe = new ApiClient(QUrl(address), fingerprint_, this);
            probe->network_.setProxy(QNetworkProxy::NoProxy);
            // Chỉ gửi health check không chứa token. Chỉ đổi địa chỉ sau khi TLS xác thực cùng fingerprint.
            auto* request = probe->send("GET", QStringLiteral("/api/v1/server/health"), {}, {},
                [this, probe, remaining, found](int status, const QByteArray& bytes, const QString&) {
                    if (!*found && status == 200
                        && QJsonDocument::fromJson(bytes).object().value("status") == QStringLiteral("ready")) {
                        *found = true;
                        endpoint_ = probe->endpoint();
                        network_.clearConnectionCache();
                    }
                    probe->deleteLater();
                    if (--*remaining == 0) {
                        recovering_ = false;
                        recoveryCooldown_.start();
                    }
                });
            QTimer::singleShot(1500, request, [request] { if (!request->isFinished()) request->abort(); });
        }
    });
}

void ApiClient::restoreSession(QByteArrayView refresh, Finished finished)
{
    const auto revision = tokenRevision_;
    const QJsonObject request{{"refresh", QString::fromLatin1(refresh)}};
    send("POST", QStringLiteral("/api/v1/auth/refresh"), QJsonDocument(request).toJson(QJsonDocument::Compact),
         "application/json", [this, revision, finished = std::move(finished)](int status, QByteArray bytes, QString error) {
        if (revision != tokenRevision_)
            return;
        if (status == 200) {
            const auto result = QJsonDocument::fromJson(bytes).object();
            const auto access = result.value("access").toString().toLatin1();
            const auto next = result.value("refresh").toString().toLatin1();
            if (access.isEmpty() || next.size() != 43) {
                finished(500, {}, tr("Máy chủ trả về phiên không hợp lệ."));
                return;
            }
            setTokens(access, next);
            if (changed_)
                changed_(refreshToken_);
        }
        finished(status, {}, std::move(error));
    });
}

void ApiClient::setTokens(QByteArray access, QByteArray refresh)
{
    ++tokenRevision_;
    sodium_memzero(accessToken_.data(), static_cast<size_t>(accessToken_.size()));
    sodium_memzero(refreshToken_.data(), static_cast<size_t>(refreshToken_.size()));
    accessToken_ = std::move(access);
    refreshToken_ = std::move(refresh);
    if (refreshToken_.isEmpty()) {
        refreshTimer_.stop();
        heartbeatTimer_.stop();
    } else {
        refreshTimer_.start(4 * 60 * 1000);
        heartbeatTimer_.start();
    }
}

ApiClient::~ApiClient()
{
    setTokens({}, {});
}
}
