#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QStackedWidget>
#include <QLineEdit>
#include <QComboBox>
#include <QPushButton>
#include <QLabel>
#include <QProgressBar>
#include <QSystemTrayIcon>
#include <QMenu>
#include <QCloseEvent>

#include "ConfigManager.h"
#include "AuthManager.h"
#include "RecorderEngine.h"
#include "S3Uploader.h"

class QvkMainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit QvkMainWindow(QWidget *parent = nullptr);
    ~QvkMainWindow();
    bool canAutoLogin() const;

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onLoginClicked();
    void onLoginSuccess(const QString &token);
    void onLoginFailed(const QString &error);
    void onRecordingStarted(const QString &filePath);
    void onRecordingStopped(const QString &filePath);
    void onSegmentCompleted(const QString &filePath);
    void onRecordingError(const QString &error);
    void onUploadCompleted(const QString &localPath, const QString &s3Key);
    void onUploadFailed(const QString &localPath, const QString &error);
    void onUploadProgress(const QString &file, qint64 sent, qint64 total);
    void updateStatusDisplay();

private:
    void setupUi();
    void setupTray();
    void loadSavedCredentials();

    // UI
    QStackedWidget *m_stack;

    // Login page
    QWidget *m_loginPage;
    QLineEdit *m_usernameEdit;
    QLineEdit *m_passwordEdit;
    QComboBox *m_roomCombo;
    QPushButton *m_loginButton;
    QLabel *m_loginStatus;

    // Status page
    QWidget *m_statusPage;
    QLabel *m_userLabel;
    QLabel *m_roomLabel;
    QLabel *m_recordingIndicator;
    QLabel *m_currentHourLabel;
    QLabel *m_uploadStatusLabel;
    QLabel *m_uploadStatsLabel;
    QProgressBar *m_uploadProgress;
    QPushButton *m_startButton;
    QPushButton *m_stopButton;

    // Tray
    QSystemTrayIcon *m_trayIcon;
    QMenu *m_trayMenu;

    // Modules
    AuthManager *m_auth;
    RecorderEngine *m_recorder;
    S3Uploader *m_uploader;

    QTimer *m_statusTimer;
};

#endif // MAINWINDOW_H
