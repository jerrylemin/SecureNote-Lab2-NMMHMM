#include "NotesWindow.hpp"
#include "NotePreview.hpp"
#include "client/notes/NoteTransfer.hpp"

#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QProgressBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QUrl>
#include <algorithm>
#include <memory>
#include <stdexcept>
#include <utility>

namespace sn {
void NotesWindow::track(NoteTransfer* transfer)
{
    transfer_ = transfer;
    progress_->setVisible(transfer != nullptr);
    cancel_->setVisible(transfer != nullptr);
    if (!transfer)
        return;
    progress_->setRange(0, QSettings().value("animations", true).toBool() ? 0 : 100);
    progress_->setValue(0);
    transfer->setProgress([this](int percent) {
        progress_->setRange(0, 100);
        progress_->setValue(percent);
    });
}

void NotesWindow::upload()
{
    uploadPaths(QFileDialog::getOpenFileNames(this, tr("Chọn tệp để tải lên")));
}

void NotesWindow::uploadPaths(const QStringList& paths)
{
    if (busy_ || showingTrash_ || paths.isEmpty())
        return;
    if (paths.size() > 100) {
        status_->setText(tr("Chọn tối đa 100 tệp mỗi lần."));
        return;
    }
    uploadQueue_ = paths;
    uploadPath(uploadQueue_.takeFirst());
}

NoteTransfer* NotesWindow::prepareUpload()
{
    auto* transfer = new NoteTransfer(api_, [this](const QString& error) {
        track(nullptr);
        setBusy(false);
        if (!error.isEmpty()) {
            uploadQueue_.clear();
            status_->setText(error);
        } else if (!uploadQueue_.isEmpty()) {
            uploadPath(uploadQueue_.takeFirst());
        } else {
            reload();
        }
    }, this);
    setBusy(true);
    status_->setText(uploadQueue_.isEmpty() ? tr("Đang mã hóa và tải tệp lên…")
                                           : tr("Đang tải lên · %1 tệp đang chờ").arg(uploadQueue_.size()));
    track(transfer);
    return transfer;
}

void NotesWindow::uploadPath(const QString& path)
{
    if (busy_ || showingTrash_ || path.isEmpty())
        return;
    try {
        auto key = privateKey();
        prepareUpload()->upload(path, std::move(key));
    } catch (const std::exception& error) {
        setBusy(false);
        status_->setText(QObject::tr(error.what()));
    }
}

void NotesWindow::writeNote()
{
    bool ok = false;
    auto name = QInputDialog::getText(this, tr("Viết ghi chú"), tr("Tiêu đề"), QLineEdit::Normal, {}, &ok).trimmed();
    if (!ok || name.isEmpty())
        return;
    QInputDialog editor(this);
    editor.setWindowTitle(tr("Viết ghi chú"));
    editor.setLabelText(tr("Nội dung"));
    editor.setOption(QInputDialog::UsePlainTextEditForTextInput);
    editor.setInputMode(QInputDialog::TextInput);
    editor.setTextValue({});
    if (auto* input = editor.findChild<QPlainTextEdit*>())
        input->setAccessibleName(tr("Nội dung"));
    if (editor.exec() != QDialog::Accepted)
        return;
    const auto text = editor.textValue();
    if (!name.endsWith(".txt", Qt::CaseInsensitive))
        name += ".txt";
    try {
        auto key = privateKey();
        prepareUpload()->uploadText(name, text.toUtf8(), std::move(key));
    } catch (const std::exception& error) {
        setBusy(false);
        status_->setText(QObject::tr(error.what()));
    }
}

void NotesWindow::dragEnterEvent(QDragEnterEvent* event)
{
    const auto urls = event->mimeData()->urls();
    if (!busy_ && !showingTrash_ && !urls.isEmpty() && urls.size() <= 100
        && std::all_of(urls.cbegin(), urls.cend(), [](const QUrl& url) { return url.isLocalFile(); }))
        event->acceptProposedAction();
}

void NotesWindow::dropEvent(QDropEvent* event)
{
    const auto urls = event->mimeData()->urls();
    if (busy_ || showingTrash_ || urls.isEmpty() || urls.size() > 100
        || !std::all_of(urls.cbegin(), urls.cend(), [](const QUrl& url) { return url.isLocalFile(); }))
        return;
    QStringList paths;
    for (const auto& url : urls)
        paths.append(url.toLocalFile());
    event->acceptProposedAction();
    uploadPaths(paths);
}

void NotesWindow::download()
{
    const auto item = selected();
    if (item.isEmpty())
        return;
    const auto path = QFileDialog::getSaveFileName(this, tr("Lưu ghi chú"), selectedItem()->text());
    if (path.isEmpty())
        return;
    try {
        auto key = privateKey();
        setBusy(true);
        status_->setText(tr("Đang tải và xác thực ciphertext…"));
        auto* transfer = new NoteTransfer(api_, [this](const QString& error) {
            track(nullptr);
            setBusy(false);
            status_->setText(error.isEmpty() ? tr("Đã lưu tệp đã xác thực.") : error);
        }, this);
        track(transfer);
        transfer->download(path, item, std::move(key));
    } catch (const std::exception& error) {
        setBusy(false);
        status_->setText(QObject::tr(error.what()));
    }
}

void NotesWindow::preview()
{
    const auto item = selected();
    if (item.isEmpty())
        return;
    const auto title = selectedItem()->text();
    if (!canPreview(title)) {
        status_->setText(tr("Định dạng này có thể tải về. Xem trước hỗ trợ TXT, Markdown, PNG, JPEG và PDF."));
        return;
    }
    try {
        auto key = privateKey();
        const auto temp = std::make_shared<QTemporaryDir>();
        if (!temp->isValid())
            throw std::runtime_error("Không mở được vùng tạm để xem trước.");
        const auto path = temp->filePath("verified-preview");
        auto* transfer = new NoteTransfer(api_, [this, title, path, temp](const QString& error) {
            track(nullptr);
            setBusy(false);
            if (error.isEmpty())
                openPreview(*this, path, title, temp);
            else
                status_->setText(error);
        }, this);
        track(transfer);
        setBusy(true);
        status_->setText(tr("Đang tải bản xem trước mã hóa…"));
        transfer->download(path, item, std::move(key));
    } catch (const std::exception& error) {
        setBusy(false);
        status_->setText(QObject::tr(error.what()));
    }
}
}
