#pragma once

#include <QString>
#include <memory>

namespace sn {
class StopEvent {
public:
    explicit StopEvent(const QString& name, bool create);
    ~StopEvent();
    void signal();
    bool wait(unsigned milliseconds) const;

private:
    struct Event;
    std::unique_ptr<Event> event_;
};
}
