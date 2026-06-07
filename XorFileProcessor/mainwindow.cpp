#include "mainwindow.h"
#include "fileprocessor.h"

#include <QApplication>
#include <QCloseEvent>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    buildUi();

    m_workerThread = new QThread(this);
    m_processor    = new FileProcessor;
    m_processor->moveToThread(m_workerThread);
    connect(m_workerThread, &QThread::finished,
            m_processor, &QObject::deleteLater);
    m_workerThread->start();

    m_pollTimer = new QTimer(this);
    m_pollTimer->setSingleShot(false);

    connectSignals();

    setWindowTitle(tr("XOR File Processor"));
    resize(760, 640);
}

MainWindow::~MainWindow()
{
    // Make sure the worker thread is stopped before destruction.
    if (m_workerThread && m_workerThread->isRunning()) {
        if (m_processor)
            m_processor->requestStop();
        m_workerThread->quit();
        m_workerThread->wait();
    }
}

void MainWindow::buildUi()
{
    auto *central = new QWidget(this);
    auto *root = new QVBoxLayout(central);

    // --- Settings group ---
    auto *settingsBox = new QGroupBox(tr("Settings"), central);
    auto *form = new QFormLayout(settingsBox);

    m_inputMaskEdit = new QLineEdit(QStringLiteral("*.bin"));
    m_inputMaskEdit->setToolTip(tr("Wildcard mask(s) separated by ';' or ',', e.g.  *.txt;testFile.bin"));
    form->addRow(tr("File mask:"), m_inputMaskEdit);

    {
        auto *row = new QWidget(settingsBox);
        auto *h = new QHBoxLayout(row);
        h->setContentsMargins(0, 0, 0, 0);
        m_inputPathEdit  = new QLineEdit;
        m_browseInputBtn = new QPushButton(QStringLiteral("..."));
        m_browseInputBtn->setFixedWidth(32);
        h->addWidget(m_inputPathEdit);
        h->addWidget(m_browseInputBtn);
        form->addRow(tr("Input directory:"), row);
    }

    {
        auto *row = new QWidget(settingsBox);
        auto *h = new QHBoxLayout(row);
        h->setContentsMargins(0, 0, 0, 0);
        m_outputPathEdit  = new QLineEdit;
        m_browseOutputBtn = new QPushButton(QStringLiteral("..."));
        m_browseOutputBtn->setFixedWidth(32);
        h->addWidget(m_outputPathEdit);
        h->addWidget(m_browseOutputBtn);
        form->addRow(tr("Output directory:"), row);
    }

    m_keyEdit = new QLineEdit(QStringLiteral("1234567890ABCDEF"));
    m_keyEdit->setInputMask(QStringLiteral("HHHHHHHHHHHHHHHH"));
    m_keyEdit->setToolTip(tr("8 bytes in hex, e.g.  1234567890ABCDEF"));
    form->addRow(tr("XOR key (8 bytes, hex):"), m_keyEdit);

    m_deleteInputCheck = new QCheckBox(tr("Delete input files after processing"));
    form->addRow(QString(), m_deleteInputCheck);

    m_collisionCombo = new QComboBox;
    m_collisionCombo->addItem(tr("Overwrite"),    int(FileProcessor::Overwrite));
    m_collisionCombo->addItem(tr("Add counter"),  int(FileProcessor::AddCounter));
    m_collisionCombo->setCurrentIndex(1);
    form->addRow(tr("On name collision:"), m_collisionCombo);

    m_timerModeCheck = new QCheckBox(tr("Timer mode (continuously poll input dir)"));
    form->addRow(QString(), m_timerModeCheck);

    m_timerIntervalSpin = new QSpinBox;
    m_timerIntervalSpin->setRange(1, 3600);
    m_timerIntervalSpin->setValue(5);
    m_timerIntervalSpin->setSuffix(tr(" sec"));
    form->addRow(tr("Poll interval:"), m_timerIntervalSpin);

    root->addWidget(settingsBox);

    // --- Control buttons ---
    auto *btnRow = new QHBoxLayout;
    m_startBtn        = new QPushButton(tr("Start"));
    m_pauseResumeBtn  = new QPushButton(tr("Pause"));
    m_stopBtn         = new QPushButton(tr("Stop"));
    m_pauseResumeBtn->setEnabled(false);
    m_stopBtn->setEnabled(false);
    btnRow->addWidget(m_startBtn);
    btnRow->addWidget(m_pauseResumeBtn);
    btnRow->addWidget(m_stopBtn);
    btnRow->addStretch();
    root->addLayout(btnRow);

    // --- Status / progress ---
    m_currentFileLabel = new QLabel(tr("No file"));
    m_currentFileLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    root->addWidget(m_currentFileLabel);

    m_progressBar = new QProgressBar;
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);
    m_progressBar->setFormat(QStringLiteral("%p%"));
    root->addWidget(m_progressBar);

    m_statusLabel = new QLabel(tr("Status: idle"));
    root->addWidget(m_statusLabel);

    auto *logBox = new QGroupBox(tr("Log"), central);
    auto *logLayout = new QVBoxLayout(logBox);
    m_logList = new QListWidget;
    logLayout->addWidget(m_logList);
    root->addWidget(logBox, 1);

    setCentralWidget(central);
}

