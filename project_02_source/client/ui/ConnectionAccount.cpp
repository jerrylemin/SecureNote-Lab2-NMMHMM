#include "dashboard/Dashboard.hpp"
#include <QAction>
#include "ConnectionWindow.hpp"
#include "NotesWindow.hpp"
#include "client/local_storage/IdentityVault.hpp"
#include "client/local_storage/VaultBackup.hpp"
#include "client/network/ApiClient.hpp"
#include "crypto/AesGcm.hpp"
#include "crypto/EnvelopeSignature.hpp"
#include "crypto/KeyEnvelope.hpp"
#include "shared/RuntimePaths.hpp"

#include <QFile>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QUrl>
#include <sodium.h>
#include <stdexcept>

namespace sn {
QByteArray ConnectionWindow::verifiedPin() const
{
    const auto text = fingerprint_->text().trimmed().remove(':').toLatin1().toLower();
    const auto pin = QByteArray::fromHex(text);
    if (pin.size() != 32 || pin.toHex() != text)
        throw std::invalid_argument("Fingerprint phải có đúng 64 chữ số hex.");
    return pin;
}

QString ConnectionWindow::vaultPath(const QByteArray& pin, const QString& username) const
{
    static const QRegularExpression validUser(QStringLiteral("\\A[a-z0-9_.-]{3,48}\\z"));
    if (!validUser.match(username).hasMatch())
        throw std::invalid_argument("Tên đăng nhập cần 3–48 ký tự hợp lệ.");
    const auto directory = applicationDataDirectory();
    if (directory.isEmpty() || !QDir().mkpath(directory))
        throw std::runtime_error("Không tạo được thư mục vault.");
    return QDir(directory).filePath(QString::fromLatin1(pin.toHex()) + '-' + username + QStringLiteral(".vault"));
}

void ConnectionWindow::manageVault(bool restore)
{
    try {
        const auto vault = vaultPath(verifiedPin(), username_->text().trimmed());
        const auto backup = restore ? QFileDialog::getOpenFileName(this, tr("Mở bản sao lưu vault"), {}, tr("Vault (*.snv)"))
                                    : QFileDialog::getSaveFileName(this, tr("Lưu bản sao vault"), {}, tr("Vault (*.snv)"));
        if (backup.isEmpty())
            return;
        if (restore && QFileInfo::exists(vault)
            && QMessageBox::question(this, tr("Thay thế vault"), tr("Thay thế vault của tài khoản đang chọn?")) != QMessageBox::Yes)
            return;
        bool ok = false;
        auto password = QInputDialog::getText(this, tr("Mật khẩu vault"), tr("Nhập mật khẩu vault riêng"),
                                               QLineEdit::Password, {}, &ok).toUtf8();
        if (!ok)
            return;
        try {
            if (restore)
                restoreVault(backup, vault, password);
            else
                backupVault(vault, backup, password);
        } catch (...) {
            sodium_memzero(password.data(), static_cast<size_t>(password.size()));
            throw;
        }
        sodium_memzero(password.data(), static_cast<size_t>(password.size()));
        status_->setText(restore ? tr("Đã khôi phục vault.") : tr("Đã sao lưu vault mã hóa."));
    } catch (const std::exception& error) {
        status_->setText(QObject::tr(error.what()));
    }
}

QString ConnectionWindow::credentialsPath() const
{
    return QDir(applicationDataDirectory()).filePath(QStringLiteral("remembered-login.dpapi"));
}

void ConnectionWindow::forgetCredentials()
{
    if (QFile::exists(credentialsPath()) && !QFile::remove(credentialsPath())) {
        status_->setText(tr("Không xóa được thông tin đăng nhập đã lưu."));
        return;
    }
    QSettings().remove("server/user");
    rememberCredentials_->setChecked(false);
    password_->clear();
    status_->setText(tr("Đã xóa thông tin đăng nhập đã lưu."));
}

void ConnectionWindow::registerAccount()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Đăng ký tài khoản SecureNote"));
    auto* fields = new QFormLayout(&dialog);
    auto* account = new QLineEdit(username_->text(), &dialog);
    auto* password = new QLineEdit(&dialog);
    auto* confirmation = new QLineEdit(&dialog);
    password->setEchoMode(QLineEdit::Password);
    confirmation->setEchoMode(QLineEdit::Password);
    fields->addRow(tr("Tên tài khoản"), account);
    fields->addRow(tr("Mật khẩu"), password);
    fields->addRow(tr("Xác nhận mật khẩu"), confirmation);
    auto* error = new QLabel(&dialog);
    error->setWordWrap(true);
    fields->addRow(error);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Đăng ký"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("Hủy"));
    fields->addRow(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        if (password->text() != confirmation->text())
            error->setText(tr("Hai mật khẩu không khớp."));
        else if (password->text().toUtf8().size() < 12)
            error->setText(tr("Mật khẩu tối thiểu 12 byte."));
        else
            dialog.accept();
    });
    if (dialog.exec() == QDialog::Accepted) {
        username_->setText(account->text().trimmed());
        authenticate(true, false, password->text());
    }
}

