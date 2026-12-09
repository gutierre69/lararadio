#ifndef SESSIONRECORDER_H
#define SESSIONRECORDER_H

#include <QAudioFormat>
#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QObject>
#include <QString>
#include <QVector>

class QAudioBuffer;
class QTimer;

// Records the audio that LaraRadio sends to its audio outputs and writes a
// session log in CSV. The audio is captured from QAudioBufferOutput taps, so
// it does not depend on external tools (ffmpeg, pw-record, PulseAudio) and
// keeps working inside the AppImage.
//
// The file is a continuous WAV (PCM 16-bit). Pauses are written as silence so
// the file keeps the same timeline as the session log. The recording is split
// into blocks (60 minutes by default) to keep each file valid and reduce the
// loss in case of a crash.
class SessionRecorder : public QObject
{
    Q_OBJECT

public:
    enum Source {
        MusicLeft = 0,
        MusicRight = 1,
        Auxiliary = 2, // time announcement
        Microphone = 3, // input device, captured by MainWindow
        CartBase = 16  // cart wall slots use CartBase + index
    };

    explicit SessionRecorder(QObject *parent = nullptr);
    ~SessionRecorder() override;

    static QAudioFormat recordingFormat(int sampleRate = 48000, int channels = 2);

    bool start(const QString &directory, int splitMinutes, int minFreeMb,
               int sampleRate, int channels, bool writeLog,
               QString *errorMessage = nullptr);
    void stop();
    bool isRecording() const { return m_recording; }

    QAudioFormat format() const;
    int sampleRate() const { return m_sampleRate; }
    int channels() const { return m_channels; }

    QString audioPath() const { return m_audioPath; }
    QString logPath() const { return m_logPath; }
    QString sessionBaseName() const { return m_baseName; }
    QString directory() const { return m_directory; }
    qint64 elapsedMs() const;

    void addAudio(int source, const QAudioBuffer &buffer, float gain = 1.0f);
    void logEvent(const QString &event, const QString &details = QString());

    // Test hooks: replace the block size and force the pending audio to be
    // written without waiting for the flush timer.
    void setBlockFramesForTest(qint64 frames) { m_splitFrames = frames; }
    void flushForTest();
    // Writes only the audio that every active source has already delivered,
    // leaving the rest pending (same rule the flush timer uses).
    void flushPendingForTest();
    // Runs a tick as if the GUI thread had been blocked for `lateMs`.
    void tickForTest(qint64 lateMs = 0);

signals:
    void started(const QString &audioPath, const QString &logPath);
    void stopped(const QString &audioPath);
    void rotated(const QString &newAudioPath);
    void error(const QString &message);

private slots:
    void tick();

private:
    struct SourceState
    {
        qint64 nextFrame = 0; // absolute frame of the next buffer
        qint64 lastMs = -1;   // last time a buffer arrived
    };

    struct ResampleState
    {
        double phase = 0.0;    // source-frame position of the next output frame
        float lastLeft = 0.0f; // last sample of the previous buffer
        float lastRight = 0.0f;
    };

    bool openBlock(QString *errorMessage);
    bool rotateBlock();
    void closeBlock();
    void writeHeader();
    void writePending(bool flushAll = false);
    void writeSilence(qint64 frames);
    void writeFrames(const qint16 *samples, qint64 frames);
    bool convertBuffer(int source, const QAudioBuffer &buffer, qint64 *frames);
    bool diskSpaceAvailable(int requiredMb) const;
    qint64 nowMs() const;
    QString timestamp() const;
    void writeLogLine(const QString &event, const QString &details);
    QString uniquePath(const QString &path) const;

    QFile m_file;
    QFile m_logFile;
    QTimer *m_timer = nullptr;
    QElapsedTimer m_clock;
    QVector<qint16> m_pending;
    QVector<qint16> m_converted;
    QVector<float> m_sourceLeft;
    QVector<float> m_sourceRight;
    QHash<int, SourceState> m_sources;
    QHash<int, ResampleState> m_resamplers;

    QString m_directory;
    QString m_baseName;
    QString m_audioPath;
    QString m_logPath;

    int m_sampleRate = 48000;
    int m_channels = 2;
    int m_bytesPerFrame = 4;
    int m_splitMinutes = 60;
    int m_minFreeMb = 1024;
    int m_blockIndex = 1;
    qint64 m_splitFrames = 0;
    qint64 m_framesInBlock = 0;
    qint64 m_baseFrame = 0; // absolute frame of m_pending[0]
    qint64 m_lastHeaderMs = 0;
    qint64 m_lastDiskCheckMs = 0;
    qint64 m_lastAudioMs = 0;
    qint64 m_lastTickMs = 0;
    qint64 m_deferUntilMs = 0;
    bool m_silenceDeferred = false;
    bool m_recording = false;
    bool m_writeLog = true;
};

#endif // SESSIONRECORDER_H
