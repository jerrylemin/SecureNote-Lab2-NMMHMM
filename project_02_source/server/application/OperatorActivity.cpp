#include "OperatorActivity.hpp"
#include "telemetry/DashboardProtocol.hpp"
#include "server/database/Database.hpp"
#include "server/database/QueryValues.hpp"
#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QMutex>
#include <QQueue>
#include <QRegularExpression>
#include <QUuid>

namespace sn::telemetry {
namespace {
thread_local Activity* current = nullptr;
QMutex mutex;
struct SessionPresence {
    QString ip;
    qint64 seen = 0;
};
QHash<QString, QHash<QString, SessionPresence>> sessions;
QHash<QString, QHash<QString, qint64>> devices;
QHash<QString, qint64> connectedAt;
QHash<QString, qint64> lastSeen;
QQueue<QString> order;
QHash<QString, QJsonObject> operations;
qint64 uploads = 0;
qint64 downloads = 0;
qint64 shares = 0;
constexpr qint64 timeout = 45000;

void prune(qint64 now)
{
    for (auto account = sessions.begin(); account != sessions.end();) {
        auto& active = account.value();
        for (auto session = active.begin(); session != active.end();) {
            if (now - session->seen > timeout)
                session = active.erase(session);
            else
                ++session;
        }
        if (active.isEmpty())
            account = sessions.erase(account);
        else
            ++account;
    }
}
}

Activity::Activity(const drogon::HttpRequestPtr& request)
    : previous_(current), peerIp_(QString::fromStdString(request->peerAddr().toIp())), started_(QDateTime::currentMSecsSinceEpoch())
{
    current = this;
    clock_.start();
    const auto& path = request->path();
    const auto method = request->method();
    if (path == "/api/v1/auth/login") action_ = QStringLiteral("Đăng nhập");
    else if (path == "/api/v1/auth/register") action_ = QStringLiteral("Đăng ký");
    else if (path == "/api/v1/auth/logout") action_ = QStringLiteral("Đăng xuất");
    else if (path == "/api/v1/auth/refresh") action_ = QStringLiteral("Khôi phục phiên");
    else if (path == "/api/v1/shares/create") action_ = QStringLiteral("Chia sẻ ghi chú");
    else if (path == "/api/v1/shares/redeem" || path == "/api/v1/shares/chunk") {
        action_ = QStringLiteral("Tải ghi chú được chia sẻ");
        completes_ = false;
    } else if (path == "/api/v1/notes" && method == drogon::Post) {
        action_ = QStringLiteral("Tải tệp lên");
        completes_ = false;
    } else if (path == "/api/v1/notes/chunk") {
        action_ = method == drogon::Get ? QStringLiteral("Tải tệp về") : QStringLiteral("Tải tệp lên");
        completes_ = false;
    } else if (path == "/api/v1/notes/metadata") {
        action_ = QStringLiteral("Cập nhật ghi chú");
    } else if (path == "/api/v1/notes/restore") {
        action_ = QStringLiteral("Khôi phục ghi chú");
    } else if (path == "/api/v1/notes/purge" || (path == "/api/v1/notes" && method == drogon::Delete)) {
        action_ = QStringLiteral("Xóa ghi chú");
    }
    if (action_.isEmpty())
        return;
    const auto supplied = QString::fromStdString(request->getHeader(correlationHeader));
    static const QRegularExpression valid(QStringLiteral(R"(\A[0-9a-f]{32}-[0-9]{1,20}\z)"));
    const auto& stages = request->getHeader(clientStepsHeader);
    if (stages.size() < 192)
        clientSteps_ = QByteArray::fromStdString(stages);
    correlation_ = valid.match(supplied).hasMatch()
        ? supplied : QUuid::createUuid().toString(QUuid::WithoutBraces);
}

Activity::~Activity() { current = previous_; }
void Activity::publicVisitor()
{
    if (current && current->account_.isEmpty())
        current->account_ = QStringLiteral("@public");
}
void Activity::identify(const QString& id) { if (current) current->account_ = id; }
void Activity::transferComplete(bool complete) { if (current) current->completes_ = complete; }
void Activity::sender(const QString& id) { if (current) current->sender_ = id; }
void Activity::recipient(const QString& id) { if (current) current->recipient_ = id; }

void Activity::presence(const QString& account, const QString& session, bool connected)
{
    if (!current)
        return;
    const auto now = QDateTime::currentMSecsSinceEpoch();
    QMutexLocker guard(&mutex);
    prune(now);
    lastSeen[account] = now;
    auto& seen = devices[account];
    seen[current->peerIp_] = now;
    if (seen.size() > 32) {
        auto oldest = seen.begin();
        for (auto it = seen.begin(); it != seen.end(); ++it) {
            if (it.value() < oldest.value())
                oldest = it;
        }
        seen.erase(oldest);
    }
    if (connected) {
        if (!sessions.contains(account))
            connectedAt[account] = now;
        sessions[account][session] = {current->peerIp_, now};
    } else if (auto it = sessions.find(account); it != sessions.end()) {
        it->remove(session);
        if (it->isEmpty())
            sessions.erase(it);
    }
}

void Activity::finish(int status, const trace::RequestTrace& observed)
{
    if (account_.isEmpty() || action_.isEmpty())
        return;
    const auto now = QDateTime::currentMSecsSinceEpoch();
    const bool ok = status >= 200 && status < 300;
    const auto key = account_ + ':' + action_ + ':' + correlation_;
    QMutexLocker guard(&mutex);
    lastSeen[account_] = now;
    auto& operation = operations[key];
    if (operation.isEmpty()) {
        order.enqueue(key);
        operation = {{"id", QUuid::createUuid().toString(QUuid::WithoutBraces)},
                     {"correlation", correlation_}, {"accountId", account_},
                     {"action", action_}, {"started", started_}};
    }
    if (!recipient_.isEmpty())
        operation["recipientId"] = recipient_;
    if (!sender_.isEmpty()) {
        operation["senderId"] = sender_;
        operation["recipientId"] = account_;
    }
    const auto previousState = operation.value("state").toInt();
    const int state = !ok || previousState == 2 ? 2 : completes_ ? 1 : previousState;
    if (state == 1 && previousState == 0) {
        if (action_ == QStringLiteral("Tải tệp lên")) ++uploads;
        else if (action_.startsWith(QStringLiteral("Tải"))) ++downloads;
        else if (action_ == QStringLiteral("Chia sẻ ghi chú")) ++shares;
    }
    operation["state"] = state;
    operation["elapsed"] = qMax<qint64>(0, started_ - operation.value("started").toInteger() + clock_.elapsed());
    operation["updated"] = now;
    operation["peerIp"] = peerIp_;
    auto steps = operation.value("steps").toArray();
    const auto append = [&](QJsonArray step) {
        if (steps.size() >= 96) {
            steps.removeAt(32);
            operation["truncated"] = true;
        }
        steps.append(std::move(step));
    };
    for (const auto& stage : clientSteps_.split(',')) {
        const auto fields = stage.split(':');
        if (fields.size() != 3)
            continue;
        bool validStep, validState, validTime;
        const auto step = fields[0].toInt(&validStep);
        const auto stageState = fields[1].toInt(&validState);
        const auto time = fields[2].toLongLong(&validTime);
        if (validStep && validState && validTime && step >= 0 && step < static_cast<int>(trace::Step::Count)
            && trace::isClientStage(static_cast<trace::Step>(step)) && stageState >= 1 && stageState <= 2
            && time >= 0 && time <= 86400000)
            append(QJsonArray{step, stageState, started_, time, false});
    }
    for (const auto& item : observed.events()) {
        append(QJsonArray{static_cast<int>(item.step), static_cast<int>(item.state),
                                item.timestamp, item.elapsed, true});
    }
    operation["steps"] = steps;
    while (order.size() > 120)
        operations.remove(order.dequeue());
}

QJsonObject snapshot(const QString& database)
{
    QList<std::pair<QString, QString>> users;
    Database db(database);
    auto query = db.prepare("SELECT id, username FROM users ORDER BY username");
    int result;
    while ((result = sqlite3_step(query.get())) == SQLITE_ROW)
        users.emplaceBack(readText(query.get(), 0), readText(query.get(), 1));
    if (result != SQLITE_DONE)
        throw std::runtime_error("Cannot read dashboard accounts");
    const auto now = QDateTime::currentMSecsSinceEpoch();
    QMutexLocker guard(&mutex);
    prune(now);
    QJsonArray accounts;
    QJsonArray history;
    QJsonArray peers;
    QHash<QString, QString> names;
    qsizetype connections = 0;
    for (const auto& [id, name] : users) {
        names.insert(id, name);
        const auto active = sessions.constFind(id);
        const auto count = active == sessions.cend() ? 0 : active->size();
        connections += count;
        accounts.append(QJsonObject{{"name", name}, {"online", count > 0},
                                     {"connected", connectedAt.value(id)}, {"last", lastSeen.value(id)}});
        QHash<QString, int> byIp;
        if (active != sessions.cend()) {
            for (const auto& session : active.value())
                ++byIp[session.ip];
        }
        const auto observed = devices.value(id);
        for (auto it = observed.cbegin(); it != observed.cend(); ++it) {
            const auto countAtIp = byIp.value(it.key());
            peers.append(QJsonObject{{"account", name}, {"ip", it.key()}, {"sessions", countAtIp},
                                     {"online", countAtIp > 0}, {"last", it.value()}});
        }
    }
    for (const auto& key : order) {
        auto item = operations.value(key);
        const auto actor = item.take("accountId").toString();
        item["account"] = actor == QStringLiteral("@public") ? QStringLiteral("Khách công khai") : names.value(actor);
        item["recipient"] = names.value(item.take("recipientId").toString());
        item["sender"] = names.value(item.take("senderId").toString());
        if (item.value("state").toInt() == 0 && now - item.value("updated").toInteger() > timeout)
            item["state"] = 2;
        history.append(item);
    }
    return {{"accounts", accounts}, {"peers", peers}, {"history", history}, {"connections", connections},
            {"online", sessions.size()}, {"uploads", uploads}, {"downloads", downloads}, {"shares", shares}};
}
}
