#pragma once
#include "telemetry/Trace.hpp"
#include <QHash>
#include <QWidget>

class QTreeWidget;
class QTreeWidgetItem;
class QComboBox;
class QDateTimeEdit;
class QCheckBox;
class QLineEdit;
class QPushButton;

namespace sn::dashboard {
struct HistoryEntry {
    QString id, correlation, account, action, recipient;
    qint64 started = 0;
    qint64 elapsed = 0;
    trace::State state = trace::State::Running;
    QList<trace::Event> steps;
    bool truncated = false;
    QString sender;
};

class OperationHistory : public QWidget {
public:
    explicit OperationHistory(QWidget* parent);
    void updateEntry(const HistoryEntry& entry);
    void removeEntry(const QString& id);
    void clear();
    std::function<void(const QString&)> openDetails;
private:
    void filter();
    void exportHistory(bool json);
    void updateSteps(QTreeWidgetItem*, const HistoryEntry&);
    QTreeWidget* tree_;
    QLineEdit* search_;
    QComboBox* status_;
    QComboBox* account_;
    QComboBox* action_;
    QDateTimeEdit* since_;
    QDateTimeEdit* until_;
    QCheckBox* timeFilter_;
    QPushButton* details_;
    QHash<QString, QTreeWidgetItem*> rows_;
    QHash<QString, HistoryEntry> entries_;
};
}
