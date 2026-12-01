#include "TlsIdentity.hpp"

#include "crypto/AesGcm.hpp"
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSslCertificate>
#include <QCryptographicHash>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509v3.h>
#include <memory>
#include <stdexcept>

namespace sn {
namespace {
using Certificate = std::unique_ptr<X509, decltype(&X509_free)>;
using Key = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;
using Bio = std::unique_ptr<BIO, decltype(&BIO_free)>;

void require(bool success)
{
    if (!success)
        throw std::runtime_error("Could not create the local TLS identity");
}

void saveBio(const QString& name, BIO* bio)
{
    char* bytes = nullptr;
    const auto size = BIO_get_mem_data(bio, &bytes);
    QSaveFile file(name);
    require(size > 0 && file.open(QIODevice::WriteOnly) && file.write(bytes, size) == size && file.commit());
}

void addUsage(X509* certificate, int nid, const char* value)
{
    X509V3_CTX context{};
    X509V3_set_ctx(&context, certificate, certificate, nullptr, nullptr, 0);
    std::unique_ptr<X509_EXTENSION, decltype(&X509_EXTENSION_free)>
        extension(X509V3_EXT_nconf_nid(nullptr, &context, nid, value), X509_EXTENSION_free);
    require(extension && X509_add_ext(certificate, extension.get(), -1) == 1);
}

void generate(const QString& certificatePath, const QString& keyPath)
{
    Key key(EVP_PKEY_Q_keygen(nullptr, nullptr, "EC", "prime256v1"), EVP_PKEY_free);
    Certificate certificate(X509_new(), X509_free);
    require(key && certificate && X509_set_version(certificate.get(), 2) == 1);
    auto serial = randomBytes(16);
    serial[0] &= 0x7f;
    serial[0] |= 1;
    std::unique_ptr<BIGNUM, decltype(&BN_free)>
        number(BN_bin2bn(reinterpret_cast<const unsigned char*>(serial.constData()), serial.size(), nullptr), BN_free);
    require(number && BN_to_ASN1_INTEGER(number.get(), X509_get_serialNumber(certificate.get())));
    require(X509_gmtime_adj(X509_getm_notBefore(certificate.get()), -300)
            && X509_gmtime_adj(X509_getm_notAfter(certificate.get()), 365 * 86400)
            && X509_set_pubkey(certificate.get(), key.get()) == 1);
    auto* subject = X509_get_subject_name(certificate.get());
    require(subject && X509_NAME_add_entry_by_txt(subject, "CN", MBSTRING_ASC,
             reinterpret_cast<const unsigned char*>("SecureNote"), -1, -1, 0) == 1
            && X509_set_issuer_name(certificate.get(), subject) == 1);
    addUsage(certificate.get(), NID_basic_constraints, "critical,CA:FALSE");
    addUsage(certificate.get(), NID_key_usage, "critical,digitalSignature");
    addUsage(certificate.get(), NID_ext_key_usage, "serverAuth");
    addUsage(certificate.get(), NID_subject_alt_name, "DNS:localhost,IP:127.0.0.1");
    require(X509_sign(certificate.get(), key.get(), EVP_sha256()) > 0);

    Bio keyPem(BIO_new(BIO_s_mem()), BIO_free);
    Bio certificatePem(BIO_new(BIO_s_mem()), BIO_free);
    require(keyPem && certificatePem
            && PEM_write_bio_PrivateKey(keyPem.get(), key.get(), nullptr, nullptr, 0, nullptr, nullptr) == 1
            && PEM_write_bio_X509(certificatePem.get(), certificate.get()) == 1);
    saveBio(keyPath, keyPem.get());
    try {
        saveBio(certificatePath, certificatePem.get());
    } catch (...) {
        QFile::remove(keyPath);
        throw;
    }
}
}

QByteArray ensureTlsIdentity(const QString& certificatePath, const QString& keyPath)
{
    const bool haveCertificate = QFileInfo::exists(certificatePath);
    const bool haveKey = QFileInfo::exists(keyPath);
    if (haveCertificate != haveKey)
        throw std::runtime_error("The TLS key and certificate must be restored together");
    if (!haveCertificate)
        generate(certificatePath, keyPath);

    QFile file(certificatePath);
    require(file.open(QIODevice::ReadOnly) && file.size() <= 16384);
    const QSslCertificate certificate(file.readAll());
    require(!certificate.isNull());
    return certificate.digest(QCryptographicHash::Sha256);
}
}
