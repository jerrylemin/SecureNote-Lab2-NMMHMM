#pragma once

#include "telemetry/Trace.hpp"
#include <drogon/drogon.h>

namespace sn {
inline void attachTrace(const drogon::HttpResponsePtr& response, const trace::RequestTrace& observed)
{
    const auto status = static_cast<int>(response->statusCode());
    const auto header = observed.serialize(status >= 200 && status < 300);
    if (!header.isEmpty())
        response->addHeader(sn::trace::responseHeader, header.toStdString());
}
}
