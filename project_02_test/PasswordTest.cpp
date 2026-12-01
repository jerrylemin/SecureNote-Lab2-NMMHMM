#include "crypto/AesGcm.hpp"
#include "server/security/Password.hpp"
#include <gtest/gtest.h>

TEST(Password, UsesRandomSaltAndServerPepper)
{
    const auto pepper = sn::randomBytes(32);
    const auto hash = sn::hashPassword("sample test password", pepper);
    EXPECT_TRUE(hash.startsWith("$argon2id$"));
    EXPECT_NE(hash, sn::hashPassword("sample test password", pepper));
    EXPECT_TRUE(sn::verifyPassword("sample test password", pepper, hash));
    EXPECT_FALSE(sn::verifyPassword("incorrect", pepper, hash));
    EXPECT_FALSE(sn::verifyPassword("sample test password", sn::randomBytes(32), hash));
    EXPECT_FALSE(sn::verifyPassword("sample test password", pepper, "invalid"));
}
