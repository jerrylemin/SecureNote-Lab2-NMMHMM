#include "telemetry/Trace.hpp"
#include "EnvelopeSignature.hpp"

#include <sodium.h>
#include <QtEndian>
#include <array>
#include <stdexcept>

namespace sn {
namespace {
const unsigned char* bytes(QByteArrayView data)
{
    return reinterpret_cast<const unsigned char*>(data.data());
}

struct SigningPair {
    std::array<unsigned char, crypto_sign_PUBLICKEYBYTES> publicKey{};
    std::array<unsigned char, crypto_sign_SECRETKEYBYTES> secretKey{};

    explicit SigningPair(QByteArrayView seed)
    {
        if (seed.size() != crypto_sign_SEEDBYTES)
            throw std::invalid_argument("Invalid Ed25519 seed");
        if (sodium_init() < 0 || crypto_sign_seed_keypair(publicKey.data(), secretKey.data(), bytes(seed)) != 0)
            throw std::runtime_error("Could not derive the Ed25519 signing key");
    }

    SigningPair(const SigningPair&) = delete;
    SigningPair& operator=(const SigningPair&) = delete;
    ~SigningPair() { sodium_memzero(secretKey.data(), secretKey.size()); }
};

QByteArray signedMessage(QByteArrayView context, QByteArrayView envelope)
{
    if (context.empty() || context.size() > 4096 || envelope.size() != 80)
        throw std::invalid_argument("Invalid context or envelope");
    QByteArray message("SecureNote Ed25519 envelope v1");
    // Mã hóa độ dài để ranh giới giữa ngữ cảnh và envelope luôn rõ ràng.
    char size[4];
    qToBigEndian(static_cast<quint32>(context.size()), size);
    return message.append(size, sizeof size).append(context.data(), context.size())
                  .append(envelope.data(), envelope.size());
}
}

QByteArray signingPublicKey(QByteArrayView seed)
{
    const SigningPair pair(seed);
    return QByteArray(reinterpret_cast<const char*>(pair.publicKey.data()), pair.publicKey.size());
}

QByteArray signEnvelope(QByteArrayView seed, QByteArrayView context, QByteArrayView envelope)
{
    trace::Scope observed(trace::Step::Sign);
    const SigningPair pair(seed);
    const auto message = signedMessage(context, envelope);
    QByteArray signature(crypto_sign_BYTES, Qt::Uninitialized);
    if (crypto_sign_detached(reinterpret_cast<unsigned char*>(signature.data()), nullptr,
                             bytes(message), message.size(), pair.secretKey.data()) != 0)
        throw std::runtime_error("Could not sign key envelope");
    return signature;
}

bool verifyEnvelope(QByteArrayView publicKey, QByteArrayView context, QByteArrayView envelope,
                    QByteArrayView signature)
{
    trace::Scope observed(trace::Step::VerifySignature);
    if (publicKey.size() != crypto_sign_PUBLICKEYBYTES || signature.size() != crypto_sign_BYTES) {
        observed.failed();
        return false;
    }
    if (sodium_init() < 0)
        throw std::runtime_error("Could not initialize libsodium");
    const auto message = signedMessage(context, envelope);
    const bool verified = crypto_sign_verify_detached(bytes(signature), bytes(message), message.size(), bytes(publicKey)) == 0;
    if (!verified)
        observed.failed();
    return verified;
}
}
