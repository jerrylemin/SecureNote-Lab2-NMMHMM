#include "Diagram.hpp"

namespace sn::dashboard {
QPointF position(Node node)
{
    static constexpr std::array points{
        QPointF(110,190), QPointF(345,70), QPointF(580,100), QPointF(820,55),
        QPointF(820,145), QPointF(110,355), QPointF(110,530), QPointF(345,530),
        QPointF(345,355), QPointF(580,475), QPointF(345,190), QPointF(580,225),
        QPointF(820,245), QPointF(820,345), QPointF(580,590), QPointF(820,465)
    };
    return points[node];
}
}
