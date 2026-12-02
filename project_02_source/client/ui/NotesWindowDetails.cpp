#include "NotesWindow.hpp"
#include "client/network/ApiClient.hpp"

#include <QDialog>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QVBoxLayout>

namespace sn {
namespace {
void details(QWidget& parent, const QString& title, const QString& content)
{
    auto* window = new QDialog(&parent);
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->setWindowTitle(title);
    window->resize(620, 380);
    auto* layout = new QVBoxLayout(window);
    auto* text = new QPlainTextEdit(content, window);
    text->setReadOnly(true);
    layout->addWidget(text);
    window->open();
}
}

void NotesWindow::showOverview()
{
    qint64 size = 0;
    for (int row = 0; row < notes_->count(); ++row)
        size += notes_->item(row)->data(Qt::UserRole).toJsonObject().value("size").toInteger();
    const auto total = locale().formattedDataSize(size);
    details(*this, tr("Tổng quan"), tr("Ghi chú trong danh sách: %1\nDung lượng ciphertext: %2\nTệp đang chờ tải lên: %3")
            .arg(notes_->count()).arg(total).arg(uploadQueue_.size()));
}

void NotesWindow::showSecurity()
{
    const auto pin = QString::fromLatin1(api_.fingerprint().toHex());
    details(*this, tr("Bảo mật"), tr("HTTPS: %1\nFingerprint SHA-256: %2\n\n"
           "Nội dung: AES-256-GCM tại máy khách\n"
           "Chia sẻ riêng tư: HPKE X25519, HKDF-SHA256 và chữ ký Ed25519\n"
           "Vault: Windows DPAPI theo người dùng\n"
           "Bản sao lưu vault: Argon2id và AES-GCM").arg(api_.endpoint().toString(), pin));
}

void NotesWindow::showActivity()
{
    const auto rows = api_.activity();
    details(*this, tr("Hoạt động"), rows.isEmpty() ? tr("Chưa có yêu cầu đã hoàn tất.") : rows.join('\n'));
}

void NotesWindow::showDetails()
{
    const auto item = selected();
    if (item.isEmpty())
        return;
    const auto name = selectedItem()->data(Qt::UserRole + 2).toString();
    const auto folder = selectedItem()->data(Qt::UserRole + 1).toString();
    details(*this, tr("Chi tiết tệp"), tr("Tên: %1\nThư mục: %2\nID: %3\nDung lượng ciphertext: %4")
            .arg(name, folder.isEmpty() ? tr("Không thư mục") : folder, item.value("id").toString(),
                 locale().formattedDataSize(item.value("size").toInteger())));
}
}
