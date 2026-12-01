#pragma once
#include <QByteArray>
#include <QByteArrayView>

namespace sn {
QByteArray hashPassword(QByteArrayView password, QByteArrayView pepper);
bool verifyPassword(QByteArrayView password, QByteArrayView pepper, QByteArrayView hash);
}
