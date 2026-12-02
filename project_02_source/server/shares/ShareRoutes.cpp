#include "server/application/RequestTrace.hpp"
#include "server/application/OperatorActivity.hpp"
#include "ShareRoutes.hpp"
#include "Shares.hpp"
#include "server/auth/Accounts.hpp"
#include "server/notes/NoteStorage.hpp"

#include <QDateTime>
#include <QThreadPool>
#include <drogon/drogon.h>
#include <stdexcept>

namespace sn {
namespace {
using Request = drogon::HttpRequestPtr;
using Reply = std::function<void(const drogon::HttpResponsePtr&)>;

QString field(const Json::Value& body, const char* key, bool optional = false)
{
    if (optional && !body.isMember(key))
        return {};
    if (!body[key].isString())
        throw std::invalid_argument("Missing share field");
    return QString::fromStdString(body[key].asString());
}

qint64 number(const Json::Value& body, const char* key)
{
    if (!body[key].isInt64())
        throw std::invalid_argument("Invalid share number");
    return body[key].asInt64();
}

QByteArray decode(const Json::Value& body, const char* key)
{
    const auto encoded = field(body, key).toLatin1();
    auto decoded = QByteArray::fromBase64Encoding(encoded, QByteArray::AbortOnBase64DecodingErrors);
    if (!decoded || decoded.decoded.toBase64() != encoded)
        throw std::invalid_argument("Invalid share field");
    return std::move(decoded.decoded);
}

QString userFor(Accounts& accounts, const Request& request, bool optional)
{
    const auto authorization = QByteArray::fromStdString(request->getHeader("authorization"));
    if (optional && authorization.isEmpty())
        return {};
    if (!authorization.startsWith("Bearer "))
        throw std::invalid_argument("Authentication required");
    return accounts.authenticate(QByteArrayView(authorization).sliced(7));
}

struct ShareWorkers {
    QThreadPool pool;
    ShareWorkers() { pool.setMaxThreadCount(2); }
    ~ShareWorkers() { pool.waitForDone(); }
};

template<typename Operation>
void route(const char* path, std::shared_ptr<ShareWorkers> workers, Operation operation)
{
    drogon::app().registerHandler(path, [workers, operation](const Request& request, Reply&& reply) {
        const auto respond = std::make_shared<Reply>(std::move(reply));
        const auto task = [request, respond, operation] {
            telemetry::Activity activity(request);
            trace::RequestTrace observed(true);
            drogon::HttpResponsePtr response;
            try {
                const auto body = request->getJsonObject();
                if (request->body().size() > 8192 || !body || !body->isObject())
                    throw std::invalid_argument("Invalid share request");
                response = operation(request, *body);
            } catch (const std::invalid_argument&) {
                response = drogon::HttpResponse::newHttpResponse();
                response->setStatusCode(drogon::k400BadRequest);
            } catch (const std::exception&) {
                response = drogon::HttpResponse::newHttpResponse();
                response->setStatusCode(drogon::k500InternalServerError);
            }
            response->addHeader("cache-control", "no-store");
            activity.finish(static_cast<int>(response->statusCode()), observed);
            if (request->getHeader(trace::requestHeader) == "1")
                attachTrace(response, observed);
            (*respond)(response);
        };
        if (!workers->pool.tryStart(task)) {
            auto response = drogon::HttpResponse::newHttpResponse();
            response->setStatusCode(drogon::k429TooManyRequests);
            (*respond)(response);
        }
    }, {drogon::Post});
}
}

void registerShareRoutes(std::shared_ptr<Accounts> accounts, std::shared_ptr<Shares> shares,
                         std::shared_ptr<NoteStorage> notes)
{
    const auto workers = std::make_shared<ShareWorkers>();
    route("/api/v1/shares/create", workers, [accounts, shares](const Request& request, const Json::Value& body) {
        const auto recipient = field(body, "recipient", true);
        shares->create(userFor(*accounts, request, false),
                       {field(body, "id"), field(body, "note"), field(body, "recipient", true),
                        decode(body, "capability"), decode(body, "envelope"), field(body, "password", true).toUtf8(),
                        number(body, "expires"), number(body, "limit")});
        telemetry::Activity::recipient(recipient);
        return drogon::HttpResponse::newHttpJsonResponse(Json::Value(Json::objectValue));
    });
    route("/api/v1/shares/redeem", workers, [accounts, shares](const Request& request, const Json::Value& body) {
        const auto grant = shares->redeem(field(body, "id"), decode(body, "capability"),
                                          userFor(*accounts, request, true), field(body, "password", true).toUtf8(),
                                          QDateTime::currentSecsSinceEpoch());
        Json::Value result;
        telemetry::Activity::publicVisitor();
        telemetry::Activity::sender(grant.ownerId);
        result["id"] = grant.noteId.toStdString();
        result["size"] = static_cast<Json::Int64>(grant.size);
        result["metadata"] = grant.metadata.toBase64().toStdString();
        result["envelope"] = grant.envelope.toBase64().toStdString();
        result["ticket"] = grant.ticket.toBase64().toStdString();
        return drogon::HttpResponse::newHttpJsonResponse(result);
    });
    route("/api/v1/shares/chunk", workers, [accounts, shares, notes](const Request& request, const Json::Value& body) {
        const auto user = userFor(*accounts, request, true);
        const auto ticket = decode(body, "ticket");
        const auto id = shares->authorizeDownload(ticket, user);
        bool complete = false;
        const auto data = notes->readSharedChunk(id, number(body, "offset"), &complete);
        shares->authorizeDownload(ticket, user);
        telemetry::Activity::publicVisitor();
        telemetry::Activity::transferComplete(complete);
        auto response = drogon::HttpResponse::newHttpResponse();
        response->setContentTypeCode(drogon::CT_APPLICATION_OCTET_STREAM);
        response->setBody(data.toStdString());
        return response;
    });
    route("/api/v1/shares/list", workers, [accounts, shares](const Request& request, const Json::Value& body) {
        if (!body["incoming"].isBool())
            throw std::invalid_argument("Choose incoming or outgoing shares");
        Json::Value result(Json::objectValue);
        result["now"] = static_cast<Json::Int64>(QDateTime::currentSecsSinceEpoch());
        result["items"] = Json::Value(Json::arrayValue);
        for (const auto& share : shares->list(userFor(*accounts, request, false), body["incoming"].asBool())) {
            Json::Value row(Json::objectValue);
            row["id"] = share.id.toStdString();
            row["note"] = share.noteId.toStdString();
            row["peer"] = share.peer.toStdString();
            row["expires"] = static_cast<Json::Int64>(share.expiresAt);
            row["remaining"] = static_cast<Json::Int64>(share.remaining);
            row["revoked"] = share.revoked;
            result["items"].append(row);
        }
        return drogon::HttpResponse::newHttpJsonResponse(result);
    });
    route("/api/v1/shares/delete", workers, [accounts, shares](const Request& request, const Json::Value& body) {
        shares->remove(userFor(*accounts, request, false), field(body, "id"));
        return drogon::HttpResponse::newHttpJsonResponse(Json::Value(Json::objectValue));
    });
    route("/api/v1/shares/revoke", workers, [accounts, shares](const Request& request, const Json::Value& body) {
        shares->revoke(userFor(*accounts, request, false), field(body, "id"));
        return drogon::HttpResponse::newHttpJsonResponse(Json::Value(Json::objectValue));
    });
}
}
