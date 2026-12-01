#include "ConnectionWindow.hpp"
#include "Appearance.hpp"
#include "CryptoInspector.hpp"
#include "ShareDialogs.hpp"
#include "client/network/ApiClient.hpp"

#include <QFormLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>
#include <algorithm>
#include <stdexcept>

namespace sn {
ConnectionWindow::ConnectionWindow()
{
    setWindowTitle(tr("SecureNote"));
    resize(660, 440);
    auto* page = new QVBoxLayout(this);
    page->setContentsMargins(32, 32, 32, 32);
    auto* heading = new QLabel(tr("Kết nối SecureNote"), this);
    auto font = heading->font();
    font.setPointSize(24);
    font.setBold(true);
    heading->setFont(font);
    page->addWidget(heading);
    auto* modes = new QHBoxLayout;
    auto* local = new QPushButton(tr("Chế độ cục bộ"), this);
    auto* host = new QPushButton(tr("Máy chủ LAN"), this);
    auto* stop = new QPushButton(tr("Dừng máy chủ"), this);
    modes->addWidget(local);
    modes->addWidget(host);
    modes->addWidget(stop);
    auto* discover = new QPushButton(tr("Tìm trên LAN"), this);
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
    connect(local, &QPushButton::clicked, this, [this] { startServer(false); });
    connect(host, &QPushButton::clicked, this, [this] { startServer(true); });
    connect(stop, &QPushButton::clicked, &server_, &ServerProcess::stop);
    auto* fields = new QFormLayout;
    endpoint_ = new QLineEdit(QStringLiteral("https://127.0.0.1:8443"), this);
    fingerprint_ = new QLineEdit(this);
    username_ = new QLineEdit(this);
    password_ = new QLineEdit(this);
    password_->setEchoMode(QLineEdit::Password);
    const QSettings knownServer;
    endpoint_->setText(knownServer.value("server/url", endpoint_->text()).toString());
    fingerprint_->setText(knownServer.value("server/pin").toString());
    username_->setText(knownServer.value("server/user").toString());
    fields->addRow(tr("&Địa chỉ HTTPS"), endpoint_);
    fields->addRow(tr("&Fingerprint SHA-256 đã xác minh"), fingerprint_);
    fields->addRow(tr("&Tên đăng nhập"), username_);
    fields->addRow(tr("&Mật khẩu"), password_);
    page->addLayout(fields);
    status_ = new QLabel(tr("Đối chiếu fingerprint với người vận hành máy chủ trước khi đăng nhập."), this);
    status_->setWordWrap(true);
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
    actions->addWidget(register_);
    actions->addWidget(login_);
    resume_ = new QPushButton(tr("Khôi phục phiên"), this);
    actions->addWidget(resume_);
    connect(resume_, &QPushButton::clicked, this, [this] { authenticate(false, true); });
    auto* shared = new QPushButton(tr("Mở liên kết công khai"), this);
    actions->addWidget(shared);
    connect(shared, &QPushButton::clicked, this, [this] {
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
    auto* backup = new QPushButton(tr("Sao lưu vault"), this);
    auto* restore = new QPushButton(tr("Khôi phục vault"), this);
    tools->addWidget(backup);
    tools->addWidget(restore);
    tools->addWidget(inspect);
    auto* about = new QPushButton(tr("Giới thiệu"), this);
    tools->addWidget(about);
    connect(about, &QPushButton::clicked, this, [this] {
        QMessageBox::about(this, tr("Giới thiệu SecureNote"),
            tr("SecureNote 1.0.0\nỨng dụng mã hóa và chia sẻ tệp qua HTTPS.\n\n"
               "Sử dụng Qt %1 và các thư viện nguồn mở. Xem tài liệu về giấy phép và relink đi kèm bản phân phối.")
                .arg(QString::fromLatin1(qVersion())));
    });
    auto* appearance = new QPushButton(tr("Giao diện"), this);
    tools->addWidget(appearance);
    auto* language = new QPushButton(tr("Ngôn ngữ"), this);
    tools->addWidget(language);
    auto* motion = new QPushButton(tr("Hiệu ứng"), this);
    motion->setCheckable(true);
    motion->setChecked(QSettings().value("animations", true).toBool());
    tools->addWidget(motion);
    connect(motion, &QPushButton::toggled, this, [](bool enabled) {
        QSettings().setValue("animations", enabled);
    });
    connect(language, &QPushButton::clicked, this, [this] {
        const QStringList names{QStringLiteral("Tiếng Việt"), QStringLiteral("English")};
        bool selected = false;
        const auto current = QSettings().value("language").toString() == "en" ? 1 : 0;
        const auto next = QInputDialog::getItem(this, tr("Ngôn ngữ"), tr("Ngôn ngữ"), names,
                                                current, false, &selected);
        if (selected) {
            QSettings().setValue("language", next == names[1] ? "en" : "vi");
            status_->setText(tr("Lựa chọn sẽ áp dụng khi mở lại SecureNote."));
        }
    });
    connect(appearance, &QPushButton::clicked, this, [this] {
        const QStringList modes{tr("Theo Windows"), tr("Sáng"), tr("Tối")};
        const QStringList ids{"system", "light", "dark"};
        const auto current = QSettings().value("appearance", "system").toString();
        bool selected = false;
        const auto choice = QInputDialog::getItem(this, tr("Giao diện"), tr("Chủ đề"), modes,
                                                  (std::max)(0, static_cast<int>(ids.indexOf(current))), false, &selected);
        if (selected) {
            const auto id = ids.value(modes.indexOf(choice));
            QSettings().setValue("appearance", id);
            applyAppearance(id);
        }
    });
    page->addLayout(tools);
    connect(backup, &QPushButton::clicked, this, [this] { manageVault(false); });
    connect(restore, &QPushButton::clicked, this, [this] { manageVault(true); });
    connect(register_, &QPushButton::clicked, this, [this] { authenticate(true); });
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
