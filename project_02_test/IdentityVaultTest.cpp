#include "client/local_storage/IdentityVault.hpp"
#include "client/local_storage/VaultBackup.hpp"
#include "crypto/AesGcm.hpp"
#include <QTemporaryDir>
#include <gtest/gtest.h>

TEST(IdentityVault, AuthenticatesBackupBeforeReplacingIdentity)
{
    QTemporaryDir directory(QStringLiteral("D:/SecureNote-Build/test-data/vault-XXXXXX"));
    ASSERT_TRUE(directory.isValid());
    const auto current = directory.filePath("identity.vault");
    const auto restored = directory.filePath("restore.vault");
    const auto backup = directory.filePath("backup.snv");
    const auto identity = sn::randomBytes(64);
    sn::storeIdentity(current, identity);
    EXPECT_EQ(sn::loadIdentity(current), identity);
    sn::backupVault(current, backup, "separate vault password");
    sn::restoreVault(backup, restored, "separate vault password");
    EXPECT_EQ(sn::loadIdentity(restored), identity);
    EXPECT_THROW(sn::restoreVault(backup, restored, "wrong vault password"), std::runtime_error);
    EXPECT_EQ(sn::loadIdentity(restored), identity);
}
