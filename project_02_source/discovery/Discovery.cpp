#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <netlistmgr.h>
#include <wrl/client.h>

#include "Discovery.hpp"
#include <QNetworkDatagram>
#include <QElapsedTimer>
#include <QMutex>
#include <QNetworkInterface>
#include <QSet>
#include <QTimer>
#include <memory>
#include <utility>

namespace sn {
namespace {
const QByteArray query("SecureNote Discover v1");
const QByteArray reply("SecureNote Endpoint v1 ");

struct LanAddress {
    uint index;
    QNetworkAddressEntry entry;
};

QList<GUID> privateAdapters()
{
    using Microsoft::WRL::ComPtr;
    const auto apartment = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    QList<GUID> adapters;
    {
        ComPtr<INetworkListManager> manager;
        ComPtr<IEnumNetworkConnections> connections;
        if ((SUCCEEDED(apartment) || apartment == RPC_E_CHANGED_MODE)
            && SUCCEEDED(CoCreateInstance(__uuidof(NetworkListManager), nullptr, CLSCTX_ALL,
                                          IID_PPV_ARGS(&manager)))
            && SUCCEEDED(manager->GetNetworkConnections(&connections))) {
            ComPtr<INetworkConnection> connection;
            while (connections->Next(1, connection.ReleaseAndGetAddressOf(), nullptr) == S_OK) {
                ComPtr<INetwork> network;
                GUID adapter{};
                NLM_NETWORK_CATEGORY category{};
                VARIANT_BOOL connected{};
                if (SUCCEEDED(connection->get_IsConnected(&connected)) && connected == VARIANT_TRUE
                    && SUCCEEDED(connection->GetNetwork(&network))
                    && SUCCEEDED(network->GetCategory(&category)) && category == NLM_NETWORK_CATEGORY_PRIVATE
                    && SUCCEEDED(connection->GetAdapterId(&adapter)))
                    adapters.append(adapter);
            }
        }
    }
    if (SUCCEEDED(apartment))
        CoUninitialize();
    return adapters;
}

QList<LanAddress> lanAddresses(bool privateOnly = false)
{
    const auto privateIds = privateOnly ? privateAdapters() : QList<GUID>{};
    QList<LanAddress> addresses;
    for (const auto& adapter : QNetworkInterface::allInterfaces()) {
        const auto flags = adapter.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) || !flags.testFlag(QNetworkInterface::IsRunning)
            || !flags.testFlag(QNetworkInterface::CanBroadcast))
            continue;
        MIB_IF_ROW2 info{};
        info.InterfaceIndex = adapter.index();
        if (GetIfEntry2(&info) != NO_ERROR || !info.InterfaceAndOperStatusFlags.HardwareInterface
            || (info.Type != IF_TYPE_ETHERNET_CSMACD && info.Type != IF_TYPE_IEEE80211))
            continue;
        if (privateOnly && !privateIds.contains(info.InterfaceGuid))
            continue;
        for (const auto& entry : adapter.addressEntries()) {
            const auto ip = entry.ip();
            if (ip.protocol() == QAbstractSocket::IPv4Protocol && ip.isGlobal()
                && !ip.isLoopback() && !ip.isMulticast() && !ip.isLinkLocal()
                && entry.prefixLength() > 0 && entry.prefixLength() < 31 && !entry.broadcast().isNull())
                addresses.append({info.InterfaceIndex, entry});
        }
    }
    return addresses;
}

QString endpoint(const QHostAddress& address, quint16 port)
{
    return QStringLiteral("https://%1:%2").arg(address.toString()).arg(port);
}

bool sameSubnet(const QHostAddress& address, const QNetworkAddressEntry& entry)
{
    return address.protocol() == QAbstractSocket::IPv4Protocol && address.isGlobal()
        && address != entry.broadcast() && !address.isMulticast()
        && address.isInSubnet(entry.ip(), entry.prefixLength());
}
}

