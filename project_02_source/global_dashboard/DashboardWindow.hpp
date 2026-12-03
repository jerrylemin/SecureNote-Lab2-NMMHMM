#pragma once
#include "client/ui/dashboard/OperationHistory.hpp"
#include <QJsonObject>
#include <QJsonArray>
#include <QLocalSocket>
#include <QTimer>

class QLabel;
class QTableWidget;
class QGraphicsScene;
class QDialog;
class QGraphicsView;

namespace sn::operator_ui {
class DashboardWindow : public QWidget {
public:
    explicit DashboardWindow(QString database);
protected:
    void closeEvent(QCloseEvent*) override;
private:
    void poll();
    void receive();
    void render(const QJsonObject& snapshot);
    void drawTopology(const QJsonArray& accounts);
    void replay(const QString& id);
    QString endpoint_;
    QLabel* status_;
    QLabel* counters_;
    QTableWidget* accounts_;
    QGraphicsScene* topology_;
    QGraphicsView* view_;
    dashboard::OperationHistory* history_;
    QHash<QString, dashboard::HistoryEntry> entries_;
    QHash<QString, qint64> revisions_;
    QHash<QString, qint64> pulses_;
    QJsonArray peerSnapshot_;
    QHash<QString, QString> eventPeers_;
    QTimer pollTimer_;
    QTimer animationTimer_;
    QTimer timeout_;
    QLocalSocket socket_;
    QByteArray input_;
    QDialog* replay_ = nullptr;
};
}
