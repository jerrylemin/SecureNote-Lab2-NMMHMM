#include "server/application/RequestTrace.hpp"
#include "server/application/OperatorActivity.hpp"
#include "NoteRoutes.hpp"
#include "NoteStorage.hpp"
#include "server/auth/Accounts.hpp"

#include <QThreadPool>
#include <drogon/drogon.h>
#include <stdexcept>

namespace sn {
namespace {
using Request = drogon::HttpRequestPtr;
using Reply = std::function<void(const drogon::HttpResponsePtr&)>;

QString param(const Request& request, const std::string& key)
{
    return QString::fromStdString(request->getParameter(key));
}

qint64 offset(const Request& request)
{
    bool ok = false;
    const auto value = param(request, "offset").toLongLong(&ok);
    if (!ok)
        throw std::invalid_argument("Invalid offset");
    return value;
}

QByteArray decode(const Json::Value& body, const char* key)
{
    if (!body[key].isString())
        throw std::invalid_argument("Missing encrypted field");
    const auto encoded = QByteArray::fromStdString(body[key].asString());
    auto result = QByteArray::fromBase64Encoding(encoded, QByteArray::AbortOnBase64DecodingErrors);
    if (!result || result.decoded.toBase64() != encoded)
        throw std::invalid_argument("Invalid encrypted field");
    return std::move(result.decoded);
}

template <typename Operation>
void route(const char* path, drogon::HttpMethod method, std::shared_ptr<Accounts> accounts,
           std::shared_ptr<QThreadPool> workers, Operation op)
{
    drogon::app().registerHandler(path, [accounts, workers, op](const Request& request, Reply&& reply) {
        const auto respond = std::make_shared<Reply>(std::move(reply));
        const auto task = [accounts, request, op, respond] {
            telemetry::Activity activity(request);
            trace::RequestTrace observed(true);
            drogon::HttpResponsePtr response;
            try {
                const auto header = QByteArray::fromStdString(request->getHeader("authorization"));
                if (!header.startsWith("Bearer "))
                    throw std::invalid_argument("Authorization required");
                const auto owner = accounts->authenticate(QByteArrayView(header).sliced(7));
                response = op(request, owner);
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
        if (!workers->tryStart(task)) {
            auto response = drogon::HttpResponse::newHttpResponse();
            response->setStatusCode(drogon::k429TooManyRequests);
            (*respond)(response);
        }
    }, {method});
}
}

void registerNoteRoutes(std::shared_ptr<Accounts> accounts, std::shared_ptr<NoteStorage> notes)
{
    const auto workers = std::make_shared<QThreadPool>();
    workers->setMaxThreadCount(4);
    route("/api/v1/notes", drogon::Post, accounts, workers, [notes](const Request& request, const QString& owner) {
        const auto body = request->getJsonObject();
        if (!body || !body->isObject() || !(*body)["id"].isString() || !(*body)["size"].isInt64())
            throw std::invalid_argument("Invalid note draft");
        notes->create(owner, {QString::fromStdString((*body)["id"].asString()), decode(*body, "ownerKey"),
                              decode(*body, "metadata"), (*body)["size"].asInt64()});
        return drogon::HttpResponse::newHttpJsonResponse(Json::Value(Json::objectValue));
    });
    route("/api/v1/notes", drogon::Get, accounts, workers, [notes](const Request& request, const QString& owner) {
        Json::Value result(Json::arrayValue);
        for (const auto& note : notes->list(owner, param(request, "trash") == "1")) {
            Json::Value item;
            item["id"] = note.id.toStdString();
            item["ownerKey"] = note.ownerKey.toBase64().toStdString();
            item["metadata"] = note.metadata.toBase64().toStdString();
            item["size"] = static_cast<Json::Int64>(note.size);
            result.append(item);
        }
        return drogon::HttpResponse::newHttpJsonResponse(result);
    });
    route("/api/v1/notes/chunk", drogon::Put, accounts, workers, [notes](const Request& request, const QString& owner) {
        const auto bytes = request->body();
        bool complete = false;
        const auto received = notes->writeChunk(owner, param(request, "id"), offset(request),
                                                 QByteArrayView(bytes.data(), bytes.size()), &complete);
        telemetry::Activity::transferComplete(complete);
        Json::Value result;
        result["received"] = static_cast<Json::Int64>(received);
        return drogon::HttpResponse::newHttpJsonResponse(result);
    });
    route("/api/v1/notes/chunk", drogon::Get, accounts, workers, [notes](const Request& request, const QString& owner) {
        bool complete = false;
        const auto bytes = notes->readChunk(owner, param(request, "id"), offset(request), &complete);
        telemetry::Activity::transferComplete(complete);
        auto response = drogon::HttpResponse::newHttpResponse();
        response->setContentTypeCode(drogon::CT_APPLICATION_OCTET_STREAM);
        response->setBody(bytes.toStdString());
        return response;
    });
    route("/api/v1/notes/metadata", drogon::Put, accounts, workers, [notes](const Request& request, const QString& owner) {
        const auto body = request->getJsonObject();
        if (!body || !body->isObject())
            throw std::invalid_argument("Invalid encrypted metadata");
        notes->rename(owner, param(request, "id"), decode(*body, "metadata"));
        return drogon::HttpResponse::newHttpJsonResponse(Json::Value(Json::objectValue));
    });
    route("/api/v1/notes/restore", drogon::Post, accounts, workers, [notes](const Request& request, const QString& owner) {
        notes->restore(owner, param(request, "id"));
        return drogon::HttpResponse::newHttpJsonResponse(Json::Value(Json::objectValue));
    });
    route("/api/v1/notes/purge", drogon::Delete, accounts, workers, [notes](const Request& request, const QString& owner) {
        notes->purge(owner, param(request, "id"));
        return drogon::HttpResponse::newHttpJsonResponse(Json::Value(Json::objectValue));
    });
    route("/api/v1/notes", drogon::Delete, accounts, workers, [notes](const Request& request, const QString& owner) {
        notes->markDeleted(owner, param(request, "id"));
        return drogon::HttpResponse::newHttpJsonResponse(Json::Value(Json::objectValue));
    });
}
}
