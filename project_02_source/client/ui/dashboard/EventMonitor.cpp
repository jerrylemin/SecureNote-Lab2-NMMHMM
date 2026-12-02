#include "Diagram.hpp"
#include "OperationHistory.hpp"

namespace sn::dashboard {
Monitor::Monitor(Diagram& diagram, OperationHistory& log, QObject* parent)
    : QObject(parent), diagram_(diagram), log_(log)
{
    timer_.setInterval(33);
    connect(&timer_, &QTimer::timeout, this, [this] {
        if (replay_)
            return;
        diagram_.advance();
        if (!playback_.isEmpty())
            diagram_.accept(playback_.takeFirst());
    });
}

Monitor::~Monitor() { stop(); }

void Monitor::setAccount(QString account) { account_ = std::move(account); }

void Monitor::start()
{
    active_ = true;
    paused_ = false;
    trace::subscribe(true, [this] {
        QMetaObject::invokeMethod(this, [this] { consume(); }, Qt::QueuedConnection);
    });
    timer_.start();
}

void Monitor::stop()
{
    active_ = false;
    timer_.stop();
    trace::subscribe(false);
}

void Monitor::pause(bool paused)
{
    paused_ = paused;
    if (!active_)
        return;
    if (!paused && !replay_)
        timer_.start();
    else
        timer_.stop();
}

void Monitor::consume()
{
    if (!active_)
        return;
    const auto events = trace::drain();
    QSet<quint64> updated;
    for (const auto& event : events) {
        if (!history_.contains(event.flow))
            flowOrder_.append(event.flow);
        auto& flow = history_[event.flow];
        if (flow.size() < 32768) {
            flow.append(event);
            ++stored_;
        } else {
            // Giữ bước kết thúc để thời lượng và trạng thái vẫn phản ánh kết quả thực.
            flow.last() = event;
            truncated_.insert(event.flow);
        }
        while (flowOrder_.size() > 400 || stored_ > 65536) {
            const auto oldest = flowOrder_.takeFirst();
            stored_ -= history_.take(oldest).size();
            truncated_.remove(oldest);
            log_.removeEntry(QString::number(oldest));
        }
        if (!replay_ && !paused_) {
            if (playback_.size() == 128)
                playback_.removeFirst();
            playback_.append(event);
        }
        updated.insert(event.flow);
    }
    for (const auto id : flowOrder_) {
        if (!updated.contains(id))
            continue;
        const auto& steps = history_[id];
        if (steps.isEmpty())
            continue;
        const auto info = trace::flowInfo(id);
        using enum trace::Step;
        if (info.action.isEmpty() && (steps.constFirst().step == Request || steps.constFirst().step == PinCheck))
            continue;
        auto state = trace::State::Running;
        const auto last = steps.constLast();
        const bool transfer = info.action.startsWith(QStringLiteral("Tải"));
        if (last.step == TransferResult || (!transfer && (last.step == Response || last.step == RecipientResponse))
            || ((last.step == Response || last.step == RecipientResponse) && last.state == trace::State::Failure))
            state = last.state;
        else if (info.action.isEmpty() && last.step == steps.constFirst().step)
            state = last.state;
        log_.updateEntry({QString::number(id), info.correlation, account_,
            info.action.isEmpty() ? describe(steps.constFirst().step).text : info.action,
            info.action == QStringLiteral("Tải ghi chú được chia sẻ") ? account_ : info.recipient,
            steps.constFirst().timestamp, qMax<qint64>(0, last.timestamp - steps.constFirst().timestamp),
            state, steps, truncated_.contains(id)});
    }
}

void Monitor::setReplay(bool replay)
{
    replay_ = replay;
    playback_.clear();
    if (replay_)
        timer_.stop();
    else if (active_ && !paused_)
        timer_.start();
}

QList<trace::Event> Monitor::flow(quint64 id) const { return history_.value(id); }
bool Monitor::truncated(quint64 id) const { return truncated_.contains(id); }

void Monitor::clear()
{
    trace::drain();
    playback_.clear();
    history_.clear();
    flowOrder_.clear();
    truncated_.clear();
    stored_ = 0;
    diagram_.clearActivity();
    log_.clear();
}
}
