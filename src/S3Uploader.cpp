#include "S3Uploader.h"
#include "ConfigManager.h"

#include <QFileInfo>
#include <QDateTime>
#include <QCryptographicHash>
#include <QMessageAuthenticationCode>
#include <QUrl>
#include <QDebug>
#include <QDate>
#include <QTextStream>

static void s3log(const QString &msg)
{
    QFile f(ConfigManager::instance().configDir() + "/recorder.log");
    if (f.open(QIODevice::Append | QIODevice::Text)) {
        QTextStream ts(&f);
        ts << QDateTime::currentDateTime().toString("HH:mm:ss.zzz") << " [S3] " << msg << "\n";
        f.close();
    }
}

S3Uploader::S3Uploader(QObject *parent)
    : QObject(parent)
    , m_nam(new QNetworkAccessManager(this))
    , m_replyCleanupTimer(new QTimer(this))
{
    m_replyCleanupTimer->setInterval(60000);
    connect(m_replyCleanupTimer, &QTimer::timeout, this, &S3Uploader::cleanupReplies);
    m_replyCleanupTimer->start();
}

void S3Uploader::cleanupReplies()
{
    if (m_finishedReplies.isEmpty()) return;
    int count = m_finishedReplies.size();
    for (QNetworkReply *r : m_finishedReplies) {
        r->deleteLater();
    }
    m_finishedReplies.clear();
    s3log(QString("Cleaned up %1 finished replies").arg(count));
}

void S3Uploader::enqueueFile(const QString &localPath)
{
    s3log("enqueueFile called: " + localPath);

    QFileInfo fi(localPath);
    if (!fi.exists() || fi.size() == 0) {
        s3log("Skipping non-existent or empty file");
        return;
    }

    s3log("File size: " + QString::number(fi.size()));

    ConfigManager &cfg = ConfigManager::instance();
    s3log("accessKey: " + cfg.wasabiAccessKey().left(5) + "...");
    s3log("bucket: " + cfg.wasabiBucket());
    s3log("endpoint: " + cfg.wasabiEndpoint());

    if (cfg.wasabiAccessKey().isEmpty() || cfg.wasabiSecretKey().isEmpty()) {
        s3log("ERROR: Wasabi credentials empty, skipping upload");
        return;
    }

    UploadJob job;
    job.localPath = localPath;
    job.s3Key = buildS3Key(localPath);
    m_queue.enqueue(job);

    s3log("Enqueued: " + job.s3Key);

    if (!m_uploading) {
        processQueue();
    }
    s3log("enqueueFile done");
}

int S3Uploader::queueSize() const
{
    return m_queue.size();
}

bool S3Uploader::isUploading() const
{
    return m_uploading;
}

int S3Uploader::totalUploaded() const
{
    return m_totalUploaded;
}

qint64 S3Uploader::totalBytesUploaded() const
{
    return m_totalBytesUploaded;
}

QString S3Uploader::currentFileName() const
{
    if (!m_uploading) return QString();
    return QFileInfo(m_currentJob.localPath).fileName();
}

QString S3Uploader::buildS3Key(const QString &localPath) const
{
    ConfigManager &cfg = ConfigManager::instance();
    QFileInfo fi(localPath);

    QString dateDir = QFileInfo(fi.path()).fileName();
    QString filename = fi.fileName();

    return QString("zvuk/%1/%2/%3/%4")
        .arg(cfg.roomShort())
        .arg(cfg.username())
        .arg(dateDir)
        .arg(filename);
}

// AWS SigV4 Implementation
QByteArray S3Uploader::hmacSha256(const QByteArray &key, const QByteArray &data) const
{
    return QMessageAuthenticationCode::hash(data, key, QCryptographicHash::Sha256);
}

QByteArray S3Uploader::getSignatureKey(const QString &secretKey, const QString &dateStamp,
                                         const QString &region, const QString &service) const
{
    QByteArray kDate = hmacSha256(("AWS4" + secretKey).toUtf8(), dateStamp.toUtf8());
    QByteArray kRegion = hmacSha256(kDate, region.toUtf8());
    QByteArray kService = hmacSha256(kRegion, service.toUtf8());
    QByteArray kSigning = hmacSha256(kService, "aws4_request");
    return kSigning;
}

