#pragma once
#include <QByteArrayView>

class QIODevice;

namespace sn {
inline constexpr qint64 defaultFileLimit = 1024LL * 1024 * 1024;

// Output of decryptFile must be an uncommitted QSaveFile. Commit only on success.
void encryptFile(QIODevice& input, QIODevice& output, QByteArrayView key,
                 QByteArrayView noteId, qint64 size, qint64 limit = defaultFileLimit);
void decryptFile(QIODevice& input, QIODevice& output, QByteArrayView key,
                 QByteArrayView noteId, qint64 limit = defaultFileLimit);
}
