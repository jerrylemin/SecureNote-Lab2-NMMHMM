#include "Diagram.hpp"

namespace sn::dashboard {
Monitor::Monitor(Diagram& diagram, QListWidget& log, QObject* parent)
    : QObject(parent), diagram_(diagram), log_(log)
{
    timer_.setInterval(33);
    connect(&timer_, &QTimer::timeout, this, [this] {
        diagram_.advance();
        if (!playback_.isEmpty())
            diagram_.accept(playback_.takeFirst());
    });
}

Monitor::~Monitor() { stop(); }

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
    if (paused) {
        timer_.stop();
    } else {
        consume();
        timer_.start();
    }
}

void Monitor::consume()
{
    if (!active_ || paused_)
        return;
    const auto events = trace::drain();
    for (const auto& event : events) {
        if (playback_.size() == 128)
            playback_.removeFirst();
        playback_.append(event);
        append(log_, event);
    }
    if (!events.isEmpty())
        log_.scrollToBottom();
}

void Monitor::clear()
{
    trace::drain();
    playback_.clear();
    diagram_.clearActivity();
    log_.clear();
}
}
