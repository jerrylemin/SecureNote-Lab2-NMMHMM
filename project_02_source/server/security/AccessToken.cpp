#include "telemetry/Trace.hpp"
#include "AccessToken.hpp"

#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>
#include <sodium.h>
#include <stdexcept>

namespace sn {
namespace {
const QByteArray header = "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9"; // {"alg":"HS256","typ":"JWT"}
constexpr auto base64 = QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals;

bool canonicalId(const QString& value)
{
    const QUuid id = QUuid::fromString(value);
    return !id.isNull() && id.toString(QUuid::WithoutBraces) == value;
}

QByteArray signature(QByteArrayView message, QByteArrayView key)
{
    if (key.size() != crypto_auth_hmacsha256_KEYBYTES || sodium_init() < 0)
        throw std::runtime_error("JWT signing is unavailable");
    QByteArray mac(crypto_auth_hmacsha256_BYTES, Qt::Uninitialized);
    if (crypto_auth_hmacsha256(reinterpret_cast<unsigned char*>(mac.data()),
                            reinterpret_cast<const unsigned char*>(message.data()), message.size(),
                            reinterpret_cast<const unsigned char*>(key.data())) != 0)
        throw std::runtime_error("JWT signing failed");
    return mac.toBase64(base64);
}
}

QByteArray issueAccessToken(const AccessClaims& claims, QByteArrayView key)
{
    trace::Scope observed(trace::Step::IssueToken);
    if (!canonicalId(claims.userId) || !canonicalId(claims.sessionId) || claims.expiresAt < 1)
        throw std::invalid_argument("Invalid access claims");
    const QJsonObject payload{{"iss", "securenote"}, {"aud", "securenote-api"}, {"sub", claims.userId},
                              {"sid", claims.sessionId}, {"exp", claims.expiresAt}};
    const auto body = header + '.' + QJsonDocument(payload).toJson(QJsonDocument::Compact).toBase64(base64);
    return body + '.' + signature(body, key);
}

AccessClaims verifyAccessToken(QByteArrayView token, QByteArrayView key, qint64 now)
{
    trace::Scope observed(trace::Step::VerifyToken);
    if (token.size() > 2048)
        throw std::invalid_argument("Invalid access token");
    const auto parts = token.toByteArray().split('.');
    if (parts.size() != 3 || parts[0] != header)
        throw std::invalid_argument("Invalid access token");

    // Xác thực nguyên văn header và payload trước khi diễn giải bất kỳ claim nào.
    const auto expected = signature(parts[0] + '.' + parts[1], key);
    if (parts[2].size() != expected.size()
        || sodium_memcmp(parts[2].constData(), expected.constData(), expected.size()) != 0)
        throw std::invalid_argument("Invalid access token");

    auto payload = QByteArray::fromBase64Encoding(parts[1], base64 | QByteArray::AbortOnBase64DecodingErrors);
    if (!payload || payload.decoded.toBase64(base64) != parts[1])
        throw std::invalid_argument("Invalid access token");
    const auto object = QJsonDocument::fromJson(payload.decoded).object();
    const AccessClaims claims{object.value("sub").toString(), object.value("sid").toString(),
                              object.value("exp").toInteger(-1)};
    if (object.value("iss").toString() != QStringLiteral("securenote")
        || object.value("aud").toString() != QStringLiteral("securenote-api")
        || claims.expiresAt <= now || !canonicalId(claims.userId) || !canonicalId(claims.sessionId))
        throw std::invalid_argument("Invalid or expired access token");
    return claims;
}
}
