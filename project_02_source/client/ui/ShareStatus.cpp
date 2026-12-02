#include "telemetry/Trace.hpp"
#include "ShareStatus.hpp"
#include "client/local_storage/IdentityVault.hpp"
#include "client/notes/NoteCodec.hpp"
#include "client/network/ApiClient.hpp"

#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <stdexcept>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QPushButton>
#include <QStringList>

namespace sn {
namespace {
QString state(const QJsonObject& share, qint64 now)
{
    if (share.value("revoked").toBool())
        return QObject::tr("Đã thu hồi");
    if (share.value("expires").toInteger() <= now) {
        trace::record(trace::Step::ExpiredLink, trace::State::Failure);
        return QObject::tr("Đã hết hạn");
    }
    if (share.value("remaining").toInteger() <= 0)
        return QObject::tr("Đã hết lượt");
    return QObject::tr("Đang hoạt động");
}

void editShare(QWidget& window, ApiClient& api, const QJsonObject& share, const QString& vault)
{
    const auto id = share.value("id").toString();
    try {
        noteContext(id);
    } catch (const std::exception& error) {
        QMessageBox::warning(&window, QObject::tr("Quản lý liên kết"), QObject::tr(error.what()));
        return;
    }
    const auto cached = vault + QStringLiteral(".share-") + id;
    QMessageBox choices(QMessageBox::Question, QObject::tr("Quản lý liên kết"),
                        QObject::tr("Thao tác áp dụng cho liên kết %1.").arg(share.value("id").toString()),
                        QMessageBox::NoButton, &window);
    auto* revoke = choices.addButton(QObject::tr("Thu hồi"), QMessageBox::ActionRole);
    auto* remove = choices.addButton(QObject::tr("Xóa liên kết"), QMessageBox::DestructiveRole);
    QPushButton* copy = nullptr;
    if (QFileInfo::exists(cached))
        copy = choices.addButton(QObject::tr("Sao chép liên kết"), QMessageBox::ActionRole);
    choices.addButton(QMessageBox::Cancel);
    choices.exec();
    const auto* action = choices.clickedButton();
    if (copy && action == copy) {
        try {
            QApplication::clipboard()->setText(QString::fromUtf8(loadLocalSecret(cached)));
        } catch (const std::exception& error) {
            QMessageBox::warning(&window, QObject::tr("Quản lý liên kết"), QObject::tr(error.what()));
        }
        return;
    }
    if (action != revoke && action != remove)
        return;
    const auto path = action == revoke ? QStringLiteral("/api/v1/shares/revoke") : QStringLiteral("/api/v1/shares/delete");
    const QJsonObject body{{"id", share.value("id")}};
    api.send("POST", path, QJsonDocument(body).toJson(QJsonDocument::Compact), "application/json",
             [&window, cached](int status, const QByteArray&, const QString& error) {
        if (status == 200) {
            QFile::remove(cached);
            QMessageBox::information(&window, QObject::tr("Quản lý liên kết"), QObject::tr("Đã cập nhật liên kết."));
        } else {
            QMessageBox::warning(&window, QObject::tr("Quản lý liên kết"), error);
        }
    }, &window);
}
}

void showShares(QWidget& window, ApiClient& api, bool incoming, const QString& vault)
{
    const QJsonObject request{{"incoming", incoming}};
    api.send("POST", QStringLiteral("/api/v1/shares/list"), QJsonDocument(request).toJson(QJsonDocument::Compact),
             "application/json", [&window, &api, incoming, vault](int status, const QByteArray& body, const QString& error) {
        const auto title = incoming ? QObject::tr("Được chia sẻ với tôi") : QObject::tr("Liên kết đã tạo");
        if (status != 200) {
            QMessageBox::warning(&window, title, error);
            return;
        }
        const auto listing = QJsonDocument::fromJson(body).object();
        const auto items = listing.value("items").toArray();
        QStringList rows;
        for (const auto& item : items) {
            const auto share = item.toObject();
            const auto expiry = QDateTime::fromSecsSinceEpoch(share.value("expires").toInteger()).toLocalTime();
            const auto peer = share.value("peer").toString();
            rows.append(QObject::tr("%1 · %2 · %3 lượt · %4 · %5")
                        .arg(peer.isEmpty() ? QObject::tr("Công khai") : peer,
                             state(share, listing.value("now").toInteger()),
                             QString::number(share.value("remaining").toInteger()), expiry.toString("dd/MM hh:mm"),
                             share.value("id").toString()));
        }
        if (rows.isEmpty()) {
            QMessageBox::information(&window, title, QObject::tr("Chưa có liên kết."));
            return;
        }
        bool chosen = false;
        const auto row = QInputDialog::getItem(&window, title,
                         incoming ? QObject::tr("Dùng liên kết từ người gửi để giải mã.")
                                  : QObject::tr("Chọn liên kết để quản lý."),
                         rows, 0, false, &chosen);
        if (chosen && !incoming && rows.contains(row))
            editShare(window, api, items.at(rows.indexOf(row)).toObject(), vault);
    }, &window);
}
}
