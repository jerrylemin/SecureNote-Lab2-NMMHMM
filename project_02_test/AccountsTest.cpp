#include "crypto/AesGcm.hpp"
#include "server/auth/Accounts.hpp"
#include <QTemporaryDir>
#include <gtest/gtest.h>

TEST(Accounts, RegistersLogsInRotatesAndRevokes)
{
    QTemporaryDir directory(QStringLiteral("D:/SecureNote-Build/test-data/auth-XXXXXX"));
    ASSERT_TRUE(directory.isValid());
    sn::Accounts accounts(directory.filePath("users.sqlite"), sn::randomBytes(32), sn::randomBytes(32));
    const sn::Credentials user{QStringLiteral("alice"), "sample test password"};
    const auto agreement = sn::randomBytes(32);
    const auto signing = sn::randomBytes(32);
    const auto id = accounts.registerUser(user, agreement, signing);
    EXPECT_THROW(accounts.registerUser(user, agreement, signing), std::invalid_argument);
    EXPECT_THROW(accounts.login({user.username, "wrong sample password"}), std::invalid_argument);
    const auto tokens = accounts.login(user);
    EXPECT_EQ(accounts.authenticate(tokens.access), id);
    const auto rotated = accounts.refresh(tokens.refresh);
    EXPECT_NE(rotated.refresh, tokens.refresh);
    EXPECT_THROW(accounts.refresh(tokens.refresh), std::invalid_argument);
    accounts.logout(rotated.access);
    EXPECT_THROW(accounts.authenticate(tokens.access), std::invalid_argument);
    EXPECT_THROW(accounts.refresh(rotated.refresh), std::invalid_argument);
    const auto previous = accounts.login(user);
    accounts.changePassword(previous.access, user.password, "new longer password");
    EXPECT_THROW(accounts.authenticate(previous.access), std::invalid_argument);
    EXPECT_THROW(accounts.login(user), std::invalid_argument);
    EXPECT_EQ(accounts.authenticate(accounts.login({user.username, "new longer password"}).access), id);
}
