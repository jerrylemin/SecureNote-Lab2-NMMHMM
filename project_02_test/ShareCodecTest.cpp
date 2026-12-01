#include "client/notes/NoteCodec.hpp"
#include "client/notes/ShareCodec.hpp"
#include "crypto/AesGcm.hpp"
#include "crypto/EnvelopeSignature.hpp"
#include "crypto/KeyEnvelope.hpp"
#include <QUuid>
#include <gtest/gtest.h>

namespace {
QString id() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
}

TEST(ShareCodec, KeepsPublicDecryptionSecretInFragment)
{
    const QUrl endpoint("https://192.168.1.20:8443");
    const sn::ShareLink share{id(), sn::randomBytes(32), sn::randomBytes(32)};
    const auto note = id();
    const auto key = sn::randomBytes(32);
    const auto url = sn::makeShareLink(endpoint, share);
    const auto parsed = sn::parseShareLink(endpoint, url);
    EXPECT_FALSE(QUrl(url).hasQuery());
    EXPECT_EQ(parsed.capability, share.capability);
    EXPECT_EQ(parsed.secret, share.secret);
    const auto wrapped = sn::wrapPublicShare(share, note, key);
    EXPECT_EQ(sn::unwrapPublicShare(parsed, note, wrapped), key);
    EXPECT_THROW(sn::unwrapPublicShare(parsed, id(), wrapped), std::runtime_error);
}

TEST(ShareCodec, AuthenticatesSenderAndRecipientAndNote)
{
    const auto recipient = sn::randomBytes(32);
    const auto sender = sn::randomBytes(32);
    const auto key = sn::randomBytes(32);
    const auto share = id();
    const auto note = id();
    const auto senderPublic = sn::signingPublicKey(sender);
    auto envelope = sn::wrapPrivateShare(share, note, sn::agreementPublicKey(recipient), sender, key);
    EXPECT_EQ(sn::unwrapPrivateShare(share, note, recipient, envelope, senderPublic), key);
    EXPECT_THROW(sn::unwrapPrivateShare(share, id(), recipient, envelope, senderPublic), std::invalid_argument);
    EXPECT_THROW(sn::unwrapPrivateShare(share, note, sn::randomBytes(32), envelope, senderPublic), std::invalid_argument);
    envelope[175] ^= 1;
    EXPECT_THROW(sn::unwrapPrivateShare(share, note, recipient, envelope, senderPublic), std::invalid_argument);
}

TEST(NoteCodec, DetectsMetadataMovedToAnotherNote)
{
    const auto note = id();
    const auto key = sn::randomBytes(32);
    const auto protectedName = sn::sealMetadata(key, note, "document.pdf");
    EXPECT_EQ(sn::openMetadata(key, note, protectedName), QStringLiteral("document.pdf"));
    EXPECT_TRUE(sn::readMetadata(key, note, protectedName).folder.isEmpty());
    const auto inFolder = sn::sealMetadata(key, note, "document.pdf", "Course");
    EXPECT_EQ(sn::readMetadata(key, note, inFolder).folder, QStringLiteral("Course"));
    EXPECT_EQ(sn::openMetadata(key, note, inFolder), QStringLiteral("document.pdf"));
    EXPECT_THROW(sn::openMetadata(key, id(), protectedName), std::runtime_error);
}
