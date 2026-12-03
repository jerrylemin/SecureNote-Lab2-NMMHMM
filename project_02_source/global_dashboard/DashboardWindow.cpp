#include "DashboardWindow.hpp"
#include "client/ui/dashboard/Diagram.hpp"
#include "client/ui/dashboard/Replay.hpp"
#include "telemetry/DashboardProtocol.hpp"
#include <QCloseEvent>
#include <QDialog>
#include <QGraphicsItem>
#include <QGraphicsView>
#include <QHeaderView>
#include <QJsonDocument>
#include <QLabel>
#include <QTableWidget>
#include <QTabWidget>
#include <QVBoxLayout>
#include <cmath>

namespace sn::operator_ui {
namespace {
QString displayTime(qint64 timestamp)
{
    return timestamp ? QDateTime::fromMSecsSinceEpoch(timestamp).toString("dd/MM/yyyy HH:mm:ss")
                     : QStringLiteral("—");
}
}
DashboardWindow::DashboardWindow(QString database) : endpoint_(telemetry::pipeName(database))
{
    setWindowTitle(tr("SecureNote · Global Live Dashboard"));
    resize(1100, 760);
    auto* layout = new QVBoxLayout(this);
    status_ = new QLabel(tr("Đang kết nối với máy chủ cục bộ…"), this);
    status_->setTextFormat(Qt::PlainText);
    counters_ = new QLabel(this);
    layout->addWidget(status_);
    layout->addWidget(counters_);
    auto* tabs = new QTabWidget(this);
    auto* overview = new QWidget(tabs);
    auto* overviewLayout = new QVBoxLayout(overview);
    accounts_ = new QTableWidget(0, 5, overview);
    accounts_->setAccessibleName(tr("Máy tính có phiên SecureNote"));
    accounts_->setHorizontalHeaderLabels({tr("IP quan sát được"), tr("Tài khoản"), tr("Trạng thái"), tr("Phiên đang hoạt động"), tr("Lần cuối thấy")});
    accounts_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    accounts_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    overviewLayout->addWidget(accounts_, 1);
    topology_ = new QGraphicsScene(this);
    view_ = new QGraphicsView(topology_, overview);
    view_->setRenderHint(QPainter::Antialiasing);
    overviewLayout->addWidget(view_, 2);
    tabs->addTab(overview, tr("Toàn hệ thống"));
    history_ = new dashboard::OperationHistory(tabs);
    history_->openDetails = [this](const QString& id) { replay(id); };
    tabs->addTab(history_, tr("Lịch sử hoạt động"));
    layout->addWidget(tabs, 1);

    socket_.setReadBufferSize(telemetry::maxSnapshot + 1);
    connect(&socket_, &QLocalSocket::readyRead, this, &DashboardWindow::receive);
    connect(&socket_, &QLocalSocket::errorOccurred, this, [this] {
        timeout_.stop();
        status_->setText(tr("Không kết nối được IPC. Kiểm tra máy chủ và tài khoản Windows vận hành."));
    });
    timeout_.setSingleShot(true);
    connect(&timeout_, &QTimer::timeout, this, [this] {
        socket_.abort();
        status_->setText(tr("Máy chủ cục bộ không phản hồi."));
    });
    connect(&pollTimer_, &QTimer::timeout, this, &DashboardWindow::poll);
    pollTimer_.start(1000);
    connect(&animationTimer_, &QTimer::timeout, this, [this, tabs, overview] {
        if (tabs->currentWidget() == overview && !pulses_.isEmpty())
            drawTopology(peerSnapshot_);
    });
    animationTimer_.start(80);
    QTimer::singleShot(0, this, &DashboardWindow::poll);
}

void DashboardWindow::poll()
{
    if (socket_.state() != QLocalSocket::UnconnectedState)
        return;
    input_.clear();
    timeout_.start(2500);
    socket_.connectToServer(endpoint_, QIODevice::ReadOnly);
}

void DashboardWindow::receive()
{
    input_.append(socket_.readAll());
    if (input_.size() > telemetry::maxSnapshot + 1) {
        socket_.abort();
        return;
    }
    if (!input_.endsWith('\n'))
        return;
    timeout_.stop();
    socket_.disconnectFromServer();
    const auto object = QJsonDocument::fromJson(input_).object();
    if (!object.contains("accounts") || !object.contains("history")) {
        status_->setText(tr("Dữ liệu IPC không hợp lệ hoặc vượt giới hạn."));
        return;
    }
    render(object);
}

void DashboardWindow::render(const QJsonObject& snapshot)
{
    status_->setText(tr("Đã kết nối IPC cục bộ · %1").arg(QTime::currentTime().toString("HH:mm:ss")));
    counters_->setText(tr("Online %1   |   Kết nối %2   |   Tải lên %3   |   Tải xuống %4   |   Chia sẻ %5")
        .arg(snapshot.value("online").toInteger()).arg(snapshot.value("connections").toInteger())
        .arg(snapshot.value("uploads").toInteger()).arg(snapshot.value("downloads").toInteger())
        .arg(snapshot.value("shares").toInteger()));
    const auto users = snapshot.value("peers").toArray();
    if (users != peerSnapshot_ || accounts_->rowCount() == 0) {
        peerSnapshot_ = users;
        accounts_->setRowCount(static_cast<int>(users.size()));
        for (int i = 0; i < users.size(); ++i) {
            const auto user = users[i].toObject();
            const QStringList values{user.value("ip").toString(), user.value("account").toString(),
                                     user.value("online").toBool() ? tr("Online") : tr("Offline"),
                                     QString::number(user.value("sessions").toInt()),
                                     displayTime(user.value("last").toInteger())};
            for (int col = 0; col < values.size(); ++col)
                accounts_->setItem(i, col, new QTableWidgetItem(values[col]));
        }
        drawTopology(users);
    }
    QSet<QString> current;
    for (const auto& value : snapshot.value("history").toArray()) {
        const auto row = value.toObject();
        const auto id = row.value("id").toString();
        const auto updated = row.value("updated").toInteger();
        const auto state = static_cast<trace::State>(row.value("state").toInt());
        current.insert(id);
        if (revisions_.value(id) == updated && entries_.value(id).state == state)
            continue;
        dashboard::HistoryEntry entry{id, row.value("correlation").toString(), row.value("account").toString(),
            row.value("action").toString(), row.value("recipient").toString(), row.value("started").toInteger(),
            row.value("elapsed").toInteger(), state, {}, row.value("truncated").toBool(), row.value("sender").toString()};
        for (const auto& step : row.value("steps").toArray()) {
            const auto fields = step.toArray();
            if (fields.size() != 5 || fields[0].toInt(-1) < 0
                || fields[0].toInt() >= static_cast<int>(trace::Step::Count)
                || fields[1].toInt(-1) < 0 || fields[1].toInt() > 2)
                continue;
            entry.steps.append({static_cast<trace::Step>(fields[0].toInt()),
                                static_cast<trace::State>(fields[1].toInt()),
                                fields[2].toInteger(), fields[3].toInteger(), fields[4].toBool()});
        }
        history_->updateEntry(entry);
        entries_.insert(id, entry);
        eventPeers_[id] = row.value("peerIp").toString();
        if (QDateTime::currentMSecsSinceEpoch() - updated < 2500 && revisions_.value(id) != updated) {
            const auto ip = eventPeers_.value(id);
            if (!ip.isEmpty())
                pulses_[ip + QChar(31) + entry.account] = updated;
            for (const auto& step : entry.steps) {
                if (step.step == trace::Step::Database)
                    pulses_[QStringLiteral("database")] = updated;
                if (step.step == trace::Step::PasswordHash || step.step == trace::Step::PasswordCheck
                    || step.step == trace::Step::IssueToken || step.step == trace::Step::VerifyToken)
                    pulses_[QStringLiteral("crypto")] = updated;
            }
        }
        revisions_[id] = updated;
    }
    for (const auto& id : entries_.keys()) {
        if (!current.contains(id)) {
            history_->removeEntry(id);
            entries_.remove(id);
            revisions_.remove(id);
            eventPeers_.remove(id);
        }
    }
}

void DashboardWindow::drawTopology(const QJsonArray& users)
{
    const auto now = QDateTime::currentMSecsSinceEpoch();
    for (auto it = pulses_.begin(); it != pulses_.end();) {
        if (now - it.value() >= 2400)
            it = pulses_.erase(it);
        else
            ++it;
    }
    topology_->clear();
    const QPointF server(510, 100);
    const auto edge = [this, now](QPointF from, QPointF to, const QString& account, bool active) {
        topology_->addLine(QLineF(from, to), QPen(active ? QColor("#5a819d") : QColor("#444e60"), 2));
        if (pulses_.contains(account)) {
            const double progress = std::fmod(qMax<qint64>(0, now - pulses_.value(account)), 800.0) / 800;
            const auto pos = from + (to - from) * progress;
            topology_->addEllipse(QRectF(pos - QPointF(5, 5), QSizeF(10, 10)),
                                  Qt::NoPen, QBrush(QColor("#54d9ff")));
        }
    };
    const auto node = [this](QPointF center, const QString& label, bool active) {
        const QRectF box(center - QPointF(80, 16), QSizeF(160, 32));
        topology_->addRect(box, QPen(QColor("#6087a0")), QBrush(active ? QColor("#22485b") : QColor("#293142")));
        auto* text = topology_->addSimpleText(QFontMetrics(QFont{}).elidedText(label, Qt::ElideRight, 154));
        text->setBrush(QColor("#e9f0fa"));
        text->setPos(center.x() - text->boundingRect().width() / 2, center.y() - text->boundingRect().height() / 2);
        text->setToolTip(label);
    };
    const QPointF database(270, 42), crypto(750, 42);
    edge(server, database, QStringLiteral("database"), true);
    edge(server, crypto, QStringLiteral("crypto"), true);
    for (int i = 0; i < users.size(); ++i) {
        const auto user = users[i].toObject();
        const auto peer = user.value("ip").toString() + QChar(31) + user.value("account").toString();
        const QPointF center(90 + (i % 6) * 168, 185 + (i / 6) * 52);
        edge(center, server, peer, user.value("online").toBool());
    }
    for (int i = 0; i < users.size(); ++i) {
        const auto user = users[i].toObject();
        node(QPointF(90 + (i % 6) * 168, 185 + (i / 6) * 52),
             user.value("ip").toString() + QStringLiteral(" · ") + user.value("account").toString(),
             user.value("online").toBool());
    }
    node(server, tr("Máy chủ"), true);
    node(database, tr("Cơ sở dữ liệu"), true);
    node(crypto, tr("Module mật mã"), true);
    topology_->setSceneRect(0, 0, 1020, qMax(230, 220 + static_cast<int>(users.size() / 6) * 52));
}

void DashboardWindow::replay(const QString& id)
{
    const auto entry = entries_.value(id);
    if (entry.steps.isEmpty())
        return;
    if (replay_)
        replay_->close();
    replay_ = new QDialog(this);
    replay_->setAttribute(Qt::WA_DeleteOnClose);
    replay_->setWindowTitle(entry.account + " · " + entry.action);
    const auto from = entry.sender.isEmpty() ? entry.account : entry.sender;
    const auto participants = entry.recipient.isEmpty() ? from : from + QStringLiteral(" → ") + entry.recipient;
    replay_->resize(900, 640);
    auto* layout = new QVBoxLayout(replay_);
    auto* participantsLabel = new QLabel(participants, replay_);
    participantsLabel->setTextFormat(Qt::PlainText);
    layout->addWidget(participantsLabel);
    const auto peer = eventPeers_.value(id);
    if (!peer.isEmpty())
        layout->addWidget(new QLabel(tr("IP của client thực hiện yêu cầu · %1").arg(peer), replay_));
    auto* diagram = new dashboard::Diagram(replay_);
    auto* view = new dashboard::View(diagram);
    auto* playback = new dashboard::Replay(*diagram, replay_);
    auto* detail = new QLabel(replay_);
    detail->setWordWrap(true);
    for (auto* item : diagram->items())
        item->setFlag(QGraphicsItem::ItemIsSelectable);
    connect(diagram, &QGraphicsScene::selectionChanged, detail, [diagram, detail] {
        if (!diagram->selectedItems().isEmpty()) {
            const auto node = static_cast<dashboard::Node>(diagram->selectedItems().first()->data(0).toInt());
            detail->setText(dashboard::name(node) + " · " + dashboard::detail(node));
        }
    });
    connect(replay_, &QDialog::finished, playback, &dashboard::Replay::reset);
    connect(replay_, &QDialog::finished, this, [this] { replay_ = nullptr; });
    layout->addWidget(view, 2);
    layout->addWidget(playback, 1);
    layout->addWidget(detail);
    replay_->show();
    view->fitInView(diagram->sceneRect(), Qt::KeepAspectRatio);
    playback->load(entry.steps, entry.truncated);
}

void DashboardWindow::closeEvent(QCloseEvent* event)
{
    pollTimer_.stop();
    animationTimer_.stop();
    timeout_.stop();
    socket_.abort();
    if (replay_)
        replay_->close();
    QWidget::closeEvent(event);
}
}