QNetworkRequest S3Uploader::signRequestUnsigned(const QString &method, const QString &path,
                                                  const QMap<QString, QString> &extraHeaders) const
{
    ConfigManager &cfg = ConfigManager::instance();
    QString accessKey = cfg.wasabiAccessKey();
    QString secretKey = cfg.wasabiSecretKey();
    QString region = cfg.wasabiRegion();
    QString bucket = cfg.wasabiBucket();
    QString endpoint = cfg.wasabiEndpoint();
    QString service = "s3";

    QDateTime now = QDateTime::currentDateTimeUtc();
    QString amzDate = now.toString("yyyyMMdd'T'HHmmss'Z'");
    QString dateStamp = now.toString("yyyyMMdd");

    QString host = bucket + "." + endpoint;
    QString canonicalUri = "/" + path;

    QString canonicalQuerystring;
    int qpos = path.indexOf('?');
    if (qpos >= 0) {
        canonicalUri = "/" + path.left(qpos);
        canonicalQuerystring = path.mid(qpos + 1);
    }

    QString payloadHash = "UNSIGNED-PAYLOAD";

    QMap<QString, QString> headers;
    headers["host"] = host;
    headers["x-amz-content-sha256"] = payloadHash;
    headers["x-amz-date"] = amzDate;
    for (auto it = extraHeaders.begin(); it != extraHeaders.end(); ++it) {
        headers[it.key().toLower()] = it.value();
    }

    QStringList sortedKeys = headers.keys();
    sortedKeys.sort();
    QString canonicalHeaders;
    QString signedHeaders;
    for (const QString &key : sortedKeys) {
        canonicalHeaders += key + ":" + headers[key].trimmed() + "\n";
        if (!signedHeaders.isEmpty()) signedHeaders += ";";
        signedHeaders += key;
    }

    QString canonicalRequest = method + "\n"
        + canonicalUri + "\n"
        + canonicalQuerystring + "\n"
        + canonicalHeaders + "\n"
        + signedHeaders + "\n"
        + payloadHash;

    QString credentialScope = dateStamp + "/" + region + "/" + service + "/aws4_request";
    QString stringToSign = "AWS4-HMAC-SHA256\n"
        + amzDate + "\n"
        + credentialScope + "\n"
        + QString(QCryptographicHash::hash(canonicalRequest.toUtf8(), QCryptographicHash::Sha256).toHex());

    QByteArray signingKey = getSignatureKey(secretKey, dateStamp, region, service);
    QString signature = QString(hmacSha256(signingKey, stringToSign.toUtf8()).toHex());

    QString authHeader = "AWS4-HMAC-SHA256 Credential=" + accessKey + "/" + credentialScope
        + ", SignedHeaders=" + signedHeaders
        + ", Signature=" + signature;

    QUrl url("https://" + host + canonicalUri);
    if (!canonicalQuerystring.isEmpty()) {
        url.setQuery(canonicalQuerystring);
    }

    QNetworkRequest request(url);
    request.setRawHeader("Authorization", authHeader.toUtf8());
    request.setRawHeader("x-amz-content-sha256", payloadHash.toUtf8());
    request.setRawHeader("x-amz-date", amzDate.toUtf8());
    for (auto it = extraHeaders.begin(); it != extraHeaders.end(); ++it) {
        request.setRawHeader(it.key().toUtf8(), it.value().toUtf8());
    }

    return request;
}

void S3Uploader::processQueue()
{
    s3log("processQueue called, queue size: " + QString::number(m_queue.size()));

    if (m_queue.isEmpty()) {
        m_uploading = false;
        emit queueEmpty();
        return;
    }

    m_uploading = true;
    m_currentJob = m_queue.dequeue();

    QFileInfo fi(m_currentJob.localPath);
    if (!fi.exists()) {
        s3log("File disappeared: " + m_currentJob.localPath);
        processQueue();
        return;
    }

    s3log("Processing: " + m_currentJob.localPath + " size: " + QString::number(fi.size()));
    remuxAndUpload(m_currentJob);
    s3log("processQueue done");
}

