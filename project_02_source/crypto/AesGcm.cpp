#include "telemetry/Trace.hpp"
#include "AesGcm.hpp"

#include <openssl/evp.h>
#include <openssl/rand.h>
#include <sodium.h>

#include <limits>
#include <memory>
#include <stdexcept>

namespace sn {
namespace {
constexpr int tagSize = 16;
using CipherContext = std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)>;

int length(QByteArrayView bytes)
{
    if (bytes.size() > (std::numeric_limits<int>::max)() - tagSize)
        throw std::length_error("AES-GCM input exceeds the EVP length limit");
    return static_cast<int>(bytes.size());
}

void require(int result)
{
    if (result != 1)
        throw std::runtime_error("AES-GCM operation failed");
}

CipherContext start(QByteArrayView key, QByteArrayView nonce, QByteArrayView aad, bool encrypt)
{
    if (key.size() != 32 || nonce.size() != 12)
        throw std::invalid_argument("AES-GCM requires a 32-byte key and a 12-byte nonce");

    CipherContext context(EVP_CIPHER_CTX_new(), &EVP_CIPHER_CTX_free);
    if (!context)
        throw std::bad_alloc();

    require(EVP_CipherInit_ex(context.get(), EVP_aes_256_gcm(), nullptr,
                             reinterpret_cast<const unsigned char*>(key.data()),
                             reinterpret_cast<const unsigned char*>(nonce.data()), encrypt));
    int ignored = 0;
    if (!aad.empty())
        require(EVP_CipherUpdate(context.get(), nullptr, &ignored,
                                 reinterpret_cast<const unsigned char*>(aad.data()), length(aad)));
    return context;
}
}

QByteArray randomBytes(int count)
{
    if (count <= 0)
        throw std::invalid_argument("Random byte count must be positive");
    QByteArray bytes(count, Qt::Uninitialized);
    if (RAND_bytes(reinterpret_cast<unsigned char*>(bytes.data()), count) != 1)
        throw std::runtime_error("Could not generate cryptographically secure random bytes");
    return bytes;
}

QByteArray seal(QByteArrayView key, QByteArrayView nonce, QByteArrayView plaintext, QByteArrayView aad)
{
    trace::Scope observed(trace::Step::Seal);
    const int size = length(plaintext);
    auto context = start(key, nonce, aad, true);
    QByteArray result(size + tagSize, Qt::Uninitialized);
    auto* output = reinterpret_cast<unsigned char*>(result.data());
    int written = 0;
    int tail = 0;
    if (size != 0)
        require(EVP_EncryptUpdate(context.get(), output, &written,
                                  reinterpret_cast<const unsigned char*>(plaintext.data()), size));
    require(EVP_EncryptFinal_ex(context.get(), output + written, &tail));
    require(EVP_CIPHER_CTX_ctrl(context.get(), EVP_CTRL_GCM_GET_TAG, tagSize, output + written + tail));
    result.resize(written + tail + tagSize);
    return result;
}

QByteArray open(QByteArrayView key, QByteArrayView nonce, QByteArrayView ciphertext, QByteArrayView aad)
{
    trace::Scope observed(trace::Step::Open);
    if (ciphertext.size() < tagSize)
        throw std::invalid_argument("AES-GCM ciphertext has no complete tag");
    const int size = length(ciphertext) - tagSize;
    auto context = start(key, nonce, aad, false);
    require(EVP_CIPHER_CTX_ctrl(context.get(), EVP_CTRL_GCM_SET_TAG, tagSize,
                                const_cast<char*>(ciphertext.data() + size)));
    QByteArray result(size + tagSize, Qt::Uninitialized);
    auto* output = reinterpret_cast<unsigned char*>(result.data());
    int written = 0;
    int tail = 0;
    // Chỉ trả dữ liệu sau khi OpenSSL xác thực tag thành công.
    if ((size != 0 && EVP_DecryptUpdate(context.get(), output, &written,
         reinterpret_cast<const unsigned char*>(ciphertext.data()), size) != 1)
         || EVP_DecryptFinal_ex(context.get(), output + written, &tail) != 1) {
        sodium_memzero(output, static_cast<size_t>(result.size()));
        throw std::runtime_error("AES-GCM authentication failed");
    }
    result.resize(written + tail);
    return result;
}
}
