#pragma once
#include <QByteArray>
#include <QByteArrayView>

namespace sn {
QByteArray signingPublicKey(QByteArrayView seed);
QByteArray signEnvelope(QByteArrayView seed, QByteArrayView context, QByteArrayView envelope);
bool verifyEnvelope(QByteArrayView publicKey, QByteArrayView context, QByteArrayView envelope,
                    QByteArrayView signature);
}
