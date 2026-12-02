#include "telemetry/Trace.hpp"
#include <algorithm>
#include "client/network/ApiClient.hpp"
#include "client/notes/NoteCodec.hpp"
#include "client/notes/ShareCodec.hpp"
#include "crypto/AesGcm.hpp"
#include "crypto/EnvelopeSignature.hpp"
#include "crypto/FileCipher.hpp"
#include "crypto/KeyEnvelope.hpp"
#include "launcher/TlsIdentity.hpp"

#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QEventLoop>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QThread>
#include <QUuid>
#include <gtest/gtest.h>
#include <stdexcept>
#include <utility>

namespace {
QString serverExecutable;

struct Response {
    int status = 0;
    QByteArray body;

    QJsonObject json() const { return QJsonDocument::fromJson(body).object(); }
};

Response call(sn::ApiClient& client, const QByteArray& method, const QString& path,
              const QByteArray& data = {}, const QByteArray& content = {})
{
    QEventLoop event;
    Response result;
    client.send(method, path, data, content, [&event, &result](int status, QByteArray body, const QString&) {
        result = {status, std::move(body)};
        event.quit();
    });
    event.exec();
    return result;
}

Response post(sn::ApiClient& client, const QString& path, const QJsonObject& data)
{
    return call(client, "POST", path, QJsonDocument(data).toJson(QJsonDocument::Compact), "application/json");
}

QString encoded(QByteArrayView data) { return QString::fromLatin1(data.toByteArray().toBase64()); }
QByteArray decoded(const QJsonObject& obj, const char* name) { return QByteArray::fromBase64(obj.value(name).toString().toLatin1()); }
QString uuid() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

class Instance {
public:
    explicit Instance(const QTemporaryDir& data)
    {
        const auto bindAddress = qEnvironmentVariable("SECURENOTE_INTEGRATION_ADDRESS", "127.0.0.1");
        const QHostAddress address(bindAddress);
        QTcpServer temporary;
        if (address.protocol() != QAbstractSocket::IPv4Protocol || !temporary.listen(address))
            throw std::runtime_error("Could not allocate a loopback port");
        const auto port = QString::number(temporary.serverPort());
        endpoint = QUrl(QStringLiteral("https://%1:%2").arg(bindAddress, port));
        const auto cert = data.filePath("tls.pem");
        const auto key = data.filePath("tls.key");
        pin = sn::ensureTlsIdentity(cert, key);
        process_.setWorkingDirectory(data.path());
        process_.setProgram(serverExecutable);
        process_.setArguments({"--server-only", "--listen", bindAddress, "--port", port, "--certificate", cert, "--private-key", key,
                               "--database", data.filePath("integration.sqlite"),
                               "--auth-secrets", data.filePath("server.vault"),
                               "--storage", data.filePath("files")});
    }

    ~Instance() { stop(); }

    bool start()
    {
        process_.start();
        if (!process_.waitForStarted())
            return false;
        sn::ApiClient readiness(endpoint, pin);
        for (int attempt = 0; attempt < 30 && process_.state() != QProcess::NotRunning; ++attempt) {
            if (call(readiness, "GET", "/api/v1/server/health").status == 200)
                return true;
            QThread::msleep(100);
        }
        return false;
    }

    void stop()
    {
        if (process_.state() != QProcess::NotRunning) {
            process_.kill();
            process_.waitForFinished();
        }
    }

    QUrl endpoint;
    QByteArray pin;

private:
    QProcess process_;
};
}

