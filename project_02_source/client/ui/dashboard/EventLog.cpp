#include "Diagram.hpp"

namespace sn::dashboard {
void append(QListWidget& log, const trace::Event& event)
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
    if (log.count() >= 400)
        delete log.takeItem(0);
    auto* item = new QListWidgetItem(message, &log);
    item->setForeground(color(event.state));
}
}
