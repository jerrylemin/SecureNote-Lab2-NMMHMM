#pragma once
#include <QByteArray>
#include <QByteArrayView>

namespace sn {
QByteArray randomBytes(int count);
QByteArray seal(QByteArrayView key, QByteArrayView nonce, QByteArrayView plaintext, QByteArrayView aad);
QByteArray open(QByteArrayView key, QByteArrayView nonce, QByteArrayView ciphertext, QByteArrayView aad);
}