bool acceptsLanPeer(const QHostAddress& local, const QHostAddress& peer)
{
    if (local.isLoopback() && peer.isLoopback())
        return true;
    static QMutex lock;
    static QElapsedTimer age;
    static QList<LanAddress> addresses;
    const QMutexLocker guard(&lock);
    if (!age.isValid() || age.hasExpired(1000)) {
        addresses = lanAddresses(true);
        age.start();
    }
    for (const auto& address : addresses) {
        if (address.entry.ip() == local && sameSubnet(peer, address.entry))
            return true;
    }
    return false;
}

QStringList lanEndpoints(quint16 port, bool privateOnly)
{
    QStringList result;
    for (const auto& address : lanAddresses(privateOnly))
        result.append(endpoint(address.entry.ip(), port));
    result.removeDuplicates();
    result.sort();
    return result;
}

Discovery::Discovery(QObject* parent) : QObject(parent)
{
    connect(&listener_, &QUdpSocket::readyRead, this, [this] {
        const auto addresses = lanAddresses(true);
        while (listener_.hasPendingDatagrams()) {
            const auto packet = listener_.receiveDatagram(128);
            if (packet.data() != query || !httpsPort_)
                continue;
            for (const auto& address : addresses) {
                if ((packet.interfaceIndex() && packet.interfaceIndex() != address.index)
                    || !sameSubnet(packet.senderAddress(), address.entry))
                    continue;
                QNetworkDatagram response(reply + QByteArray::number(httpsPort_),
                                          packet.senderAddress(), packet.senderPort());
                response.setSender(address.entry.ip());
                response.setInterfaceIndex(address.index);
                listener_.writeDatagram(response);
                break;
            }
        }
    });
}

bool Discovery::advertise(quint16 port)
{
    stop();
    for (quint16 candidate = firstDiscoveryPort; candidate <= lastDiscoveryPort; ++candidate) {
        if (listener_.bind(QHostAddress::AnyIPv4, candidate, QUdpSocket::DontShareAddress)) {
            httpsPort_ = port;
            return true;
        }
    }
    return false;
}

void Discovery::stop()
{
    httpsPort_ = 0;
    listener_.close();
}

void Discovery::find(std::function<void(QStringList)> done)
{
    const auto addresses = lanAddresses();
    if (addresses.isEmpty()) {
        done({});
        return;
    }
    auto results = std::make_shared<QSet<QString>>();
    auto* search = new QObject(this);
    for (const auto& address : addresses) {
        auto* socket = new QUdpSocket(search);
        if (!socket->bind(address.entry.ip(), 0, QUdpSocket::DontShareAddress))
            continue;
        connect(socket, &QUdpSocket::readyRead, search, [socket, address, results] {
            while (socket->hasPendingDatagrams()) {
                const auto packet = socket->receiveDatagram(128);
                if (results->size() >= 64 || !packet.data().startsWith(reply)
                    || packet.senderPort() < firstDiscoveryPort || packet.senderPort() > lastDiscoveryPort
                    || !sameSubnet(packet.senderAddress(), address.entry))
                    continue;
                bool valid = false;
                const auto port = packet.data().sliced(reply.size()).toUShort(&valid);
                // UDP chỉ gợi ý địa chỉ. Kết nối HTTPS vẫn cần fingerprint đã xác minh.
                if (valid && port)
                    results->insert(endpoint(packet.senderAddress(), port));
            }
        });
        const auto broadcast = [socket, address] {
            for (quint16 port = firstDiscoveryPort; port <= lastDiscoveryPort; ++port) {
                QNetworkDatagram packet(query, address.entry.broadcast(), port);
                packet.setSender(address.entry.ip());
                packet.setInterfaceIndex(address.index);
                socket->writeDatagram(packet);
            }
        };
        broadcast();
        QTimer::singleShot(400, socket, broadcast);
        QTimer::singleShot(900, socket, broadcast);
    }
    QTimer::singleShot(1700, search, [search, results, done = std::move(done)] {
        auto list = results->values();
        list.sort();
        search->deleteLater();
        done(list);
    });
}
}
