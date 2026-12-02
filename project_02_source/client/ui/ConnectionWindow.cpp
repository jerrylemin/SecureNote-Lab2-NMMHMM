#include "dashboard/Dashboard.hpp"
#include "ConnectionWindow.hpp"
#include "CryptoInspector.hpp"
#include "ShareDialogs.hpp"
#include "client/network/ApiClient.hpp"

#include <QFormLayout>
#include <QCheckBox>
#include <QPainter>
#include <QPainterPath>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <sodium.h>
#include "client/local_storage/IdentityVault.hpp"
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>
#include <QMenu>
#include <stdexcept>

namespace sn {
ConnectionWindow::ConnectionWindow()
{
    setWindowTitle(tr("SecureNote"));
    resize(700, 480);
    auto* page = new QVBoxLayout(this);
    page->setContentsMargins(32, 28, 32, 28);
    page->setSpacing(16);
    auto* heading = new QLabel(tr("Kết nối SecureNote"), this);
    auto font = heading->font();
    font.setPointSize(24);
    font.setBold(true);
    heading->setFont(font);
    page->addWidget(heading);
    auto* modes = new QHBoxLayout;
    auto* local = new QPushButton(tr("Local Mode"), this);
    auto* host = new QPushButton(tr("Host LAN"), this);
    auto* stop = new QPushButton(tr("Dừng máy chủ"), this);
    modes->addWidget(local);
    modes->addWidget(host);
    modes->addWidget(stop);
    auto* discover = new QPushButton(tr("Join LAN"), this);
    modes->addWidget(discover);
    connect(discover, &QPushButton::clicked, this, [this, discover] {
        discover->setEnabled(false);
        discovery_.find([this, discover](const QStringList& servers) {
            discover->setEnabled(true);
            if (servers.isEmpty()) {
                status_->setText(tr("Chưa tìm thấy máy chủ. Có thể nhập địa chỉ HTTPS thủ công."));
                return;
            }
            bool chosen = false;
            const auto server = QInputDialog::getItem(this, tr("Máy chủ LAN"), tr("Chọn địa chỉ"),
                                                       servers, 0, false, &chosen);
            if (chosen) {
                endpoint_->setText(server);
                fingerprint_->clear();
                status_->setText(tr("Đối chiếu fingerprint với người vận hành qua kênh riêng."));
            }
        });
    });
    page->addLayout(modes);
    stop->setEnabled(false);
    connect(&server_.process(), &QProcess::stateChanged, stop, [stop](QProcess::ProcessState state) {
        stop->setEnabled(state != QProcess::NotRunning);
    });
    connect(local, &QPushButton::clicked, this, [this] { startServer(false); });
    connect(host, &QPushButton::clicked, this, [this] { startServer(true); });
    connect(stop, &QPushButton::clicked, &server_, &ServerProcess::stop);
    auto* fields = new QFormLayout;
    endpoint_ = new QLineEdit(QStringLiteral("https://127.0.0.1:8443"), this);
    fingerprint_ = new QLineEdit(this);
    username_ = new QLineEdit(this);
    password_ = new QLineEdit(this);
    password_->setEchoMode(QLineEdit::Password);
    QPixmap eye(24, 24);
    eye.fill(Qt::transparent);
    {
        QPainter painter(&eye);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(palette().color(QPalette::Text), 1.6));
        QPainterPath outline;
        outline.moveTo(2, 12);
        outline.quadTo(12, -1, 22, 12);
        outline.quadTo(12, 25, 2, 12);
        painter.drawPath(outline);
        painter.drawEllipse(QPointF(12, 12), 3, 3);
    }
    auto* showPassword = password_->addAction(QIcon(eye), QLineEdit::TrailingPosition);
    showPassword->setCheckable(true);
    showPassword->setText(tr("Hiện mật khẩu"));
    connect(showPassword, &QAction::toggled, this, [this, showPassword](bool visible) {
        password_->setEchoMode(visible ? QLineEdit::Normal : QLineEdit::Password);
        showPassword->setText(visible ? tr("Ẩn mật khẩu") : tr("Hiện mật khẩu"));
    });
    rememberCredentials_ = new QCheckBox(tr("Ghi nhớ tài khoản và mật khẩu trên máy này"), this);
    const QSettings knownServer;
    endpoint_->setText(knownServer.value("server/url", endpoint_->text()).toString());
    fingerprint_->setText(knownServer.value("server/pin").toString());

