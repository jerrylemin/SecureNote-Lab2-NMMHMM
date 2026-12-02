#include "OperationHistory.hpp"
#include "Diagram.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QFileDialog>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QTreeWidget>
#include <QTimeZone>
#include <QVBoxLayout>

namespace sn::dashboard {
namespace {
QString stateName(trace::State state)
{
    switch (state) {
    case trace::State::Running: return QObject::tr("Đang xử lý");
    case trace::State::Success: return QObject::tr("Thành công");
    case trace::State::Failure: return QObject::tr("Thất bại");
    }
    return {};
}

QString csvField(QString text)
{
    if (!text.isEmpty() && QStringLiteral("=+-@\t\r").contains(text.front()))
        text.prepend(QChar(0x27));
    text.replace('"', QString(2, QChar('"')));
    return '"' + text + '"';
}
}

OperationHistory::OperationHistory(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* filters = new QHBoxLayout;
    search_ = new QLineEdit(this);
    search_->setPlaceholderText(tr("Tìm hoạt động, tài khoản hoặc mã"));
    search_->setClearButtonEnabled(true);
    account_ = new QComboBox(this);
    account_->addItem(tr("Mọi tài khoản"));
    action_ = new QComboBox(this);
    action_->addItem(tr("Mọi hoạt động"));
    status_ = new QComboBox(this);
    status_->addItem(tr("Mọi trạng thái"));
    for (const auto state : {trace::State::Running, trace::State::Success, trace::State::Failure})
        status_->addItem(stateName(state), static_cast<int>(state));
    filters->addWidget(search_, 1);
    filters->addWidget(account_);
    filters->addWidget(action_);
    filters->addWidget(status_);
    layout->addLayout(filters);
    auto* commands = new QHBoxLayout;
    timeFilter_ = new QCheckBox(tr("Khoảng thời gian"), this);
    since_ = new QDateTimeEdit(QDateTime::currentDateTime().addDays(-1), this);
    until_ = new QDateTimeEdit(QDateTime::currentDateTime().addDays(1), this);
    for (auto* date : {since_, until_}) {
        date->setCalendarPopup(true);
        date->setDisplayFormat(QStringLiteral("dd/MM/yyyy HH:mm"));
        date->setEnabled(false);
        connect(timeFilter_, &QCheckBox::toggled, date, &QWidget::setEnabled);
        connect(date, &QDateTimeEdit::dateTimeChanged, this, [this] { filter(); });
    }
    commands->addWidget(timeFilter_);
    commands->addWidget(since_);
    commands->addWidget(until_);
    commands->addStretch();
    auto* json = new QPushButton(tr("Xuất JSON"), this);
    auto* csv = new QPushButton(tr("Xuất CSV"), this);
    details_ = new QPushButton(tr("Chi tiết"), this);
    details_->hide();
    layout->addLayout(commands);
    auto* outputs = new QHBoxLayout;
    outputs->addWidget(json);
    outputs->addWidget(csv);
    outputs->addStretch();
    outputs->addWidget(details_);
    layout->addLayout(outputs);
    tree_ = new QTreeWidget(this);
    tree_->setAccessibleName(tr("Lịch sử hoạt động"));
    tree_->setHeaderLabels({tr("Bắt đầu"), tr("Tài khoản"), tr("Hoạt động"), tr("Người nhận"),
                            tr("Thời lượng"), tr("Trạng thái")});
    tree_->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    tree_->setUniformRowHeights(true);
    tree_->setExpandsOnDoubleClick(false);
    layout->addWidget(tree_, 1);
    connect(search_, &QLineEdit::textChanged, this, [this] { filter(); });
    connect(timeFilter_, &QCheckBox::toggled, this, [this] { filter(); });
    for (auto* combo : {account_, action_, status_})
        connect(combo, &QComboBox::currentIndexChanged, this, [this] { filter(); });
    connect(tree_, &QTreeWidget::itemSelectionChanged, this, [this] {
        details_->setVisible(!tree_->selectedItems().isEmpty());
    });
    connect(tree_, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem* item) {
        if (!item->parent())
            updateSteps(item, entries_.value(item->data(0, Qt::UserRole).toString()));
    });
    const auto open = [this](QTreeWidgetItem* item) {
        if (item && openDetails) {
            if (item->parent())
                item = item->parent();
            openDetails(item->data(0, Qt::UserRole).toString());
        }
    };
    connect(tree_, &QTreeWidget::itemDoubleClicked, this, open);
    connect(details_, &QPushButton::clicked, this, [this, open] {
        const auto selected = tree_->selectedItems();
        if (!selected.isEmpty())
            open(selected.first());
    });
    connect(json, &QPushButton::clicked, this, [this] { exportHistory(true); });
    connect(csv, &QPushButton::clicked, this, [this] { exportHistory(false); });
}

void OperationHistory::updateSteps(QTreeWidgetItem* row, const HistoryEntry& entry)
{
    qDeleteAll(row->takeChildren());
    const auto count = qMin<qsizetype>(entry.steps.size(), 12);
    for (qsizetype n = 0; n < count; ++n) {
        const auto& step = entry.steps[n];
        auto* child = new QTreeWidgetItem(row);
        child->setText(0, eventText(step));
        child->setFirstColumnSpanned(true);
    }
    if (entry.steps.size() > count || entry.truncated) {
        auto* child = new QTreeWidgetItem(row);
        child->setText(0, tr("Mở Chi tiết để xem các bước đã lưu."));
        child->setFirstColumnSpanned(true);
    }
}

