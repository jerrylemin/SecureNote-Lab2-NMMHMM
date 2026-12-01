#include "NotePreview.hpp"
#include "PdfPreview.hpp"
#include "WindowsImage.hpp"

#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QPixmap>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QThread>
#include <QVBoxLayout>
#include <memory>
#include <stdexcept>

namespace sn {
namespace {
const QStringList supported{"txt", "md", "markdown", "png", "jpg", "jpeg", "pdf"};

void showImage(QVBoxLayout* layout, const QImage& image, QWidget* owner)
{
    if (image.isNull()) {
        layout->addWidget(new QLabel(QObject::tr("Không dựng được ảnh xem trước."), owner));
        return;
    }
    auto* view = new QScrollArea(owner);
    auto* label = new QLabel(view);
    label->setAlignment(Qt::AlignCenter);
    label->setPixmap(QPixmap::fromImage(image));
    view->setWidget(label);
    view->setWidgetResizable(true);
    layout->addWidget(view);
}

void previewText(QVBoxLayout* layout, const QString& source, QWidget* owner)
{
    QFile file(source);
    if (!file.open(QIODevice::ReadOnly))
        throw std::runtime_error("Không đọc được bản xem trước.");
    auto* text = new QPlainTextEdit(owner);
    text->setPlainText(QString::fromUtf8(file.read(1024 * 1024)));
    text->setReadOnly(true);
    layout->addWidget(text);
    if (!file.atEnd())
        layout->addWidget(new QLabel(QObject::tr("Hiển thị 1 MiB đầu tiên."), owner));
}
}

bool canPreview(const QString& filename)
{
    return supported.contains(QFileInfo(filename).suffix(), Qt::CaseInsensitive);
}

void openPreview(QWidget& parent, const QString& source, const QString& displayName, std::shared_ptr<QTemporaryDir> storage)
{
    auto* window = new QDialog(&parent);
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->setWindowTitle(displayName);
    window->resize(740, 620);
    auto* layout = new QVBoxLayout(window);
    try {
        const auto extension = QFileInfo(displayName).suffix().toLower();
        if (extension == "txt" || extension == "md" || extension == "markdown") {
            previewText(layout, source, window);
        } else {
            const bool pdf = extension == "pdf";
            auto* pending = new QLabel(pdf ? QObject::tr("Đang dựng trang đầu PDF…")
                                           : QObject::tr("Đang đọc ảnh…"), window);
            layout->addWidget(pending);
            auto image = std::make_shared<QImage>();
            auto error = std::make_shared<QString>();
            auto* worker = QThread::create([image, error, source, storage, pdf] {
                try {
                    *image = pdf ? renderPdfPage(QDir::toNativeSeparators(source), 0)
                                 : decodeWindowsImage(QDir::toNativeSeparators(source));
                } catch (const std::exception& failure) {
                    *error = QObject::tr(failure.what());
                }
            });
            worker->setParent(window);
            QObject::connect(worker, &QThread::finished, window, [image, error, pending, layout, window, worker] {
                worker->deleteLater();
                if (error->isEmpty()) {
                    pending->deleteLater();
                    showImage(layout, *image, window);
                } else {
                    pending->setText(*error);
                }
            });
            worker->start();
        }
        window->open();
    } catch (const std::exception& error) {
        window->deleteLater();
        QMessageBox::warning(&parent, QObject::tr("Xem trước"), QObject::tr(error.what()));
    }
}
}
