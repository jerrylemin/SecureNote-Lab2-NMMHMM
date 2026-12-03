#include "discovery/Discovery.hpp"
#include "Server.hpp"
#include "OperatorPipe.hpp"
#include "server/database/Database.hpp"
#include "server/auth/Accounts.hpp"
#include "server/auth/AuthRoutes.hpp"
#include "server/notes/NoteRoutes.hpp"
#include "server/notes/NoteStorage.hpp"
#include "server/shares/ShareRoutes.hpp"
#include "server/shares/Shares.hpp"
#include "client/local_storage/IdentityVault.hpp"
#include "crypto/AesGcm.hpp"
#include <sodium.h>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <drogon/drogon.h>
#include <stdexcept>
#include <thread>
#include "launcher/StopEvent.hpp"

int runServer(int argc, char** argv)
{
    QCoreApplication application(argc, argv);
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addOptions({
        { "server-only", QStringLiteral("Run the HTTPS server.") },
        { "lan-only", QStringLiteral("Restrict client access to loopback or a Private LAN.") },
        { "listen", QStringLiteral("Listener address."), "address", "127.0.0.1" },
        { "port", QStringLiteral("HTTPS port."), "port", "8443" },
        { "certificate", QStringLiteral("TLS certificate in PEM format."), "path" },
        { "private-key", QStringLiteral("TLS private key in PEM format."), "path" },
        { "database", QStringLiteral("SQLite database path."), "path" },
        { "file-limit-mib", QStringLiteral("Maximum plaintext file size, in MiB."), "size", "1024" },
        { "stop-event", QStringLiteral("Local launcher shutdown event."), "name" },
        { "storage", QStringLiteral("Encrypted storage directory."), "path" },
        { "auth-secrets", QStringLiteral("DPAPI-protected server secrets path."), "path" }
    });
    parser.process(application);
    const auto certificate = parser.value("certificate");
    const auto privateKey = parser.value("private-key");
    const auto database = parser.value("database");
    bool portOk = false;
    const auto port = parser.value("port").toUShort(&portOk);
    if (!portOk || !port || !QFileInfo(certificate).isFile() ||
        !QFileInfo(privateKey).isFile() || database.isEmpty())
        throw std::invalid_argument("Server requires valid --port, --certificate, --private-key and --database.");

    const auto secretFile = parser.value("auth-secrets");
    if (secretFile.isEmpty())
        throw std::invalid_argument("Server requires --auth-secrets.");
    if (!QFileInfo::exists(secretFile)) {
        if (QFileInfo::exists(database))
            throw std::runtime_error("Server secrets are missing for the existing database.");
        auto generated = sn::randomBytes(64);
        sn::storeIdentity(secretFile, generated);
        sodium_memzero(generated.data(), static_cast<size_t>(generated.size()));
    }
    auto secret = sn::loadIdentity(secretFile);
    auto accounts = std::make_shared<sn::Accounts>(database, secret.first(32), secret.last(32));
    auto shares = std::make_shared<sn::Shares>(database, secret.first(32));
    sodium_memzero(secret.data(), static_cast<size_t>(secret.size()));
    sn::Database storage(database);
    bool limitOk = false;
    const auto fileLimit = parser.value("file-limit-mib").toLongLong(&limitOk);
    if (!limitOk)
        throw std::invalid_argument("Invalid --file-limit-mib");
    auto notes = std::make_shared<sn::NoteStorage>(database, parser.value("storage"), fileLimit);
    sn::registerAuthRoutes(accounts);
    sn::registerNoteRoutes(accounts, notes);
    sn::registerShareRoutes(accounts, std::move(shares), std::move(notes));
    const auto documentRoot = QDir(parser.value("storage")).filePath(".empty-http-root");
    if (!QDir().mkpath(documentRoot))
        throw std::runtime_error("Could not isolate the HTTP document root");
    auto& server = drogon::app();
    // Chỉ route API được phép đọc dữ liệu. Không phục vụ tệp từ thư mục làm việc của server.
    server.setDocumentRoot(documentRoot.toStdString());
    server.setFileTypes({});
    server.setMaxConnectionNum(64);
    server.setMaxConnectionNumPerIP(16);
    server.setIdleConnectionTimeout(60);
    server.setClientMaxBodySize(1024 * 1024);
    server.setClientMaxMemoryBodySize(1024 * 1024);
    server.setUploadPath(parser.value("storage").toStdString());
    if (parser.isSet("lan-only")) {
        // Ràng buộc thêm ở server. Quy tắc Firewall do Windows quản lý độc lập.
        server.registerSyncAdvice([](const drogon::HttpRequestPtr& request) -> drogon::HttpResponsePtr {
            const QHostAddress local(QString::fromStdString(request->localAddr().toIp()));
            const QHostAddress peer(QString::fromStdString(request->peerAddr().toIp()));
            if (sn::acceptsLanPeer(local, peer))
                return nullptr;
            auto response = drogon::HttpResponse::newHttpResponse();
            response->setStatusCode(drogon::k403Forbidden);
            return response;
        });
    }
    server.addListener(parser.value("listen").toStdString(), port, true,
                       certificate.toStdString(), privateKey.toStdString());
    server.registerHandler("/api/v1/server/health",
        [accounts](const drogon::HttpRequestPtr& request, std::function<void(const drogon::HttpResponsePtr&)>&& reply) {
            Json::Value health;
            health["status"] = "ready";
            health["name"] = "SecureNote";
            if (request->peerAddr().isLoopbackIp()) {
                try {
                    health["activeSessions"] = static_cast<Json::Int64>(accounts->activeSessionCount());
                } catch (const std::exception&) {
                    health["sessionStatus"] = "unavailable";
                }
            }
            reply(drogon::HttpResponse::newHttpJsonResponse(health));
        }, {drogon::Get});
    sn::telemetry::OperatorPipe operatorPipe(database);
    std::jthread operatorWorker([&operatorPipe](std::stop_token stop) {
        while (!stop.stop_requested()) {
            operatorPipe.poll();
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    });
    const auto eventName = parser.value("stop-event");
    if (!eventName.isEmpty()) {
        auto event = std::make_shared<sn::StopEvent>(eventName, false);
        server.registerBeginningAdvice([event, &server] {
            server.getLoop()->runEvery(0.2, [event, &server] {
                if (event->wait(0))
                    server.quit();
            });
        });
    }
    server.run();
    return 0;
}
