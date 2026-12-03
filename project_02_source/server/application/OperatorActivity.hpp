#pragma once
#include "telemetry/Trace.hpp"
#include <QElapsedTimer>
#include <QJsonObject>
#include <QString>
#include <drogon/drogon.h>

namespace sn::telemetry {
class Activity {
public:
    explicit Activity(const drogon::HttpRequestPtr& request);
    ~Activity();
    void finish(int status, const trace::RequestTrace& observed);
    static void publicVisitor();
    static void identify(const QString& accountId);
    static void transferComplete(bool complete);
    static void sender(const QString& accountId);
    static void recipient(const QString& accountId);
    static void presence(const QString& accountId, const QString& sessionId, bool connected);
private:
    Activity* previous_;
    QString peerIp_;
    QString account_;
    QString recipient_;
    QString sender_;
    QString action_;
    QString correlation_;
    QByteArray clientSteps_;
    QElapsedTimer clock_;
    qint64 started_;
    bool completes_ = true;
};
QJsonObject snapshot(const QString& database);
}
