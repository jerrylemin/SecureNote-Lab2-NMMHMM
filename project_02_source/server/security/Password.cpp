#include "Password.hpp"

#include <sodium.h>
#include <array>
#include <stdexcept>

namespace sn {
namespace {
class PasswordMaterial {
public:
    PasswordMaterial(QByteArrayView password, QByteArrayView pepper)
    {
        if (sodium_init() < 0)
            throw std::runtime_error("Could not initialize libsodium");
        if (password.empty() || password.size() > 1024 || pepper.size() != crypto_auth_KEYBYTES)
            throw std::invalid_argument("Invalid password or server pepper length");
        // Pepper độc lập với SQLite. Argon2id tự sinh salt cho từng bản ghi.
        if (crypto_auth(value_.data(), reinterpret_cast<const unsigned char*>(password.data()),
                        password.size(), reinterpret_cast<const unsigned char*>(pepper.data())) != 0)
            throw std::runtime_error("Password preprocessing failed");
    }

    PasswordMaterial(const PasswordMaterial&) = delete;
    PasswordMaterial& operator=(const PasswordMaterial&) = delete;
    ~PasswordMaterial() { sodium_memzero(value_.data(), value_.size()); }
    const char* data() const { return reinterpret_cast<const char*>(value_.data()); }
    size_t size() const { return value_.size(); }

private:
    std::array<unsigned char, crypto_auth_BYTES> value_{};
};
}

QByteArray hashPassword(QByteArrayView password, QByteArrayView pepper)
{
    const PasswordMaterial material(password, pepper);
    std::array<char, crypto_pwhash_STRBYTES> hash{};
    if (crypto_pwhash_str_alg(hash.data(), material.data(), material.size(),
                              crypto_pwhash_OPSLIMIT_INTERACTIVE, crypto_pwhash_MEMLIMIT_INTERACTIVE,
                              crypto_pwhash_ALG_ARGON2ID13) != 0)
        throw std::runtime_error("Could not hash password");
    return QByteArray(hash.data());
}

bool verifyPassword(QByteArrayView password, QByteArrayView pepper, QByteArrayView hash)
{
    if (!hash.startsWith("$argon2id$") || hash.size() >= crypto_pwhash_STRBYTES || hash.contains('\0'))
        return false;
    const PasswordMaterial material(password, pepper);
    const auto terminated = hash.toByteArray();
    return crypto_pwhash_str_verify(terminated.constData(), material.data(), material.size()) == 0;
}
}