void S3Uploader::remuxAndUpload(UploadJob job)
{
    // Remux fragmented MP4 to regular MP4 with moov at start (faststart)
    QString inputPath = job.localPath;
    QString outputPath = inputPath + ".faststart.mp4";

    // Find ffmpeg — check GStreamer bin dir and common locations
    QString ffmpegPath;
    QStringList candidates = {
        "C:/Program Files/gstreamer/1.0/mingw_x86_64/bin/ffmpeg.exe",
        "C:/ffmpeg/bin/ffmpeg.exe",
        "ffmpeg"
    };
    for (const QString &c : candidates) {
        if (QFile::exists(c) || c == "ffmpeg") {
            ffmpegPath = c;
            break;
        }
    }

    s3log("Remuxing with ffmpeg: " + ffmpegPath);
    s3log("Input: " + inputPath);
    s3log("Output: " + outputPath);

    QProcess proc;
    proc.setProcessChannelMode(QProcess::MergedChannels);
    proc.start(ffmpegPath, {"-i", inputPath, "-movflags", "+faststart", "-c", "copy", "-y", outputPath});

    if (!proc.waitForStarted(5000)) {
        s3log("ffmpeg failed to start, uploading original");
        uploadSimple(job);
        return;
    }

    proc.waitForFinished(60000);

    QString output = QString::fromUtf8(proc.readAll()).left(500);
    int exitCode = proc.exitCode();
    s3log("ffmpeg exit code: " + QString::number(exitCode) + " output: " + output);

    if (exitCode == 0 && QFile::exists(outputPath) && QFileInfo(outputPath).size() > 0) {
        s3log("Remux OK, uploading faststart file");
        QFile::remove(inputPath);
        QFile::rename(outputPath, inputPath);
    } else {
        s3log("Remux failed, uploading original fragmented file");
        QFile::remove(outputPath);
    }

    uploadSimple(job);
}

void S3Uploader::uploadSimple(const UploadJob &job)
{
    s3log("uploadSimple start: " + job.localPath);

    QFile file(job.localPath);
    if (!file.open(QIODevice::ReadOnly)) {
        s3log("Cannot open file!");
        retryOrFail(m_currentJob, "Cannot open file");
        return;
    }

    QByteArray fileData = file.readAll();
    file.close();

    qint64 fileSize = fileData.size();
    s3log("File read into memory, size: " + QString::number(fileSize));

    QMap<QString, QString> extra;
    extra["Content-Type"] = "video/mp4";
    extra["Content-Length"] = QString::number(fileSize);

    QNetworkRequest request = signRequestUnsigned("PUT", m_currentJob.s3Key, extra);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "video/mp4");
    request.setHeader(QNetworkRequest::ContentLengthHeader, fileSize);

    QNetworkReply *reply = m_nam->put(request, fileData);
    reply->setProperty("jobType", "simple");
    reply->setProperty("localPath", job.localPath);
    reply->setProperty("s3Key", job.s3Key);

    connect(reply, &QNetworkReply::finished, this, [this, reply]() { onUploadFinished(reply); });
    connect(reply, &QNetworkReply::uploadProgress, this, [this, job](qint64 sent, qint64 total) {
        emit uploadProgress(job.localPath, sent, total);
    });

    s3log("Simple upload started: " + job.s3Key);
}

void S3Uploader::retryOrFail(UploadJob job, const QString &error)
{
    job.retryCount++;
    if (job.retryCount <= MAX_RETRIES) {
        int delay = (1 << job.retryCount) * 1000;
        s3log(QString("Retry %1 in %2 ms: %3").arg(job.retryCount).arg(delay).arg(error));
        m_queue.prepend(job);
        QTimer::singleShot(delay, this, &S3Uploader::processQueue);
        m_uploading = false;
    } else {
        s3log("Upload failed after retries: " + job.localPath + " " + error);
        emit uploadFailed(job.localPath, error);
        processQueue();
    }
}

void S3Uploader::onUploadFinished(QNetworkReply *reply)
{
    s3log("onUploadFinished ENTER");

    if (!reply) {
        s3log("ERROR: reply is null!");
        return;
    }

    QString jobType = reply->property("jobType").toString();
    int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    s3log("onUploadFinished: type=" + jobType + " status=" + QString::number(statusCode));

    if (reply->error() == QNetworkReply::NoError && (statusCode == 200 || statusCode == 204)) {
        QString localPath = reply->property("localPath").toString();
        QString s3Key = reply->property("s3Key").toString();
        QFileInfo fi(localPath);
        qint64 fileSize = fi.size();
        m_totalUploaded++;
        m_totalBytesUploaded += fileSize;
        s3log(QString("Upload OK: %1 (%2 bytes, total: %3 files)")
              .arg(s3Key).arg(fileSize).arg(m_totalUploaded));

        QTimer::singleShot(2000, this, [localPath]() {
            QFile::remove(localPath);
        });

        emit uploadCompleted(localPath, s3Key);
        processQueue();
    } else {
        QString errBody = reply->readAll().left(500);
        s3log("Upload FAILED: status=" + QString::number(statusCode) + " error=" + reply->errorString());
        retryOrFail(m_currentJob, reply->errorString());
    }

    m_finishedReplies.append(reply);
    s3log("onUploadFinished done, reply stored for deferred cleanup");
}
