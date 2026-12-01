#include "crypto/AesGcm.hpp"

#include <gtest/gtest.h>

TEST(AesGcm, KnownAnswerForEmptyMessage)
{
    const QByteArray key(32, '\0');
    const QByteArray nonce(12, '\0');
    const auto encrypted = sn::seal(key, nonce, {}, {});
    EXPECT_EQ(encrypted.toHex(), QByteArray("530f8afbc74536b9a963b4f1c4cb738b"));
    EXPECT_TRUE(sn::open(key, nonce, encrypted, {}).isEmpty());
}

TEST(AesGcm, RejectsAlteredCiphertextTagContextAndKey)
{
    const auto key = sn::randomBytes(32);
    const auto nonce = sn::randomBytes(12);
    const auto payload = QByteArray::fromHex("00ff807f");
    const auto encrypted = sn::seal(key, nonce, payload, "note-v1");
    EXPECT_EQ(sn::open(key, nonce, encrypted, "note-v1"), payload);
    auto altered = encrypted;
    altered[0] ^= 1;
    EXPECT_THROW(sn::open(key, nonce, altered, "note-v1"), std::runtime_error);
    altered = encrypted;
    altered[altered.size() - 1] ^= 1;
    EXPECT_THROW(sn::open(key, nonce, altered, "note-v1"), std::runtime_error);
    EXPECT_THROW(sn::open(key, nonce, encrypted, "other-note"), std::runtime_error);
    auto wrongKey = key;
    wrongKey[0] ^= 1;
    EXPECT_THROW(sn::open(wrongKey, nonce, encrypted, "note-v1"), std::runtime_error);
}
