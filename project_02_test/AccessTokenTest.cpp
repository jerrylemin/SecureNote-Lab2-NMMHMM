#include "crypto/AesGcm.hpp"
#include "server/security/AccessToken.hpp"
#include <QUuid>
#include <gtest/gtest.h>

TEST(AccessToken, ChecksSignatureAndExpiry)
{
    const auto key = sn::randomBytes(32);
    const sn::AccessClaims expected{QUuid::createUuid().toString(QUuid::WithoutBraces),
                                    QUuid::createUuid().toString(QUuid::WithoutBraces), 500};
    const auto token = sn::issueAccessToken(expected, key);
    EXPECT_EQ(sn::verifyAccessToken(token, key, 499).sessionId, expected.sessionId);
    EXPECT_THROW(sn::verifyAccessToken(token, key, 500), std::invalid_argument);
    EXPECT_THROW(sn::verifyAccessToken(token, sn::randomBytes(32), 499), std::invalid_argument);
    EXPECT_THROW(sn::verifyAccessToken("e30.e30.invalid", key, 499), std::invalid_argument);
}
