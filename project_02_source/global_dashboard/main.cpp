#include "DashboardWindow.hpp"
#include "client/ui/Appearance.hpp"
#include "shared/RuntimePaths.hpp"
#include <QApplication>
#include <QCommandLineParser>

int main(int argc, char** argv)
{
    QApplication application(argc, argv);
    application.setOrganizationName(QStringLiteral("SecureNote"));
    application.setApplicationName(QStringLiteral("SecureNote"));
    sn::applyAppearance(application);
    QCommandLineParser parser;
    parser.addHelpOption();
    const QCommandLineOption db(QStringLiteral("database"), QObject::tr("Đường dẫn cơ sở dữ liệu dùng để xác định IPC."),
                               QStringLiteral("path"),
                               QDir(sn::applicationDataDirectory()).filePath(QStringLiteral("server/server.sqlite")));
    parser.addOption(db);
    parser.process(application);
    sn::operator_ui::DashboardWindow window(parser.value(db));
    window.show();
    return application.exec();
}
