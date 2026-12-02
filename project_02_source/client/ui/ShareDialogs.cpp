#include "telemetry/Trace.hpp"
#include "ShareDialogs.hpp"
#include "client/local_storage/IdentityVault.hpp"
#include "client/network/ApiClient.hpp"
#include "client/notes/NoteCodec.hpp"
#include "client/notes/NoteTransfer.hpp"
#include "client/notes/ShareCodec.hpp"
#include "crypto/AesGcm.hpp"
#include "crypto/EnvelopeSignature.hpp"
#include "crypto/KeyEnvelope.hpp"

#include <QApplication>
#include <QClipboard>
#include <QCryptographicHash>
#include <QDateTime>
#include <QFileDialog>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLineEdit>
#include <stdexcept>
#include <utility>
#include <QMessageBox>
#include <QUuid>
#include <sodium.h>

namespace sn {
namespace {
struct Secret {
    QByteArray bytes;
    ~Secret() { sodium_memzero(bytes.data(), static_cast<size_t>(bytes.size())); }
};

QByteArray bytes(const QJsonObject& data, const char* field)
{
    return QByteArray::fromBase64(data.value(QLatin1StringView(field)).toString().toLatin1());
}

QString base64(QByteArrayView data)
{
    return QString::fromLatin1(data.toByteArray().toBase64());
}

QString fingerprint(QByteArrayView key)
{
    return QString::fromLatin1(QCryptographicHash::hash(key, QCryptographicHash::Sha256).toHex());
}

void showFailure(QWidget& window, const QString& message)
{
    QMessageBox::warning(&window, QObject::tr("Chia sẻ ghi chú"), message);
}

void post(QWidget& window, ApiClient& api, QString path, QJsonObject data, ApiClient::Finished done, quint64 flow = 0)
{
    api.send("POST", path, QJsonDocument(data).toJson(QJsonDocument::Compact), "application/json",
             std::move(done), &window, flow);
}

bool confirmFingerprint(QWidget& window, const QString& label, QByteArrayView key)
{
    bool ok = false;
    const auto entered = QInputDialog::getText(&window, QObject::tr("Xác minh khóa"),
             label, QLineEdit::Normal, {}, &ok);
    return ok && entered.trimmed().remove(':').toLower() == fingerprint(key);
}

void submitShare(QWidget& window, ApiClient& api, const QString& vault, const QJsonObject& note,
                 QJsonObject draft, const QJsonObject& recipient, quint64 flow)
{
    try {
        const trace::Flow context(flow);
        const auto noteId = note.value("id").toString();
        const Secret identity{loadIdentity(vault)};
        const Secret key{unwrapKey(QByteArrayView(identity.bytes).first(32), bytes(note, "ownerKey"), noteContext(noteId))};
        const bool privateShare = !recipient.isEmpty();
        ShareLink link{QUuid::createUuid().toString(QUuid::WithoutBraces), randomBytes(32),
                       privateShare ? QByteArray{} : randomBytes(32)};
        QByteArray envelope;
        if (privateShare) {
            const auto agreement = bytes(recipient, "agreementKey");
            const auto signing = bytes(recipient, "signingKey");
            if (agreement.size() != 32 || signing.size() != 32
                || !confirmFingerprint(window, QObject::tr("Nhập fingerprint bộ khóa của người nhận từ kênh riêng."),
                                       agreement + signing))
                throw std::invalid_argument("Không xác minh được fingerprint người nhận.");
            envelope = wrapPrivateShare(link.id, noteId, agreement, QByteArrayView(identity.bytes).last(32), key.bytes);
            draft["recipient"] = recipient.value("id");
        } else {
            envelope = wrapPublicShare(link, noteId, key.bytes);
        }
        draft["id"] = link.id;
        draft["note"] = noteId;
        draft["capability"] = base64(link.capability);
        draft["envelope"] = base64(envelope);
        const auto url = makeShareLink(api.endpoint(), link);
        sodium_memzero(link.secret.data(), static_cast<size_t>(link.secret.size()));
        post(window, api, QStringLiteral("/api/v1/shares/create"), draft,
             [&window, url, vault, shareId = link.id](int status, const QByteArray&, const QString& error) {
            if (status != 200) {
                showFailure(window, error);
                return;
            }
            try {
                storeLocalSecret(vault + QStringLiteral(".share-") + shareId, url.toUtf8());
            } catch (const std::exception&) {
                QApplication::clipboard()->setText(url);
                showFailure(window, QObject::tr("Đã sao chép nhưng không lưu được liên kết vào vault."));
                return;
            }
            QApplication::clipboard()->setText(url);
            QMessageBox::information(&window, QObject::tr("Liên kết đã tạo"),
                                     QObject::tr("Đã sao chép liên kết vào clipboard."));
        }, flow);
    } catch (const std::exception& error) {
        showFailure(window, QObject::tr(error.what()));
    }
}
}

void shareNote(QWidget& window, ApiClient& api, const QString& vault, const QJsonObject& note)
{
    bool ok = false;
    const QStringList modes{QObject::tr("Công khai"), QObject::tr("Riêng tư bằng Diffie–Hellman")};
    const auto mode = QInputDialog::getItem(&window, QObject::tr("Tạo liên kết chia sẻ"),
        QObject::tr("Chế độ chia sẻ"), modes, 0, false, &ok);
    if (!ok)
        return;
    QString recipient;
    if (mode == modes.last()) {
        recipient = QInputDialog::getText(&window, QObject::tr("Tạo liên kết chia sẻ"),
            QObject::tr("Tên tài khoản nhận"), QLineEdit::Normal, {}, &ok).trimmed();
        if (!ok || recipient.isEmpty())
            return;
    }
    const auto minutes = QInputDialog::getInt(&window, QObject::tr("Hết hạn"), QObject::tr("Số phút hiệu lực"),
                                              60, 1, 43200, 1, &ok);
    if (!ok)
        return;
    const auto visits = QInputDialog::getInt(&window, QObject::tr("Giới hạn"), QObject::tr("Số lượt tải"),
                                             1, 1, 10000, 1, &ok);
    if (!ok)
        return;
    const auto password = QInputDialog::getText(&window, QObject::tr("Mật khẩu chia sẻ"),
        QObject::tr("Mật khẩu tùy chọn"), QLineEdit::Password, {}, &ok);
    if (!ok)
        return;
    const QJsonObject draft{{"expires", QDateTime::currentSecsSinceEpoch() + minutes * 60},
                            {"limit", visits}, {"password", password}};
    const auto flow = trace::newFlow();
    trace::identifyFlow(flow, QObject::tr("Chia sẻ ghi chú"), {}, recipient);
    if (recipient.trimmed().isEmpty()) {
        submitShare(window, api, vault, note, draft, {}, flow);
        return;
    }
    post(window, api, QStringLiteral("/api/v1/users/identity"), {{"username", recipient.trimmed()}},
         [&window, &api, vault, note, draft, flow](int status, const QByteArray& body, const QString& error) {
        const auto identity = QJsonDocument::fromJson(body).object();
        if (status == 200 && !identity.isEmpty())
            submitShare(window, api, vault, note, draft, identity, flow);
        else
            showFailure(window, error.isEmpty() ? QObject::tr("Máy chủ trả về danh tính không hợp lệ.") : error);
    }, flow);
}

void openShare(QWidget& window, ApiClient& api, const QString& vault)
{
    bool ok = false;
    const auto url = QInputDialog::getText(&window, QObject::tr("Mở liên kết chia sẻ"),
        QObject::tr("Dán liên kết từ SecureNote"), QLineEdit::Password, {}, &ok);
    if (!ok)
        return;
    try {
        const auto flow = trace::newFlow();
        const auto parse = [&] {
            const trace::Flow context(flow);
            trace::Scope observed(trace::Step::ParseLink);
            return parseShareLink(api.endpoint(), url.trimmed());
        };
        auto link = parse();
        if (link.secret.isEmpty() && vault.isEmpty())
            throw std::invalid_argument("Đăng nhập bằng tài khoản nhận để mở liên kết riêng tư.");
        const auto password = QInputDialog::getText(&window, QObject::tr("Mật khẩu chia sẻ"),
            QObject::tr("Mật khẩu liên kết nếu có"), QLineEdit::Password, {}, &ok);
        if (!ok)
            return;
        const QJsonObject request{{"id", link.id}, {"capability", base64(link.capability)}, {"password", password}};
        // Chỉ capability đi qua HTTPS. Bí mật fragment được giữ trong client.
        post(window, api, QStringLiteral("/api/v1/shares/redeem"), request,
             [&window, &api, vault, flow, link = std::move(link)](int status, const QByteArray& body, const QString& error) mutable {
            const Secret fragment{std::move(link.secret)};
            if (status != 200) {
                showFailure(window, error);
                return;
            }
            try {
                const auto grant = QJsonDocument::fromJson(body).object();
                const auto note = grant.value("id").toString();
                const auto envelope = bytes(grant, "envelope");
                Secret key;
                if (!fragment.bytes.isEmpty()) {
                    const ShareLink publicLink{link.id, {}, fragment.bytes};
                    key.bytes = unwrapPublicShare(publicLink, note, envelope);
                } else {
                    if (envelope.size() != 176)
                        throw std::invalid_argument("Envelope riêng tư không hợp lệ.");
                    const auto sender = QByteArrayView(envelope).sliced(80, 32);
                    if (!confirmFingerprint(window, QObject::tr("Nhập fingerprint khóa ký của người gửi từ kênh riêng."), sender))
                        throw std::invalid_argument("Không xác minh được khóa ký người gửi.");
                    const Secret identity{loadIdentity(vault)};
                    key.bytes = unwrapPrivateShare(link.id, note, QByteArrayView(identity.bytes).first(32), envelope, sender);
                }
                const auto filename = openMetadata(key.bytes, note, bytes(grant, "metadata"));
                const auto destination = QFileDialog::getSaveFileName(&window, QObject::tr("Lưu ghi chú chia sẻ"), filename);
                if (destination.isEmpty())
                    return;
                auto* transfer = new NoteTransfer(api, [&window](const QString& message) {
                    if (message.isEmpty())
                        QMessageBox::information(&window, QObject::tr("Chia sẻ ghi chú"), QObject::tr("Đã lưu tệp đã xác thực."));
                    else
                        showFailure(window, message);
                }, &window, flow);
                transfer->downloadShared(destination, grant, std::move(key.bytes));
            } catch (const std::exception& exception) {
                showFailure(window, QObject::tr(exception.what()));
            }
        }, flow);
    } catch (const std::exception& error) {
        showFailure(window, QObject::tr(error.what()));
    }
}

void revokeShare(QWidget& window, ApiClient& api)
{
    bool ok = false;
    const auto input = QInputDialog::getText(&window, QObject::tr("Thu hồi liên kết"),
        QObject::tr("Dán liên kết đã tạo"), QLineEdit::Password, {}, &ok);
    if (!ok)
        return;
    try {
        auto link = parseShareLink(api.endpoint(), input.trimmed());
        sodium_memzero(link.secret.data(), static_cast<size_t>(link.secret.size()));
        post(window, api, QStringLiteral("/api/v1/shares/revoke"), {{"id", link.id}},
             [&window](int status, const QByteArray&, const QString& error) {
            if (status == 200)
                QMessageBox::information(&window, QObject::tr("Chia sẻ ghi chú"), QObject::tr("Đã thu hồi liên kết."));
            else
                showFailure(window, error);
        });
    } catch (const std::exception& error) {
        showFailure(window, QObject::tr(error.what()));
    }
}

void showIdentityFingerprint(QWidget& window, const QString& vault)
{
    try {
        const Secret identity{loadIdentity(vault)};
        const auto agreement = agreementPublicKey(QByteArrayView(identity.bytes).first(32));
        const auto signing = signingPublicKey(QByteArrayView(identity.bytes).last(32));
        QMessageBox box(QMessageBox::Information, QObject::tr("Fingerprint danh tính"),
                        QObject::tr("Bộ khóa: %1\n\nKhóa ký: %2").arg(fingerprint(agreement + signing), fingerprint(signing)),
                        QMessageBox::Ok, &window);
        box.setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
        box.exec();
    } catch (const std::exception& error) {
        showFailure(window, QObject::tr(error.what()));
    }
}
}
