#include "NotesWindow.hpp"
#include "AccountDialogs.hpp"
#include "ShareDialogs.hpp"
#include "ShareStatus.hpp"
#include "client/local_storage/IdentityVault.hpp"
#include "client/network/ApiClient.hpp"
#include "client/notes/NoteCodec.hpp"
#include "client/notes/NoteTransfer.hpp"
#include "crypto/KeyEnvelope.hpp"

#include <QCloseEvent>
#include <QComboBox>
#include <QFileInfo>
#include <QFrame>
#include <QIcon>
#include <QPixmap>
#include <QPainter>
#include <QSet>
#include <QSignalBlocker>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>
#include <algorithm>
#include <sodium.h>
#include <stdexcept>
#include <utility>

namespace sn {
namespace {
QIcon noteIcon(const QString& name, const QPalette& palette)
{
    QPixmap tile(56, 56);
    tile.fill(Qt::transparent);
    QPainter paint(&tile);
    paint.setRenderHint(QPainter::Antialiasing);
    paint.setPen(Qt::NoPen);
    paint.setBrush(palette.highlight());
    paint.drawRoundedRect(QRectF(8, 4, 40, 48), 7, 7);
    paint.setPen(palette.highlightedText().color());
    auto font = paint.font();
    font.setBold(true);
    paint.setFont(font);
    auto label = QFileInfo(name).suffix().left(4).toUpper();
    if (label.isEmpty())
        label = QObject::tr("TỆP");
    paint.drawText(tile.rect(), Qt::AlignCenter, label);
    return QIcon(tile);
}
}
NotesWindow::NotesWindow(ApiClient& api, QString vault, std::function<void()> closed, QWidget* parent)
    : QWidget(parent, Qt::Window), api_(api), vault_(std::move(vault)), closed_(std::move(closed))
{
    setWindowTitle(tr("SecureNote · Ghi chú của tôi"));
    resize(1050, 650);
    setAttribute(Qt::WA_DeleteOnClose);
    setAcceptDrops(true);
    auto* shell = new QHBoxLayout(this);
    shell->setContentsMargins(16, 16, 16, 16);
    shell->setSpacing(20);
    auto* sidebar = new QFrame(this);
    sidebar->setFrameShape(QFrame::StyledPanel);
    sidebar->setMinimumWidth(180);
    auto* navigation = new QVBoxLayout(sidebar);
    navigation->setContentsMargins(12, 12, 12, 12);
    auto* brand = new QLabel(QStringLiteral("SecureNote"), sidebar);
    auto brandFont = brand->font();
    brandFont.setBold(true);
    brandFont.setPointSize(17);
    brand->setFont(brandFont);
    navigation->addWidget(brand);
    navigation->addSpacing(12);
    shell->addWidget(sidebar);
    auto* layout = new QVBoxLayout;
    shell->addLayout(layout, 1);
    auto* title = new QLabel(tr("Ghi chú của tôi"), this);
    auto titleFont = title->font();
    titleFont.setBold(true);
    titleFont.setPointSize(22);
    title->setFont(titleFont);
    layout->addWidget(title);
    auto* filters = new QHBoxLayout;
    search_ = new QLineEdit(this);
    search_->setPlaceholderText(tr("Tìm theo tên tệp"));
    filters->addWidget(search_, 1);
    folders_ = new QComboBox(this);
    folders_->setAccessibleName(tr("Thư mục"));
    folders_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    folders_->setMinimumContentsLength(17);
    filters->addWidget(folders_);
    order_ = new QComboBox(this);
    order_->setAccessibleName(tr("Sắp xếp"));
    order_->addItems({tr("Mới nhất"), tr("Tên A–Z"), tr("Tên Z–A")});
    filters->addWidget(order_);
    auto* grid = new QPushButton(tr("Dạng lưới"), this);
    grid->setCheckable(true);
    filters->addWidget(grid);
    auto* overview = new QPushButton(tr("Tổng quan"), this);
    navigation->addWidget(overview);
    connect(overview, &QPushButton::clicked, this, [this] { showOverview(); });
    layout->addLayout(filters);
    notes_ = new QListWidget(this);
    notes_->setAccessibleName(tr("Ghi chú của tôi"));
    notes_->setResizeMode(QListView::Adjust);
    layout->addWidget(notes_, 1);
    connect(grid, &QPushButton::toggled, this, [this](bool selected) {
        notes_->setViewMode(selected ? QListView::IconMode : QListView::ListMode);
        notes_->setIconSize(selected ? QSize(56, 56) : QSize(24, 24));
    });
    connect(folders_, &QComboBox::currentIndexChanged, this, [this] { applyFilters(); });
    connect(order_, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index == 0)
            reload();
        else
            notes_->sortItems(index == 1 ? Qt::AscendingOrder : Qt::DescendingOrder);
    });

    auto* actions = new QHBoxLayout;
    write_ = new QPushButton(tr("Viết ghi chú"), this);
    upload_ = new QPushButton(tr("Tải tệp lên"), this);
    preview_ = new QPushButton(tr("Xem trước"), this);
    download_ = new QPushButton(tr("Tải về"), this);
    remove_ = new QPushButton(tr("Xóa ghi chú"), this);
    refresh_ = new QPushButton(tr("Làm mới"), this);
    rename_ = new QPushButton(tr("Đổi tên"), this);
    move_ = new QPushButton(tr("Chuyển thư mục"), this);
    trash_ = new QPushButton(tr("Thùng rác"), this);
    trash_->setCheckable(true);
    purge_ = new QPushButton(tr("Xóa vĩnh viễn"), this);
    purge_->hide();
    connect(purge_, &QPushButton::clicked, this, [this] { purgeNote(); });
    auto* owned = new QPushButton(tr("Ghi chú của tôi"), sidebar);
    navigation->addWidget(owned);
    connect(owned, &QPushButton::clicked, this, [this] {
        if (busy_)
            return;
        if (showingTrash_)
            trash_->setChecked(false);
        else
            reload();
    });
    for (auto* button : {write_, upload_, download_, preview_, rename_, move_, remove_, purge_, refresh_})
        actions->addWidget(button);
    layout->addLayout(actions);
    auto* shares = new QHBoxLayout;
    auto* share = new QPushButton(tr("Chia sẻ"), this);
    auto* open = new QPushButton(tr("Mở liên kết"), this);
    auto* revoke = new QPushButton(tr("Thu hồi liên kết"), this);
    auto* fingerprint = new QPushButton(tr("Fingerprint danh tính"), this);
    for (auto* button : {share, open, revoke, fingerprint})
        shares->addWidget(button);
    layout->addLayout(shares);

    auto* password = new QPushButton(tr("Đổi mật khẩu"), this);
    auto* sessions = new QPushButton(tr("Các phiên đăng nhập"), this);
    auto* sharedWithMe = new QPushButton(tr("Được chia sẻ với tôi"), this);
    auto* outgoing = new QPushButton(tr("Liên kết đã tạo"), this);
    navigation->addWidget(sharedWithMe);
    navigation->addWidget(outgoing);
    connect(sharedWithMe, &QPushButton::clicked, this, [this] { if (!busy_) showShares(*this, api_, true, vault_); });
    connect(outgoing, &QPushButton::clicked, this, [this] { if (!busy_) showShares(*this, api_, false, vault_); });
    auto* security = new QPushButton(tr("Bảo mật"), this);
    auto* activity = new QPushButton(tr("Hoạt động"), this);
    auto* details = new QPushButton(tr("Chi tiết tệp"), this);
    for (auto* button : {activity, security, trash_})
        navigation->addWidget(button);
    navigation->addStretch();
    navigation->addWidget(password);
    navigation->addWidget(sessions);
    actions->addWidget(details);
    connect(security, &QPushButton::clicked, this, [this] { showSecurity(); });
    connect(activity, &QPushButton::clicked, this, [this] { showActivity(); });
    connect(details, &QPushButton::clicked, this, [this] { showDetails(); });
    connect(password, &QPushButton::clicked, this, [this] { if (!busy_) changeAccountPassword(*this, api_); });
    connect(sessions, &QPushButton::clicked, this, [this] { if (!busy_) manageSessions(*this, api_); });
    connect(share, &QPushButton::clicked, this, [this] {
        const auto item = selected();
        if (!busy_ && !showingTrash_ && !item.isEmpty())
            shareNote(*this, api_, vault_, item);
    });
    connect(open, &QPushButton::clicked, this, [this] { if (!busy_) openShare(*this, api_, vault_); });
    connect(revoke, &QPushButton::clicked, this, [this] { if (!busy_) revokeShare(*this, api_); });
    connect(fingerprint, &QPushButton::clicked, this, [this] { showIdentityFingerprint(*this, vault_); });
    status_ = new QLabel(this);
    status_->setWordWrap(true);
    layout->addWidget(status_);
    auto* transferControls = new QHBoxLayout;
    progress_ = new QProgressBar(this);
    cancel_ = new QPushButton(tr("Hủy truyền"), this);
    transferControls->addWidget(progress_, 1);
    transferControls->addWidget(cancel_);
    layout->addLayout(transferControls);
    progress_->hide();
    cancel_->hide();
    connect(cancel_, &QPushButton::clicked, this, [this] {
        if (transfer_)
            transfer_->cancel();
    });
    connect(write_, &QPushButton::clicked, this, [this] { writeNote(); });
    connect(upload_, &QPushButton::clicked, this, [this] { upload(); });
    connect(preview_, &QPushButton::clicked, this, [this] { preview(); });
    connect(download_, &QPushButton::clicked, this, [this] { download(); });
    connect(rename_, &QPushButton::clicked, this, [this] { editMetadata(false); });
    connect(move_, &QPushButton::clicked, this, [this] { editMetadata(true); });
    connect(remove_, &QPushButton::clicked, this, [this] {
        if (showingTrash_)
            restoreNote();
        else
            removeNote();
    });
    connect(trash_, &QPushButton::toggled, this, [this, title](bool checked) {
        showingTrash_ = checked;
        title->setText(checked ? tr("Thùng rác") : tr("Ghi chú của tôi"));
        purge_->setVisible(checked);
        remove_->setText(checked ? tr("Khôi phục") : tr("Xóa ghi chú"));
        reload();
    });
    connect(refresh_, &QPushButton::clicked, this, [this] { reload(); });
    connect(search_, &QLineEdit::textChanged, this, [this] { applyFilters(); });
    reload();
}

