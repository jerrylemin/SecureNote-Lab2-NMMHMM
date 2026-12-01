#include "VaultBackup.hpp"
#include "IdentityVault.hpp"
#include "crypto/AesGcm.hpp"

#include <QFile>
#include <QSaveFile>
#include <sodium.h>
#include <stdexcept>

namespace sn {
namespace {
constexpr QByteArrayView format("SNV1");
constexpr int saltSize = crypto_pwhash_SALTBYTES;
constexpr int nonceSize = 12;
constexpr int headerSize = 4 + saltSize + nonceSize;
constexpr int encryptedIdentitySize = 64 + 16;

struct Secret {
    QByteArray data;
    ~Secret() { sodium_memzero(data.data(), static_cast<size_t>(data.size())); }
};

QByteArray deriveKey(QByteArrayView password, QByteArrayView salt)
{
    if (sodium_init() < 0 || password.size() < 12 || password.size() > 1024 || salt.size() != saltSize)
        throw std::invalid_argument("Mật khẩu vault cần từ 12 đến 1024 byte.");
    QByteArray key(32, Qt::Uninitialized);
    // Tham số theo phiên bản định dạng. Không lấy chi phí KDF từ tệp do người khác cung cấp.
    if (crypto_pwhash(reinterpret_cast<unsigned char*>(key.data()), key.size(), password.data(), password.size(),
                      reinterpret_cast<const unsigned char*>(salt.data()), crypto_pwhash_OPSLIMIT_INTERACTIVE,
                      crypto_pwhash_MEMLIMIT_INTERACTIVE, crypto_pwhash_ALG_ARGON2ID13) != 0) {
        sodium_memzero(key.data(), static_cast<size_t>(key.size()));
        throw std::runtime_error("Không dẫn xuất được khóa vault.");
    }
    return key;
}
}

void backupVault(const QString& vault, const QString& destination, QByteArrayView password)
{
    const Secret identity{loadIdentity(vault)};
    const auto salt = randomBytes(saltSize);
    const auto nonce = randomBytes(nonceSize);
    const Secret key{deriveKey(password, salt)};
    const auto header = format.toByteArray() + salt + nonce;
    const auto payload = header + seal(key.data, nonce, identity.data, header);
    QSaveFile output(destination);
    if (!output.open(QIODevice::WriteOnly) || output.write(payload) != payload.size() || !output.commit())
        throw std::runtime_error("Không ghi được bản sao lưu vault.");
}

void restoreVault(const QString& source, const QString& vault, QByteArrayView password)
{
    QFile file(source);
    if (!file.open(QIODevice::ReadOnly) || file.size() != headerSize + encryptedIdentitySize)
        throw std::runtime_error("Bản sao lưu vault không hợp lệ.");
    const auto input = file.read(headerSize + encryptedIdentitySize + 1);
    const QByteArrayView bytes(input);
    if (bytes.size() != headerSize + encryptedIdentitySize || !bytes.startsWith(format))
        throw std::runtime_error("Không nhận diện được bản sao lưu vault.");
    const Secret key{deriveKey(password, bytes.sliced(format.size(), saltSize))};
    const Secret identity{open(key.data, bytes.sliced(4 + saltSize, nonceSize),
                               bytes.sliced(headerSize), bytes.first(headerSize))};
    storeIdentity(vault, identity.data);
}
}