TEST(SecureNoteIntegration, DashboardReceivesScopedEventsFromServerProcess)
{
    using namespace sn::trace;
    QTemporaryDir data(QStringLiteral("D:/SecureNote-Build/test-data/dashboard-XXXXXX"));
    ASSERT_TRUE(data.isValid());
    Instance server(data);
    ASSERT_TRUE(server.start());
    sn::ApiClient client(server.endpoint, server.pin);
    const auto registerUser = [&](const QString& user) {
        return post(client, "/api/v1/auth/register", {{"username", user}, {"password", "integration password"},
            {"agreementKey", encoded(sn::agreementPublicKey(sn::randomBytes(32)))},
            {"signingKey", encoded(sn::signingPublicKey(sn::randomBytes(32)))}});
    };

    ASSERT_EQ(registerUser("unobserved").status, 200);
    EXPECT_TRUE(drain().isEmpty());
    subscribe(true);
    struct Unsubscribe { ~Unsubscribe() { subscribe(false); } } cleanup;
    ASSERT_EQ(registerUser("observed").status, 200);
    const auto registration = drain();
    const auto has = [](const QVector<Event>& events, Step step, State state, bool server) {
        return std::any_of(events.cbegin(), events.cend(), [=](const Event& event) {
            return event.step == step && event.state == state && event.server == server && event.timestamp > 0;
        });
    };
    EXPECT_TRUE(has(registration, Step::Request, State::Running, false));
    EXPECT_TRUE(has(registration, Step::PasswordHash, State::Success, true));
    EXPECT_TRUE(has(registration, Step::Register, State::Success, true));
    EXPECT_TRUE(has(registration, Step::Response, State::Success, false));

    const auto login = [&](const QString& user, const QString& password) {
        return post(client, "/api/v1/auth/login", {{"username", user}, {"password", password}});
    };
    ASSERT_EQ(login("observed", "incorrect integration password").status, 400);
    const auto denied = drain();
    EXPECT_TRUE(has(denied, Step::Login, State::Failure, true));
    EXPECT_TRUE(has(denied, Step::Response, State::Failure, false));
    EXPECT_FALSE(has(denied, Step::PasswordCheck, State::Failure, true));
    ASSERT_EQ(login("observed", "integration password").status, 200);
    const auto signedIn = drain();
    EXPECT_TRUE(has(signedIn, Step::PasswordCheck, State::Success, true));
    EXPECT_TRUE(has(signedIn, Step::IssueToken, State::Success, true));
}

