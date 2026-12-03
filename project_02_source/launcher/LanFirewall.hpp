#pragma once

#include <QtTypes>
#include <QString>
#include <functional>

class QObject;

namespace sn {
int configureLanFirewall(quint16 port);
void checkLanFirewall(quint16 port, QObject* owner, std::function<void(QString)> done);
}
