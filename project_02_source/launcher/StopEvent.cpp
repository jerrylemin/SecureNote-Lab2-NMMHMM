#include "StopEvent.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <stdexcept>

namespace sn {
struct StopEvent::Event {
    HANDLE handle = nullptr;
    ~Event() { if (handle) CloseHandle(handle); }
};

StopEvent::StopEvent(const QString& name, bool create) : event_(std::make_unique<Event>())
{
    if (!name.startsWith(QStringLiteral("Local\\SecureNoteStop-")) || name.size() > 80)
        throw std::invalid_argument("Invalid server shutdown event");
    const auto wide = name.toStdWString();
    event_->handle = create ? CreateEventW(nullptr, TRUE, FALSE, wide.c_str())
                            : OpenEventW(SYNCHRONIZE, FALSE, wide.c_str());
    if (!event_->handle || (create && GetLastError() == ERROR_ALREADY_EXISTS))
        throw std::runtime_error("Could not open the server shutdown event");
}

StopEvent::~StopEvent() = default;

void StopEvent::signal()
{
    if (!SetEvent(event_->handle))
        throw std::runtime_error("Could not stop the SecureNote server");
}

bool StopEvent::wait(unsigned milliseconds) const
{
    return WaitForSingleObject(event_->handle, milliseconds) == WAIT_OBJECT_0;
}
}
