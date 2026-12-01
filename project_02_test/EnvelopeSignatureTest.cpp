#include "crypto/AesGcm.hpp"
#include "crypto/EnvelopeSignature.hpp"
#include <gtest/gtest.h>

TEST(EnvelopeSignature, BindsIdentityContextAndEnvelope)
{
    const auto seed = sn::randomBytes(32);
    const auto publicKey = sn::signingPublicKey(seed);
    auto envelope = sn::randomBytes(80);
    const auto signature = sn::signEnvelope(seed, "share:recipient:note", envelope);
    EXPECT_TRUE(sn::verifyEnvelope(publicKey, "share:recipient:note", envelope, signature));
    EXPECT_FALSE(sn::verifyEnvelope(publicKey, "different-share", envelope, signature));
    EXPECT_FALSE(sn::verifyEnvelope(sn::signingPublicKey(sn::randomBytes(32)),
                                    "share:recipient:note", envelope, signature));
    envelope[0] ^= 1;
    EXPECT_FALSE(sn::verifyEnvelope(publicKey, "share:recipient:note", envelope, signature));
}
