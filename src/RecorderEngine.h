#ifndef RECORDERENGINE_H
#define RECORDERENGINE_H

#include <QObject>
#include <QTimer>
#include <QDateTime>
#include <gst/gst.h>

class RecorderEngine : public QObject
{
    Q_OBJECT

public:
    explicit RecorderEngine(QObject *parent = nullptr);
    ~RecorderEngine();

    bool isRecording() const;
    QString currentFilePath() const;
    int currentHour() const;

public slots:
    void startRecording();
    void stopRecording();

signals:
    void recordingStarted(const QString &filePath);
    void recordingStopped(const QString &filePath);
    void segmentCompleted(const QString &filePath);
    void errorOccurred(const QString &errorMessage);

private slots:
    void onHourlyRestart();
    void checkPipelineState();

private:
    void buildAndStartPipeline(const QString &outputPath);
    void destroyPipeline();
    QString generateOutputPath() const;
    QString recordingsBaseDir() const;

    GstElement *m_pipeline = nullptr;
    bool m_recording = false;
    QString m_currentFile;
    QTimer *m_hourlyTimer;
    QTimer *m_stateCheckTimer;
    QDateTime m_segmentStart;
    bool m_useSplitmux = true;
};

#endif // RECORDERENGINE_H
