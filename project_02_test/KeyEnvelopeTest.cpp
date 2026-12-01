#include "crypto/AesGcm.hpp"
#include "crypto/KeyEnvelope.hpp"
#include <gtest/gtest.h>

TEST(KeyEnvelope, RequiresMatchingRecipientAndContext)
{
    const auto recipient = sn::randomBytes(32);
    const auto other = sn::randomBytes(32);
    const auto key = sn::randomBytes(32);
    const auto publicKey = sn::agreementPublicKey(recipient);
    const auto envelope = sn::wrapKey(publicKey, key, "test-share-v1");
    EXPECT_EQ(sn::unwrapKey(recipient, envelope, "test-share-v1"), key);
    EXPECT_NE(sn::wrapKey(publicKey, key, "test-share-v1"), envelope);
    EXPECT_THROW(sn::unwrapKey(other, envelope, "test-share-v1"), std::runtime_error);
    EXPECT_THROW(sn::unwrapKey(recipient, envelope, "other-share"), std::runtime_error);
}
