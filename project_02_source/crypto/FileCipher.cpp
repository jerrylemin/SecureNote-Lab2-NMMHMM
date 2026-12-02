#include "telemetry/Trace.hpp"
#include "FileCipher.hpp"
#include "AesGcm.hpp"
#include <QIODevice>
#include <QThread>
#include <QtEndian>
#include <algorithm>
#include <stdexcept>

namespace sn {
namespace {
constexpr qint64 chunkSize = 1024 * 1024;
constexpr int tagSize = 16;
constexpr int headerSize = 16;
constexpr char magic[] = "SNF1";

QByteArray readExactly(QIODevice& input, qint64 count)
{
    QByteArray bytes(count, Qt::Uninitialized);
    for (qint64 position = 0; position < count;) {
        const auto read = input.read(bytes.data() + position, count - position);
        if (read <= 0)
            throw std::runtime_error("Unexpected end of file or read error");
        position += read;
    }
    return bytes;
}

void writeAll(QIODevice& output, QByteArrayView bytes)
{
    while (!bytes.empty()) {
        const auto written = output.write(bytes.data(), bytes.size());
        if (written <= 0)
            throw std::runtime_error("Could not write file");
        bytes = bytes.sliced(written);
    }
}

void requireEnd(QIODevice& input)
{
    char extra;
    if (input.read(&extra, 1) != 0)
        throw std::runtime_error("Unexpected trailing data or read error");
}

void checkInterrupted()
{
    if (QThread::currentThread()->isInterruptionRequested())
        throw std::runtime_error("File operation cancelled");
}

void validate(QByteArrayView noteId, qint64 limit)
{
    if (noteId.size() != 16 || limit < 0 || limit / chunkSize >= 0xffffffffLL)
        throw std::invalid_argument("Invalid file cipher context");
}

QByteArray nonce(quint64 index, QByteArrayView header)
{
    trace::Scope observed(trace::Step::Nonce);
    QByteArray result(12, Qt::Uninitialized);
    std::copy_n(header.data() + 12, 4, result.data());
    qToBigEndian(index, result.data() + 4);
    return result;
}
}

void encryptFile(QIODevice& input, QIODevice& output, QByteArrayView key,
                 QByteArrayView noteId, qint64 size, qint64 limit)
{
    trace::Scope observed(trace::Step::Encrypt);
    validate(noteId, limit);
    if (size < 0 || size > limit)
        throw std::invalid_argument("File exceeds the configured limit");
    QByteArray header(headerSize, Qt::Uninitialized);
    std::copy_n(magic, 4, header.data());
    qToBigEndian(static_cast<quint64>(size), header.data() + 4);
    const auto prefix = randomBytes(4);
    std::copy_n(prefix.constData(), 4, header.data() + 12);
    writeAll(output, header);
    const auto aad = header + noteId.toByteArray();

    // Mỗi lần mã hóa cần DEK mới. Chỉ số 64 bit giúp nonce từng chunk khác nhau.
    quint64 index = 0;
    while (size > 0) {
        checkInterrupted();
        const auto count = std::min(size, chunkSize);
        writeAll(output, seal(key, nonce(index++, header), readExactly(input, count), aad));
        size -= count;
    }
    checkInterrupted();
    requireEnd(input);
    writeAll(output, seal(key, nonce(index, header), {}, aad));
}

void decryptFile(QIODevice& input, QIODevice& output, QByteArrayView key,
                 QByteArrayView noteId, qint64 limit)
{
    trace::Scope observed(trace::Step::Decrypt);
    validate(noteId, limit);
    const auto header = readExactly(input, headerSize);
    const auto size = qFromBigEndian<quint64>(header.constData() + 4);
    if (!header.startsWith(magic) || size > static_cast<quint64>(limit))
        throw std::runtime_error("Invalid encrypted file header");
    const auto aad = header + noteId.toByteArray();

    quint64 index = 0;
    auto remaining = static_cast<qint64>(size);
    while (remaining > 0) {
        checkInterrupted();
        const auto count = std::min(remaining, chunkSize);
        writeAll(output, open(key, nonce(index++, header), readExactly(input, count + tagSize), aad));
        remaining -= count;
    }
    // Tag cuối xác thực cả tệp rỗng và buộc bên nhận kiểm tra điểm kết thúc.
    open(key, nonce(index, header), readExactly(input, tagSize), aad);
    checkInterrupted();
    requireEnd(input);
}
}
