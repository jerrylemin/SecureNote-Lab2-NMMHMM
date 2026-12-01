#include "NotesWindow.hpp"
#include "client/network/ApiClient.hpp"
#include "client/notes/NoteCodec.hpp"
#include "crypto/KeyEnvelope.hpp"

#include <QInputDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <sodium.h>
#include <stdexcept>

namespace sn {
void NotesWindow::removeNote()
{
    const auto item = selected();
    if (item.isEmpty() || QMessageBox::question(this, tr("Xóa ghi chú"), tr("Xóa ghi chú này khỏi danh sách và ngừng quyền tải?"))
        != QMessageBox::Yes)
        return;
    setBusy(true);
    api_.send("DELETE", QStringLiteral("/api/v1/notes?id=%1").arg(item.value("id").toString()),
              {}, {}, [this](int status, const QByteArray&, const QString& error) {
        setBusy(false);
        if (status == 200)
            reload();
        else
            status_->setText(error);
    }, this);
}

void NotesWindow::editMetadata(bool changeFolder)
{
    const auto item = selected();
    if (item.isEmpty())
        return;
    bool confirmed = false;
    const auto name = selectedItem()->text();
    const auto folder = selectedItem()->data(Qt::UserRole + 1).toString();
    const auto next = QInputDialog::getText(this, changeFolder ? tr("Chuyển thư mục") : tr("Đổi tên"),
        changeFolder ? tr("Tên thư mục, để trống để bỏ thư mục") : tr("Tên tệp"), QLineEdit::Normal,
        changeFolder ? folder : name, &confirmed);
    if (!confirmed)
        return;
    try {
        struct Secret {
            QByteArray bytes;
            ~Secret() { sodium_memzero(bytes.data(), static_cast<size_t>(bytes.size())); }
        };
        const Secret identity{privateKey()};
        const auto id = item.value("id").toString();
        const Secret key{unwrapKey(identity.bytes, QByteArray::fromBase64(item.value("ownerKey").toString().toLatin1()),
                                   noteContext(id))};
        const auto metadata = sealMetadata(key.bytes, id, changeFolder ? name : next, changeFolder ? next : folder);
        const QJsonObject body{{"metadata", QString::fromLatin1(metadata.toBase64())}};
        setBusy(true);
        api_.send("PUT", QStringLiteral("/api/v1/notes/metadata?id=%1").arg(id),
                  QJsonDocument(body).toJson(QJsonDocument::Compact), "application/json",
                  [this](int status, const QByteArray&, const QString& error) {
            setBusy(false);
            if (status == 200)
                reload();
            else
                status_->setText(error);
        }, this);
    } catch (const std::exception& error) {
        setBusy(false);
        status_->setText(QObject::tr(error.what()));
    }
}

void NotesWindow::restoreNote()
{
    const auto item = selected();
    if (item.isEmpty())
        return;
    setBusy(true);
    api_.send("POST", QStringLiteral("/api/v1/notes/restore?id=%1").arg(item.value("id").toString()),
              {}, {}, [this](int status, const QByteArray&, const QString& error) {
        setBusy(false);
        if (status == 200)
            reload();
        else
            status_->setText(error);
    }, this);
}

void NotesWindow::purgeNote()
{
    const auto item = selected();
    if (item.isEmpty() || !showingTrash_
        || QMessageBox::question(this, tr("Xóa vĩnh viễn"), tr("Xóa tệp mã hóa và mọi liên kết của ghi chú này?"))
            != QMessageBox::Yes)
        return;
    setBusy(true);
    api_.send("DELETE", QStringLiteral("/api/v1/notes/purge?id=%1").arg(item.value("id").toString()),
              {}, {}, [this](int status, const QByteArray&, const QString& error) {
        setBusy(false);
        if (status == 200)
            reload();
        else
            status_->setText(error);
    }, this);
}
}
