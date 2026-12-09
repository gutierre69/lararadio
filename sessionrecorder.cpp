#include "sessionrecorder.h"

#include <QAudioBuffer>
#include <QDataStream>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QStorageInfo>
#include <QTimer>
#include <QtEndian>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace {
constexpr int kFlushIntervalMs = 100;
constexpr int kSilenceToleranceMs = 250;
constexpr int kMaxSilenceChunkMs = 5000;
constexpr int kHeaderUpdateMs = 5000;
constexpr int kDiskCheckMs = 10000;
constexpr int kStopFreeMb = 256;
constexpr qint64 kSourceResetMs = 300;
// If the flush timer runs this late, the GUI thread was blocked (for example
// while ffmpeg transcodes a new track). The audio buffers for that interval
// are usually queued and arrive right after the block, so the recorder waits
// one tick before filling the gap with silence.
constexpr int kStallJumpMs = 250;
// How long to wait after a stall for the audio buffers that were played during
// the block to reach the recorder before completing the gap with silence.
constexpr int kStallWaitMs = 500;

bool recDebugEnabled()
{
    static const bool enabled = qEnvironmentVariableIsSet("LARARADIO_REC_DEBUG");
    return enabled;
}
}

SessionRecorder::SessionRecorder(QObject *parent)
    : QObject(parent)
{
    m_timer = new QTimer(this);
    m_timer->setInterval(kFlushIntervalMs);
    connect(m_timer, &QTimer::timeout, this, &SessionRecorder::tick);
}

SessionRecorder::~SessionRecorder()
{
    stop();
}

QAudioFormat SessionRecorder::recordingFormat(int sampleRate, int channels)
{
    QAudioFormat format;
    format.setSampleRate(qBound(8000, sampleRate, 192000));
    format.setChannelCount(qBound(1, channels, 2));
    format.setSampleFormat(QAudioFormat::Int16);
    return format;
}

QAudioFormat SessionRecorder::format() const
{
    return recordingFormat(m_sampleRate, m_channels);
}

qint64 SessionRecorder::nowMs() const
{
    return m_clock.isValid() ? m_clock.elapsed() : 0;
}

qint64 SessionRecorder::elapsedMs() const
{
    return m_recording ? nowMs() : 0;
}

bool SessionRecorder::start(const QString &directory, int splitMinutes, int minFreeMb,
                            int sampleRate, int channels, bool writeLog,
                            QString *errorMessage)
{
    if (m_recording)
        return true;

    QString dir = directory.trimmed();
    if (dir.isEmpty())
        dir = QDir::homePath() + "/LaraRadio/gravacoes";

    if (!QDir().mkpath(dir)) {
        const QString message = tr("Não foi possível criar a pasta de gravações: %1").arg(dir);
        if (errorMessage) *errorMessage = message;
        emit error(message);
        return false;
    }

    dir = QDir(dir).absolutePath();
    if (!diskSpaceAvailable(qMax(1, minFreeMb))) {
        const QString message = tr("Espaço livre insuficiente em %1. Libere pelo menos %2 MB.")
                                    .arg(dir).arg(minFreeMb);
        if (errorMessage) *errorMessage = message;
        emit error(message);
        return false;
    }

    m_directory = dir;
    m_sampleRate = qBound(8000, sampleRate, 192000);
    m_channels = qBound(1, channels, 2);
    m_bytesPerFrame = m_channels * 2;
    m_writeLog = writeLog;

    m_baseName = "LaraRadio_" + QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss");
    m_logPath = writeLog ? uniquePath(m_directory + "/" + m_baseName + ".csv") : QString();
    m_logFile.setFileName(m_logPath);
    if (writeLog && !m_logFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        const QString message = tr("Não foi possível criar o log da sessão: %1").arg(m_logPath);
        if (errorMessage) *errorMessage = message;
        emit error(message);
        return false;
    }
    if (writeLog)
        m_logFile.write("\xEF\xBB\xBF" "data_hora;evento;detalhes\n");

    m_splitMinutes = qBound(1, splitMinutes, 120);
    m_minFreeMb = qMax(1, minFreeMb);
    m_splitFrames = qint64(m_splitMinutes) * 60 * m_sampleRate;
    m_blockIndex = 1;
    m_framesInBlock = 0;
    m_baseFrame = 0;
    m_pending.clear();
    m_sources.clear();
    m_resamplers.clear();
    m_lastHeaderMs = 0;
    m_lastDiskCheckMs = 0;
    m_lastAudioMs = 0;
    m_lastTickMs = 0;
    m_silenceDeferred = false;
    m_deferUntilMs = 0;
    m_clock.start();

    QString blockError;
    if (!openBlock(&blockError)) {
        if (m_logFile.isOpen()) {
            m_logFile.close();
            m_logFile.remove();
        }
        if (errorMessage) *errorMessage = blockError;
        emit error(blockError);
        return false;
    }

    m_recording = true;
    m_timer->start(kFlushIntervalMs);
    writeLogLine("sessao_inicio",
                 QString("pasta=%1;taxa=%2;canais=%3;bloco_min=%4;espaco_min_mb=%5")
                     .arg(m_directory).arg(m_sampleRate).arg(m_channels)
                     .arg(m_splitMinutes).arg(m_minFreeMb));
    emit started(m_audioPath, m_logPath);
    return true;
}

