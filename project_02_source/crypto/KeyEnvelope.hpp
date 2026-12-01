#pragma once
#include <QByteArray>
#include <QByteArrayView>

namespace sn {
QByteArray agreementPublicKey(QByteArrayView privateKey);
QByteArray wrapKey(QByteArrayView recipientPublicKey, QByteArrayView key, QByteArrayView context);
QByteArray unwrapKey(QByteArrayView recipientPrivateKey, QByteArrayView envelope, QByteArrayView context);
}
