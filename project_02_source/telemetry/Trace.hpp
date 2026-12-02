#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QVector>
#include <chrono>
#include <exception>
#include <functional>

namespace sn::trace {
enum class Step {
    Request, Response, Register, Login, Authenticate, PasswordHash, PasswordCheck,
    IssueToken, VerifyToken, GenerateKey, Encrypt, Decrypt, Seal, Open,
    Wrap, Unwrap, Sign, VerifySignature, Database, Store, Load,
    CreateLink, RedeemLink, RevokeLink, CheckDownload, ParseLink, Upload, Download, RecipientRequest, RecipientResponse, Nonce, ExpiredLink, PinCheck, Count
};
enum class State { Running, Success, Failure };
struct Event {
    Step step;
    State state;
    qint64 timestamp;
    qint64 elapsed;
    bool server;
    int progress = -1;
};
inline constexpr auto requestHeader = "x-securenote-observe";
inline constexpr auto responseHeader = "x-securenote-events";
void subscribe(bool enabled, std::function<void()> notify = {});
QVector<Event> drain();
bool subscribed();
void record(Step step, State state, qint64 elapsed = 0, int progress = -1);
void receive(QByteArrayView header);

class Silence {
public:
    Silence();
    ~Silence();
    Silence(const Silence&) = delete;
    Silence& operator=(const Silence&) = delete;
};

class RequestTrace {
public:
    explicit RequestTrace(bool enabled);
    ~RequestTrace();
    QByteArray serialize(bool successful) const;
private:
    QVector<Event> events_;
    QVector<Event>* previous_;
};

class Scope {
public:
    explicit Scope(Step step);
    ~Scope();
    void failed() { failed_ = true; }
    qint64 elapsed() const;
private:
    Step step_;
    bool active_;
    bool failed_ = false;
    int exceptions_ = std::uncaught_exceptions();
    std::chrono::steady_clock::time_point start_;
};
}
