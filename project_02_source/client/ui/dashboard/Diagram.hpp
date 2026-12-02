#pragma once
#include "telemetry/Trace.hpp"
#include <QColor>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QListWidget>
#include <QTimer>
#include <array>

namespace sn::dashboard {
enum Node { A, B, Auth, Argon, Jwt, Aes, Dh, Hkdf, Hpke, Ed, Tls, Server, Sql, Storage, Url, Access, Count };
struct Operation { QString text; QList<Node> path; };
Operation describe(trace::Step step);
QString name(Node node);
QString detail(Node node);
QPointF position(Node node);
QColor color(trace::State state);
void append(QListWidget& log, const trace::Event& event);

class Diagram : public QGraphicsScene {
public:
    explicit Diagram(QObject* parent);
    void accept(const trace::Event& event);
    void clearActivity();
    void advance();
protected:
    void drawBackground(QPainter* painter, const QRectF& rect) override;
    void drawForeground(QPainter* painter, const QRectF& rect) override;
private:
    void connectNodes(Node from, Node to);
    struct Pulse { Node from; Node to; trace::State state; int frame; };
    QList<std::pair<Node, Node>> edges_;
    QList<Pulse> pulses_;
    std::array<QGraphicsSimpleTextItem*, Count> labels_{};
    std::array<QGraphicsRectItem*, Count> nodes_{};
};

class View : public QGraphicsView {
public:
    explicit View(Diagram* diagram);
protected:
    void wheelEvent(QWheelEvent* event) override;
};

class Monitor : public QObject {
public:
    Monitor(Diagram& diagram, QListWidget& log, QObject* parent);
    ~Monitor() override;
    void start();
    void stop();
    void pause(bool paused);
    void clear();
private:
    void consume();
    QTimer timer_;
    bool active_ = false;
    bool paused_ = false;
    QList<trace::Event> playback_;
    Diagram& diagram_;
    QListWidget& log_;
};
}
