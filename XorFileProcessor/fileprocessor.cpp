#include "fileprocessor.h"

#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QByteArray>
#include <QElapsedTimer>

namespace {
// 1 MB chunk — small enough to keep the UI responsive via frequent
// pause/stop checks, large enough to keep I/O throughput high.
constexpr qint64 CHUNK_SIZE = 1 << 20;
}

FileProcessor::FileProcessor(QObject *parent)
    : QObject(parent)
{
}

void FileProcessor::setKey(quint64 key)              { m_key = key; }
void FileProcessor::setOutputDir(const QString &dir) { m_outputDir = dir; }
void FileProcessor::setCollisionPolicy(int policy)   { m_collisionPolicy = policy; }
void FileProcessor::setDeleteInput(bool del)         { m_deleteInput = del; }

void FileProcessor::requestPause()
{
    m_paused = true;
}

void FileProcessor::requestResume()
{
    {
        QMutexLocker locker(&m_pauseMutex);
        m_paused = false;
    }
    m_pauseCond.wakeAll();
}

void FileProcessor::requestStop()
{
    {
        QMutexLocker locker(&m_pauseMutex);
        m_stopRequested = true;
        m_paused = false;
    }
    m_pauseCond.wakeAll();
}

void FileProcessor::clearStop()
{
    m_stopRequested = false;
    m_paused = false;
}

QString FileProcessor::resolveOutputPath(const QString &inputPath) const
{
    QFileInfo fi(inputPath);
    QDir outDir(m_outputDir);
    QString candidate = outDir.absoluteFilePath(fi.fileName());

    if (!QFile::exists(candidate) || m_collisionPolicy == Overwrite)
        return candidate;

    const QString base   = fi.completeBaseName();
    const QString suffix = fi.suffix();
    int counter = 1;
    while (true) {
        QString name = suffix.isEmpty()
            ? QString("%1_%2").arg(base).arg(counter)
            : QString("%1_%2.%3").arg(base).arg(counter).arg(suffix);
        QString full = outDir.absoluteFilePath(name);
        if (!QFile::exists(full))
            return full;
        ++counter;
    }
}

void FileProcessor::processFile(const QString &inputPath)
{
    // Build a byte-addressable copy of the 8-byte key (big-endian: the
    // user types 1234567890ABCDEF and expects byte 0 to be 0x12).
    quint8 keyBytes[8];
    for (int i = 0; i < 8; ++i)
        keyBytes[i] = static_cast<quint8>((m_key >> (8 * (7 - i))) & 0xFFu);

    QFile in(inputPath);
    if (!in.open(QIODevice::ReadOnly)) {
        emit fileFinished(inputPath, false,
                          QStringLiteral("Cannot open input file: %1").arg(in.errorString()));
        return;
    }

    const qint64 totalSize = in.size();
    const QString outputPath = resolveOutputPath(inputPath);

    if (!QDir().mkpath(QFileInfo(outputPath).absolutePath())) {
        emit fileFinished(inputPath, false,
                          QStringLiteral("Cannot create output directory"));
        return;
    }

    QFile out(outputPath);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        emit fileFinished(inputPath, false,
                          QStringLiteral("Cannot open output file: %1").arg(out.errorString()));
        return;
    }

    emit fileStarted(inputPath, totalSize);

    QByteArray buffer;
    buffer.resize(static_cast<int>(CHUNK_SIZE));

    qint64 processed = 0;
    // Throttle progress signals so we don't flood the event loop on a 10GB file.
    QElapsedTimer progressTimer;
    progressTimer.start();

    while (processed < totalSize) {
        if (m_stopRequested.load()) {
            in.close();
            out.close();
            QFile::remove(outputPath); // discard partial output on stop
            emit fileFinished(inputPath, false, QStringLiteral("Stopped by user"));
            return;
        }

        // Pause point — block here until resumed or stopped.
        {
            QMutexLocker locker(&m_pauseMutex);
            while (m_paused.load() && !m_stopRequested.load())
                m_pauseCond.wait(&m_pauseMutex);
            if (m_stopRequested.load()) {
                in.close();
                out.close();
                QFile::remove(outputPath);
                emit fileFinished(inputPath, false, QStringLiteral("Stopped by user"));
                return;
            }
        }

        const qint64 toRead = qMin(CHUNK_SIZE, totalSize - processed);
        const qint64 read = in.read(buffer.data(), toRead);
        if (read <= 0) {
            in.close();
            out.close();
            emit fileFinished(inputPath, false,
                              QStringLiteral("Read error: %1").arg(in.errorString()));
            return;
        }

        // XOR in place. Key byte index = (file offset) mod 8.
        char *data = buffer.data();
        for (qint64 i = 0; i < read; ++i) {
            const qint64 keyIdx = (processed + i) & 0x7; // mod 8
            data[i] = static_cast<char>(static_cast<quint8>(data[i]) ^ keyBytes[keyIdx]);
        }

        const qint64 written = out.write(data, read);
        if (written != read) {
            in.close();
            out.close();
            emit fileFinished(inputPath, false,
                              QStringLiteral("Write error: %1").arg(out.errorString()));
            return;
        }

        processed += read;

        // Emit progress at most ~20 Hz, plus always on the last chunk.
        if (progressTimer.elapsed() >= 50 || processed == totalSize) {
            emit progressUpdated(processed, totalSize);
            progressTimer.restart();
        }
    }

    in.close();
    out.flush();
    out.close();

    if (m_deleteInput) {
        if (!QFile::remove(inputPath)) {
            emit fileFinished(inputPath, true,
                              QStringLiteral("Done, but input removal failed"));
            return;
        }
    }

    emit fileFinished(inputPath, true, QStringLiteral("OK"));
}
