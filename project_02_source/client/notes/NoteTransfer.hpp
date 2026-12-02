#pragma once

#include <QObject>
#include <QPointer>
#include <QJsonObject>
#include <functional>
#include <memory>
#include <utility>

class QIODevice;
class QTemporaryFile;
class QThread;
class QNetworkReply;

namespace sn {
class ApiClient;

class NoteTransfer : public QObject {
public:
    using Done = std::function<void(QString error)>;
    NoteTransfer(ApiClient& api, Done done, QObject* parent, quint64 flow = 0);
    ~NoteTransfer() override;
    void cancel();
    void setProgress(std::function<void(int)> progress) { progress_ = std::move(progress); }
    void uploadText(const QString& name, QByteArray text, QByteArray privateKey);
    void upload(const QString& file, QByteArray privateKey);
    void downloadShared(const QString& destination, const QJsonObject& grant, QByteArray key);
    void download(const QString& destination, const QJsonObject& metadata, QByteArray privateKey);

private:
    void uploadSource(QString name, QByteArray privateKey, std::function<std::unique_ptr<QIODevice>()> source);
    void performFileWork(std::function<void()> work, std::function<void()> completed);
    void preparedUpload(const QJsonObject& draft);
    void uploadNext();
    void downloadNext();
    void decryptDownload();
    void finish(QString error);

    ApiClient& api_;
    const quint64 flow_;
    Done done_;
    std::function<void(int)> progress_;
    QPointer<QNetworkReply> pending_;
    bool cancelled_ = false;
    std::unique_ptr<QTemporaryFile> encrypted_;
    QString id_;
    QString destination_;
    QByteArray key_;
    QString ticket_;
    QThread* worker_ = nullptr;
    QString fileError_;
    qint64 offset_ = 0;
    qint64 size_ = 0;
};
}
