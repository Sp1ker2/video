#include "mainwindow.h"
#include "global.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QApplication>
#include <QMessageBox>
#include <QDebug>
#include <QStyle>
#include <QTimer>
#include <QTime>
#include <QFileInfo>

QvkMainWindow::QvkMainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_auth(new AuthManager(this))
    , m_recorder(new RecorderEngine(this))
    , m_uploader(new S3Uploader(this))
    , m_statusTimer(new QTimer(this))
{
    setWindowTitle(global::name + " v" + global::version);
    setWindowFlags(Qt::Window | Qt::WindowMinimizeButtonHint);  // no close button
    setMinimumSize(400, 300);
    resize(420, 350);

    setupUi();
    setupTray();

    // Auth connections
    connect(m_auth, &AuthManager::loginSuccess, this, &QvkMainWindow::onLoginSuccess);
    connect(m_auth, &AuthManager::loginFailed, this, &QvkMainWindow::onLoginFailed);

    // Recorder connections
    connect(m_recorder, &RecorderEngine::recordingStarted, this, &QvkMainWindow::onRecordingStarted);
    connect(m_recorder, &RecorderEngine::recordingStopped, this, &QvkMainWindow::onRecordingStopped);
    connect(m_recorder, &RecorderEngine::segmentCompleted, this, &QvkMainWindow::onSegmentCompleted);
    connect(m_recorder, &RecorderEngine::errorOccurred, this, &QvkMainWindow::onRecordingError);

    // Uploader connections
    connect(m_uploader, &S3Uploader::uploadCompleted, this, &QvkMainWindow::onUploadCompleted);
    connect(m_uploader, &S3Uploader::uploadFailed, this, &QvkMainWindow::onUploadFailed);
    connect(m_uploader, &S3Uploader::uploadProgress, this, &QvkMainWindow::onUploadProgress);

    // Status timer
    m_statusTimer->setInterval(1000);
    connect(m_statusTimer, &QTimer::timeout, this, &QvkMainWindow::updateStatusDisplay);

    loadSavedCredentials();
}

QvkMainWindow::~QvkMainWindow()
{
    m_recorder->stopRecording();
}

bool QvkMainWindow::canAutoLogin() const
{
    const ConfigManager &cfg = ConfigManager::instance();
    return !cfg.wasabiAccessKey().isEmpty() && !cfg.wasabiSecretKey().isEmpty() && !cfg.username().isEmpty();
}