void ConnectionWindow::enableAuthentication(bool enabled)
{
    username_->setEnabled(enabled);
    password_->setEnabled(enabled);
    rememberCredentials_->setEnabled(enabled);
    register_->setEnabled(enabled);
    login_->setEnabled(enabled);
    resume_->setEnabled(enabled);
    shared_->setEnabled(enabled);
}

void ConnectionWindow::openNotes(const QString& vault)
{
    if (!QFileInfo::exists(vault)) {
        status_->setText(tr("Đã đăng nhập. Cần khôi phục vault trên máy này để giải mã ghi chú."));
        enableAuthentication(true);
        return;
    }
    enableAuthentication(false);
    dashboard::beginSession(username_->text().trimmed());
    auto* notes = new NotesWindow(*client_, vault, username_->text().trimmed(), [this, vault] {
        show();
        raise();
        QFile::remove(vault + QStringLiteral(".session"));
        client_->onRefresh({});
        client_->send("POST", QStringLiteral("/api/v1/auth/logout"), {}, {},
                      [this](int status, const QByteArray&, const QString& error) {
            client_->setTokens({}, {});
            enableAuthentication(true);
            status_->setText(status == 200 ? tr("Đã đăng xuất.") : error);
        });
    }, this);
    hide();
    notes->show();
    dashboard::alignWithOpenDashboard(*notes);
    status_->setText(tr("Đã kết nối qua HTTPS · Tài khoản %1").arg(username_->text().trimmed()));
}

