#include "RecorderEngine.h"
#include "ConfigManager.h"

#include <QDir>
#include <QDebug>
#include <QDate>
#include <QTime>
#include <QFile>
#include <QTextStream>
#include <QGuiApplication>
#include <QScreen>

static void logToFile(const QString &msg)
{
    QFile f(ConfigManager::instance().configDir() + "/recorder.log");
    if (f.open(QIODevice::Append | QIODevice::Text)) {
        QTextStream ts(&f);
        ts << QDateTime::currentDateTime().toString("HH:mm:ss.zzz") << " " << msg << "\n";
        f.close();
    }
}

RecorderEngine::RecorderEngine(QObject *parent)
    : QObject(parent)
    , m_hourlyTimer(new QTimer(this))
    , m_stateCheckTimer(new QTimer(this))
{
    m_hourlyTimer->setSingleShot(true);
    connect(m_hourlyTimer, &QTimer::timeout, this, &RecorderEngine::onHourlyRestart);

    m_stateCheckTimer->setInterval(5000);
    connect(m_stateCheckTimer, &QTimer::timeout, this, &RecorderEngine::checkPipelineState);

    m_useSplitmux = false;
    qDebug() << "[Recorder] Using timer-based hourly segmentation";
}

RecorderEngine::~RecorderEngine()
{
    stopRecording();
}

bool RecorderEngine::isRecording() const
{
    return m_recording;
}

QString RecorderEngine::currentFilePath() const
{
    return m_currentFile;
}

int RecorderEngine::currentHour() const
{
    return QTime::currentTime().hour();
}

QString RecorderEngine::recordingsBaseDir() const
{
    return ConfigManager::instance().recordingsDir();
}

QString RecorderEngine::generateOutputPath() const
{
    QString dateStr = QDate::currentDate().toString("yyyy-MM-dd");
    QString dir = recordingsBaseDir() + "/" + dateStr;
    QDir().mkpath(dir);

    QTime now = QTime::currentTime();
    return dir + QString("/rec_%1-%2.mp3")
        .arg(now.hour(), 2, 10, QChar('0'))
        .arg(now.minute(), 2, 10, QChar('0'));
}

void RecorderEngine::startRecording()
{
    if (m_recording) {
        qDebug() << "[Recorder] Already recording";
        return;
    }

    QString outputPath = generateOutputPath();
    buildAndStartPipeline(outputPath);
}

void RecorderEngine::buildAndStartPipeline(const QString &outputPath)
{
    destroyPipeline();

    m_currentFile = outputPath;
    m_segmentStart = QDateTime::currentDateTime();

    // Audio-only pipeline: system audio (loopback) + microphone -> MP3
    QString pipelineStr = QString(
        "wasapisrc loopback=true ! audioconvert ! audioresample quality=10 ! audio/x-raw,rate=48000 ! audiorate ! queue ! audiomixer name=mix ! audioconvert ! lamemp3enc target=bitrate bitrate=192 ! filesink location=\"%1\" "
        "wasapi2src low-latency=true ! audioconvert ! audioresample quality=10 ! audio/x-raw,rate=48000 ! audiorate ! audioconvert ! queue ! mix."
    ).arg(outputPath);

    qDebug() << "[Recorder] Pipeline:" << pipelineStr;

    GError *error = nullptr;
    m_pipeline = gst_parse_launch(pipelineStr.toUtf8().constData(), &error);

    if (error) {
        QString errMsg = QString("Pipeline error: %1").arg(error->message);
        qDebug() << "[Recorder]" << errMsg;
        g_error_free(error);
        error = nullptr;

        // Fallback: loopback only, no mic
        pipelineStr = QString(
            "wasapisrc loopback=true ! audioconvert ! audioresample quality=10 ! audio/x-raw,rate=48000 ! audiorate ! audioconvert ! lamemp3enc target=bitrate bitrate=192 ! filesink location=\"%1\""
        ).arg(outputPath);

        qDebug() << "[Recorder] Trying fallback pipeline:" << pipelineStr;
        m_pipeline = gst_parse_launch(pipelineStr.toUtf8().constData(), &error);

        if (error) {
            errMsg = QString("Fallback pipeline also failed: %1").arg(error->message);
            qDebug() << "[Recorder]" << errMsg;
            g_error_free(error);
            emit errorOccurred(errMsg);
            return;
        }
    }

    GstStateChangeReturn ret = gst_element_set_state(m_pipeline, GST_STATE_PLAYING);
    if (ret == GST_STATE_CHANGE_FAILURE) {
        qDebug() << "[Recorder] Failed to set pipeline to PLAYING";
        destroyPipeline();
        emit errorOccurred("Failed to start pipeline");
        return;
    }

    m_recording = true;
    m_stateCheckTimer->start();

    // Hourly segmentation — cut at every :00
    QTime now = QTime::currentTime();
    int secUntilNext = (60 - now.minute()) * 60 - now.second();
    if (secUntilNext <= 30) secUntilNext += 3600;
    m_hourlyTimer->start(secUntilNext * 1000);
    qDebug() << "[Recorder] Next segment cut in" << secUntilNext << "seconds";

    logToFile("Recording started: " + outputPath);
    qDebug() << "[Recorder] Recording started:" << outputPath;
    emit recordingStarted(outputPath);
}

