#ifndef S3UPLOADER_H
#define S3UPLOADER_H

#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QQueue>
#include <QTimer>
#include <QFile>
#include <QList>
#include <QProcess>

struct UploadJob {
    QString localPath;
    QString s3Key;
    int retryCount = 0;
};

class S3Uploader : public QObject
{
    Q_OBJECT

public:
    explicit S3Uploader(QObject *parent = nullptr);

    void enqueueFile(const QString &localPath);
    int queueSize() const;
    bool isUploading() const;
    int totalUploaded() const;
    qint64 totalBytesUploaded() const;
    QString currentFileName() const;

signals:
    void uploadProgress(const QString &file, qint64 bytesSent, qint64 bytesTotal);
    void uploadCompleted(const QString &localPath, const QString &s3Key);
    void uploadFailed(const QString &localPath, const QString &errorMessage);
    void queueEmpty();

private slots:
    void processQueue();
    void onUploadFinished(QNetworkReply *reply);
    void cleanupReplies();

private:
    static const int MAX_RETRIES = 5;

    QString buildS3Key(const QString &localPath) const;

    // AWS SigV4 signing
    QByteArray hmacSha256(const QByteArray &key, const QByteArray &data) const;
    QByteArray getSignatureKey(const QString &secretKey, const QString &dateStamp,
                                const QString &region, const QString &service) const;
    QNetworkRequest signRequestUnsigned(const QString &method, const QString &path,
                                         const QMap<QString, QString> &extraHeaders = {}) const;

    void uploadSimple(const UploadJob &job);
    void remuxAndUpload(UploadJob job);
    void retryOrFail(UploadJob job, const QString &error);

    QNetworkAccessManager *m_nam;
    QQueue<UploadJob> m_queue;
    bool m_uploading = false;
    UploadJob m_currentJob;
    int m_totalUploaded = 0;
    qint64 m_totalBytesUploaded = 0;

    // Deferred reply cleanup
    QList<QNetworkReply*> m_finishedReplies;
    QTimer *m_replyCleanupTimer;
};

#endif // S3UPLOADER_H
