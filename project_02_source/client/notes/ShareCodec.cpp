#include "ShareCodec.hpp"
#include "NoteCodec.hpp"
#include "crypto/AesGcm.hpp"
#include "crypto/EnvelopeSignature.hpp"
#include "crypto/KeyEnvelope.hpp"

#include <stdexcept>

namespace sn {
namespace {
constexpr auto base64 = QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals;

QByteArray decode(const QString& value)
{
    const auto encoded = value.toLatin1();
    auto result = QByteArray::fromBase64Encoding(encoded, base64 | QByteArray::AbortOnBase64DecodingErrors);
    if (!result || result.decoded.size() != 32 || result.decoded.toBase64(base64) != encoded)
        throw std::invalid_argument("Liên kết chia sẻ không hợp lệ.");
    return std::move(result.decoded);
}

QByteArray context(const QString& share, const QString& note)
{
    return QByteArray("SecureNote share v1") + noteContext(share) + noteContext(note);
}
}

QString makeShareLink(const QUrl& endpoint, const ShareLink& link)
{
    auto url = endpoint;
    url.setPath(QStringLiteral("/share/") + link.id);
    auto fragment = QString::fromLatin1(link.capability.toBase64(base64));
    if (!link.secret.isEmpty())
        fragment += '.' + QString::fromLatin1(link.secret.toBase64(base64));
    url.setFragment(fragment);
    return url.toString(QUrl::FullyEncoded);
}

ShareLink parseShareLink(const QUrl& endpoint, const QString& text)
{
    const QUrl url(text, QUrl::StrictMode);
    const auto expected = endpoint.port(443);
    if (!url.isValid() || url.scheme() != "https" || url.host() != endpoint.host() || url.port(443) != expected
        || !url.userInfo().isEmpty() || url.hasQuery() || !url.path().startsWith("/share/") || text.size() > 1024)
        throw std::invalid_argument("Liên kết không trỏ đến máy chủ HTTPS đang kết nối.");
    const auto id = url.path().sliced(7);
    noteContext(id);
    const auto fragments = url.fragment(QUrl::FullyEncoded).split('.');
    if (fragments.size() != 1 && fragments.size() != 2)
        throw std::invalid_argument("Liên kết chia sẻ không hợp lệ.");
    return {id, decode(fragments[0]), fragments.size() == 2 ? decode(fragments[1]) : QByteArray{}};
}

QByteArray wrapPublicShare(const ShareLink& link, const QString& note, QByteArrayView key)
{
    const auto nonce = randomBytes(12);
    return nonce + seal(link.secret, nonce, key, context(link.id, note));
}

QByteArray unwrapPublicShare(const ShareLink& link, const QString& note, QByteArrayView envelope)
{
    if (envelope.size() != 60)
        throw std::invalid_argument("Invalid public share envelope");
    return open(link.secret, envelope.first(12), envelope.sliced(12), context(link.id, note));
}

QByteArray wrapPrivateShare(const QString& share, const QString& note, QByteArrayView recipient,
                            QByteArrayView seed, QByteArrayView key)
{
    const auto bound = context(share, note) + recipient.toByteArray();
    const auto envelope = wrapKey(recipient, key, bound);
    return envelope + signingPublicKey(seed) + signEnvelope(seed, bound, envelope);
}

QByteArray unwrapPrivateShare(const QString& share, const QString& note, QByteArrayView recipient,
                              QByteArrayView envelope, QByteArrayView verifiedSenderKey)
{
    if (envelope.size() != 176 || envelope.sliced(80, 32) != verifiedSenderKey)
        throw std::invalid_argument("Invalid sender identity or share envelope");
    const auto bound = context(share, note) + agreementPublicKey(recipient);
    if (!verifyEnvelope(verifiedSenderKey, bound, envelope.first(80), envelope.sliced(112)))
        throw std::invalid_argument("Could not verify sender signature");
    return unwrapKey(recipient, envelope.first(80), bound);
}
}
