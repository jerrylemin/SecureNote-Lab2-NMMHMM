#include "NoteCodec.hpp"
#include "crypto/AesGcm.hpp"

#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>
#include <sodium.h>
#include <stdexcept>

namespace sn {
namespace {
constexpr QByteArrayView namedFolder("SNM2\0", 5);
QByteArray metadataKey(QByteArrayView key)
{
    if (key.size() != crypto_auth_hmacsha256_KEYBYTES || sodium_init() < 0)
        throw std::invalid_argument("Invalid note key");
    constexpr unsigned char context[] = "SecureNote metadata key v1";
    QByteArray output(crypto_auth_hmacsha256_BYTES, Qt::Uninitialized);
    if (crypto_auth_hmacsha256(reinterpret_cast<unsigned char*>(output.data()), context, sizeof(context) - 1,
                              reinterpret_cast<const unsigned char*>(key.data())) != 0)
        throw std::runtime_error("Could not derive the metadata key");
    return output;
}

struct MetadataKey {
    explicit MetadataKey(QByteArrayView key) : bytes(metadataKey(key)) {}
    QByteArray bytes;
    ~MetadataKey() { sodium_memzero(bytes.data(), static_cast<size_t>(bytes.size())); }
};

void validateName(const QString& name)
{
    if (name.isEmpty() || name.size() > 255 || name == "." || name == ".."
        || name.contains(QChar::Null) || name.contains('/') || name.contains('\\') || name.contains(':'))
        throw std::runtime_error("Invalid encrypted file name");
}
}

QByteArray noteContext(const QString& text)
{
    const auto id = QUuid::fromString(text);
    if (id.isNull() || id.toString(QUuid::WithoutBraces) != text)
        throw std::invalid_argument("Invalid note identifier");
    return id.toRfc4122();
}

QByteArray sealMetadata(QByteArrayView key, const QString& id, const QString& name, const QString& folder)
{
    validateName(name);
    if (!folder.isEmpty())
        validateName(folder);
    // Khóa metadata được dẫn xuất riêng nên không chung miền nonce với các chunk tệp.
    const MetadataKey metadata(key);
    const auto nonce = randomBytes(12);
    const QJsonObject fields{{"name", name}, {"folder", folder}};
    const auto plaintext = folder.isEmpty() ? name.toUtf8()
        : namedFolder.toByteArray() + QJsonDocument(fields).toJson(QJsonDocument::Compact);
    return nonce + seal(metadata.bytes, nonce, plaintext, noteContext(id));
}

NoteMetadata readMetadata(QByteArrayView key, const QString& id, QByteArrayView metadata)
{
    if (metadata.size() < 28 || metadata.size() > 16384)
        throw std::invalid_argument("Invalid encrypted metadata");
    const MetadataKey derived(key);
    const auto bytes = open(derived.bytes, metadata.first(12), metadata.sliced(12), noteContext(id));
    if (bytes.startsWith(namedFolder)) {
        const auto data = QJsonDocument::fromJson(bytes.sliced(namedFolder.size())).object();
        const NoteMetadata fields{data.value("name").toString(), data.value("folder").toString()};
        validateName(fields.name);
        if (!fields.folder.isEmpty())
            validateName(fields.folder);
        return fields;
    }
    const auto name = QString::fromUtf8(bytes);
    validateName(name);
    return {name, {}};
}
QString openMetadata(QByteArrayView key, const QString& id, QByteArrayView metadata)
{
    return readMetadata(key, id, metadata).name;
}
}
