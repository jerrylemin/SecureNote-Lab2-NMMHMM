#pragma once
#include "Diagram.hpp"
#include <QElapsedTimer>
#include <QWidget>

class QLabel;
class QPushButton;
class QListView;
class QSlider;

namespace sn::dashboard {
class ReplaySteps;

class Replay : public QWidget {
public:
    explicit Replay(Diagram& diagram, QWidget* parent);
    void load(QList<trace::Event> events, bool truncated);
    void reset();
private:
    void restart();
    void setPlaying(bool playing);
    void tick();
    void showStep(int row);
    Diagram& diagram_;
    ReplaySteps* steps_;
    QListView* list_;
    QSlider* timeline_;
    QLabel* details_;
    QLabel* count_;
    QPushButton* pause_;
    QTimer timer_;
    QElapsedTimer clock_;
    bool playing_ = false;
    int row_ = -1;
    double speed_ = 1;
    double waiting_ = 0;
};
}
