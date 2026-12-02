#include "telemetry/Trace.hpp"
#include "KeyEnvelope.hpp"

#include <openssl/evp.h>
#include <openssl/hpke.h>
#include <openssl/crypto.h>
#include <memory>
#include <stdexcept>

namespace sn {
namespace {
constexpr OSSL_HPKE_SUITE suite{
    OSSL_HPKE_KEM_ID_X25519, OSSL_HPKE_KDF_ID_HKDF_SHA256, OSSL_HPKE_AEAD_ID_AES_GCM_256
};
constexpr QByteArrayView protocol("SecureNote HPKE v1");
constexpr size_t keySize = 32;
constexpr size_t sealedSize = 48;
using Key = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;
using Context = std::unique_ptr<OSSL_HPKE_CTX, decltype(&OSSL_HPKE_CTX_free)>;

auto bytes(QByteArrayView data)
{
    return reinterpret_cast<const unsigned char*>(data.data());
}

auto bytes(QByteArray& data)
{
    return reinterpret_cast<unsigned char*>(data.data());
}

Key privateKey(QByteArrayView raw)
{
    if (raw.size() != keySize)
        throw std::invalid_argument("Invalid X25519 private key length");
    Key key(EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, nullptr, bytes(raw), keySize), EVP_PKEY_free);
    if (!key)
        throw std::runtime_error("Could not import X25519 private key");
    return key;
}

Context setup(int role)
{
    Context context(OSSL_HPKE_CTX_new(OSSL_HPKE_MODE_BASE, suite, role, nullptr, nullptr), OSSL_HPKE_CTX_free);
    if (!context)
        throw std::runtime_error("Could not initialize HPKE");
    return context;
}
}

QByteArray agreementPublicKey(QByteArrayView raw)
{
    auto key = privateKey(raw);
    QByteArray output(keySize, Qt::Uninitialized);
    size_t length = keySize;
    if (EVP_PKEY_get_raw_public_key(key.get(), bytes(output), &length) != 1 || length != keySize)
        throw std::runtime_error("Could not export X25519 public key");
    return output;
}

QByteArray wrapKey(QByteArrayView recipient, QByteArrayView key, QByteArrayView context)
{
    trace::Scope observed(trace::Step::Wrap);
    if (recipient.size() != keySize || key.size() != keySize || context.empty())
        throw std::invalid_argument("Invalid HPKE envelope inputs");
    auto sender = setup(OSSL_HPKE_ROLE_SENDER);
    QByteArray envelope(keySize + sealedSize, Qt::Uninitialized);
    size_t encapsulation = keySize;
    size_t ciphertext = sealedSize;
    // OpenSSL tạo khóa X25519 tạm thời và thực hiện HKDF theo RFC 9180.
    if (OSSL_HPKE_encap(sender.get(), bytes(envelope), &encapsulation, bytes(recipient),
                        keySize, bytes(protocol), protocol.size()) != 1 || encapsulation != keySize
        || OSSL_HPKE_seal(sender.get(), bytes(envelope) + keySize, &ciphertext, bytes(context),
                          context.size(), bytes(key), keySize) != 1 || ciphertext != sealedSize)
        throw std::runtime_error("Could not seal HPKE envelope");
    return envelope;
}

QByteArray unwrapKey(QByteArrayView recipient, QByteArrayView envelope, QByteArrayView context)
{
    trace::Scope observed(trace::Step::Unwrap);
    if (envelope.size() != keySize + sealedSize || context.empty())
        throw std::invalid_argument("Invalid HPKE envelope");
    auto key = privateKey(recipient);
    auto receiver = setup(OSSL_HPKE_ROLE_RECEIVER);
    if (OSSL_HPKE_decap(receiver.get(), bytes(envelope), keySize, key.get(),
                        bytes(protocol), protocol.size()) != 1)
        throw std::runtime_error("Could not decapsulate HPKE envelope");
    QByteArray plaintext(keySize, Qt::Uninitialized);
    size_t length = keySize;
    if (OSSL_HPKE_open(receiver.get(), bytes(plaintext), &length, bytes(context), context.size(),
                       bytes(envelope) + keySize, sealedSize) != 1 || length != keySize) {
        OPENSSL_cleanse(plaintext.data(), keySize);
        throw std::runtime_error("HPKE envelope authentication failed");
    }
    return plaintext;
}
}
