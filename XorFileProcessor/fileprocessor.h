#ifndef FILEPROCESSOR_H
#define FILEPROCESSOR_H

#include <QObject>
#include <QString>
#include <QMutex>
#include <QWaitCondition>
#include <atomic>

class FileProcessor : public QObject
{
    Q_OBJECT
public:
    enum CollisionPolicy {
        Overwrite   = 0,
        AddCounter  = 1
    };

    explicit FileProcessor(QObject *parent = nullptr);

    // Configuration setters (called from GUI thread before processFile is invoked).
    void setKey(quint64 key);
    void setOutputDir(const QString &dir);
    void setCollisionPolicy(int policy);
    void setDeleteInput(bool deleteInput);

    // Control methods are safe to call from any thread:
    // they only touch atomics and a wait condition.
    void requestPause();
    void requestResume();
    void requestStop();
    void clearStop();

public slots:
    // Runs in the worker thread (queued connection).
    void processFile(const QString &inputPath);

signals:
    void fileStarted(const QString &path, qint64 totalSize);
    void progressUpdated(qint64 bytesProcessed, qint64 totalBytes);
    void fileFinished(const QString &path, bool success, const QString &message);

private:
    QString resolveOutputPath(const QString &inputPath) const;

    quint64        m_key            = 0;
    QString        m_outputDir;
    int            m_collisionPolicy = AddCounter;
    bool           m_deleteInput    = false;

    QMutex            m_pauseMutex;
    QWaitCondition    m_pauseCond;
    std::atomic<bool> m_paused{false};
    std::atomic<bool> m_stopRequested{false};
};

#endif // FILEPROCESSOR_H
