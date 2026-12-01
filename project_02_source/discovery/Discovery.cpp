#include "Discovery.hpp"

#include <QHostAddress>
#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QTimer>
#include <QSet>
#include <utility>

namespace sn {
namespace {
constexpr quint16 discoveryPort = 45542;
const QByteArray query("SecureNote Discover v1");
const QByteArray reply("SecureNote Endpoint v1 ");
}

Discovery::Discovery(QObject* parent) : QObject(parent)
{
    connect(&listener_, &QUdpSocket::readyRead, this, [this] {
        while (listener_.hasPendingDatagrams()) {
            const auto packet = listener_.receiveDatagram(128);
            if (packet.data() == query && httpsPort_) {
                listener_.writeDatagram(reply + QByteArray::number(httpsPort_),
                                        packet.senderAddress(), packet.senderPort());
            }
        }
    });
}

bool Discovery::advertise(quint16 port)
{
    stop();
    httpsPort_ = port;
    return listener_.bind(QHostAddress::AnyIPv4, discoveryPort, QUdpSocket::DontShareAddress);
}

void Discovery::stop()
{
    httpsPort_ = 0;
    listener_.close();
}

void Discovery::find(std::function<void(QStringList)> done)
{
    if (scanner_.state() == QAbstractSocket::BoundState)
        return;
    if (!scanner_.bind(QHostAddress::AnyIPv4, 0)) {
        done({});
        return;
    }
    scanner_.writeDatagram(query, QHostAddress::Broadcast, discoveryPort);
    for (const auto& interface : QNetworkInterface::allInterfaces()) {
        if (!(interface.flags() & QNetworkInterface::IsUp)
            || !(interface.flags() & QNetworkInterface::CanBroadcast))
            continue;
        for (const auto& entry : interface.addressEntries()) {
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol && !entry.broadcast().isNull())
                scanner_.writeDatagram(query, entry.broadcast(), discoveryPort);
        }
    }
    QTimer::singleShot(1000, this, [this, done = std::move(done)] {
        QSet<QString> addresses;
        while (scanner_.hasPendingDatagrams() && addresses.size() < 64) {
            const auto datagram = scanner_.receiveDatagram(128);
            if (!datagram.data().startsWith(reply) || datagram.senderPort() != discoveryPort)
                continue;
            bool valid = false;
            const auto port = datagram.data().sliced(reply.size()).toUShort(&valid);
            if (valid && port)
                addresses.insert(QStringLiteral("https://%1:%2").arg(datagram.senderAddress().toString()).arg(port));
        }
        scanner_.close();
        auto list = addresses.values();
        list.sort();
        // Phản hồi UDP chỉ gợi ý địa chỉ. Client vẫn yêu cầu fingerprint qua kênh riêng.
        done(list);
    });
}
}