void NotesWindow::setBusy(bool busy)
{
    busy_ = busy;
    order_->setEnabled(!busy);
    for (auto* button : {write_, upload_, download_, preview_, rename_, move_})
        button->setEnabled(!busy && !showingTrash_);
    for (auto* button : {remove_, refresh_, trash_, purge_})
        button->setEnabled(!busy);
}

QByteArray NotesWindow::privateKey() const
{
    auto identity = loadIdentity(vault_);
    auto agreement = identity.first(32);
    sodium_memzero(identity.data(), static_cast<size_t>(identity.size()));
    return agreement;
}

QListWidgetItem* NotesWindow::selectedItem() const
{
    const auto items = notes_->selectedItems();
    return items.size() == 1 && !items.first()->isHidden() ? items.first() : nullptr;
}

QJsonObject NotesWindow::selected() const
{
    const auto* item = selectedItem();
    return item ? item->data(Qt::UserRole).toJsonObject() : QJsonObject{};
}

void NotesWindow::reload()
{
    setBusy(true);
    status_->setText(tr("Đang tải danh sách ghi chú…"));
    const auto path = showingTrash_ ? QStringLiteral("/api/v1/notes?trash=1") : QStringLiteral("/api/v1/notes");
    api_.send("GET", path, {}, {}, [this](int status, const QByteArray& bytes,
                                                                    const QString& error) {
        setBusy(false);
        if (status != 200) {
            status_->setText(error);
            return;
        }
        notes_->clear();
        QByteArray privateKeyBytes;
        try {
            privateKeyBytes = privateKey();
            const auto entries = QJsonDocument::fromJson(bytes);
            if (!entries.isArray())
                throw std::runtime_error("Máy chủ không trả về danh sách ghi chú hợp lệ.");
            for (const auto& entry : entries.array()) {
                const auto object = entry.toObject();
                const auto id = object.value("id").toString();
                auto key = unwrapKey(privateKeyBytes, QByteArray::fromBase64(object.value("ownerKey").toString().toLatin1()),
                                     noteContext(id));
                NoteMetadata metadata;
                try {
                    metadata = readMetadata(key, id, QByteArray::fromBase64(object.value("metadata").toString().toLatin1()));
                } catch (...) {
                    sodium_memzero(key.data(), static_cast<size_t>(key.size()));
                    throw;
                }
                sodium_memzero(key.data(), static_cast<size_t>(key.size()));
                auto* item = new QListWidgetItem(noteIcon(metadata.name, palette()), metadata.name, notes_);
                item->setData(Qt::UserRole + 1, metadata.folder);
                if (!metadata.folder.isEmpty())
                    item->setToolTip(metadata.folder + '/' + metadata.name);
                item->setData(Qt::UserRole, object);
            }
            refreshFilters();
            if (order_->currentIndex() != 0)
                notes_->sortItems(order_->currentIndex() == 1 ? Qt::AscendingOrder : Qt::DescendingOrder);
            status_->setText(tr("%1 ghi chú").arg(notes_->count()));
        } catch (const std::exception& problem) {
            status_->setText(QObject::tr(problem.what()));
        }
        sodium_memzero(privateKeyBytes.data(), static_cast<size_t>(privateKeyBytes.size()));
    }, this);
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
        item->setHidden(!item->text().contains(phrase, Qt::CaseInsensitive)
                        || (folders_->currentIndex() > 0 && item->data(Qt::UserRole + 1).toString() != folder));
    }
    for (auto* item : notes_->selectedItems()) {
        if (item->isHidden())
            item->setSelected(false);
    }
}

void NotesWindow::closeEvent(QCloseEvent* event)
{
    if (busy_) {
        event->ignore();
        return;
    }
    closed_();
    QWidget::closeEvent(event);
}
}