void ConnectionWindow::authenticate(bool registering, bool restoring, QString registrationPassword)
{
    try {
        const auto username = username_->text().trimmed();
        const auto password = registering ? registrationPassword : password_->text();
        if (!restoring && password.toUtf8().size() < 12)
            throw std::invalid_argument("Mật khẩu tối thiểu 12 byte.");
        const auto pin = verifiedPin();
        const auto vault = vaultPath(pin, username);
        const auto endpoint = QUrl(endpoint_->text().trimmed(), QUrl::StrictMode);
        delete client_;
        client_ = nullptr;
        client_ = new ApiClient(endpoint, pin, this);
        const bool joinedLan = !joinedEndpoint_.isEmpty() && endpoint.toString() == joinedEndpoint_;
        if (joinedLan)
            client_->enableLanRecovery();
        const auto sessionPath = vault + QStringLiteral(".session");
        const auto remember = [this, sessionPath, pin, joinedLan](QByteArrayView token) {
            try {
                storeLocalSecret(sessionPath, token);
                QSettings settings;
                settings.setValue("server/url", client_->endpoint().toString());
                settings.setValue("server/lan", joinedLan);
                settings.setValue("server/pin", QString::fromLatin1(pin.toHex()));
                settings.remove("server/user");
            } catch (const std::exception& error) {
                status_->setText(QObject::tr(error.what()));
            }
        };
        client_->onRefresh(remember);
        if (restoring) {
            auto token = loadLocalSecret(sessionPath);
            enableAuthentication(false);
            client_->restoreSession(token, [this, vault](int status, const QByteArray&, const QString& error) {
                if (status == 200) {
                    openNotes(vault);
                } else {
                    enableAuthentication(true);
                    status_->setText(error.isEmpty() ? tr("Phiên đã hết hạn. Hãy đăng nhập lại.") : error);
                }
            });
            sodium_memzero(token.data(), static_cast<size_t>(token.size()));
            return;
        }
        QJsonObject requestData{{"username", username}, {"password", password}};
        if (registering) {
            auto identity = QFileInfo::exists(vault) ? loadIdentity(vault) : randomBytes(64);
            try {
                storeIdentity(vault, identity);
                requestData["agreementKey"] = QString::fromLatin1(agreementPublicKey(QByteArrayView(identity).first(32)).toBase64());
                requestData["signingKey"] = QString::fromLatin1(signingPublicKey(QByteArrayView(identity).last(32)).toBase64());
            } catch (...) {
                sodium_memzero(identity.data(), static_cast<size_t>(identity.size()));
                throw;
            }
            sodium_memzero(identity.data(), static_cast<size_t>(identity.size()));
        }
        const bool saveLogin = !registering && rememberCredentials_->isChecked();
        password_->clear();
        password_->setEchoMode(QLineEdit::Password);
        password_->actions().first()->setChecked(false);
        enableAuthentication(false);
        status_->setText(tr("Đang kết nối qua HTTPS…"));
        client_->send("POST", registering ? QStringLiteral("/api/v1/auth/register") : QStringLiteral("/api/v1/auth/login"),
                      QJsonDocument(requestData).toJson(QJsonDocument::Compact), "application/json",
                      [this, registering, vault, remember, saveLogin, username, endpoint, pin, password = saveLogin ? password : QString{}](int status, const QByteArray& bytes, const QString& error) {
            enableAuthentication(true);
            if (status != 200) {
                if (!registering && (status == 400 || status == 401))
                    status_->setText(tr("Tên tài khoản hoặc mật khẩu không đúng."));
                else if (registering && status == 409)
                    status_->setText(tr("Tên tài khoản đã được sử dụng."));
                else
                    status_->setText(status == 0 ? error : tr("Máy chủ từ chối yêu cầu (HTTP %1).").arg(status));
                return;
            }
            if (registering) {
                status_->setText(tr("Đăng ký thành công. Nhập lại mật khẩu để đăng nhập."));
                return;
            }
            const auto response = QJsonDocument::fromJson(bytes).object();
            client_->setTokens(response.value("access").toString().toLatin1(), response.value("refresh").toString().toLatin1());
            remember(response.value("refresh").toString().toLatin1());
            openNotes(vault);
            if (!saveLogin) {
                if (QFile::exists(credentialsPath()))
                    QFile::remove(credentialsPath());
                return;
            }
            auto saved = QJsonDocument(QJsonObject{
                {"username", username}, {"password", password}, {"endpoint", endpoint.toString()},
                {"pin", QString::fromLatin1(pin.toHex())}})
                             .toJson(QJsonDocument::Compact);
            try {
                storeLocalSecret(credentialsPath(), saved);
            } catch (const std::exception&) {
                show();
                status_->setText(tr("Đã kết nối qua HTTPS, nhưng không lưu được thông tin đăng nhập."));
            }
            sodium_memzero(saved.data(), static_cast<size_t>(saved.size()));
        });
    } catch (const std::exception& error) {
        enableAuthentication(true);
        status_->setText(QObject::tr(error.what()));
    }
}
}
