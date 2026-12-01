#include "IdentityVault.hpp"
#include <QFile>
#include <QSaveFile>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dpapi.h>
#include <memory>
#include <stdexcept>

namespace sn {
namespace {
constexpr int identitySize = 64;
constexpr int maxVaultSize = 16384;

DATA_BLOB blob(QByteArrayView bytes)
{
    return {static_cast<DWORD>(bytes.size()),
            reinterpret_cast<BYTE*>(const_cast<char*>(bytes.data()))};
}

struct ProtectedMemory {
    DATA_BLOB bytes{};
    ~ProtectedMemory()
    {
        if (bytes.pbData) {
            SecureZeroMemory(bytes.pbData, bytes.cbData);
            LocalFree(bytes.pbData);
        }
    }
};
}

void storeLocalSecret(const QString& path, QByteArrayView identity)
{
    if (identity.empty() || identity.size() > 1024)
        throw std::invalid_argument("Invalid local secret length");
    auto input = blob(identity);
    ProtectedMemory output;
    // Không đặt CRYPTPROTECT_LOCAL_MACHINE để ràng buộc với người dùng Windows.
    if (!CryptProtectData(&input, L"SecureNote protected secret", nullptr, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &output.bytes))
        throw std::runtime_error("Windows could not protect the identity");
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)
        || file.write(reinterpret_cast<const char*>(output.bytes.pbData),
                      output.bytes.cbData) != output.bytes.cbData
        || !file.commit())
        throw std::runtime_error("Could not save the protected identity");
}

QByteArray loadLocalSecret(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() <= 0 || file.size() > maxVaultSize)
        throw std::runtime_error("Could not read the protected identity");
    const auto encrypted = file.read(maxVaultSize + 1);
    if (encrypted.isEmpty() || encrypted.size() > maxVaultSize || !file.atEnd())
        throw std::runtime_error("Invalid vault size");
    auto input = blob(encrypted);
    ProtectedMemory output;
    if (!CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr,
                            CRYPTPROTECT_UI_FORBIDDEN, &output.bytes)
        || output.bytes.cbData == 0 || output.bytes.cbData > 1024)
        throw std::runtime_error("Windows could not unlock the identity");
    return QByteArray(reinterpret_cast<const char*>(output.bytes.pbData), output.bytes.cbData);
}

void storeIdentity(const QString& path, QByteArrayView identity)
{
    if (identity.size() != identitySize)
        throw std::invalid_argument("Invalid identity key material");
    storeLocalSecret(path, identity);
}

QByteArray loadIdentity(const QString& path)
{
    auto secret = loadLocalSecret(path);
    if (secret.size() != identitySize) {
        SecureZeroMemory(secret.data(), static_cast<size_t>(secret.size()));
        throw std::runtime_error("Invalid identity key material");
    }
    return secret;
}
}
