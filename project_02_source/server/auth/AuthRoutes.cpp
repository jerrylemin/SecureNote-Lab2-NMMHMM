#include "server/application/RequestTrace.hpp"
#include "server/application/OperatorActivity.hpp"
#include "AuthRoutes.hpp"
#include "Accounts.hpp"

#include <QElapsedTimer>
#include <QThreadPool>
#include <drogon/drogon.h>
#include <atomic>
#include <memory>
#include <mutex>
#include <stdexcept>

namespace sn {
namespace {
using Reply = std::function<void(const drogon::HttpResponsePtr&)>;
using Request = drogon::HttpRequestPtr;
using Status = drogon::HttpStatusCode;

struct AuthWorkers {
    QThreadPool pool;
    QElapsedTimer window;
    std::mutex mutex;
    int started = 0;
    std::atomic<int> pending{0};

    AuthWorkers() { pool.setMaxThreadCount(2); window.start(); }

    ~AuthWorkers() { pool.waitForDone(); }

    bool accept()
    {
        std::lock_guard lock(mutex);
        if (window.elapsed() >= 10000) {
            window.restart();
            started = 0;
        }
        if (started >= 20 || pending.load() >= 8)
            return false;
        ++started;
        ++pending;
        return true;
    }
};

void send(const Reply& reply, Status status, const Json::Value& body)
{
    auto response = drogon::HttpResponse::newHttpJsonResponse(body);
    response->setStatusCode(status);
    response->addHeader("cache-control", "no-store");
    reply(response);
}

void error(const Reply& reply, Status status, const char* message)
{
    Json::Value body;
    body["error"] = message;
    send(reply, status, body);
}

Json::Value input(const Request& request)
{
    if (request->body().size() > 8192)
        throw std::invalid_argument("Oversized request");
    const auto body = request->getJsonObject();
    if (!body || !body->isObject())
        throw std::invalid_argument("Invalid JSON body");
    return *body;
}

QByteArray field(const Json::Value& body, const char* name)
{
    if (!body[name].isString())
        throw std::invalid_argument("Missing field");
    return QByteArray::fromStdString(body[name].asString());
}

Credentials credentials(const Json::Value& body)
{
    return {QString::fromUtf8(field(body, "username")), field(body, "password")};
}

QByteArray identityKey(const Json::Value& body, const char* name)
{
    const auto value = field(body, name);
    auto result = QByteArray::fromBase64Encoding(value, QByteArray::AbortOnBase64DecodingErrors);
    if (!result || result.decoded.size() != 32 || result.decoded.toBase64() != value)
        throw std::invalid_argument("Invalid public identity key");
    return std::move(result.decoded);
}

QByteArray accessToken(const Request& request)
{
    const auto authorization = QByteArray::fromStdString(request->getHeader("authorization"));
    if (!authorization.startsWith("Bearer "))
        throw std::invalid_argument("Missing access token");
    return authorization.sliced(7);
}

Json::Value tokenBody(const Tokens& tokens)
{
    Json::Value body;
    body["access"] = tokens.access.toStdString();
    body["refresh"] = tokens.refresh.toStdString();
    return body;
}

template <typename Operation>
void route(const char* path, const std::shared_ptr<AuthWorkers>& workers, Operation operation)
{
    drogon::app().registerHandler(path, [workers, operation](const Request& request, Reply&& reply) {
        if (!workers->accept()) {
            error(reply, drogon::k429TooManyRequests, "Try again later");
            return;
        }
        workers->pool.start([state = workers.get(), request, reply = std::move(reply), operation] {
            struct Slot {
                AuthWorkers* state;
                ~Slot() { --state->pending; }
            } slot{state};
            telemetry::Activity activity(request);
            trace::RequestTrace observed(true);
            const Reply tracedReply = [&reply, &observed, &activity, &request](const drogon::HttpResponsePtr& response) {
                activity.finish(static_cast<int>(response->statusCode()), observed);
                if (request->getHeader(trace::requestHeader) == "1")
                    attachTrace(response, observed);
                reply(response);
            };
            try {
                send(tracedReply, drogon::k200OK, operation(request));
            } catch (const std::invalid_argument&) {
                error(tracedReply, drogon::k400BadRequest, "Invalid request or credentials");
            } catch (const std::exception&) {
                error(tracedReply, drogon::k500InternalServerError, "Request failed");
            }
        });
    }, {drogon::Post});
}
}

void registerAuthRoutes(std::shared_ptr<Accounts> accounts)
{
    const auto workers = std::make_shared<AuthWorkers>();
    route("/api/v1/auth/register", workers, [accounts](const Request& request) {
        const auto body = input(request);
        Json::Value response;
        response["id"] = accounts->registerUser(credentials(body), identityKey(body, "agreementKey"),
                                                identityKey(body, "signingKey")).toStdString();
        return response;
    });
    route("/api/v1/auth/login", workers, [accounts](const Request& request) {
        return tokenBody(accounts->login(credentials(input(request))));
    });
    route("/api/v1/auth/refresh", workers, [accounts](const Request& request) {
        return tokenBody(accounts->refresh(field(input(request), "refresh")));
    });
    route("/api/v1/users/identity", workers, [accounts](const Request& request) {
        const auto authorization = QByteArray::fromStdString(request->getHeader("authorization"));
        if (!authorization.startsWith("Bearer "))
            throw std::invalid_argument("Missing access token");
        accounts->authenticate(QByteArrayView(authorization).sliced(7));
        const auto found = accounts->identity(QString::fromUtf8(field(input(request), "username")));
        Json::Value response;
        response["id"] = found.id.toStdString();
        response["agreementKey"] = found.agreement.toBase64().toStdString();
        response["signingKey"] = found.signing.toBase64().toStdString();
        return response;
    });
    route("/api/v1/sessions/list", workers, [accounts](const Request& request) {
        Json::Value result(Json::arrayValue);
        for (const auto& session : accounts->sessions(accessToken(request))) {
            Json::Value item;
            item["id"] = session.id.toStdString();
            item["expires"] = static_cast<Json::Int64>(session.expiresAt);
            item["current"] = session.current;
            result.append(item);
        }
        return result;
    });
    route("/api/v1/sessions/revoke", workers, [accounts](const Request& request) {
        accounts->revokeSession(accessToken(request), QString::fromUtf8(field(input(request), "id")));
        return Json::Value(Json::objectValue);
    });
    route("/api/v1/auth/password", workers, [accounts](const Request& request) {
        const auto authorization = QByteArray::fromStdString(request->getHeader("authorization"));
        if (!authorization.startsWith("Bearer "))
            throw std::invalid_argument("Missing access token");
        const auto body = input(request);
        accounts->changePassword(QByteArrayView(authorization).sliced(7), field(body, "previous"), field(body, "replacement"));
        return Json::Value(Json::objectValue);
    });
    route("/api/v1/session/heartbeat", workers, [accounts](const Request& request) {
        accounts->authenticate(accessToken(request));
        return Json::Value(Json::objectValue);
    });
    route("/api/v1/auth/logout", workers, [accounts](const Request& request) {
        const auto authorization = QByteArray::fromStdString(request->getHeader("authorization"));
        if (!authorization.startsWith("Bearer "))
            throw std::invalid_argument("Missing access token");
        accounts->logout(QByteArrayView(authorization).sliced(7));
        return Json::Value(Json::objectValue);
    });
}
}
