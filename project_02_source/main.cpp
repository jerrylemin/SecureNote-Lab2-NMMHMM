#include "launcher/LanFirewall.hpp"
#include "client/ui/ConnectionWindow.hpp"
#include "client/ui/Appearance.hpp"
#include "shared/RuntimePaths.hpp"
#include <QSettings>
#include "server/application/Server.hpp"
#include <QApplication>
#include <QByteArrayView>
#include <cstdio>
#include <exception>

int main(int argc, char** argv)
{
    try {
        if (argc == 3 && QByteArrayView(argv[1]) == "--configure-lan-firewall") {
            QCoreApplication helper(argc, argv);
            bool ok = false;
            const auto port = QByteArray(argv[2]).toUShort(&ok);
            return ok ? sn::configureLanFirewall(port) : 1;
        }
        for (int index = 1; index < argc; ++index) {
            if (QByteArrayView(argv[index]) == "--server-only")
                return runServer(argc, argv);
        }
        QApplication application(argc, argv);
        application.setApplicationName(QStringLiteral("SecureNote"));
        application.setOrganizationName(QStringLiteral("SecureNote"));
        if (!qEnvironmentVariableIsEmpty("SECURENOTE_DATA_DIR") &&
            QDir::isAbsolutePath(qEnvironmentVariable("SECURENOTE_DATA_DIR"))) {
            QSettings::setDefaultFormat(QSettings::IniFormat);
            QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, sn::applicationDataDirectory());
        }
        sn::applyAppearance(application);
        sn::ConnectionWindow inspector;
        inspector.show();
        const auto arguments = application.arguments();
        if (arguments.contains(QStringLiteral("--local")))
            inspector.startServer(false);
        else if (arguments.contains(QStringLiteral("--host")))
            inspector.startServer(true);
        return application.exec();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "SecureNote: %s\n", error.what());
        return 1;
    }
}
