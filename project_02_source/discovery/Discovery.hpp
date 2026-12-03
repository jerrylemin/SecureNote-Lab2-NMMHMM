#pragma once

#include <QObject>
#include <QUdpSocket>
#include <QStringList>
#include <functional>

namespace sn {
inline constexpr quint16 firstDiscoveryPort = 45542;
inline constexpr quint16 lastDiscoveryPort = 45545;
inline constexpr quint16 firstLanPort = 8443;
inline constexpr quint16 lastLanPort = 8450;

bool acceptsLanPeer(const QHostAddress& local, const QHostAddress& peer);
QStringList lanEndpoints(quint16 port, bool privateOnly = false);

class Discovery : public QObject {
public:
    explicit Discovery(QObject* parent = nullptr);
    bool advertise(quint16 port);
    void stop();
    void find(std::function<void(QStringList)> done);

private:
    QUdpSocket listener_;
    quint16 httpsPort_ = 0;
};
}