TEST(SecureNoteIntegration, RegistersTwoAccountsSharesEncryptedBytesAndRestarts)
{
    QTemporaryDir data(QStringLiteral("D:/SecureNote-Build/test-data/integration-XXXXXX"));
    ASSERT_TRUE(data.isValid());
    Instance server(data);
    ASSERT_TRUE(server.start());
    sn::ApiClient alice(server.endpoint, server.pin);
    sn::ApiClient bob(server.endpoint, server.pin);
    sn::ApiClient visitor(server.endpoint, server.pin);
    sn::ApiClient wrongPin(server.endpoint, sn::randomBytes(32));
    EXPECT_EQ(call(wrongPin, "GET", "/api/v1/server/health").status, 0);

    const auto aliceKey = sn::randomBytes(32);
    const auto bobKey = sn::randomBytes(32);
    const auto signingSeed = sn::randomBytes(32);
    const auto alicePublic = sn::agreementPublicKey(aliceKey);
    const auto bobPublic = sn::agreementPublicKey(bobKey);
    const auto registerUser = [](auto& client, QString username, const QByteArray& agreement, const QByteArray& signing) {
        return post(client, "/api/v1/auth/register", {{"username", username}, {"password", "integration password"},
                    {"agreementKey", encoded(agreement)}, {"signingKey", encoded(signing)}});
    };
    ASSERT_EQ(registerUser(alice, "alice", alicePublic, sn::signingPublicKey(signingSeed)).status, 200);
    const auto recipient = registerUser(bob, "bob", bobPublic, sn::signingPublicKey(sn::randomBytes(32)));
    ASSERT_EQ(recipient.status, 200);
    const auto bobId = recipient.json().value("id").toString();
    ASSERT_FALSE(bobId.isEmpty());

    const auto login = [](auto& client, QString name) {
        const auto response = post(client, "/api/v1/auth/login", {{"username", name}, {"password", "integration password"}});
        const auto obj = response.json();
        client.setTokens(obj.value("access").toString().toLatin1(), obj.value("refresh").toString().toLatin1());
        return response.status;
    };
    ASSERT_EQ(login(alice, "alice"), 200);
    ASSERT_EQ(login(bob, "bob"), 200);
    const auto note = uuid();
    const auto key = sn::randomBytes(32);
    QByteArray plaintext(1024 * 1024 + 1024, 'x');
    plaintext.replace(1024 * 1024, 8, QByteArray::fromHex("48656c6c6f00ff0a"));
    QBuffer input;
    input.setData(plaintext);
    QBuffer output;
    ASSERT_TRUE(input.open(QIODevice::ReadOnly));
    ASSERT_TRUE(output.open(QIODevice::WriteOnly));
    sn::encryptFile(input, output, key, sn::noteContext(note), plaintext.size());
    const auto encrypted = output.data();
    ASSERT_EQ(post(alice, "/api/v1/notes",
                   {{"id", note}, {"ownerKey", encoded(sn::wrapKey(alicePublic, key, sn::noteContext(note)))},
                    {"metadata", encoded(sn::sealMetadata(key, note, "integration.bin"))},
                    {"size", encrypted.size()}}).status, 200);
    constexpr qsizetype chunkSize = 1024 * 1024;
    const auto ownerChunk = [note](qsizetype offset) {
        return QStringLiteral("/api/v1/notes/chunk?id=%1&offset=%2").arg(note).arg(offset);
    };
    for (qsizetype offset = 0; offset < encrypted.size(); offset += chunkSize) {
        const auto bytes = encrypted.mid(offset, chunkSize);
        ASSERT_EQ(call(alice, "PUT", ownerChunk(offset), bytes, "application/octet-stream").status, 200);
    }
    EXPECT_EQ(call(bob, "GET", ownerChunk(0)).status, 400);

    const sn::ShareLink share{uuid(), sn::randomBytes(32), {}};
    const auto wrapped = sn::wrapPrivateShare(share.id, note, bobPublic, signingSeed, key);
    ASSERT_EQ(post(alice, "/api/v1/shares/create",
                   {{"id", share.id}, {"note", note}, {"recipient", bobId},
                    {"capability", encoded(share.capability)}, {"envelope", encoded(wrapped)},
                    {"expires", QDateTime::currentSecsSinceEpoch() + 600}, {"limit", 1}}).status, 200);
    const QJsonObject redeem{{"id", share.id}, {"capability", encoded(share.capability)}};
    ASSERT_EQ(post(visitor, "/api/v1/shares/redeem", redeem).status, 400);
    const auto grant = post(bob, "/api/v1/shares/redeem", redeem);
    ASSERT_EQ(grant.status, 200);
    const auto dataGrant = grant.json();
    const auto receivedKey = sn::unwrapPrivateShare(share.id, note, bobKey,
                                                   decoded(dataGrant, "envelope"), sn::signingPublicKey(signingSeed));
    EXPECT_EQ(receivedKey, key);
    const auto requestChunk = [&dataGrant](qsizetype offset) {
        return QJsonObject{{"ticket", dataGrant.value("ticket")}, {"offset", offset}};
    };
    QByteArray downloaded;
    for (qsizetype offset = 0; offset < encrypted.size(); offset += chunkSize) {
        const auto response = post(bob, "/api/v1/shares/chunk", requestChunk(offset));
        ASSERT_EQ(response.status, 200);
        downloaded += response.body;
    }
    QBuffer cipher;
    cipher.setData(downloaded);
    QBuffer recovered;
    ASSERT_TRUE(cipher.open(QIODevice::ReadOnly));
    ASSERT_TRUE(recovered.open(QIODevice::WriteOnly));
    sn::decryptFile(cipher, recovered, receivedKey, sn::noteContext(note));
    EXPECT_EQ(QCryptographicHash::hash(recovered.data(), QCryptographicHash::Sha256),
              QCryptographicHash::hash(plaintext, QCryptographicHash::Sha256));
    EXPECT_EQ(post(bob, "/api/v1/shares/redeem", redeem).status, 400);
    ASSERT_EQ(post(alice, "/api/v1/shares/revoke", {{"id", share.id}}).status, 200);
    EXPECT_EQ(post(bob, "/api/v1/shares/chunk", requestChunk(0)).status, 400);

    const sn::ShareLink publicLink{uuid(), sn::randomBytes(32), sn::randomBytes(32)};
    ASSERT_EQ(post(alice, "/api/v1/shares/create",
                   {{"id", publicLink.id}, {"note", note}, {"capability", encoded(publicLink.capability)},
                    {"envelope", encoded(sn::wrapPublicShare(publicLink, note, key))},
                    {"expires", QDateTime::currentSecsSinceEpoch() + 600}, {"limit", 1}}).status, 200);
    const auto publicGrant = post(visitor, "/api/v1/shares/redeem",
                                  {{"id", publicLink.id}, {"capability", encoded(publicLink.capability)}});
    ASSERT_EQ(publicGrant.status, 200);
    EXPECT_EQ(sn::unwrapPublicShare(publicLink, note, decoded(publicGrant.json(), "envelope")), key);

    server.stop();
    ASSERT_TRUE(server.start());
    sn::ApiClient restored(server.endpoint, server.pin);
    ASSERT_EQ(login(restored, "alice"), 200);
    QByteArray persisted;
    for (qsizetype offset = 0; offset < encrypted.size(); offset += chunkSize) {
        const auto response = call(restored, "GET", ownerChunk(offset));
        ASSERT_EQ(response.status, 200);
        persisted += response.body;
    }
    EXPECT_EQ(persisted, encrypted);
}

int main(int argc, char** argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    QCoreApplication app(argc, argv);
    if (app.arguments().size() != 2)
        return 2;
    serverExecutable = app.arguments().last();
    return RUN_ALL_TESTS();
}