void QvkMainWindow::setupUi()
{
    QWidget *central = new QWidget(this);
    setCentralWidget(central);

    m_stack = new QStackedWidget(central);
    QVBoxLayout *mainLayout = new QVBoxLayout(central);
    mainLayout->addWidget(m_stack);

    // === Login Page ===
    m_loginPage = new QWidget();
    QVBoxLayout *loginLayout = new QVBoxLayout(m_loginPage);

    QLabel *titleLabel = new QLabel("<h2>Recorder Login</h2>");
    titleLabel->setAlignment(Qt::AlignCenter);
    loginLayout->addWidget(titleLabel);

    QFormLayout *form = new QFormLayout();

    m_usernameEdit = new QLineEdit();
    m_usernameEdit->setPlaceholderText("Enter username");
    form->addRow("Username:", m_usernameEdit);

    m_passwordEdit = new QLineEdit();
    m_passwordEdit->setPlaceholderText("Enter password");
    m_passwordEdit->setEchoMode(QLineEdit::Password);
    form->addRow("Password:", m_passwordEdit);

    m_roomCombo = new QComboBox();
    m_roomCombo->addItem("vinn1");
    m_roomCombo->addItem("vinn2");
    m_roomCombo->addItem("borcy");
    m_roomCombo->addItem("kiev");
    m_roomCombo->addItem("zp1");
    m_roomCombo->addItem("zp2");
    m_roomCombo->addItem("azov1");
    m_roomCombo->addItem("azov2");
    m_roomCombo->addItem("tokio");
    m_roomCombo->addItem("berd1");
    m_roomCombo->addItem("berd2");
    m_roomCombo->addItem("yaryj");
    m_roomCombo->addItem("tk_rekt");
    m_roomCombo->addItem("gazon");
    form->addRow("Room:", m_roomCombo);

    loginLayout->addLayout(form);

    m_loginButton = new QPushButton("Login");
    m_loginButton->setMinimumHeight(40);
    loginLayout->addWidget(m_loginButton);

    m_loginStatus = new QLabel();
    m_loginStatus->setAlignment(Qt::AlignCenter);
    m_loginStatus->setWordWrap(true);
    loginLayout->addWidget(m_loginStatus);

    loginLayout->addStretch();
    m_stack->addWidget(m_loginPage);

    // === Status Page ===
    m_statusPage = new QWidget();
    QVBoxLayout *statusLayout = new QVBoxLayout(m_statusPage);

    QGroupBox *infoBox = new QGroupBox("Session Info");
    QFormLayout *infoForm = new QFormLayout(infoBox);
    m_userLabel = new QLabel("-");
    m_roomLabel = new QLabel("-");
    infoForm->addRow("User:", m_userLabel);
    infoForm->addRow("Room:", m_roomLabel);
    statusLayout->addWidget(infoBox);

    QGroupBox *recBox = new QGroupBox("Recording");
    QVBoxLayout *recLayout = new QVBoxLayout(recBox);
    m_recordingIndicator = new QLabel("Stopped");
    m_recordingIndicator->setStyleSheet("font-weight: bold; font-size: 16px;");
    m_recordingIndicator->setAlignment(Qt::AlignCenter);
    recLayout->addWidget(m_recordingIndicator);

    m_currentHourLabel = new QLabel("Current segment: -");
    m_currentHourLabel->setAlignment(Qt::AlignCenter);
    recLayout->addWidget(m_currentHourLabel);

    QHBoxLayout *btnLayout = new QHBoxLayout();
    m_startButton = new QPushButton("Start Recording");
    m_startButton->setMinimumHeight(40);
    m_startButton->setStyleSheet("background-color: #4CAF50; color: white; font-weight: bold;");
    m_stopButton = new QPushButton("Stop Recording");
    m_stopButton->setMinimumHeight(40);
    m_stopButton->setStyleSheet("background-color: #f44336; color: white; font-weight: bold;");
    m_stopButton->setEnabled(false);
    btnLayout->addWidget(m_startButton);
    btnLayout->addWidget(m_stopButton);
    recLayout->addLayout(btnLayout);

    connect(m_startButton, &QPushButton::clicked, this, [this]() {
        m_recorder->startRecording();
    });
    connect(m_stopButton, &QPushButton::clicked, this, [this]() {
        m_recorder->stopRecording();
    });

    statusLayout->addWidget(recBox);

    QGroupBox *uploadBox = new QGroupBox("Upload");
    QVBoxLayout *uploadLayout = new QVBoxLayout(uploadBox);
    m_uploadStatusLabel = new QLabel("Idle");
    uploadLayout->addWidget(m_uploadStatusLabel);
    m_uploadProgress = new QProgressBar();
    m_uploadProgress->setRange(0, 100);
    m_uploadProgress->setValue(0);
    uploadLayout->addWidget(m_uploadProgress);
    m_uploadStatsLabel = new QLabel("Uploaded: 0 files (0 MB)");
    m_uploadStatsLabel->setStyleSheet("color: gray; font-size: 11px;");
    uploadLayout->addWidget(m_uploadStatsLabel);
    statusLayout->addWidget(uploadBox);

    statusLayout->addStretch();
    m_stack->addWidget(m_statusPage);

    // Start on login page
    m_stack->setCurrentWidget(m_loginPage);

    // Connect login button
    connect(m_loginButton, &QPushButton::clicked, this, &QvkMainWindow::onLoginClicked);
    connect(m_passwordEdit, &QLineEdit::returnPressed, this, &QvkMainWindow::onLoginClicked);
}

