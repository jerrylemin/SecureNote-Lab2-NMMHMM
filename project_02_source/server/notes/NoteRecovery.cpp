#include "NoteStorage.hpp"
#include "server/database/Database.hpp"
#include "server/database/QueryValues.hpp"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <stdexcept>

namespace sn {
void NoteStorage::recoverPurges()
{
    const QDir directory(directory_);
    for (const auto& entry : directory.entryInfoList({"*.snf.purge"}, QDir::Files | QDir::NoSymLinks)) {
        const auto id = entry.fileName().chopped(10);
        try {
            path(id, true);
        } catch (const std::invalid_argument&) {
            continue;
        }
        QLockFile lock(path(id, true) + QStringLiteral(".lock"));
        if (!lock.tryLock())
            continue;
        Database database(database_);
        auto row = database.prepare("SELECT 1 FROM notes WHERE id=?1");
        bindText(row.get(), 1, id);
        const auto result = sqlite3_step(row.get());
        if (result == SQLITE_DONE)
            QFile::remove(entry.absoluteFilePath());
        else if (result == SQLITE_ROW)
            QFile::rename(entry.absoluteFilePath(), path(id, false));
    }
}

void NoteStorage::recoverFiles()
{
    const QDir directory(directory_);
    const auto cutoff = QDateTime::currentDateTimeUtc().addDays(-7);
    for (const auto& entry : directory.entryInfoList({"*.snf", "*.partial"}, QDir::Files | QDir::NoSymLinks)) {
        const bool staging = entry.suffix() == "partial";
        const auto id = entry.completeBaseName();
        QString partial;
        try {
            partial = path(id, true);
        } catch (const std::invalid_argument&) {
            continue;
        }
        QLockFile lock(partial + QStringLiteral(".lock"));
        if (!lock.tryLock())
            continue;

        Database database(database_);
        auto note = database.prepare("SELECT complete, file_size FROM notes WHERE id=?1");
        bindText(note.get(), 1, id);
        const int result = sqlite3_step(note.get());
        if (result == SQLITE_DONE) {
            if (entry.lastModified() < cutoff)
                QFile::remove(entry.absoluteFilePath());
            continue;
        }
        if (result != SQLITE_ROW || sqlite3_column_int(note.get(), 0) != 0)
            continue;
        const auto size = sqlite3_column_int64(note.get(), 1);
        note.reset();

        if (!staging && entry.size() == size) {
            // File đã đổi tên trước khi tiến trình dừng. Hoàn tất phần cập nhật còn thiếu.
            auto publish = database.prepare("UPDATE notes SET complete=1 WHERE id=?1 AND complete=0");
            bindText(publish.get(), 1, id);
            finish(publish.get());
        } else if (staging && entry.lastModified() < cutoff) {
            auto cancel = database.prepare("DELETE FROM notes WHERE id=?1 AND complete=0");
            bindText(cancel.get(), 1, id);
            finish(cancel.get());
            QFile::remove(entry.absoluteFilePath());
        }
    }
}
}
