#include "AccountDialogs.hpp"
#include "client/network/ApiClient.hpp"

#include <QDateTime>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QMessageBox>
#include <utility>

namespace sn {
namespace {
void post(QWidget& window, ApiClient& api, const QString& path, const QJsonObject& object, ApiClient::Finished done)
{
    api.send("POST", path, QJsonDocument(object).toJson(QJsonDocument::Compact), "application/json",
             std::move(done), &window);
}

void message(QWidget& window, const QString& text, bool success)
{
    if (success)
        QMessageBox::information(&window, QObject::tr("Bảo mật tài khoản"), text);
    else
        QMessageBox::warning(&window, QObject::tr("Bảo mật tài khoản"), text);
}
}

void changeAccountPassword(QWidget& window, ApiClient& api)
{
    bool confirmed = false;
    const auto previous = QInputDialog::getText(&window, QObject::tr("Đổi mật khẩu"),
                                                QObject::tr("Mật khẩu hiện tại"), QLineEdit::Password, {}, &confirmed);
    if (!confirmed)
        return;
    const auto replacement = QInputDialog::getText(&window, QObject::tr("Đổi mật khẩu"),
                                                    QObject::tr("Mật khẩu mới"), QLineEdit::Password, {}, &confirmed);
    if (!confirmed)
        return;
    const auto repeated = QInputDialog::getText(&window, QObject::tr("Đổi mật khẩu"),
                                                 QObject::tr("Nhập lại mật khẩu mới"), QLineEdit::Password, {}, &confirmed);
    if (!confirmed)
        return;
    if (replacement != repeated || replacement.toUtf8().size() < 12) {
        message(window, QObject::tr("Mật khẩu mới và xác nhận phải trùng nhau, tối thiểu 12 byte."), false);
        return;
    }
    post(window, api, QStringLiteral("/api/v1/auth/password"), {{"previous", previous}, {"replacement", replacement}},
         [&window, &api](int status, const QByteArray&, const QString& error) {
        if (status == 200) {
            api.setTokens({}, {});
            message(window, QObject::tr("Đã đổi mật khẩu và thu hồi các phiên đăng nhập."), true);
            window.close();
        } else {
            message(window, error, false);
        }
    });
}

void manageSessions(QWidget& window, ApiClient& api)
{
    post(window, api, QStringLiteral("/api/v1/sessions/list"), {},
         [&window, &api](int status, const QByteArray& body, const QString& error) {
        if (status != 200) {
            message(window, error, false);
            return;
        }
        QStringList choices;
        const auto sessions = QJsonDocument::fromJson(body).array();
        for (const auto& session : sessions) {
            const auto row = session.toObject();
            const auto id = row.value("id").toString();
            const auto expiry = QDateTime::fromSecsSinceEpoch(row.value("expires").toInteger()).toLocalTime();
            choices.append(QStringLiteral("%1 · %2%3").arg(id, expiry.toString("dd/MM hh:mm"),
                row.value("current").toBool() ? QObject::tr(" · phiên hiện tại") : QString{}));
        }
        if (choices.isEmpty()) {
            message(window, QObject::tr("Không có phiên hoạt động."), true);
            return;
        }
        bool selected = false;
        const auto session = QInputDialog::getItem(&window, QObject::tr("Các phiên đăng nhập"),
            QObject::tr("Chọn phiên để thu hồi, hoặc Hủy để đóng"), choices, 0, false, &selected);
        if (!selected)
            return;
        const auto index = choices.indexOf(session);
        if (index < 0)
            return;
        const auto record = sessions.at(index).toObject();
        post(window, api, QStringLiteral("/api/v1/sessions/revoke"), {{"id", record.value("id")}},
             [&window, &api, record](int revoked, const QByteArray&, const QString& problem) {
            message(window, revoked == 200 ? QObject::tr("Đã thu hồi phiên.") : problem, revoked == 200);
            if (revoked == 200 && record.value("current").toBool()) {
                api.setTokens({}, {});
                window.close();
            }
        });
    });
}
}
