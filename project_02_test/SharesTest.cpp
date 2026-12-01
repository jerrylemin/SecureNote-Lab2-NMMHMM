#include "crypto/AesGcm.hpp"
#include "server/auth/Accounts.hpp"
#include "server/notes/NoteStorage.hpp"
#include "server/shares/Shares.hpp"
#include <QDateTime>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QUuid>
#include <gtest/gtest.h>

TEST(Shares, EnforcesOwnershipPasswordRecipientExpiryRevocationAndLimit)
{
    QTemporaryDir directory(QStringLiteral("D:/SecureNote-Build/test-data/shares-XXXXXX"));
    ASSERT_TRUE(directory.isValid());
    const auto database = directory.filePath("shares.sqlite");
    const auto pepper = sn::randomBytes(32);
    sn::Accounts accounts(database, pepper, sn::randomBytes(32));
    const auto owner = accounts.registerUser({"alice", "sample owner password"},
                                             sn::randomBytes(32), sn::randomBytes(32));
    const auto recipient = accounts.registerUser({"bob", "sample recipient password"},
                                                 sn::randomBytes(32), sn::randomBytes(32));
    sn::NoteStorage notes(database, directory.filePath("ciphertext"));
    const auto note = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto ciphertext = sn::randomBytes(32);
    notes.create(owner, {note, sn::randomBytes(80), sn::randomBytes(28), ciphertext.size()});
    EXPECT_THROW(notes.writeChunk(recipient, note, 0, ciphertext), std::invalid_argument);
    EXPECT_EQ(notes.writeChunk(owner, note, 0, ciphertext), ciphertext.size());
    EXPECT_EQ(notes.writeChunk(owner, note, 0, ciphertext), ciphertext.size());
    EXPECT_EQ(notes.readChunk(owner, note, 0), ciphertext);
    EXPECT_THROW(notes.readChunk(recipient, note, 0), std::invalid_argument);

    sn::Shares shares(database, pepper);
    const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto capability = sn::randomBytes(32);
    const auto envelope = sn::randomBytes(80);
    const auto now = QDateTime::currentSecsSinceEpoch();
    const sn::ShareDraft draft{id, note, recipient, capability, envelope, "share password", now + 300, 1};
    EXPECT_THROW(shares.create(recipient, draft), std::invalid_argument);
    shares.create(owner, draft);
    EXPECT_THROW(shares.redeem(id, capability, owner, "share password", now), std::invalid_argument);
    EXPECT_THROW(shares.redeem(id, capability, recipient, "wrong", now), std::invalid_argument);
    EXPECT_THROW(shares.redeem(id, capability, recipient, "share password", now + 300), std::invalid_argument);
    EXPECT_EQ(shares.redeem(id, capability, recipient, "share password", now).envelope, envelope);
    EXPECT_THROW(shares.redeem(id, capability, recipient, "share password", now), std::invalid_argument);

    const auto publicId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto publicCapability = sn::randomBytes(32);
    shares.create(owner, {publicId, note, {}, publicCapability, envelope, {}, now + 300, 2});
    const auto grant = shares.redeem(publicId, publicCapability, {}, {}, now);
    EXPECT_EQ(grant.noteId, note);
    EXPECT_EQ(shares.authorizeDownload(grant.ticket, {}), note);
    EXPECT_THROW(shares.authorizeDownload(grant.ticket, owner), std::invalid_argument);
    EXPECT_THROW(shares.revoke(recipient, publicId), std::invalid_argument);
    shares.revoke(owner, publicId);
    EXPECT_THROW(shares.authorizeDownload(grant.ticket, {}), std::invalid_argument);
    EXPECT_THROW(shares.redeem(publicId, publicCapability, {}, {}, now), std::invalid_argument);
    EXPECT_EQ(shares.list(owner, false).size(), 2);
    EXPECT_EQ(shares.list(recipient, true).size(), 1);
    EXPECT_THROW(shares.remove(recipient, publicId), std::invalid_argument);
    shares.remove(owner, publicId);
    EXPECT_EQ(shares.list(owner, false).size(), 1);
    notes.markDeleted(owner, note);
    EXPECT_TRUE(notes.list(owner).isEmpty());
    EXPECT_EQ(notes.list(owner, true).size(), 1);
    notes.restore(owner, note);
    EXPECT_EQ(notes.readChunk(owner, note, 0), ciphertext);
    notes.markDeleted(owner, note);
    EXPECT_THROW(notes.purge(recipient, note), std::invalid_argument);
    notes.purge(owner, note);
    EXPECT_TRUE(notes.list(owner, true).isEmpty());
    EXPECT_TRUE(shares.list(recipient, true).isEmpty());
    EXPECT_FALSE(QFileInfo::exists(directory.filePath("ciphertext/" + note + ".snf")));
}
