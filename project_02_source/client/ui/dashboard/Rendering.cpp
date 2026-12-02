#include "Diagram.hpp"
#include <QGraphicsItem>
#include <QPainter>
#include <QWheelEvent>
#include <cmath>

namespace sn::dashboard {
Diagram::Diagram(QObject* parent) : QGraphicsScene(parent)
{
    setSceneRect(-20, -10, 970, 670);
    for (int i = 0; i < static_cast<int>(trace::Step::Count); ++i) {
        const auto path = describe(static_cast<trace::Step>(i)).path;
        for (qsizetype index = 1; index < path.size(); ++index)
            connectNodes(path[index-1], path[index]);
    }
    for (int i = 0; i < Count; ++i) {
        const auto node = static_cast<Node>(i);
        const auto center = position(node);
        nodes_[i] = addRect(QRectF(center.x()-103, center.y()-22, 206, 44), {}, QColor("#202b3a"));
        labels_[i] = addSimpleText(name(node));
        labels_[i]->setBrush(QColor("#f1f4fa"));
        labels_[i]->setPos(center - QPointF(labels_[i]->boundingRect().width()/2, labels_[i]->boundingRect().height()/2));
        const auto hint = name(node) + '\n' + detail(node);
        nodes_[i]->setToolTip(hint);
        labels_[i]->setToolTip(hint);
        nodes_[i]->setData(0, i);
        labels_[i]->setData(0, i);
    }
    clearActivity();
}

void Diagram::drawBackground(QPainter* painter, const QRectF& rect)
{
    painter->fillRect(rect, QColor("#131a24"));
    painter->setPen(QPen(QColor("#465467"), 1.5));
    for (const auto& [from,to] : edges_) {
        if (!filtering_ || flowEdges_.contains({from, to}))
            painter->drawLine(position(from), position(to));
    }
}

void Diagram::drawForeground(QPainter* painter, const QRectF&)
{
    for (const auto& pulse : pulses_) {
        const QLineF line(position(pulse.from), position(pulse.to));
        const auto point = line.pointAt(0.32 + pulse.frame * 0.36 / 27);
        if (!items(point).isEmpty())
            continue;
        const auto axis = (line.p2() - line.p1()) / line.length();
        const QPointF side(-axis.y(), axis.x());
        painter->setPen(Qt::NoPen);
        painter->setBrush(color(pulse.state));
        painter->drawPolygon(QPolygonF{point + axis*8, point-axis*6+side*5, point-axis*6-side*5});
    }
}

View::View(Diagram* diagram) : QGraphicsView(diagram)
{
    setRenderHint(QPainter::Antialiasing);
    setDragMode(ScrollHandDrag);
    setTransformationAnchor(AnchorUnderMouse);
    setAccessibleName(tr("Sơ đồ luồng SecureNote"));
}

void View::wheelEvent(QWheelEvent* event)
{
    const auto factor = std::pow(1.15, event->angleDelta().y() / 120.0);
    const auto next = factor * transform().m11();
    if (next >= 0.2 && next <= 3.5)
        scale(factor, factor);
    event->accept();
}
}
