#include "ServerProcess.hpp"
#include "TlsIdentity.hpp"
#include "discovery/Discovery.hpp"
#include "StopEvent.hpp"
#include "shared/RuntimePaths.hpp"
#include <QUuid>

#include <QCoreApplication>
#include <QDir>
#include <QLockFile>
#include <QTimer>
#include <QTcpServer>
#include <QHostAddress>
#include <stdexcept>

namespace sn {
ServerProcess::ServerProcess(QObject* parent) : QObject(parent)
{
    process_.setProcessChannelMode(QProcess::ForwardedChannels);
}

ServerProcess::~ServerProcess()
{
    if (process_.state() != QProcess::NotRunning) {
        try {
            if (stopEvent_)
                stopEvent_->signal();
        } catch (const std::exception&) {
            process_.terminate();
        }
        if (!process_.waitForFinished(1000)) {
            process_.kill();
            process_.waitForFinished(1000);
        }
    }
}

quint16 ServerProcess::availablePort(bool allowLan)
{
    QTcpServer probe;
    const auto address = allowLan ? QHostAddress::AnyIPv4 : QHostAddress::LocalHost;
    for (quint16 port = firstLanPort; port <= (allowLan ? lastLanPort : firstLanPort); ++port) {
        if (probe.listen(address, port))
            return port;
    }
    throw std::runtime_error("Không còn cổng HTTPS khả dụng. Hãy dừng phiên Host LAN khác trên máy này rồi thử lại.");
}

QByteArray ServerProcess::start(bool allowLan, quint16 port)
{
    if (process_.state() != QProcess::NotRunning)
        throw std::invalid_argument("Máy chủ đang chạy.");
    const auto applicationData = applicationDataDirectory();
    const QDir data(QDir(applicationData).filePath("server"));
    if (applicationData.isEmpty() || !QDir().mkpath(data.absolutePath()))
        throw std::runtime_error("Không tạo được thư mục máy chủ.");
    lock_ = std::make_unique<QLockFile>(data.filePath("host.lock"));
    lock_->setStaleLockTime(0);
    if (!lock_->tryLock(0)) {
        lock_.reset();
        throw std::runtime_error("Một tiến trình SecureNote khác đang quản lý máy chủ trên máy này.");
    }
    try {
        const auto certificate = data.filePath("server.pem");
        const auto key = data.filePath("server.key");
        const auto pin = ensureTlsIdentity(certificate, key);
        const auto eventName = QStringLiteral("Local\\SecureNoteStop-") + QUuid::createUuid().toString(QUuid::WithoutBraces);
        stopEvent_ = std::make_unique<StopEvent>(eventName, true);
        process_.setProgram(QCoreApplication::applicationFilePath());
        process_.setWorkingDirectory(data.absolutePath());
        QStringList arguments{"--server-only", "--listen", allowLan ? "0.0.0.0" : "127.0.0.1",
                               "--port", QString::number(port), "--certificate", certificate,
                               "--private-key", key, "--database", data.filePath("server.sqlite"),
                               "--auth-secrets", data.filePath("server-secrets.vault"),
                               "--storage", data.filePath("files"), "--stop-event", eventName};
        if (allowLan)
            arguments.append("--lan-only");
        process_.setArguments(arguments);
        process_.start();
        return pin;
    } catch (...) {
        lock_.reset();
        throw;
    }
}

void ServerProcess::stop()
{
    if (process_.state() == QProcess::NotRunning)
        return;
    try {
        if (stopEvent_)
            stopEvent_->signal();
    } catch (const std::exception&) {
        process_.terminate();
    }
    const auto stopping = process_.processId();
    QTimer::singleShot(1500, &process_, [this, stopping] {
        if (process_.state() != QProcess::NotRunning && process_.processId() == stopping)
            process_.kill();
    });
}
}
