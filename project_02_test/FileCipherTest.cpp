#include "crypto/AesGcm.hpp"
#include "crypto/FileCipher.hpp"
#include <QBuffer>
#include <gtest/gtest.h>

TEST(FileCipher, ChecksContextAndFinalMarker)
{
    const auto key = sn::randomBytes(32);
    const auto note = sn::randomBytes(16);
    QByteArray data(1024 * 1024 + 5, 'x');
    QBuffer input(&data);
    QBuffer encrypted;
    QBuffer output;
    ASSERT_TRUE(input.open(QIODevice::ReadOnly));
    ASSERT_TRUE(encrypted.open(QIODevice::ReadWrite));
    ASSERT_TRUE(output.open(QIODevice::WriteOnly));
    sn::encryptFile(input, encrypted, key, note, data.size());
    ASSERT_TRUE(encrypted.seek(0));
    sn::decryptFile(encrypted, output, key, note);
    EXPECT_EQ(output.data(), data);

    ASSERT_TRUE(encrypted.seek(0));
    EXPECT_THROW(sn::decryptFile(encrypted, output, key, sn::randomBytes(16)), std::runtime_error);
    encrypted.buffer().chop(1);
    ASSERT_TRUE(encrypted.seek(0));
    EXPECT_THROW(sn::decryptFile(encrypted, output, key, note), std::runtime_error);
}
