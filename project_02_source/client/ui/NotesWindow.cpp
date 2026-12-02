#include "dashboard/Dashboard.hpp"
#include <QLocale>
#include "NotesWindow.hpp"
#include "ShareDialogs.hpp"
#include "ShareStatus.hpp"
#include "client/local_storage/IdentityVault.hpp"
#include "client/network/ApiClient.hpp"
#include "client/notes/NoteCodec.hpp"
#include "client/notes/NoteTransfer.hpp"
#include "crypto/KeyEnvelope.hpp"

#include <QAction>
#include <QCloseEvent>
#include <QComboBox>
#include <QFileInfo>
#include <QFrame>
#include <QIcon>
#include <QPixmap>
#include <QPainter>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>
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
NotesWindow::NotesWindow(ApiClient& api, QString vault, QString username, std::function<void()> closed, QWidget* parent)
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
    sidebar->setObjectName(QStringLiteral("notesNavigation"));
    sidebar->setMinimumWidth(180);
    auto* navigation = new QVBoxLayout(sidebar);
    navigation->setContentsMargins(14, 16, 14, 16);
    navigation->setSpacing(10);
    auto* brand = new QLabel(QStringLiteral("SecureNote"), sidebar);
    auto brandFont = brand->font();
    brandFont.setBold(true);
    brandFont.setPointSize(17);
    brand->setFont(brandFont);
    navigation->addWidget(brand);
    auto* signedIn = new QLabel(tr("Tài khoản: %1").arg(username), sidebar);
    signedIn->setTextFormat(Qt::PlainText);
    signedIn->setWordWrap(true);
    navigation->addWidget(signedIn);
    if (parent) {
        auto* connection = new QPushButton(tr("Hiện/ẩn cửa sổ kết nối"), sidebar);
        navigation->addWidget(connection);
        connect(connection, &QPushButton::clicked, parent, [parent] {
            parent->setVisible(!parent->isVisible());
            if (parent->isVisible())
                parent->raise();
        });
    }
    navigation->addSpacing(12);
    shell->addWidget(sidebar);
    auto* layout = new QVBoxLayout;
    shell->addLayout(layout, 1);
    layout->setSpacing(12);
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
    search_->setClearButtonEnabled(true);
    search_->setAccessibleName(tr("Tìm ghi chú"));
    options_ = new QPushButton(tr("Tùy chọn ghi chú"), this);
    filters->addWidget(options_);
    auto* overview = new QPushButton(tr("Tổng quan"), this);
    navigation->addWidget(overview);
    connect(overview, &QPushButton::clicked, this, [this] { showOverview(); });
    layout->addLayout(filters);
    notes_ = new QListWidget(this);
    notes_->setAccessibleName(tr("Ghi chú của tôi"));
    notes_->setResizeMode(QListView::Adjust);
    layout->addWidget(notes_, 1);
    auto* actions = new QHBoxLayout;
    write_ = new QPushButton(tr("Viết ghi chú"), this);
    upload_ = new QPushButton(tr("Tải tệp lên"), this);
    preview_ = new QPushButton(tr("Xem trước"), this);
    download_ = new QPushButton(tr("Tải về"), this);
    remove_ = new QPushButton(tr("Xóa ghi chú"), this);
    purge_ = new QPushButton(tr("Xóa vĩnh viễn"), this);
    purge_->hide();
    connect(purge_, &QPushButton::clicked, this, [this] { purgeNote(); });
    options_->setMenu(createNotesMenu(*options_, *title));
    upload_->setProperty("primary", true);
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
    for (auto* button : {upload_, write_, download_, preview_})
        actions->addWidget(button);
    actions->addStretch();
    actions->addWidget(remove_);
    actions->addWidget(purge_);
    auto* shares = new QHBoxLayout;
    auto* share = new QPushButton(tr("Tạo liên kết chia sẻ"), this);
    auto* open = new QPushButton(tr("Mở liên kết tạm thời"), this);
    auto* revoke = new QPushButton(tr("Thu hồi liên kết"), this);
    for (auto* button : {share, open, revoke})
        shares->addWidget(button);
    shares->addStretch();
    layout->insertLayout(2, actions);
    layout->insertLayout(3, shares);

    auto* sharedWithMe = new QPushButton(tr("Được chia sẻ với tôi"), this);
    auto* outgoing = new QPushButton(tr("Liên kết đã tạo"), this);
    navigation->addWidget(sharedWithMe);
    navigation->addWidget(outgoing);
    connect(sharedWithMe, &QPushButton::clicked, this, [this] { if (!busy_) showShares(*this, api_, true, vault_); });
    connect(outgoing, &QPushButton::clicked, this, [this] { if (!busy_) showShares(*this, api_, false, vault_); });
    auto* dashboardButton = new QPushButton(tr("Live Dashboard"), this);
    logout_ = new QPushButton(tr("Đăng xuất"), this);
    navigation->addWidget(dashboardButton);
    navigation->addStretch();
    navigation->addWidget(logout_);
    connect(dashboardButton, &QPushButton::clicked, this, [this, username] { dashboard::open(*this, username); });
    connect(logout_, &QPushButton::clicked, this, &QWidget::close);
    advanced_ = new QPushButton(tr("Cài đặt nâng cao"), sidebar);
    advanced_->setMenu(createAdvancedMenu(*advanced_));
    navigation->addWidget(advanced_);
    connect(share, &QPushButton::clicked, this, [this] {
        const auto item = selected();
        if (!busy_ && !showingTrash_ && !item.isEmpty())
            shareNote(*this, api_, vault_, item);
    });
    connect(open, &QPushButton::clicked, this, [this] { if (!busy_) openShare(*this, api_, vault_); });
    connect(revoke, &QPushButton::clicked, this, [this] { if (!busy_) revokeShare(*this, api_); });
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
    connect(remove_, &QPushButton::clicked, this, [this] {
        if (showingTrash_)
            restoreNote();
        else
            removeNote();
    });
    connect(search_, &QLineEdit::textChanged, this, [this] { applyFilters(); });
    reload();
}

void NotesWindow::setBusy(bool busy)
{
    busy_ = busy;
    for (auto* button : {write_, upload_, download_, preview_})
        button->setEnabled(!busy && !showingTrash_);
    for (auto* button : {remove_, options_, advanced_, purge_, logout_})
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
                auto* item = new QListWidgetItem(noteIcon(metadata.name, palette()), tr("%1\nBản mã %2 · Đã mã hóa AES-256-GCM")
                    .arg(metadata.name, QLocale().formattedDataSize(object.value("size").toInteger())), notes_);
                item->setData(Qt::UserRole + 2, metadata.name);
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

void NotesWindow::closeEvent(QCloseEvent* event)
{
    if (busy_) {
        event->ignore();
        return;
    }
    dashboard::closePersonal();
    closed_();
    QWidget::closeEvent(event);
}
}