void OperationHistory::updateEntry(const HistoryEntry& entry)
{
    auto* row = rows_.value(entry.id);
    if (!row) {
        row = new QTreeWidgetItem;
        tree_->insertTopLevelItem(0, row);
        rows_.insert(entry.id, row);
        row->setData(0, Qt::UserRole, entry.id);
    }
    entries_.insert(entry.id, entry);
    row->setText(0, QDateTime::fromMSecsSinceEpoch(entry.started).toString("dd/MM HH:mm:ss"));
    row->setText(1, entry.account);
    row->setText(2, entry.action);
    row->setText(3, entry.recipient);
    row->setText(4, tr("%1 ms").arg(entry.elapsed));
    row->setText(5, stateName(entry.state));
    auto hint = tr("Operation ID %1\nCorrelation ID %2").arg(entry.id, entry.correlation);
    if (!entry.sender.isEmpty())
        hint += tr("\nNgười gửi %1").arg(entry.sender);
    row->setToolTip(2, hint);
    row->setChildIndicatorPolicy(entry.steps.isEmpty() ? QTreeWidgetItem::DontShowIndicator
                                                       : QTreeWidgetItem::ShowIndicator);
    if (row->isExpanded())
        updateSteps(row, entry);
    for (const auto& [combo, value] : {std::pair{account_, entry.account}, std::pair{action_, entry.action}}) {
        if (!value.isEmpty() && combo->findText(value) < 0 && combo->count() < 401)
            combo->addItem(value);
    }
    filter();
}

void OperationHistory::removeEntry(const QString& id)
{
    entries_.remove(id);
    delete rows_.take(id);
}

void OperationHistory::clear()
{
    entries_.clear();
    rows_.clear();
    tree_->clear();
    account_->clear();
    action_->clear();
    account_->addItem(tr("Mọi tài khoản"));
    action_->addItem(tr("Mọi hoạt động"));
    details_->hide();
}

void OperationHistory::filter()
{
    const auto term = search_->text().trimmed();
    for (auto it = entries_.cbegin(); it != entries_.cend(); ++it) {
        const auto& entry = it.value();
        const auto text = entry.account + ' ' + entry.action + ' ' + entry.recipient + ' ' + entry.id + ' ' + entry.correlation;
        const bool hidden = !text.contains(term, Qt::CaseInsensitive)
          || (status_->currentIndex() > 0 && status_->currentData().toInt() != static_cast<int>(entry.state))
          || (account_->currentIndex() > 0 && account_->currentText() != entry.account)
          || (action_->currentIndex() > 0 && action_->currentText() != entry.action)
          || (timeFilter_->isChecked() && (entry.started < since_->dateTime().toMSecsSinceEpoch()
                                       || entry.started > until_->dateTime().toMSecsSinceEpoch()));
        auto* row = rows_.value(it.key());
        row->setHidden(hidden);
        if (hidden && tree_->currentItem() && (tree_->currentItem() == row || tree_->currentItem()->parent() == row))
            tree_->clearSelection();
    }
}

void OperationHistory::exportHistory(bool json)
{
    const auto path = QFileDialog::getSaveFileName(this, tr("Xuất lịch sử"),
        json ? QStringLiteral("securenote.json") : QStringLiteral("securenote.csv"),
        json ? tr("JSON (*.json)") : tr("CSV (*.csv)"));
    if (path.isEmpty())
        return;
    QJsonArray exported;
    QByteArray csv = "started,account,activity,sender,recipient,duration_ms,status,operation_id,correlation_id\r\n";
    for (int row = 0; row < tree_->topLevelItemCount(); ++row) {
        auto* item = tree_->topLevelItem(row);
        if (item->isHidden())
            continue;
        const auto entry = entries_.value(item->data(0, Qt::UserRole).toString());
        const auto start = QDateTime::fromMSecsSinceEpoch(entry.started, QTimeZone::utc()).toString(Qt::ISODateWithMs);
        if (json) {
            exported.append(QJsonObject{{"started", start}, {"account", entry.account}, {"activity", entry.action},
                                    {"sender", entry.sender}, {"recipient", entry.recipient}, {"duration_ms", entry.elapsed},
                                    {"status", stateName(entry.state)}, {"operation_id", entry.id},
                                    {"correlation_id", entry.correlation}});
        } else {
            QStringList fields{start, entry.account, entry.action, entry.sender, entry.recipient, QString::number(entry.elapsed),
                               stateName(entry.state), entry.id, entry.correlation};
            for (auto& field : fields)
                field = csvField(field);
            csv += fields.join(',').toUtf8() + "\r\n";
        }
    }
    const auto bytes = json ? QJsonDocument(exported).toJson() : csv;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        QMessageBox::warning(this, tr("Xuất lịch sử"), tr("Không ghi được tệp lịch sử."));
}
}
