#include "NotesWindow.hpp"
#include "AccountDialogs.hpp"
#include "ShareDialogs.hpp"

#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QWidgetAction>
#include <algorithm>

namespace sn {
QMenu* NotesWindow::createNotesMenu(QPushButton& owner, QLabel& title)
{
    auto* menu = new QMenu(&owner);
    auto* rename = menu->addAction(tr("Đổi tên"), this, [this] { editMetadata(false); });
    auto* move = menu->addAction(tr("Chuyển thư mục"), this, [this] { editMetadata(true); });
    auto* details = menu->addAction(tr("Chi tiết tệp"), this, [this] { showDetails(); });
    menu->addAction(tr("Làm mới"), this, [this] { reload(); });
    connect(menu, &QMenu::aboutToShow, this, [this, rename, move, details] {
        const bool editable = !showingTrash_ && selectedItem();
        rename->setEnabled(editable);
        move->setEnabled(editable);
        details->setEnabled(selectedItem() != nullptr);
    });
    menu->addSeparator();
    auto* filters = new QWidget(menu);
    auto* form = new QFormLayout(filters);
    folders_ = new QComboBox(filters);
    folders_->setAccessibleName(tr("Thư mục"));
    folders_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    folders_->setMinimumContentsLength(17);
    order_ = new QComboBox(filters);
    order_->setAccessibleName(tr("Sắp xếp"));
    order_->addItems({tr("Mới nhất"), tr("Tên A–Z"), tr("Tên Z–A")});
    form->addRow(tr("Thư mục"), folders_);
    form->addRow(tr("Sắp xếp"), order_);
    auto* filterAction = new QWidgetAction(menu);
    filterAction->setDefaultWidget(filters);
    menu->addAction(filterAction);
    connect(folders_, &QComboBox::currentIndexChanged, this, [this] { applyFilters(); });
    connect(order_, &QComboBox::currentIndexChanged, this, [this, menu](int index) {
        menu->close();
        if (index == 0)
            reload();
        else
            notes_->sortItems(index == 1 ? Qt::AscendingOrder : Qt::DescendingOrder);
    });
    auto* grid = menu->addAction(tr("Dạng lưới"));
    grid->setCheckable(true);
    connect(grid, &QAction::toggled, this, [this](bool selected) {
        notes_->setViewMode(selected ? QListView::IconMode : QListView::ListMode);
        notes_->setIconSize(selected ? QSize(56, 56) : QSize(24, 24));
    });
    trash_ = menu->addAction(tr("Thùng rác"));
    trash_->setCheckable(true);
    connect(trash_, &QAction::toggled, this, [this, &title](bool checked) {
        showingTrash_ = checked;
        title.setText(checked ? tr("Thùng rác") : tr("Ghi chú của tôi"));
        purge_->setVisible(checked);
        remove_->setText(checked ? tr("Khôi phục") : tr("Xóa ghi chú"));
        reload();
    });
    return menu;
}

QMenu* NotesWindow::createAdvancedMenu(QPushButton& owner)
{
    auto* menu = new QMenu(&owner);
    menu->addAction(tr("Đổi mật khẩu"), this, [this] { changeAccountPassword(*this, api_); });
    menu->addAction(tr("Quản lý phiên đăng nhập"), this, [this] { manageSessions(*this, api_); });
    menu->addSeparator();
    menu->addAction(tr("Fingerprint danh tính"), this, [this] { showIdentityFingerprint(*this, vault_); });
    menu->addAction(tr("Bảo mật"), this, [this] { showSecurity(); });
    menu->addAction(tr("Hoạt động"), this, [this] { showActivity(); });
    return menu;
}

void NotesWindow::refreshFilters()
{
    const auto previous = folders_->currentData();
    const QSignalBlocker block(folders_);
    QSet<QString> available;
    for (int row = 0; row < notes_->count(); ++row) {
        const auto folder = notes_->item(row)->data(Qt::UserRole + 1).toString();
        if (!folder.isEmpty())
            available.insert(folder);
    }
    auto sorted = available.values();
    sorted.sort(Qt::CaseInsensitive);
    folders_->clear();
    folders_->addItem(tr("Tất cả thư mục"));
    folders_->addItem(tr("Không thư mục"), QString{});
    for (const auto& folder : sorted)
        folders_->addItem(folder, folder);
    folders_->setCurrentIndex((std::max)(0, folders_->findData(previous)));
    applyFilters();
}

void NotesWindow::applyFilters()
{
    const auto phrase = search_->text();
    const auto folder = folders_->currentData().toString();
    for (int row = 0; row < notes_->count(); ++row) {
        auto* item = notes_->item(row);
        item->setHidden(!item->data(Qt::UserRole + 2).toString().contains(phrase, Qt::CaseInsensitive)
                        || (folders_->currentIndex() > 0 && item->data(Qt::UserRole + 1).toString() != folder));
    }
    for (auto* item : notes_->selectedItems()) {
        if (item->isHidden())
            item->setSelected(false);
    }
}

}