void SessionRecorder::stop()
{
    if (!m_recording)
        return;

    if (m_timer)
        m_timer->stop();

    writePending(true);

    const qint64 duration = elapsedMs();
    const qint64 frames = m_baseFrame;
    const int blocks = m_blockIndex;

    writeLogLine("sessao_fim",
                 QString("duracao_ms=%1;blocos=%2;quadros=%3")
                     .arg(duration).arg(blocks).arg(frames));

    closeBlock();

    m_recording = false;
    m_pending.clear();
    m_sources.clear();
    m_resamplers.clear();

    if (m_logFile.isOpen()) {
        m_logFile.flush();
        m_logFile.close();
    }

    emit stopped(m_audioPath);
}

bool SessionRecorder::openBlock(QString *errorMessage)
{
    const QString suffix = m_blockIndex <= 1
        ? QString()
        : QString("_parte%1").arg(m_blockIndex, 2, 10, QChar('0'));
    m_audioPath = uniquePath(m_directory + "/" + m_baseName + suffix + ".wav");

    m_file.setFileName(m_audioPath);
    if (!m_file.open(QIODevice::ReadWrite | QIODevice::Truncate)) {
        const QString message = tr("Não foi possível criar o arquivo de gravação: %1")
                                    .arg(m_audioPath);
        if (errorMessage) *errorMessage = message;
        return false;
    }

    // Reserve the WAV header. It is rewritten with the real sizes as the
    // recording progresses and when the block is closed.
    m_file.write(QByteArray(44, '\0'));
    m_framesInBlock = 0;
    m_lastHeaderMs = nowMs();
    writeHeader();
    return true;
}

bool SessionRecorder::rotateBlock()
{
    const QString previous = m_audioPath;
    closeBlock();
    ++m_blockIndex;

    QString message;
    if (!openBlock(&message)) {
        emit error(message);
        QTimer::singleShot(0, this, [this]() { stop(); });
        return false;
    }

    writeLogLine("novo_bloco", QString("anterior=%1;novo=%2").arg(previous, m_audioPath));
    emit rotated(m_audioPath);
    return true;
}

void SessionRecorder::closeBlock()
{
    if (!m_file.isOpen())
        return;
    writeHeader();
    m_file.flush();
    m_file.close();
}

