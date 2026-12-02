#include "Trace.hpp"

#include <atomic>
#include <mutex>
#include <deque>
#include <QHash>

namespace sn::trace {
namespace {
std::atomic_bool listening{false};
std::mutex lock;
std::deque<Event> pending;
std::function<void()> notifyConsumer;
std::atomic<quint64> nextFlow{1};
QHash<quint64, FlowInfo> descriptions;
QHash<quint64, QByteArray> clientSteps;
QList<quint64> describedFlows;
quint64 minimumFlow = 0;
thread_local quint64 activeFlow = 0;
thread_local int muted = 0;
thread_local QVector<Event>* request = nullptr;
constexpr int capacity = 8192;
constexpr int requestCapacity = 48;

void publish(Event event)
{
    std::lock_guard guard(lock);
    if (!listening || event.flow < minimumFlow)
        return;
    if (!event.server && isClientStage(event.step) && event.state != State::Running) {
        if (!clientSteps.contains(event.flow) && clientSteps.size() >= 256)
            clientSteps.erase(clientSteps.begin());
        auto& stages = clientSteps[event.flow];
        if (stages.size() < 160)
            stages += QByteArray::number(static_cast<int>(event.step)) + ':'
                + QByteArray::number(static_cast<int>(event.state)) + ':'
                + QByteArray::number(qBound(qint64{0}, event.elapsed, qint64{86400000})) + ',';
    }
    const bool wake = pending.empty();
    if (pending.size() == capacity)
        pending.pop_front();
    pending.push_back(event);
    if (wake && notifyConsumer)
        notifyConsumer();
}
}

void subscribe(bool enabled, std::function<void()> notify)
{
    std::lock_guard guard(lock);
    listening = enabled;
    if (!enabled) {
        minimumFlow = nextFlow.load();
        descriptions.clear();
        clientSteps.clear();
        describedFlows.clear();
    }
    notifyConsumer = std::move(notify);
    pending.clear();
}

bool subscribed() { return listening.load(); }

QVector<Event> drain()
{
    std::lock_guard guard(lock);
    QVector<Event> result(pending.begin(), pending.end());
    pending.clear();
    return result;
}

void record(Step step, State state, qint64 elapsed, int progress)
{
    if (muted || (!request && !subscribed()))
        return;
    const Event event{step, state, QDateTime::currentMSecsSinceEpoch(), elapsed, request != nullptr, progress,
                      request ? 0 : activeFlow ? activeFlow : newFlow()};
    if (!request)
        publish(event);
    else if (request->size() < requestCapacity)
        request->append(event);
}

quint64 newFlow() { return nextFlow.fetch_add(1, std::memory_order_relaxed); }

void identifyFlow(quint64 flow, const QString& action, const QString& correlation, const QString& recipient)
{
    std::lock_guard guard(lock);
    if (!listening || flow < minimumFlow)
        return;
    if (!descriptions.contains(flow)) {
        if (describedFlows.size() >= 512)
            descriptions.remove(describedFlows.takeFirst());
        describedFlows.append(flow);
    }
    auto& entry = descriptions[flow];
    if (!action.isEmpty()) entry.action = action;
    if (!recipient.isEmpty()) entry.recipient = recipient;
    if (!correlation.isEmpty()) entry.correlation = correlation;
}

bool isClientStage(Step step)
{
    using enum Step;
    return step == GenerateKey || step == Encrypt || step == Decrypt || step == Seal
        || step == Open || step == Wrap || step == Unwrap || step == Sign
        || step == VerifySignature || step == ParseLink || step == PinCheck;
}

QByteArray takeClientSteps(quint64 flow)
{
    std::lock_guard guard(lock);
    return clientSteps.take(flow);
}

FlowInfo flowInfo(quint64 flow)
{
    std::lock_guard guard(lock);
    return descriptions.value(flow);
}

Flow::Flow(quint64 id) : previous_(activeFlow) { activeFlow = id; }
Flow::~Flow() { activeFlow = previous_; }

Silence::Silence() { ++muted; }
Silence::~Silence() { --muted; }

RequestTrace::RequestTrace(bool enabled) : previous_(request)
{
    request = enabled ? &events_ : nullptr;
}

RequestTrace::~RequestTrace() { request = previous_; }

QByteArray RequestTrace::serialize(bool successful) const
{
    QByteArray result;
    for (const auto& event : events_) {
        // Không tiết lộ nhánh kiểm tra tài khoản hoặc liên kết bị từ chối.
        if (!successful) {
            using enum Step;
            if (event.state != State::Failure || (event.step != Register && event.step != Login
                && event.step != Authenticate && event.step != RedeemLink && event.step != CreateLink
                && event.step != RevokeLink && event.step != CheckDownload))
                continue;
        }
        result += QByteArray::number(static_cast<int>(event.step)) + ':'
            + QByteArray::number(static_cast<int>(event.state)) + ':'
            + QByteArray::number(event.timestamp) + ':' + QByteArray::number(successful ? event.elapsed : 0) + ',';
    }
    return result;
}

void receive(QByteArrayView header)
{
    if (!subscribed() || header.size() > 4096 || header.isEmpty())
        return;
    int count = 0;
    for (const auto& row : header.toByteArray().split(',')) {
        if (++count > requestCapacity)
            break;
        const auto fields = row.split(':');
        if (fields.size() != 4)
            continue;
        bool valid[4]{};
        const auto step = fields[0].toInt(&valid[0]);
        const auto state = fields[1].toInt(&valid[1]);
        const auto timestamp = fields[2].toLongLong(&valid[2]);
        const auto elapsed = fields[3].toLongLong(&valid[3]);
        if (valid[0] && valid[1] && valid[2] && valid[3]
            && step >= 0 && step < static_cast<int>(Step::Count) && state >= 0 && state <= 2
            && timestamp > 0 && timestamp < 253402300800000LL && elapsed >= 0 && elapsed <= 86400000)
            publish({static_cast<Step>(step), static_cast<State>(state), timestamp, elapsed, true, -1, activeFlow});
    }
}

Scope::Scope(Step step)
    : step_(step), active_(!muted && (request || subscribed()))
{
    if (active_) {
        previousFlow_ = activeFlow;
        if (!request && !activeFlow)
            activeFlow = newFlow();
        start_ = std::chrono::steady_clock::now();
        record(step_, State::Running);
    }
}

qint64 Scope::elapsed() const
{
    return active_ ? std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start_).count() : 0;
}

Scope::~Scope()
{
    if (active_) {
        record(step_, failed_ || std::uncaught_exceptions() > exceptions_ ? State::Failure : State::Success, elapsed());
        activeFlow = previousFlow_;
    }
}
}
