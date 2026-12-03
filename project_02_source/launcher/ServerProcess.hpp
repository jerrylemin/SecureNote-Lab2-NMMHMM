#pragma once

#include <QObject>
#include <QProcess>
#include <memory>

class QLockFile;

namespace sn {
class StopEvent;
class ServerProcess : public QObject {
public:
    explicit ServerProcess(QObject* parent = nullptr);
    ~ServerProcess() override;
    static quint16 availablePort(bool allowLan);
    QByteArray start(bool allowLan, quint16 port);
    void stop();
    QProcess& process() { return process_; }

private:
    std::unique_ptr<QLockFile> lock_;
    QProcess process_;
    std::unique_ptr<StopEvent> stopEvent_;
};
}