void SessionRecorder::writeHeader()
{
    if (!m_file.isOpen())
        return;

    const quint32 dataSize = quint32(qMin<qint64>(m_framesInBlock * m_bytesPerFrame,
                                                  0xFFFFFFFFLL));
    const quint32 riffSize = 36u + dataSize;

    QByteArray header;
    QDataStream out(&header, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    out.writeRawData("RIFF", 4);
    out << riffSize;
    out.writeRawData("WAVE", 4);
    out.writeRawData("fmt ", 4);
    out << quint32(16);                          // fmt chunk size
    out << quint16(1);                           // PCM
    out << quint16(m_channels);
    out << quint32(m_sampleRate);
    out << quint32(m_sampleRate * m_bytesPerFrame);
    out << quint16(m_bytesPerFrame);
    out << quint16(16);                          // bits per sample
    out.writeRawData("data", 4);
    out << dataSize;

    const qint64 end = m_file.pos();
    m_file.seek(0);
    m_file.write(header);
    m_file.seek(end);
}

void SessionRecorder::writePending(bool flushAll)
{
    if (m_pending.isEmpty())
        return;

    const qint64 total = m_pending.size() / m_channels;
    if (total <= 0) {
        m_pending.clear();
        return;
    }

    // Write only up to the position every source that is still delivering has
    // reached. Writing the whole buffer would let a source with larger chunks
    // (the music taps deliver ~93 ms) push the file past a source that is a
    // few milliseconds behind (the microphone delivers ~21 ms). That source's
    // remaining frames would then be discarded when it resumed, which made the
    // recording drift while the voice was mixed in.
    qint64 frames = total;
    if (!flushAll) {
        const qint64 now = nowMs();
        bool active = false;
        for (auto it = m_sources.constBegin(); it != m_sources.constEnd(); ++it) {
            const SourceState &state = it.value();
            if (state.lastMs < 0 || now - state.lastMs > kSourceResetMs)
                continue;
            const qint64 position = state.nextFrame - m_baseFrame;
            if (!active || position < frames)
                frames = position;
            active = true;
        }
        if (active) {
            if (frames <= 0)
                return; // wait for the slower source to catch up
            frames = qMin(frames, total);
        }
    }

    writeFrames(m_pending.constData(), frames);
    if (frames >= total) {
        m_pending.clear();
    } else {
        m_pending.remove(0, int(frames * m_channels));
    }
    m_baseFrame += frames;
}

void SessionRecorder::writeSilence(qint64 frames)
{
    if (frames <= 0)
        return;

    const int chunkFrames = qMax(1, m_sampleRate);
    QVector<qint16> silence(chunkFrames * m_channels, 0);
    while (frames > 0) {
        const qint64 chunk = qMin<qint64>(frames, chunkFrames);
        writeFrames(silence.constData(), chunk);
        m_baseFrame += chunk;
        frames -= chunk;
    }
}

void SessionRecorder::writeFrames(const qint16 *samples, qint64 frames)
{
    if (!m_file.isOpen() || frames <= 0)
        return;

    qint64 offset = 0;
    while (offset < frames) {
        if (m_splitFrames > 0 && m_framesInBlock >= m_splitFrames) {
            if (!rotateBlock())
                return;
        }

        qint64 chunk = frames - offset;
        if (m_splitFrames > 0)
            chunk = qMin(chunk, m_splitFrames - m_framesInBlock);

        QByteArray data;
        data.resize(int(chunk) * m_bytesPerFrame);
        char *dst = data.data();
        const qint16 *src = samples + offset * m_channels;
        const qint64 sampleCount = chunk * m_channels;
        for (qint64 i = 0; i < sampleCount; ++i)
            qToLittleEndian(src[i], dst + i * 2);

        const qint64 written = m_file.write(data);
        if (written != data.size()) {
            emit error(tr("Falha ao gravar o áudio da sessão em %1.").arg(m_audioPath));
            QTimer::singleShot(0, this, [this]() { stop(); });
            return;
        }

        offset += chunk;
        m_framesInBlock += chunk;

        if (m_splitFrames > 0 && m_framesInBlock >= m_splitFrames && offset < frames) {
            if (!rotateBlock())
                return;
        }
    }
}

bool SessionRecorder::convertBuffer(int sourceKey, const QAudioBuffer &buffer, qint64 *frames)
{
    if (!buffer.isValid())
        return false;

    const QAudioFormat source = buffer.format();
    const int sourceChannels = source.channelCount();
    const qint64 sourceFrames = buffer.frameCount();
    const int sourceRate = source.sampleRate();
    if (sourceChannels <= 0 || sourceFrames <= 0 || sourceRate <= 0)
        return false;

    const void *raw = buffer.constData<void>();
    if (!raw)
        return false;

    m_sourceLeft.resize(int(sourceFrames));
    m_sourceRight.resize(int(sourceFrames));

    if (source.sampleFormat() == QAudioFormat::Int16) {
        const qint16 *s = static_cast<const qint16 *>(raw);
        for (qint64 i = 0; i < sourceFrames; ++i) {
            const float left = float(s[i * sourceChannels]) / 32768.0f;
            const float right = sourceChannels > 1
                ? float(s[i * sourceChannels + 1]) / 32768.0f
                : left;
            m_sourceLeft[int(i)] = left;
            m_sourceRight[int(i)] = right;
        }
    } else if (source.sampleFormat() == QAudioFormat::Float) {
        const float *s = static_cast<const float *>(raw);
        for (qint64 i = 0; i < sourceFrames; ++i) {
            const float left = s[i * sourceChannels];
            const float right = sourceChannels > 1 ? s[i * sourceChannels + 1] : left;
            m_sourceLeft[int(i)] = left;
            m_sourceRight[int(i)] = right;
        }
    } else if (source.sampleFormat() == QAudioFormat::Int32) {
        const qint32 *s = static_cast<const qint32 *>(raw);
        for (qint64 i = 0; i < sourceFrames; ++i) {
            const float left = float(double(s[i * sourceChannels]) / 2147483648.0);
            const float right = sourceChannels > 1
                ? float(double(s[i * sourceChannels + 1]) / 2147483648.0)
                : left;
            m_sourceLeft[int(i)] = left;
            m_sourceRight[int(i)] = right;
        }
    } else if (source.sampleFormat() == QAudioFormat::UInt8) {
        const quint8 *s = static_cast<const quint8 *>(raw);
        for (qint64 i = 0; i < sourceFrames; ++i) {
            const float left = (float(s[i * sourceChannels]) - 128.0f) / 128.0f;
            const float right = sourceChannels > 1
                ? (float(s[i * sourceChannels + 1]) - 128.0f) / 128.0f
                : left;
            m_sourceLeft[int(i)] = left;
            m_sourceRight[int(i)] = right;
        }
    } else {
        return false;
    }

    const int targetChannels = m_channels;

    auto store = [&](qint64 frame, float left, float right) {
        if (targetChannels == 1) {
            const float mono = (left + right) * 0.5f;
            m_converted[int(frame)] =
                qint16(qBound(-32768, qRound(double(mono) * 32767.0), 32767));
        } else {
            const int base = int(frame * 2);
            m_converted[base] =
                qint16(qBound(-32768, qRound(double(left) * 32767.0), 32767));
            m_converted[base + 1] =
                qint16(qBound(-32768, qRound(double(right) * 32767.0), 32767));
        }
    };

    if (sourceRate == m_sampleRate) {
        m_converted.resize(int(sourceFrames * m_channels));
        for (qint64 i = 0; i < sourceFrames; ++i)
            store(i, m_sourceLeft[int(i)], m_sourceRight[int(i)]);
        *frames = sourceFrames;
        return true;
    }

    // Linear resampling for inputs that do not use the recording rate (the
    // microphone device usually negotiates its own format). The phase is kept
    // across buffers so consecutive chunks stay contiguous.
    const double ratio = double(sourceRate) / double(m_sampleRate);
    ResampleState &state = m_resamplers[sourceKey];
    double start = state.phase;
    if (start < 0.0 && start > -1e-6)
        start = 0.0;

    const double available = (double(sourceFrames) - 1.0 - start) / ratio;
    qint64 outFrames = available >= 0.0
        ? qint64(std::floor(available)) + 1
        : 0;
    if (outFrames <= 0) {
        state.phase = start - double(sourceFrames);
        state.lastLeft = m_sourceLeft.last();
        state.lastRight = m_sourceRight.last();
        *frames = 0;
        return true;
    }

    m_converted.resize(int(outFrames * m_channels));

    auto sampleAt = [&](qint64 index, float *left, float *right) {
        if (index < 0) {
            *left = state.lastLeft;
            *right = state.lastRight;
        } else if (index >= sourceFrames) {
            *left = m_sourceLeft.last();
            *right = m_sourceRight.last();
        } else {
            *left = m_sourceLeft[int(index)];
            *right = m_sourceRight[int(index)];
        }
    };

    for (qint64 n = 0; n < outFrames; ++n) {
        const double position = start + double(n) * ratio;
        const qint64 index = qint64(std::floor(position));
        const double fraction = position - double(index);

        float left0 = 0.0f, right0 = 0.0f;
        float left1 = 0.0f, right1 = 0.0f;
        sampleAt(index, &left0, &right0);
        sampleAt(index + 1, &left1, &right1);

        const float left = float(left0 + (left1 - left0) * fraction);
        const float right = float(right0 + (right1 - right0) * fraction);
        store(n, left, right);
    }

    state.phase = start + double(outFrames) * ratio - double(sourceFrames);
    state.lastLeft = m_sourceLeft.last();
    state.lastRight = m_sourceRight.last();
    *frames = outFrames;
    return true;
}

void SessionRecorder::addAudio(int source, const QAudioBuffer &buffer, float gain)
{
    if (!m_recording)
        return;

    qint64 frames = 0;
    if (!convertBuffer(source, buffer, &frames))
        return;
    if (frames <= 0)
        return;

    const int key = source;
    const qint64 now = nowMs();

    SourceState &state = m_sources[key];
    const bool reset = (state.lastMs < 0 || now - state.lastMs > kSourceResetMs);
    if (reset)
        state.nextFrame = m_baseFrame + m_pending.size() / m_channels;
    if (state.nextFrame < m_baseFrame)
        state.nextFrame = m_baseFrame;
    state.lastMs = now;

    const qint64 offset = state.nextFrame - m_baseFrame;
    const qint64 neededFrames = offset + frames;
    if (recDebugEnabled()) {
        qInfo().noquote()
            << QString("REC add t=%1 src=%2 base=%3 pending=%4 next=%5 offset=%6 frames=%7 reset=%8")
                   .arg(now)
                   .arg(key)
                   .arg(m_baseFrame)
                   .arg(m_pending.size() / m_channels)
                   .arg(state.nextFrame)
                   .arg(offset)
                   .arg(frames)
                   .arg(reset ? 1 : 0);
    }
    const int oldSize = m_pending.size();
    m_pending.resize(int(neededFrames * m_channels));
    if (m_pending.size() > oldSize)
        std::fill(m_pending.begin() + oldSize, m_pending.end(), qint16(0));

    qint16 *dst = m_pending.data() + offset * m_channels;
    const float volume = qBound(0.0f, gain, 1.0f);
    for (qint64 i = 0; i < frames; ++i) {
        for (int c = 0; c < m_channels; ++c) {
            const int base = int(i * m_channels + c);
            const int mixed = int(dst[base])
                + qRound(double(m_converted[base]) * double(volume));
            dst[base] = qint16(qBound(-32768, mixed, 32767));
        }
    }

    state.nextFrame += frames;
    m_lastAudioMs = now;
    // Audio is flowing again, so any silence we were about to insert for a
    // blocked interval is no longer needed: the buffers themselves cover it.
    m_silenceDeferred = false;
    m_deferUntilMs = 0;
}

void SessionRecorder::flushForTest()
{
    writePending(true);
    // The test hook must be deterministic: it always completes the timeline
    // instead of waiting for the stall guard.
    m_silenceDeferred = false;
    m_deferUntilMs = 0;
    m_lastTickMs = 0;
    tick();
}

void SessionRecorder::flushPendingForTest()
{
    writePending(false);
}

void SessionRecorder::tickForTest(qint64 lateMs)
{
    if (lateMs > 0)
        m_lastTickMs = qMax<qint64>(1, nowMs() - lateMs);
    tick();
}

void SessionRecorder::tick()
{
    if (!m_recording)
        return;

    writePending();

    // Keep the file aligned with the session clock. Buffers are written as
    // soon as they arrive; when nothing is playing no buffer reaches the tap,
    // so the gap is completed with silence after a short tolerance.
    const qint64 now = nowMs();
    const qint64 target = now * m_sampleRate / 1000;
    const qint64 tolerance = qint64(kSilenceToleranceMs) * m_sampleRate / 1000;
    const qint64 sinceTick = m_lastTickMs > 0 ? now - m_lastTickMs : kFlushIntervalMs;
    m_lastTickMs = now;
    const bool idle = (m_lastAudioMs == 0) || (now - m_lastAudioMs > kSilenceToleranceMs);
    const qint64 missing = target - m_baseFrame - tolerance;
    if (idle && missing > 0) {
        qint64 frames = missing;
        const qint64 maxChunk = qint64(kMaxSilenceChunkMs) * m_sampleRate / 1000;
        if (frames > maxChunk)
            frames = maxChunk;
        // A timer that fires far later than its interval means the GUI thread
        // was blocked (for example while ffmpeg transcodes a track). The audio
        // buffers for that period are normally queued and arrive right after
        // the block; writing the whole gap as silence now would push them to
        // the wrong position. Wait one tick so the audio can land first.
        if (!m_silenceDeferred && sinceTick > kStallJumpMs) {
            m_silenceDeferred = true;
            m_deferUntilMs = now + kStallWaitMs;
            if (recDebugEnabled()) {
                qInfo().noquote()
                    << QString("REC silence-defer t=%1 base=%2 target=%3 missing=%4 sinceTick=%5")
                           .arg(now)
                           .arg(m_baseFrame)
                           .arg(target)
                           .arg(missing)
                           .arg(sinceTick);
            }
        } else if (m_silenceDeferred && now < m_deferUntilMs) {
            if (recDebugEnabled()) {
                qInfo().noquote()
                    << QString("REC silence-wait t=%1 base=%2 target=%3 missing=%4 until=%5")
                           .arg(now)
                           .arg(m_baseFrame)
                           .arg(target)
                           .arg(missing)
                           .arg(m_deferUntilMs);
            }
        } else {
            if (recDebugEnabled()) {
                qInfo().noquote()
                    << QString("REC silence t=%1 base=%2 pending=%3 target=%4 missing=%5 writing=%6 ms=%7")
                           .arg(now)
                           .arg(m_baseFrame)
                           .arg(m_pending.size() / m_channels)
                           .arg(target)
                           .arg(missing)
                           .arg(frames)
                           .arg(now - m_lastAudioMs);
            }
            writeSilence(frames);
            m_silenceDeferred = false;
            m_deferUntilMs = 0;
        }
    }

    if (now - m_lastHeaderMs >= kHeaderUpdateMs) {
        writeHeader();
        m_lastHeaderMs = now;
    }

    if (now - m_lastDiskCheckMs >= kDiskCheckMs) {
        m_lastDiskCheckMs = now;
        if (!diskSpaceAvailable(kStopFreeMb)) {
            writeLogLine("erro", "pouco_espaco_em_disco");
            emit error(tr("Gravação interrompida: o disco está quase cheio."));
            QTimer::singleShot(0, this, [this]() { stop(); });
        }
    }
}

bool SessionRecorder::diskSpaceAvailable(int requiredMb) const
{
    QStorageInfo storage(m_directory.isEmpty() ? QDir::homePath() : m_directory);
    if (!storage.isValid() || !storage.isReady())
        return true; // do not block when the filesystem cannot be queried
    return storage.bytesAvailable() >= qint64(requiredMb) * 1024 * 1024;
}

QString SessionRecorder::timestamp() const
{
    return QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz");
}

void SessionRecorder::logEvent(const QString &event, const QString &details)
{
    if (event.isEmpty())
        return;
    writeLogLine(event, details);
}

void SessionRecorder::writeLogLine(const QString &event, const QString &details)
{
    if (!m_logFile.isOpen())
        return;

    QString clean = details;
    clean.replace('\r', ' ');
    clean.replace('\n', ' ');
    clean.replace('"', "\"\"");

    const QString line = timestamp() + ";" + event + ";\"" + clean + "\"\n";
    m_logFile.write(line.toUtf8());
    // Flush each line so the log survives a crash or a power failure.
    m_logFile.flush();
}

QString SessionRecorder::uniquePath(const QString &path) const
{
    if (!QFileInfo::exists(path))
        return path;

    const QFileInfo info(path);
    const QString base = info.completeBaseName();
    const QString suffix = info.suffix();
    const QString dir = info.absolutePath();
    for (int i = 2; i < 10000; ++i) {
        const QString candidate = dir + "/" + base + "_" + QString::number(i)
            + (suffix.isEmpty() ? QString() : "." + suffix);
        if (!QFileInfo::exists(candidate))
            return candidate;
    }
    return path;
}
