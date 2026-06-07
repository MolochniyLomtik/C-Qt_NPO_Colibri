#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QQueue>
#include <QSet>
#include <QString>

class QLineEdit;
class QCheckBox;
class QComboBox;
class QSpinBox;
class QPushButton;
class QProgressBar;
class QLabel;
class QListWidget;
class QTimer;
class QThread;
class FileProcessor;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onBrowseInputClicked();
    void onBrowseOutputClicked();
    void onStartClicked();
    void onPauseResumeClicked();
    void onStopClicked();

    void onTimerTick();

    void onFileStarted(const QString &path, qint64 totalSize);
    void onProgressUpdated(qint64 bytesProcessed, qint64 totalBytes);
    void onFileFinished(const QString &path, bool success, const QString &message);

private:
    void buildUi();
    void connectSignals();
    void setSettingsEnabled(bool enabled);
    void resetToIdleState();

    bool parseHexKey(const QString &text, quint64 &out) const;
    QStringList parseMask(const QString &mask) const;

    void scanAndEnqueue();
    void processNextInQueue();

    // UI
    QLineEdit    *m_inputMaskEdit    = nullptr;
    QLineEdit    *m_inputPathEdit    = nullptr;
    QLineEdit    *m_outputPathEdit   = nullptr;
    QLineEdit    *m_keyEdit          = nullptr;
    QCheckBox    *m_deleteInputCheck = nullptr;
    QComboBox    *m_collisionCombo   = nullptr;
    QCheckBox    *m_timerModeCheck   = nullptr;
    QSpinBox     *m_timerIntervalSpin = nullptr;
    QPushButton  *m_startBtn         = nullptr;
    QPushButton  *m_pauseResumeBtn   = nullptr;
    QPushButton  *m_stopBtn          = nullptr;
    QPushButton  *m_browseInputBtn   = nullptr;
    QPushButton  *m_browseOutputBtn  = nullptr;
    QProgressBar *m_progressBar      = nullptr;
    QLabel       *m_statusLabel      = nullptr;
    QLabel       *m_currentFileLabel = nullptr;
    QListWidget  *m_logList          = nullptr;

    // Worker
    QThread       *m_workerThread = nullptr;
    FileProcessor *m_processor    = nullptr;

    // Scheduling
    QTimer            *m_pollTimer = nullptr;
    QQueue<QString>    m_pendingQueue;
    QSet<QString>      m_seenPaths;

    // State
    bool m_isProcessing = false;
    bool m_isPaused     = false;
    bool m_workerBusy   = false;
    bool m_userStopped  = false;
    bool m_shuttingDown = false;
};

#endif // MAINWINDOW_H
