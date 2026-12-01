#pragma once

#include <QObject>
#include <QUdpSocket>
#include <QStringList>
#include <functional>

namespace sn {
class Discovery : public QObject {
public:
    explicit Discovery(QObject* parent = nullptr);
    bool advertise(quint16 port);
    void stop();
    void find(std::function<void(QStringList)> done);

private:
    QUdpSocket listener_;
    QUdpSocket scanner_;
    quint16 httpsPort_ = 0;
};
}
