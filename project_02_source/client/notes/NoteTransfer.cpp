#include "telemetry/Trace.hpp"
#include "NoteTransfer.hpp"
#include "NoteCodec.hpp"
#include "client/network/ApiClient.hpp"
#include "crypto/AesGcm.hpp"
#include "crypto/FileCipher.hpp"
#include "crypto/KeyEnvelope.hpp"

#include <QFile>
#include <QBuffer>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QSaveFile>
#include <QTemporaryFile>
#include <QThread>
#include <QUuid>
#include <sodium.h>
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace sn {
namespace {
constexpr qint64 chunkSize = 1024 * 1024;

QString chunkPath(const QString& id, qint64 offset)
{
    return QStringLiteral("/api/v1/notes/chunk?id=%1&offset=%2").arg(id).arg(offset);
}

QString requestError(int status, const QString& error)
{
    return status == 0 ? error : QObject::tr("Máy chủ từ chối truyền tệp (HTTP %1).").arg(status);
}
}

NoteTransfer::NoteTransfer(ApiClient& api, Done done, QObject* parent, quint64 flow)
    : QObject(parent), api_(api), flow_(flow ? flow : trace::newFlow()), done_(std::move(done))
{
}

NoteTransfer::~NoteTransfer()
{
    if (worker_) {
        worker_->requestInterruption();
        worker_->wait();
    }
    if (!key_.isEmpty())
        sodium_memzero(key_.data(), static_cast<size_t>(key_.size()));
}

void NoteTransfer::cancel()
{
    cancelled_ = true;
    if (worker_)
        worker_->requestInterruption();
    if (pending_)
        pending_->abort();
}

void NoteTransfer::performFileWork(std::function<void()> work, std::function<void()> completed)
{
    worker_ = QThread::create([this, work = std::move(work)] {
        const trace::Flow context(flow_);
        try {
            work();
        } catch (const std::exception& error) {
            fileError_ = QString::fromUtf8(error.what());
        }
    });
    worker_->setParent(this);
    connect(worker_, &QThread::finished, this, [this, completed = std::move(completed)] {
        worker_->deleteLater();
        worker_ = nullptr;
        if (fileError_.isEmpty() && !cancelled_)
            completed();
        else
            finish(fileError_);
    }, Qt::QueuedConnection);
    worker_->start();
}

void NoteTransfer::upload(const QString& path, QByteArray privateKey)
{
    uploadSource(QFileInfo(path).fileName(), std::move(privateKey), [path] {
        return std::make_unique<QFile>(path);
    });
}

void NoteTransfer::uploadText(const QString& name, QByteArray text, QByteArray privateKey)
{
    uploadSource(name, std::move(privateKey), [text = std::move(text)] {
        auto buffer = std::make_unique<QBuffer>();
        buffer->setData(text);
        return buffer;
    });
}

void NoteTransfer::uploadSource(QString name, QByteArray privateKey,
                                std::function<std::unique_ptr<QIODevice>()> source)
{
    auto draft = std::make_shared<QJsonObject>();
    auto* mainThread = thread();
    performFileWork([this, name = std::move(name), privateKey = std::move(privateKey),
                     source = std::move(source), draft, mainThread]() mutable {
        struct Wipe {
            QByteArray& data;
            ~Wipe() { sodium_memzero(data.data(), static_cast<size_t>(data.size())); }
        } wipe{privateKey};
        const auto publicKey = agreementPublicKey(privateKey);
        id_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
        {
            trace::Scope observed(trace::Step::GenerateKey);
            key_ = randomBytes(32);
        }
        auto input = source();
        auto temp = std::make_unique<QTemporaryFile>();
        if (!input->open(QIODevice::ReadOnly) || !temp->open())
            throw std::runtime_error("Không mở được tệp nguồn hoặc tệp tạm.");
        encryptFile(*input, *temp, key_, noteContext(id_), input->size());
        if (!temp->flush() || !temp->seek(0))
            throw std::runtime_error("Không đọc lại được ciphertext.");
        size_ = temp->size();
        const auto metadata = sealMetadata(key_, id_, name);
        const auto envelope = wrapKey(publicKey, key_, noteContext(id_));
        *draft = {{"id", id_}, {"ownerKey", QString::fromLatin1(envelope.toBase64())},
                  {"metadata", QString::fromLatin1(metadata.toBase64())}, {"size", size_}};
        temp->moveToThread(mainThread);
        encrypted_ = std::move(temp);
    }, [this, draft] { preparedUpload(*draft); });
}

void NoteTransfer::preparedUpload(const QJsonObject& draft)
{
    pending_ = api_.send("POST", QStringLiteral("/api/v1/notes"), QJsonDocument(draft).toJson(QJsonDocument::Compact),
              "application/json", [this](int status, const QByteArray&, const QString& error) {
        if (status == 200)
            uploadNext();
        else
            finish(requestError(status, error));
    }, this, flow_);
}

void NoteTransfer::uploadNext()
{
    const auto count = (std::min)(chunkSize, size_ - offset_);
    const auto bytes = encrypted_->read(count);
    if (bytes.size() != count) {
        finish(tr("Không đọc được tệp mã hóa."));
        return;
    }
    pending_ = api_.send("PUT", chunkPath(id_, offset_), bytes, "application/octet-stream",
              [this, count](int status, const QByteArray& response, const QString& error) {
        if (status != 200) {
            finish(requestError(status, error));
            return;
        }
        offset_ += count;
        const auto percent = static_cast<int>(offset_ * 100 / size_);
        trace::record(trace::Step::Upload, trace::State::Success, 0, percent);
        if (progress_)
            progress_(percent);
        if (QJsonDocument::fromJson(response).object().value("received").toInteger(-1) != offset_) {
            finish(tr("Máy chủ trả về vị trí ciphertext không hợp lệ."));
            return;
        }
        if (offset_ == size_)
            finish({});
        else
            uploadNext();
    }, this, flow_);
}

void NoteTransfer::download(const QString& destination, const QJsonObject& metadata, QByteArray privateKey)
{
    const trace::Flow context(flow_);
    try {
        id_ = metadata.value("id").toString();
        size_ = metadata.value("size").toInteger(-1);
        destination_ = destination;
        encrypted_ = std::make_unique<QTemporaryFile>();
        if (size_ < 32 || size_ > defaultFileLimit + 16 * 1024 + 32 || !encrypted_->open())
            throw std::runtime_error("Tệp có kích thước không hợp lệ hoặc không mở được vùng tạm.");
        key_ = unwrapKey(privateKey, QByteArray::fromBase64(metadata.value("ownerKey").toString().toLatin1()),
                         noteContext(id_));
        sodium_memzero(privateKey.data(), static_cast<size_t>(privateKey.size()));
        downloadNext();
    } catch (const std::exception& error) {
        sodium_memzero(privateKey.data(), static_cast<size_t>(privateKey.size()));
        finish(QString::fromUtf8(error.what()));
    }
}

void NoteTransfer::downloadShared(const QString& destination, const QJsonObject& grant, QByteArray key)
{
    size_ = grant.value("size").toInteger(-1);
    id_ = grant.value("id").toString();
    ticket_ = grant.value("ticket").toString();
    destination_ = destination;
    key_ = std::move(key);
    encrypted_ = std::make_unique<QTemporaryFile>();
    if (size_ < 32 || size_ > defaultFileLimit + 16 * 1024 + 32 || ticket_.size() != 44 || !encrypted_->open()) {
        finish(tr("Không thể chuẩn bị tải ghi chú chia sẻ."));
        return;
    }
    downloadNext();
}

void NoteTransfer::downloadNext()
{
    const QJsonObject ticket{{"offset", offset_}, {"ticket", ticket_}};
    const auto path = ticket_.isEmpty() ? chunkPath(id_, offset_) : QStringLiteral("/api/v1/shares/chunk");
    const auto body = ticket_.isEmpty() ? QByteArray{} : QJsonDocument(ticket).toJson(QJsonDocument::Compact);
    pending_ = api_.send(ticket_.isEmpty() ? "GET" : "POST", path, body, ticket_.isEmpty() ? "" : "application/json",
              [this](int status, const QByteArray& bytes, const QString& error) {
        if (status != 200) {
            finish(requestError(status, error));
            return;
        }
        const auto count = (std::min)(chunkSize, size_ - offset_);
        if (bytes.size() != count || encrypted_->write(bytes) != bytes.size()) {
            finish(tr("Không lưu được chunk đã tải."));
            return;
        }
        offset_ += count;
        const auto percent = static_cast<int>(offset_ * 100 / size_);
        trace::record(trace::Step::Download, trace::State::Success, 0, percent);
        if (progress_)
            progress_(percent);
        if (offset_ == size_)
            decryptDownload();
        else
            downloadNext();
    }, this, flow_);
}

void NoteTransfer::decryptDownload()
{
    if (!encrypted_->flush()) {
        finish(tr("Không lưu được ciphertext tạm."));
        return;
    }
    encrypted_->close();
    const auto source = encrypted_->fileName();
    performFileWork([this, source] {
        QFile input(source);
        QSaveFile output(destination_);
        if (!input.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly))
            throw std::runtime_error("Không mở được tệp tạm hoặc tệp đích.");
        decryptFile(input, output, key_, noteContext(id_));
        if (!output.commit())
            throw std::runtime_error("Không lưu được tệp đã giải mã.");
    }, [this] { finish({}); });
}

void NoteTransfer::finish(QString error)
{
    const trace::Flow context(flow_);
    trace::record(trace::Step::TransferResult, error.isEmpty() && !cancelled_
        ? trace::State::Success : trace::State::Failure);
    deleteLater();
    done_(cancelled_ ? tr("Đã hủy truyền tệp.") : std::move(error));
}
}
