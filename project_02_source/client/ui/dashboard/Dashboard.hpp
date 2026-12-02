#pragma once
class QWidget;
class QString;
namespace sn::dashboard {
void open(QWidget& anchor, const QString& account);
void beginSession(const QString& account);
void closePersonal();
void alignWithOpenDashboard(QWidget& anchor);
}
