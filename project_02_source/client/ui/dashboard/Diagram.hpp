#pragma once
#include "telemetry/Trace.hpp"
#include <QColor>
#include <QHash>
#include <QSet>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QListWidget>
#include <QTimer>
#include <array>

namespace sn::dashboard {
class OperationHistory;
enum Node { A, B, Auth, Argon, Jwt, Aes, Dh, Hkdf, Hpke, Ed, Tls, Server, Sql, Storage, Url, Access, Count };
struct Operation { QString text; QList<Node> path; };
Operation describe(trace::Step step);
QString name(Node node);
QString detail(Node node);
QPointF position(Node node);
QColor color(trace::State state);
QString eventText(const trace::Event& event);

class Diagram : public QGraphicsScene {
public:
    explicit Diagram(QObject* parent);
    void accept(const trace::Event& event);
    void clearActivity();
    void showFlow(const QList<trace::Event>& events);
    void showLive();
    void advance(double frames = 1);
protected:
    void drawBackground(QPainter* painter, const QRectF& rect) override;
    void drawForeground(QPainter* painter, const QRectF& rect) override;
private:
    void connectNodes(Node from, Node to);
    struct Pulse { Node from; Node to; trace::State state; double frame; };
    QList<std::pair<Node, Node>> edges_;
    QList<Pulse> pulses_;
    QSet<std::pair<Node, Node>> flowEdges_;
    bool filtering_ = false;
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
    Monitor(Diagram& diagram, OperationHistory& log, QObject* parent);
    void setAccount(QString account);
    ~Monitor() override;
    void start();
    void stop();
    void pause(bool paused);
    void clear();
    void setReplay(bool replay);
    QList<trace::Event> flow(quint64 id) const;
    bool truncated(quint64 id) const;
private:
    void consume();
    QTimer timer_;
    bool active_ = false;
    bool paused_ = false;
    bool replay_ = false;
    QHash<quint64, QList<trace::Event>> history_;
    QList<quint64> flowOrder_;
    QSet<quint64> truncated_;
    qsizetype stored_ = 0;
    QList<trace::Event> playback_;
    Diagram& diagram_;
    OperationHistory& log_;
    QString account_;
};
}
