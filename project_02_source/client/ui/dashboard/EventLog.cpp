#include "Diagram.hpp"

namespace sn::dashboard {
QString eventText(const trace::Event& event)
{
    const auto state = event.state == trace::State::Running ? QStringLiteral("Đang xử lý")
        : event.state == trace::State::Success ? QStringLiteral("Thành công") : QStringLiteral("Thất bại");
    auto message = QDateTime::fromMSecsSinceEpoch(event.timestamp).toString("HH:mm:ss.zzz")
        + QStringLiteral("  [%1]  %2 · %3").arg(event.server ? QStringLiteral("Máy chủ") : QStringLiteral("Client"),
                                              describe(event.step).text, state);
    if (event.progress >= 0)
        message += QStringLiteral(" · %1%").arg(event.progress);
    else if (event.state != trace::State::Running)
        message += QStringLiteral(" · %1 ms").arg(event.elapsed);
    return message;
}

}
