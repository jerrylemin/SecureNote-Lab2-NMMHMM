#include "Dashboard.hpp"
#include "Diagram.hpp"

#include <QApplication>
#include <QCloseEvent>
#include <QGraphicsItem>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QSplitter>
#include <QVBoxLayout>

namespace sn::dashboard {
namespace {
class Window : public QWidget {
public:
    Window() : QWidget(nullptr, Qt::Window)
    {
        setAttribute(Qt::WA_QuitOnClose, false);
        setWindowTitle(tr("SecureNote · Live Dashboard"));
        setMinimumSize(380, 360);
        auto* layout = new QVBoxLayout(this);
        auto* controls = new QHBoxLayout;
        auto* pause = new QPushButton(tr("Tạm dừng"), this);
        auto* clear = new QPushButton(tr("Xóa lịch sử"), this);
        auto* fit = new QPushButton(tr("Vừa khung"), this);
        pause->setCheckable(true);
        controls->addWidget(pause);
        controls->addWidget(clear);
        controls->addWidget(fit);
        controls->addStretch();
        layout->addLayout(controls);
        auto* splitter = new QSplitter(Qt::Vertical, this);
        auto* diagram = new Diagram(this);
        view_ = new View(diagram);
        auto* log = new QListWidget(splitter);
        log->setMinimumHeight(148);
        log->setAccessibleName(tr("Nhật ký sự kiện"));
        splitter->insertWidget(0, view_);
        splitter->setStretchFactor(0, 1);
        layout->addWidget(splitter, 1);
        auto* details = new QLabel(tr("Cuộn để zoom, kéo nền để di chuyển, chọn node để xem chi tiết."), this);
        details->setWordWrap(true);
        layout->addWidget(details);
        connect(diagram, &QGraphicsScene::selectionChanged, details, [diagram, details] {
            const auto items = diagram->selectedItems();
            if (!items.isEmpty()) {
                const auto node = static_cast<Node>(items.first()->data(0).toInt());
                details->setText(name(node) + QStringLiteral(" · ") + detail(node));
            }
        });
        for (auto* item : diagram->items())
            item->setFlag(QGraphicsItem::ItemIsSelectable);
        monitor_ = new Monitor(*diagram, *log, this);
        connect(pause, &QPushButton::toggled, this, [this, pause](bool paused) {
            pause->setText(paused ? tr("Tiếp tục") : tr("Tạm dừng"));
            monitor_->pause(paused);
        });
        connect(clear, &QPushButton::clicked, monitor_, &Monitor::clear);
        connect(fit, &QPushButton::clicked, this, [this] { fitView(); });
        pause_ = pause;
    }

    void begin()
    {
        const bool wasVisible = isVisible();
        if (isMinimized())
            setWindowState(windowState() & ~Qt::WindowMinimized);
        show();
        raise();
        activateWindow();
        if (!wasVisible) {
            pause_->setChecked(false);
            monitor_->start();
            fitView();
        }
    }
protected:
    void closeEvent(QCloseEvent* event) override
    {
        monitor_->stop();
        monitor_->clear();
        QWidget::closeEvent(event);
    }
private:
    void fitView() { view_->fitInView(view_->sceneRect(), Qt::KeepAspectRatio); }
    View* view_;
    Monitor* monitor_;
    QPushButton* pause_;
};

QPointer<Window> dashboardWindow;
}

void open(QWidget& anchor)
{
    auto& dashboard = dashboardWindow;
    if (!dashboard) {
        dashboard = new Window;
        QObject::connect(qApp, &QCoreApplication::aboutToQuit, dashboard, &QObject::deleteLater);
    }
    if (!dashboard->isVisible()) {
        const auto available = anchor.screen()->availableGeometry();
        const int width = qMin(available.width() - 420,
            qMax(available.width() / 2, anchor.minimumSizeHint().width() + 24));
        const int height = qMin(780, available.height()-64);
        const int right = available.left() + width;
        const int top = available.top() + 32;
        anchor.resize(qMin(anchor.width(), width-24), qMin(anchor.height(), height));
        anchor.move(available.left()+8, top);
        dashboard->setGeometry(right+8, top, available.width()-width-24, height);
    }
    dashboard->begin();
}

void alignWithOpenDashboard(QWidget& anchor)
{
    if (!dashboardWindow || !dashboardWindow->isVisible()
        || dashboardWindow->isMaximized() || dashboardWindow->isMinimized()
        || anchor.screen() != dashboardWindow->screen())
        return;

    const auto available = anchor.screen()->availableGeometry();
    const auto frame = dashboardWindow->frameGeometry();
    const int leftWidth = frame.left() - available.left() - 28;
    if (leftWidth < anchor.minimumSizeHint().width())
        return;
    anchor.resize(qMin(anchor.width(), leftWidth), qMin(anchor.height(), frame.height() - 48));
    anchor.move(available.left()+8, qMax(available.top()+32, frame.top()+32));
}
}
