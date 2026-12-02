#include "Diagram.hpp"
#include <QGraphicsRectItem>

namespace sn::dashboard {
QColor color(trace::State state)
{
    switch (state) {
    case trace::State::Running: return QColor("#f2c65e");
    case trace::State::Success: return QColor("#54d898");
    case trace::State::Failure: return QColor("#ff727d");
    }
    return QColor("#727e8e");
}

void Diagram::accept(const trace::Event& event)
{
    const auto path = describe(event.step).path;
    for (const auto node : path)
        nodes_[node]->setPen(QPen(color(event.state), 2));
    for (qsizetype index = 1; index < path.size(); ++index) {
        if (pulses_.size() >= 48)
            pulses_.removeFirst();
        pulses_.append({path[index-1], path[index], event.state, 0});
    }
    update();
}

void Diagram::advance()
{
    if (pulses_.isEmpty())
        return;
    for (auto& pulse : pulses_)
        ++pulse.frame;
    pulses_.removeIf([](const auto& pulse) { return pulse.frame >= 28; });
    update();
}

void Diagram::clearActivity()
{
    pulses_.clear();
    for (auto* node : nodes_)
        node->setPen(QPen(QColor("#727e8e"), 1));
    update();
}
}
