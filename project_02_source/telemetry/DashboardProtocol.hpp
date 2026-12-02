#pragma once
#include <QCryptographicHash>
#include <QDir>
#include <QString>
#include <QFileInfo>
namespace sn::telemetry {
inline constexpr auto correlationHeader = "x-securenote-correlation";
inline constexpr auto clientStepsHeader = "x-securenote-client-steps";
inline constexpr auto heartbeatPath = "/api/v1/session/heartbeat";
inline constexpr qsizetype maxSnapshot = 2 * 1024 * 1024;
inline QString pipeName(const QString& database)
{
    const auto path = QDir::cleanPath(QFileInfo(database).absoluteFilePath()).toCaseFolded();
    return QStringLiteral("SecureNote-Dashboard-")
        + QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha256).toHex());
}
}
