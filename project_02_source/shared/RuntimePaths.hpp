#pragma once

#include <QDir>
#include <QStandardPaths>

namespace sn {
inline QString applicationDataDirectory()
{
    const auto isolated = qEnvironmentVariable("SECURENOTE_DATA_DIR");
    if (QDir::isAbsolutePath(isolated))
        return QDir::cleanPath(isolated);
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
}
}