    fields->addRow(tr("&Địa chỉ HTTPS"), endpoint_);
    fields->addRow(tr("&Fingerprint SHA-256 đã xác minh"), fingerprint_);
    fields->addRow(tr("&Tên đăng nhập"), username_);
    fields->addRow(tr("&Mật khẩu"), password_);
    fields->addRow(rememberCredentials_);
    page->addLayout(fields);
    status_ = new QLabel(tr("Đối chiếu fingerprint với người vận hành máy chủ trước khi đăng nhập."), this);
    status_->setWordWrap(true);
    status_->setTextFormat(Qt::PlainText);
    try {
        if (QFile::exists(credentialsPath())) {
            auto secret = loadLocalSecret(credentialsPath());
            const auto saved = QJsonDocument::fromJson(secret).object();
            sodium_memzero(secret.data(), static_cast<size_t>(secret.size()));
            if (saved.value("endpoint").toString() == endpoint_->text()
                && saved.value("pin").toString() == fingerprint_->text()) {
                username_->setText(saved.value("username").toString());
                password_->setText(saved.value("password").toString());
                rememberCredentials_->setChecked(true);
            }
        }
    } catch (const std::exception&) {
        status_->setText(tr("Không đọc được thông tin đăng nhập đã lưu. Hãy nhập lại hoặc xóa bản lưu."));
    }
    for (auto* field : {username_, endpoint_, fingerprint_})
        connect(field, &QLineEdit::textChanged, password_, &QLineEdit::clear);
    connect(rememberCredentials_, &QCheckBox::toggled, this, [this](bool checked) {
        if (!checked && QFile::exists(credentialsPath()) && !QFile::remove(credentialsPath())) {
            rememberCredentials_->setChecked(true);
            status_->setText(tr("Không xóa được thông tin đăng nhập đã lưu."));
        }
    });
    connect(&server_.process(), &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        status_->setText(tr("Không khởi động được máy chủ: %1").arg(server_.process().errorString()));
    });
    connect(&server_.process(), &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus) {
        discovery_.stop();
        status_->setText(tr("Máy chủ đã dừng (mã %1). Nếu tự dừng, hãy kiểm tra cổng đang dùng.").arg(exitCode));
    });
    page->addWidget(status_);
    auto* actions = new QHBoxLayout;
    register_ = new QPushButton(tr("Đăng ký"), this);
    login_ = new QPushButton(tr("Đăng nhập"), this);
    login_->setProperty("primary", true);
    actions->addWidget(login_);
    actions->addWidget(register_);
    actions->addStretch();
    shared_ = new QPushButton(tr("Mở liên kết công khai"), this);
    actions->addWidget(shared_);
    connect(shared_, &QPushButton::clicked, this, [this] {
        try {
            const auto fingerprint = fingerprint_->text().trimmed().remove(':').toLatin1().toLower();
            const auto pin = QByteArray::fromHex(fingerprint);
            if (pin.size() != 32 || pin.toHex() != fingerprint)
                throw std::invalid_argument("Fingerprint phải có đúng 64 chữ số hex.");
            auto* api = new ApiClient(QUrl(endpoint_->text().trimmed(), QUrl::StrictMode), pin, this);
            openShare(*this, *api, {});
        } catch (const std::exception& error) {
            status_->setText(QObject::tr(error.what()));
        }
    });
    page->addLayout(actions);
    page->addStretch();
    auto* inspect = new QPushButton(tr("Crypto Inspector"), this);
    auto* tools = new QHBoxLayout;
    auto* advanced = new QPushButton(tr("Cài đặt nâng cao"), this);
    auto* settings = new QMenu(advanced);
    advanced->setMenu(settings);
    resume_ = settings->addAction(tr("Khôi phục phiên"), this, [this] { authenticate(false, true); });
    settings->addAction(tr("Sao lưu vault"), this, [this] { manageVault(false); });
    settings->addAction(tr("Khôi phục vault"), this, [this] { manageVault(true); });
    settings->addAction(tr("Xóa tài khoản và mật khẩu đã lưu"), this, &ConnectionWindow::forgetCredentials);
    settings->addSeparator();
    settings->addAction(tr("Giới thiệu"), this, [this] {
        QMessageBox::about(this, tr("Giới thiệu SecureNote"),
            tr("SecureNote 1.3.0\nỨng dụng mã hóa và chia sẻ tệp qua HTTPS.\n\n"
               "Sử dụng Qt %1. Xem giấy phép và hướng dẫn relink đi kèm bản phân phối.")
                .arg(QString::fromLatin1(qVersion())));
    });
    tools->addWidget(inspect);
    tools->addStretch();
    tools->addWidget(advanced);
    page->addLayout(tools);
    connect(register_, &QPushButton::clicked, this, &ConnectionWindow::registerAccount);
    for (auto* field : {endpoint_, fingerprint_, username_, password_})
        connect(field, &QLineEdit::returnPressed, login_, &QPushButton::click);
    connect(login_, &QPushButton::clicked, this, [this] { authenticate(false); });
    connect(inspect, &QPushButton::clicked, this, [this] {
        auto* inspector = new CryptoInspector(this);
        inspector->setWindowFlag(Qt::Window);
        inspector->setAttribute(Qt::WA_DeleteOnClose);
        inspector->show();
    });
}

ConnectionWindow::~ConnectionWindow()
{
    disconnect(&server_.process(), nullptr, this, nullptr);
}
}
