#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <sddl.h>
#include "OperatorPipe.hpp"
#include "OperatorActivity.hpp"
#include "telemetry/DashboardProtocol.hpp"
#include <QJsonDocument>
#include <stdexcept>

namespace sn::telemetry {
namespace {
QString ownerSddl()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        throw std::runtime_error("Cannot read operator identity");
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    QByteArray buffer(size, Qt::Uninitialized);
    const bool ok = size && GetTokenInformation(token, TokenUser, buffer.data(), size, &size);
    CloseHandle(token);
    LPWSTR sid = nullptr;
    if (!ok || !ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(buffer.data())->User.Sid, &sid))
        throw std::runtime_error("Cannot resolve operator SID");
    // Đường ống cho đúng SID Windows của tiến trình máy chủ.
    const auto sddl = QStringLiteral("D:P(A;;GA;;;") + QString::fromWCharArray(sid) + ')';
    LocalFree(sid);
    return sddl;
}
}
struct OperatorPipe::State {
    QString database;
    HANDLE pipe = INVALID_HANDLE_VALUE;
    HANDLE signal = nullptr;
    OVERLAPPED io{};
    QByteArray payload;
    enum { Start, Connecting, Writing } phase = Start;
    QElapsedTimer deadline;
    explicit State(QString path) : database(std::move(path)) {}
    ~State()
    {
        if (pipe != INVALID_HANDLE_VALUE) {
            if (phase != Start) {
                CancelIoEx(pipe, &io);
                DWORD unused;
                GetOverlappedResult(pipe, &io, &unused, TRUE);
            }
            CloseHandle(pipe);
        }
        if (signal)
            CloseHandle(signal);
    }
};

OperatorPipe::OperatorPipe(QString database) : state_(std::make_unique<State>(std::move(database)))
{
    auto& s = *state_;
    s.signal = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!s.signal)
        throw std::runtime_error("Cannot initialize operator pipe");
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    const auto acl = ownerSddl().toStdWString();
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(acl.c_str(), SDDL_REVISION_1, &descriptor, nullptr))
        throw std::runtime_error("Cannot set operator pipe permissions");
    SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), descriptor, FALSE};
    const auto path = (QStringLiteral("\\\\.\\pipe\\") + pipeName(s.database)).toStdWString();
    s.pipe = CreateNamedPipeW(path.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                              PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_REJECT_REMOTE_CLIENTS,
                              1, 65536, 1024, 0, &security);
    LocalFree(descriptor);
    if (s.pipe == INVALID_HANDLE_VALUE)
        throw std::runtime_error("Cannot open local operator pipe");
}

OperatorPipe::~OperatorPipe() = default;

void OperatorPipe::poll()
{
    auto& s = *state_;
    const auto reset = [&] {
        DisconnectNamedPipe(s.pipe);
        s.phase = State::Start;
        s.payload.clear();
    };
    DWORD transferred = 0;
    if (s.phase == State::Writing) {
        if (GetOverlappedResult(s.pipe, &s.io, &transferred, FALSE)) {
            if (s.deadline.hasExpired(400)) reset();
        }
        else if (GetLastError() != ERROR_IO_INCOMPLETE)
            reset();
        else if (s.deadline.hasExpired(2000))
            CancelIoEx(s.pipe, &s.io);
        return;
    }
    if (s.phase == State::Connecting) {
        if (!GetOverlappedResult(s.pipe, &s.io, &transferred, FALSE)) {
            if (GetLastError() != ERROR_IO_INCOMPLETE)
                reset();
            return;
        }
    } else {
        ResetEvent(s.signal);
        s.io = {};
        s.io.hEvent = s.signal;
        if (!ConnectNamedPipe(s.pipe, &s.io)) {
            const auto error = GetLastError();
            if (error == ERROR_IO_PENDING) {
                s.phase = State::Connecting;
                return;
            }
            if (error != ERROR_PIPE_CONNECTED) {
                reset();
                return;
            }
        }
    }
    try {
        s.payload = QJsonDocument(snapshot(s.database)).toJson(QJsonDocument::Compact);
    } catch (const std::exception&) {
        s.payload = R"({"error":"Không đọc được trạng thái máy chủ."})";
    }
    if (s.payload.size() > maxSnapshot)
        s.payload = R"({"error":"Trạng thái vượt giới hạn kích thước."})";
    s.payload.append('\n');
    ResetEvent(s.signal);
    s.io = {};
    s.io.hEvent = s.signal;
    s.deadline.start();
    if (WriteFile(s.pipe, s.payload.constData(), static_cast<DWORD>(s.payload.size()), &transferred, &s.io)) {
        // Cho đầu đọc thời gian lấy dữ liệu trước khi tái sử dụng instance.
        s.phase = State::Writing;
    } else if (GetLastError() == ERROR_IO_PENDING) {
        s.phase = State::Writing;
    } else {
        reset();
    }
}
}
