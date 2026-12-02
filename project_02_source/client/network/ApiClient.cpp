#include "telemetry/Trace.hpp"
#include <QElapsedTimer>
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

    refreshTimer_.setSingleShot(true);
    refreshTimer_.setInterval(4 * 60 * 1000);
    connect(&refreshTimer_, &QTimer::timeout, this, [this] {
        restoreSession(refreshToken_, [](int, const QByteArray&, const QString&) {});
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
        trace::Scope observed(trace::Step::PinCheck);
        if (!matchesPin(reply->sslConfiguration().peerCertificate(), fingerprint_)) {
            observed.failed();
            reply->abort();
        }
    });
}

QNetworkReply* ApiClient::send(const QByteArray& method, const QString& path, const QByteArray& body,
                     const QByteArray& type, Finished finished, QObject* receiver)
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
    const bool observed = trace::subscribed();
    QElapsedTimer elapsed;
    if (observed) {
        request.setRawHeader(trace::requestHeader, "1");
        elapsed.start();
        trace::record(recipient ? trace::Step::RecipientRequest : trace::Step::Request, trace::State::Running);
    }
    auto* reply = network_.sendCustomRequest(request, method, body);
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
            [this, reply, method, route, collect, buffered, observed, recipient, elapsed, guard = QPointer<QObject>(receiver ? receiver : this),
             finished = std::move(finished)] {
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
        const auto message = !withinLimit ? tr("Phản hồi vượt giới hạn kích thước.")
            : reply->error() == QNetworkReply::NoError ? QString{} : reply->errorString();
        auto data = withinLimit ? std::move(*buffered) : QByteArray{};
        reply->deleteLater();
        if (guard)
            finished(reply->error() != QNetworkReply::NoError && status == 200 ? 0 : status,
                     std::move(data), message);
    });
    return reply;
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
    if (refreshToken_.isEmpty())
        refreshTimer_.stop();
    else
        refreshTimer_.start();
}

ApiClient::~ApiClient()
{
    setTokens({}, {});
}
}