void MainWindow::connectSignals()
{
    connect(m_browseInputBtn,  &QPushButton::clicked, this, &MainWindow::onBrowseInputClicked);
    connect(m_browseOutputBtn, &QPushButton::clicked, this, &MainWindow::onBrowseOutputClicked);
    connect(m_startBtn,        &QPushButton::clicked, this, &MainWindow::onStartClicked);
    connect(m_pauseResumeBtn,  &QPushButton::clicked, this, &MainWindow::onPauseResumeClicked);
    connect(m_stopBtn,         &QPushButton::clicked, this, &MainWindow::onStopClicked);
    connect(m_pollTimer,       &QTimer::timeout,      this, &MainWindow::onTimerTick);

    connect(m_processor, &FileProcessor::fileStarted,
            this,        &MainWindow::onFileStarted);
    connect(m_processor, &FileProcessor::progressUpdated,
            this,        &MainWindow::onProgressUpdated);
    connect(m_processor, &FileProcessor::fileFinished,
            this,        &MainWindow::onFileFinished);
}

void MainWindow::setSettingsEnabled(bool enabled)
{
    m_inputMaskEdit->setEnabled(enabled);
    m_inputPathEdit->setEnabled(enabled);
    m_outputPathEdit->setEnabled(enabled);
    m_browseInputBtn->setEnabled(enabled);
    m_browseOutputBtn->setEnabled(enabled);
    m_keyEdit->setEnabled(enabled);
    m_deleteInputCheck->setEnabled(enabled);
    m_collisionCombo->setEnabled(enabled);
    m_timerModeCheck->setEnabled(enabled);
    m_timerIntervalSpin->setEnabled(enabled);
}

void MainWindow::resetToIdleState()
{
    m_isProcessing = false;
    m_isPaused     = false;
    m_workerBusy   = false;
    m_userStopped  = false;
    m_pendingQueue.clear();
    m_seenPaths.clear();
    m_pollTimer->stop();

    m_startBtn->setEnabled(true);
    m_pauseResumeBtn->setEnabled(false);
    m_pauseResumeBtn->setText(tr("Pause"));
    m_stopBtn->setEnabled(false);
    setSettingsEnabled(true);
    m_progressBar->setValue(0);
    m_currentFileLabel->setText(tr("No file"));
    m_statusLabel->setText(tr("Status: idle"));
}

bool MainWindow::parseHexKey(const QString &text, quint64 &out) const
{
    QString s = text.trimmed();
    if (s.startsWith(QLatin1String("0x"), Qt::CaseInsensitive))
        s = s.mid(2);
    s.remove(QLatin1Char(' '));
    if (s.isEmpty() || s.length() > 16)
        return false;
    bool ok = false;
    out = s.toULongLong(&ok, 16);
    return ok;
}