void QvkMainWindow::setupTray()
{
    m_trayIcon = new QSystemTrayIcon(this);
    m_trayIcon->setIcon(QApplication::style()->standardIcon(QStyle::SP_MediaPlay));
    m_trayIcon->setToolTip(global::name);

    m_trayMenu = new QMenu(this);
    QAction *showAction = m_trayMenu->addAction("Show");
    connect(showAction, &QAction::triggered, this, [this]() {
        show();
        raise();
        activateWindow();
    });

    m_trayIcon->setContextMenu(m_trayMenu);
    m_trayIcon->show();

    connect(m_trayIcon, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::DoubleClick) {
            show();
            raise();
            activateWindow();
        }
    });
}

void QvkMainWindow::loadSavedCredentials()
{
    ConfigManager &cfg = ConfigManager::instance();
    if (!cfg.username().isEmpty()) {
        m_usernameEdit->setText(cfg.username());
    }
    if (!cfg.room().isEmpty()) {
        m_roomCombo->setCurrentText(cfg.room());
    }

    // Auto-login: if we already have wasabi credentials and username, skip login
    if (!cfg.wasabiAccessKey().isEmpty() && !cfg.wasabiSecretKey().isEmpty() && !cfg.username().isEmpty()) {
        qDebug() << "[Recorder] Auto-login: wasabi credentials found in config, skipping login page";
        QTimer::singleShot(0, this, [this]() {
            onLoginSuccess(ConfigManager::instance().sessionToken());
        });
    }
}

void QvkMainWindow::closeEvent(QCloseEvent *event)
{
    // Always ignore close — only kill via Task Manager
    hide();
    event->ignore();
}

// === Slots ===

void QvkMainWindow::onLoginClicked()
{
    QString user = m_usernameEdit->text().trimmed();
    QString pass = m_passwordEdit->text();
    QString room = m_roomCombo->currentText().trimmed();

    if (user.isEmpty() || pass.isEmpty()) {
        m_loginStatus->setStyleSheet("color: red;");
        m_loginStatus->setText("Username and password are required.");
        return;
    }

    // Save credentials locally and start recording (no server needed)
    ConfigManager &cfg = ConfigManager::instance();
    cfg.setUsername(user);
    cfg.setRoom(room);
    QString hash = QString(QCryptographicHash::hash(pass.toUtf8(), QCryptographicHash::Sha256).toHex());
    cfg.setPasswordHash(hash);
    cfg.save();

    qDebug() << "[Recorder] Local login for user:" << user << "room:" << room;
    onLoginSuccess(QString());
}

void QvkMainWindow::onLoginSuccess(const QString &token)
{
    Q_UNUSED(token)
    qDebug() << "[Recorder] Login success, switching to status page";

    ConfigManager &cfg = ConfigManager::instance();
    m_userLabel->setText(cfg.username());
    m_roomLabel->setText(cfg.room());

    m_stack->setCurrentWidget(m_statusPage);
    m_statusTimer->start();
}

void QvkMainWindow::onLoginFailed(const QString &error)
{
    m_loginButton->setEnabled(true);
    m_loginStatus->setStyleSheet("color: red;");
    m_loginStatus->setText("Login failed: " + error);
}

void QvkMainWindow::onRecordingStarted(const QString &filePath)
{
    qDebug() << "[Recorder] UI: Recording started:" << filePath;
    m_recordingIndicator->setText("RECORDING");
    m_recordingIndicator->setStyleSheet("color: red; font-weight: bold; font-size: 16px;");
    m_startButton->setEnabled(false);
    m_stopButton->setEnabled(true);
    m_trayIcon->setToolTip(global::name + " - Recording");
}