void RecorderEngine::stopRecording()
{
    if (!m_recording) return;

    m_hourlyTimer->stop();
    m_stateCheckTimer->stop();

    if (m_pipeline) {
        // Send EOS for clean file closure
        gst_element_send_event(m_pipeline, gst_event_new_eos());

        // Wait for EOS to be processed (up to 5 seconds)
        GstBus *bus = gst_element_get_bus(m_pipeline);
        if (bus) {
            gst_bus_timed_pop_filtered(bus, 5 * GST_SECOND, GST_MESSAGE_EOS);
            gst_object_unref(bus);
        }

        destroyPipeline();
    }

    m_recording = false;
    qDebug() << "[Recorder] Recording stopped:" << m_currentFile;
    emit recordingStopped(m_currentFile);
}

void RecorderEngine::destroyPipeline()
{
    if (m_pipeline) {
        gst_element_set_state(m_pipeline, GST_STATE_NULL);
        gst_object_unref(m_pipeline);
        m_pipeline = nullptr;
    }
}

void RecorderEngine::onHourlyRestart()
{
    if (!m_recording) return;

    logToFile("=== HOURLY RESTART START ===");

    m_stateCheckTimer->stop();
    m_hourlyTimer->stop();
    m_recording = false;

    QString prevFile = m_currentFile;

    if (m_pipeline) {
        logToFile("Step 1: PLAYING -> PAUSED");
        gst_element_set_state(m_pipeline, GST_STATE_PAUSED);
        logToFile("Step 1 done");

        QTimer::singleShot(500, this, [this, prevFile]() {
            logToFile("Step 2: PAUSED -> READY");
            if (m_pipeline) {
                gst_element_set_state(m_pipeline, GST_STATE_READY);
            }
            logToFile("Step 2 done");

            QTimer::singleShot(500, this, [this, prevFile]() {
                logToFile("Step 3: READY -> NULL");
                if (m_pipeline) {
                    gst_element_set_state(m_pipeline, GST_STATE_NULL);
                    logToFile("Step 3a: unref");
                    gst_object_unref(m_pipeline);
                    m_pipeline = nullptr;
                }
                logToFile("Step 3 done");

                logToFile("Emitting segmentCompleted: " + prevFile);
                emit segmentCompleted(prevFile);
                logToFile("segmentCompleted emitted");

                QTimer::singleShot(2000, this, [this]() {
                    logToFile("Step 4: startRecording");
                    startRecording();
                    logToFile("Step 4 done");
                });
            });
        });
    } else {
        logToFile("No pipeline, just restarting");
        emit segmentCompleted(prevFile);
        QTimer::singleShot(2000, this, [this]() {
            startRecording();
        });
    }
}

void RecorderEngine::checkPipelineState()
{
    if (!m_pipeline || !m_recording) return;

    GstState state, pending;
    GstStateChangeReturn ret = gst_element_get_state(m_pipeline, &state, &pending, 0);

    if (ret == GST_STATE_CHANGE_FAILURE || state == GST_STATE_NULL) {
        qDebug() << "[Recorder] Pipeline state error, attempting restart";
        destroyPipeline();
        m_recording = false;

        // Retry after a short delay
        QTimer::singleShot(3000, this, [this]() {
            startRecording();
        });
    }

}