QStringList MainWindow::parseMask(const QString &mask) const
{
    QStringList result;
    const QStringList parts = mask.split(QRegularExpression(QStringLiteral("[,;]")),
                                         Qt::SkipEmptyParts);
    for (const QString &p : parts) {
        const QString t = p.trimmed();
        if (!t.isEmpty())
            result << t;
    }
    if (result.isEmpty())
        result << QStringLiteral("*");
    return result;
}

void MainWindow::onBrowseInputClicked()
{
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Select input directory"),
                                                          m_inputPathEdit->text());
    if (!dir.isEmpty())
        m_inputPathEdit->setText(dir);
}

void MainWindow::onBrowseOutputClicked()
{
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Select output directory"),
                                                          m_outputPathEdit->text());
    if (!dir.isEmpty())
        m_outputPathEdit->setText(dir);
}

void MainWindow::onStartClicked()
{
    quint64 key = 0;
    if (!parseHexKey(m_keyEdit->text(), key)) {
        QMessageBox::warning(this, tr("Invalid input"),
                             tr("XOR key must be a hex value of up to 16 characters."));
        return;
    }

    const QString inputDir  = m_inputPathEdit->text().trimmed();
    const QString outputDir = m_outputPathEdit->text().trimmed();

    if (inputDir.isEmpty() || !QDir(inputDir).exists()) {
        QMessageBox::warning(this, tr("Invalid input"),
                             tr("Input directory does not exist."));
        return;
    }
    if (outputDir.isEmpty()) {
        QMessageBox::warning(this, tr("Invalid input"),
                             tr("Output directory must be set."));
        return;
    }
    if (!QDir().mkpath(outputDir)) {
        QMessageBox::warning(this, tr("Invalid input"),
                             tr("Cannot create output directory."));
        return;
    }

    if (QFileInfo(inputDir).canonicalFilePath() == QFileInfo(outputDir).canonicalFilePath()
        && m_deleteInputCheck->isChecked() == false) {
        // Just a warning — user may still want it. Same dir + no delete is a footgun
        // because freshly written outputs could match the mask next tick.
        const auto r = QMessageBox::question(this, tr("Warning"),
            tr("Input and output directories are the same. "
               "Newly written files may match the mask and be re-processed. Continue?"),
            QMessageBox::Yes | QMessageBox::No);
        if (r != QMessageBox::Yes)
            return;
    }

    m_processor->setKey(key);
    m_processor->setOutputDir(outputDir);
    m_processor->setCollisionPolicy(m_collisionCombo->currentData().toInt());
    m_processor->setDeleteInput(m_deleteInputCheck->isChecked());
    m_processor->clearStop();

    m_pendingQueue.clear();
    m_seenPaths.clear();
    m_userStopped = false;
    m_workerBusy  = false;

    scanAndEnqueue();

    m_isProcessing = true;
    m_isPaused     = false;
    m_startBtn->setEnabled(false);
    m_pauseResumeBtn->setEnabled(true);
    m_pauseResumeBtn->setText(tr("Pause"));
    m_stopBtn->setEnabled(true);
    setSettingsEnabled(false);
    m_statusLabel->setText(tr("Status: processing"));

    if (m_timerModeCheck->isChecked())
        m_pollTimer->start(m_timerIntervalSpin->value() * 1000);

    processNextInQueue();
}

void MainWindow::onPauseResumeClicked()
{
    if (!m_isProcessing)
        return;
    if (m_isPaused) {
        m_processor->requestResume();
        m_isPaused = false;
        m_pauseResumeBtn->setText(tr("Pause"));
        m_statusLabel->setText(tr("Status: processing"));
    } else {
        m_processor->requestPause();
        m_isPaused = true;
        m_pauseResumeBtn->setText(tr("Resume"));
        m_statusLabel->setText(tr("Status: paused"));
    }
}

void MainWindow::onStopClicked()
{
    if (!m_isProcessing)
        return;
    m_userStopped = true;
    m_pendingQueue.clear();
    m_pollTimer->stop();
    m_processor->requestStop();
    if (m_isPaused) {
        // Worker is sleeping in the pause condition — wake it so it can see the stop.
        m_processor->requestResume();
        m_isPaused = false;
        m_pauseResumeBtn->setText(tr("Pause"));
    }
    m_statusLabel->setText(tr("Status: stopping..."));

    // If the worker was idle (no file in flight), wrap up immediately.
    if (!m_workerBusy)
        resetToIdleState();
}

