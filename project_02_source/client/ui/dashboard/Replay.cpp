#include "Replay.hpp"

#include <QAbstractListModel>
#include <QLabel>
#include <QListView>
#include <QPushButton>
#include <QSlider>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <algorithm>

namespace sn::dashboard {

class ReplaySteps : public QAbstractListModel {
public:
    using QAbstractListModel::QAbstractListModel;
    int rowCount(const QModelIndex& parent = {}) const override
    {
        return parent.isValid() ? 0 : static_cast<int>(events.size());
    }

    QVariant data(const QModelIndex& index, int role) const override
    {
        if (!index.isValid() || index.row() >= events.size())
            return {};
        const auto& event = events[index.row()];
        if (role == Qt::DisplayRole)
            return QStringLiteral("%1. %2").arg(index.row() + 1).arg(eventText(event));
        if (role == Qt::ForegroundRole)
            return color(event.state);
        return {};
    }

    void replace(QList<trace::Event> replacement)
    {
        beginResetModel();
        events = std::move(replacement);
        endResetModel();
    }

    QList<trace::Event> events;
};

Replay::Replay(Diagram& diagram, QWidget* parent) : QWidget(parent), diagram_(diagram)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* controls = new QHBoxLayout;
    pause_ = new QPushButton(tr("Tạm dừng Replay"), this);
    auto* again = new QPushButton(tr("Phát lại từ đầu"), this);
    auto* speed = new QPushButton(tr("Tốc độ 1×"), this);
    speed->setToolTip(tr("Nhấn để đổi tốc độ Replay giữa 0,5×, 1×, 2× và 4×."));
    count_ = new QLabel(this);
    controls->addWidget(pause_);
    controls->addWidget(again);
    controls->addWidget(speed);
    controls->addWidget(count_, 1);
    layout->addLayout(controls);

    steps_ = new ReplaySteps(this);
    list_ = new QListView(this);
    list_->setAccessibleName(tr("Các bước Replay"));
    list_->setUniformItemSizes(true);
    list_->setModel(steps_);
    layout->addWidget(list_, 1);
    timeline_ = new QSlider(Qt::Horizontal, this);
    timeline_->setAccessibleName(tr("Timeline Replay"));
    timeline_->setRange(0, 0);
    layout->addWidget(timeline_);
    connect(timeline_, &QSlider::valueChanged, this, [this](int step) {
        if (step < steps_->rowCount() && step != row_) {
            setPlaying(false);
            diagram_.clearActivity();
            showStep(step);
        }
    });
    details_ = new QLabel(this);
    details_->setWordWrap(true);
    layout->addWidget(details_);

    connect(pause_, &QPushButton::clicked, this, [this] {
        if (!playing_ && row_ + 1 >= steps_->rowCount())
            restart();
        else
            setPlaying(!playing_);
    });
    connect(again, &QPushButton::clicked, this, [this] { restart(); });
    connect(speed, &QPushButton::clicked, this, [this, speed] {
        speed_ = speed_ == 4 ? 0.5 : speed_ * 2;
        speed->setText(tr("Tốc độ %1×").arg(speed_));
    });
    const auto inspect = [this](const QModelIndex& index) {
        if (index.isValid() && row_ != index.row()) {
            setPlaying(false);
            diagram_.clearActivity();
            showStep(index.row());
        }
    };
    connect(list_->selectionModel(), &QItemSelectionModel::currentChanged, this, inspect);
    connect(list_->selectionModel(), &QItemSelectionModel::selectionChanged, this, [inspect](const auto& selected) {
        if (!selected.indexes().isEmpty())
            inspect(selected.indexes().first());
    });
    timer_.setInterval(33);
    connect(&timer_, &QTimer::timeout, this, [this] { tick(); });
}

void Replay::load(QList<trace::Event> events, bool truncated)
{
    steps_->replace(std::move(events));
    {
        const QSignalBlocker blockTimeline(timeline_);
        timeline_->setRange(0, qMax(0, steps_->rowCount() - 1));
    }
    count_->setText(tr("%1 sự kiện%2").arg(steps_->rowCount())
        .arg(truncated ? tr(" · đã chạm giới hạn lưu") : QString{}));
    restart();
}

void Replay::reset()
{
    setPlaying(false);
    steps_->replace({});
    details_->clear();
    row_ = -1;
}

void Replay::restart()
{
    diagram_.showFlow(steps_->events);
    row_ = -1;
    waiting_ = 0;
    setPlaying(steps_->rowCount() != 0);
    if (playing_)
        showStep(0);
}

void Replay::setPlaying(bool playing)
{
    playing_ = playing;
    pause_->setText(playing ? tr("Tạm dừng Replay") : tr("Phát Replay"));
    if (playing) {
        clock_.start();
        timer_.start();
    } else {
        timer_.stop();
    }
}

void Replay::tick()
{
    const auto elapsed = static_cast<double>(clock_.restart()) * speed_;
    waiting_ -= elapsed;
    diagram_.advance(elapsed / timer_.interval());
    if (waiting_ > 0)
        return;
    if (row_ + 1 >= steps_->rowCount()) {
        setPlaying(false);
        return;
    }
    showStep(row_ + 1);
}

void Replay::showStep(int row)
{
    row_ = row;
    const QSignalBlocker blockTimeline(timeline_);
    timeline_->setValue(row);
    const auto& event = steps_->events[row];
    diagram_.accept(event);
    const auto index = steps_->index(row, 0);
    list_->setCurrentIndex(index);
    list_->scrollTo(index);
    QStringList nodes;
    for (const auto node : describe(event.step).path)
        nodes.append(name(node));
    details_->setText(tr("Bước %1/%2 · %3\n%4").arg(row + 1).arg(steps_->rowCount())
        .arg(eventText(event), nodes.join(QStringLiteral(" → "))));
    waiting_ = 940;
    if (row + 1 < steps_->rowCount()) {
        const auto& next = steps_->events[row + 1];
        waiting_ = event.server == next.server
            ? static_cast<double>(std::clamp<qint64>(next.timestamp - event.timestamp, 100, 1400)) : 180;
    }
}
}