void QvkMainWindow::onRecordingStopped(const QString &filePath)
{
    qDebug() << "[Recorder] UI: Recording stopped:" << filePath;
    m_recordingIndicator->setText("Stopped");
    m_recordingIndicator->setStyleSheet("color: gray; font-weight: bold; font-size: 16px;");
    m_startButton->setEnabled(true);
    m_stopButton->setEnabled(false);
    m_trayIcon->setToolTip(global::name + " - Stopped");

    // Upload after stop
    if (!filePath.isEmpty()) {
        qDebug() << "[Recorder] Queueing upload after stop:" << filePath;
        QTimer::singleShot(3000, this, [this, filePath]() {
            m_uploader->enqueueFile(filePath);
        });
    }
}

void QvkMainWindow::onSegmentCompleted(const QString &filePath)
{
    qDebug() << "[Recorder] Segment completed, queueing upload in 5s:" << filePath;
    // Delay upload to ensure file is fully released by GStreamer
    QTimer::singleShot(5000, this, [this, filePath]() {
        m_uploader->enqueueFile(filePath);
    });
}

void QvkMainWindow::onRecordingError(const QString &error)
{
    qDebug() << "[Recorder] Error:" << error;
    m_recordingIndicator->setText("ERROR");
    m_recordingIndicator->setStyleSheet("color: orange; font-weight: bold; font-size: 16px;");
}

void QvkMainWindow::onUploadCompleted(const QString &localPath, const QString &s3Key)
{
    Q_UNUSED(localPath)
    QString fileName = QFileInfo(localPath).fileName();
    m_uploadStatusLabel->setText("Uploaded: " + fileName);
    m_uploadProgress->setValue(100);

    double mb = m_uploader->totalBytesUploaded() / (1024.0 * 1024.0);
    m_uploadStatsLabel->setText(QString("Uploaded: %1 files (%2 MB)")
        .arg(m_uploader->totalUploaded())
        .arg(mb, 0, 'f', 1));

    qDebug() << "[Recorder] Upload completed:" << s3Key;
}

void QvkMainWindow::onUploadFailed(const QString &localPath, const QString &error)
{
    m_uploadStatusLabel->setText("Upload failed: " + error);
    qDebug() << "[Recorder] Upload failed:" << localPath << error;
}

void QvkMainWindow::onUploadProgress(const QString &file, qint64 sent, qint64 total)
{
    if (total > 0) {
        int percent = (int)(sent * 100 / total);
        m_uploadProgress->setValue(percent);
        QString fileName = QFileInfo(file).fileName();
        double sentMB = sent / (1024.0 * 1024.0);
        double totalMB = total / (1024.0 * 1024.0);
        m_uploadStatusLabel->setText(QString("Uploading %1: %2/%3 MB (%4%)")
            .arg(fileName)
            .arg(sentMB, 0, 'f', 1)
            .arg(totalMB, 0, 'f', 1)
            .arg(percent));
    }
}

void QvkMainWindow::updateStatusDisplay()
{
    QTime now = QTime::currentTime();
    m_currentHourLabel->setText(QString("Current hour: %1:00 - %1:59 | Time: %2")
        .arg(now.hour(), 2, 10, QChar('0'))
        .arg(now.toString("HH:mm:ss")));

    if (m_uploader->isUploading()) {
        int queueSize = m_uploader->queueSize();
        if (queueSize > 0) {
            QString curFile = m_uploader->currentFileName();
            m_uploadStatusLabel->setText(QString("Uploading %1... (%2 in queue)")
                .arg(curFile).arg(queueSize));
        }
    } else if (!m_uploader->isUploading() && m_uploader->totalUploaded() > 0) {
        // Keep showing stats when idle
        double mb = m_uploader->totalBytesUploaded() / (1024.0 * 1024.0);
        m_uploadStatsLabel->setText(QString("Uploaded: %1 files (%2 MB)")
            .arg(m_uploader->totalUploaded())
            .arg(mb, 0, 'f', 1));
    }
}