void MainWindow::onTimerTick()
{
    if (!m_isProcessing || m_userStopped)
        return;
    scanAndEnqueue();
    processNextInQueue();
}

void MainWindow::scanAndEnqueue()
{
    const QString inputDir = m_inputPathEdit->text().trimmed();
    QDir dir(inputDir);
    if (!dir.exists())
        return;

    const QStringList filters = parseMask(m_inputMaskEdit->text());
    const QFileInfoList list = dir.entryInfoList(filters,
                                                 QDir::Files | QDir::NoSymLinks | QDir::Readable);
    for (const QFileInfo &fi : list) {
        const QString abs = fi.absoluteFilePath();
        if (m_seenPaths.contains(abs))
            continue;
        m_seenPaths.insert(abs);
        m_pendingQueue.enqueue(abs);
    }
}

void MainWindow::processNextInQueue()
{
    if (m_workerBusy || m_userStopped)
        return;

    if (m_pendingQueue.isEmpty()) {
        if (m_timerModeCheck->isChecked()) {
            // Wait for next poll tick.
            m_statusLabel->setText(tr("Status: waiting for new files..."));
            m_currentFileLabel->setText(tr("No file"));
        } else {
            // One-shot mode: queue drained, we're done.
            m_statusLabel->setText(tr("Status: done"));
            resetToIdleState();
        }
        return;
    }

    const QString next = m_pendingQueue.dequeue();
    m_workerBusy = true;
    QMetaObject::invokeMethod(m_processor, "processFile",
                              Qt::QueuedConnection,
                              Q_ARG(QString, next));
}

void MainWindow::onFileStarted(const QString &path, qint64 totalSize)
{
    m_currentFileLabel->setText(tr("Current: %1  (%2 bytes)")
                                .arg(path).arg(totalSize));
    m_progressBar->setValue(0);
}

void MainWindow::onProgressUpdated(qint64 bytesProcessed, qint64 totalBytes)
{
    if (totalBytes <= 0) {
        m_progressBar->setValue(100);
        return;
    }
    // Use 64-bit math to avoid overflow on 10GB files.
    const int pct = static_cast<int>((bytesProcessed * 100) / totalBytes);
    m_progressBar->setValue(pct);
}

void MainWindow::onFileFinished(const QString &path, bool success, const QString &message)
{
    m_workerBusy = false;

    const QString label = success
        ? tr("[OK]   %1   (%2)").arg(path, message)
        : tr("[FAIL] %1   (%2)").arg(path, message);
    m_logList->addItem(label);
    m_logList->scrollToBottom();

    if (m_shuttingDown) {
        // Close was requested while a file was processing. Now that the worker
        // is idle, finish the close.
        close();
        return;
    }

    if (m_userStopped) {
        resetToIdleState();
        return;
    }

    processNextInQueue();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_isProcessing && m_workerBusy && !m_shuttingDown) {
        const auto reply = QMessageBox::question(this, tr("Processing in progress"),
            tr("A file is being processed. Stop and exit?"),
            QMessageBox::Yes | QMessageBox::No);
        if (reply != QMessageBox::Yes) {
            event->ignore();
            return;
        }
        m_shuttingDown = true;
        m_userStopped  = true;
        m_pollTimer->stop();
        m_pendingQueue.clear();
        m_processor->requestStop();
        if (m_isPaused) {
            m_processor->requestResume();
            m_isPaused = false;
        }
        // Defer actual close until onFileFinished is delivered. Ignoring the
        // event here keeps the window alive a fraction of a second while the
        // worker's chunk loop exits cleanly.
        event->ignore();
        m_statusLabel->setText(tr("Status: stopping before exit..."));
        return;
    }

    // No work in flight — bring the worker thread down cleanly.
    if (m_workerThread && m_workerThread->isRunning()) {
        m_processor->requestStop();
        m_workerThread->quit();
        m_workerThread->wait();
    }
    event->accept();
}
