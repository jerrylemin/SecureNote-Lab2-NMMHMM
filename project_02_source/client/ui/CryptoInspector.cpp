#include "telemetry/Trace.hpp"
#include "CryptoInspector.hpp"
#include "crypto/AesGcm.hpp"
#include "crypto/KeyEnvelope.hpp"
#include <QLabel>
#include <QDateTimeEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <sodium.h>
#include <stdexcept>

namespace {
struct DemoKey {
    QByteArray bytes = sn::randomBytes(32);
    ~DemoKey() { sodium_memzero(bytes.data(), static_cast<size_t>(bytes.size())); }
};

QString agreementDemo()
{
    const DemoKey first;
    const DemoKey second;
    const auto firstPublic = sn::agreementPublicKey(first.bytes);
    const auto secondPublic = sn::agreementPublicKey(second.bytes);
    DemoKey firstSecret;
    DemoKey secondSecret;
    DemoKey extracted;
    DemoKey output;
    const auto raw = [](QByteArray& bytes) { return reinterpret_cast<unsigned char*>(bytes.data()); };
    const auto publicBytes = [](const QByteArray& bytes) { return reinterpret_cast<const unsigned char*>(bytes.constData()); };
    if (sodium_init() < 0
        || crypto_scalarmult_curve25519(raw(firstSecret.bytes), publicBytes(first.bytes), publicBytes(secondPublic)) != 0
        || crypto_scalarmult_curve25519(raw(secondSecret.bytes), publicBytes(second.bytes), publicBytes(firstPublic)) != 0)
        throw std::runtime_error("X25519 demo failed");
    const auto salt = sn::randomBytes(32);
    constexpr char info[] = "SecureNote demo HKDF";
    if (crypto_kdf_hkdf_sha256_extract(raw(extracted.bytes), publicBytes(salt), salt.size(),
                                      publicBytes(firstSecret.bytes), firstSecret.bytes.size()) != 0
        || crypto_kdf_hkdf_sha256_expand(raw(output.bytes), output.bytes.size(), info, sizeof(info) - 1,
                                         publicBytes(extracted.bytes)) != 0)
        throw std::runtime_error("HKDF demo failed");
    return CryptoInspector::tr("Hai bên X25519: %1\nKết quả HKDF minh họa: %2")
        .arg(firstSecret.bytes == secondSecret.bytes ? CryptoInspector::tr("Cùng bí mật") : CryptoInspector::tr("Khác bí mật"),
             QString::fromLatin1(output.bytes.toHex()));
}

QString showDemo(const QByteArray& plaintext, const QDateTime& expires)
{
    const sn::trace::Silence illustration;
    const DemoKey fileKey;
    const DemoKey recipientPrivate;
    const auto nonce = sn::randomBytes(12);
    const auto aad = QByteArray("SecureNote demo context");
    const auto ciphertext = sn::seal(fileKey.bytes, nonce, plaintext, aad);
    const auto recipientPublic = sn::agreementPublicKey(recipientPrivate.bytes);
    const auto envelope = sn::wrapKey(recipientPublic, fileKey.bytes, aad);
    auto recovered = sn::unwrapKey(recipientPrivate.bytes, envelope, aad);
    const bool agreement = recovered == fileKey.bytes;
    const auto decrypted = sn::open(recovered, nonce, ciphertext, aad);
    sodium_memzero(recovered.data(), static_cast<size_t>(recovered.size()));

    auto tampered = ciphertext;
    tampered[0] ^= 1;
    bool rejected = false;
    try {
        sn::open(fileKey.bytes, nonce, tampered, aad);
    } catch (const std::runtime_error&) {
        rejected = true;
    }

    return CryptoInspector::tr("Nonce: %1\nCiphertext: %2\nTag: %3\n\n"
                               "Khóa X25519 tạm thời (public): %4\n"
                               "HPKE X25519 / HKDF-SHA256: %5\n"
                               "AES-GCM sau giải mã: %6\n"
                               "Kiểm tra sửa dữ liệu: %7")
        .arg(QString::fromLatin1(nonce.toHex()), QString::fromLatin1(ciphertext.chopped(16).toHex()),
             QString::fromLatin1(ciphertext.last(16).toHex()), QString::fromLatin1(envelope.first(32).toHex()),
             agreement ? CryptoInspector::tr("Khôi phục đúng khóa") : CryptoInspector::tr("Sai khóa"),
             QString::fromUtf8(decrypted),
             rejected ? CryptoInspector::tr("Đã từ chối") : CryptoInspector::tr("Không từ chối"))
        + "\n\n" + agreementDemo()
        + "\n" + CryptoInspector::tr("Quyền tải minh họa: %1")
            .arg(expires > QDateTime::currentDateTime() ? CryptoInspector::tr("Còn hạn") : CryptoInspector::tr("Đã hết hạn"));
}
}

CryptoInspector::CryptoInspector(QWidget* parent) : QWidget(parent)
{
    setWindowTitle(tr("SecureNote · Crypto Inspector"));
    resize(760, 540);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 24, 24, 24);
    auto* heading = new QLabel(tr("Crypto Inspector"), this);
    auto font = heading->font();
    font.setPointSize(22);
    font.setBold(true);
    heading->setFont(font);
    layout->addWidget(heading);
    auto* description = new QLabel(tr("Mỗi lần chạy sinh khóa mới để minh họa AES-GCM và chia sẻ khóa qua HPKE."), this);
    description->setWordWrap(true);
    layout->addWidget(description);
    auto* input = new QPlainTextEdit(tr("Ghi chú minh họa"), this);
    input->setAccessibleName(tr("Văn bản minh họa"));
    layout->addWidget(input, 1);
    auto* expiryLabel = new QLabel(tr("Thời hạn liên kết minh họa"), this);
    auto* expires = new QDateTimeEdit(QDateTime::currentDateTime().addSecs(60), this);
    expiryLabel->setBuddy(expires);
    layout->addWidget(expiryLabel);
    layout->addWidget(expires);
    auto* run = new QPushButton(tr("Chạy minh họa"), this);
    layout->addWidget(run);
    auto* result = new QPlainTextEdit(this);
    result->setReadOnly(true);
    result->setAccessibleName(tr("Kết quả mật mã"));
    layout->addWidget(result, 2);
    connect(run, &QPushButton::clicked, this, [input, result, expires] {
        try {
            const auto text = input->toPlainText().toUtf8();
            if (text.size() > 4096) {
                result->setPlainText(tr("Văn bản minh họa tối đa 4096 byte."));
                return;
            }
            result->setPlainText(showDemo(text, expires->dateTime()));
        } catch (const std::exception& error) {
            result->setPlainText(QString::fromUtf8(error.what()));
        }
    });
}
