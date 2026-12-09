#include <QtWidgets>
#include <QMediaPlayer>
#include "audioplayer.h"
#include <QDebug>
#include <QTimer>
#include <QAudioOutput>
#include <QAudioBufferOutput>
#include <QProcess>
#include <QFileInfo>
#include <QDir>

AudioPlayer::AudioPlayer()
{
    current_length = 0;
    player = new QMediaPlayer;
    audioOutput = new QAudioOutput;

    player->setAudioOutput(audioOutput);
    audioOutput->setVolume(1.0);
    // Default speed until the settings are loaded; Reset() must not change it.
    fadeFactor = 0.1f;

    connect(player, &QMediaPlayer::positionChanged, this, &AudioPlayer::positionChanged);
    connect(player, &QMediaPlayer::errorOccurred, this, &AudioPlayer::onPlayerError);
    connect(player, &QMediaPlayer::mediaStatusChanged, this, [=](QMediaPlayer::MediaStatus status) {
        if (status == QMediaPlayer::EndOfMedia)
            emit playbackFinished();
    });

    QTimer *fadeTimer = new QTimer(this);
    connect(fadeTimer, &QTimer::timeout, this, &AudioPlayer::fade);
    // fadeFactor is expressed per 500 ms (the historical unit used by the
    // settings dialog), but the timer ticks faster so the fade is smooth.
    fadeTimer->start(50);
}

AudioPlayer::~AudioPlayer()
{
    delete player;
    delete audioOutput;
}

void AudioPlayer::Reset()
{
    player->stop();
    player->setSource(QUrl());
    _fadeOut = false;
    _fadeIn = false;
    isFading = false;
    fadeStepOverride = 0.0f;
    maxVolume = 1.0f;
    current_length = 0;
    m_hasError = false;
}

void AudioPlayer::Play()
{
    if (!cleanFilePath.isEmpty())
        player->play();
}

void AudioPlayer::Pause()
{
    if (!player)
        return;

    player->pause();

    // Cancel any fade in progress so the volume doesn't keep dropping
    // while paused. The fade timer restores it gradually on resume.
    _fadeOut = false;
    _fadeIn = false;
    isFading = false;
    fadeStepOverride = 0.0f;
}

void AudioPlayer::Stop()
{
    player->stop();
    // Do not carry a microphone-fade step over to the next track.
    fadeStepOverride = 0.0f;
}

void AudioPlayer::addMedia(QString file)
{
    cleanFilePath = transcodeIfNeeded(file);
    player->setSource(QUrl::fromLocalFile(cleanFilePath));
}

QString AudioPlayer::transcodeIfNeeded(const QString &file)
{
    if (!file.endsWith(".mp3", Qt::CaseInsensitive))
        return file;

    QString tmpWav = QDir::tempPath() + "/laradio_"
        + QString::number(qAbs(QFileInfo(file).lastModified().toMSecsSinceEpoch()
            ^ QFileInfo(file).size()))
        + ".wav";
    if (!QFileInfo::exists(tmpWav)) {
        QProcess ffmpeg;
        ffmpeg.start("ffmpeg", {
            "-y", "-v", "error",
            "-i", file,
            "-vn",
            "-acodec", "pcm_s16le",
            "-f", "wav",
            tmpWav
        });
        ffmpeg.waitForFinished(30000);
        if (ffmpeg.exitCode() == 0)
            return tmpWav;
    } else {
        return tmpWav;
    }
    return file;
}

void AudioPlayer::positionChanged(qint64 position)
{
    emit update_position(position);
}

void AudioPlayer::onPlayerError(QMediaPlayer::Error error, const QString &errorString)
{
    m_hasError = true;
    qWarning() << "AudioPlayer error:" << error << errorString;
    emit mediaError(player->source().toLocalFile(), errorString);
}

void AudioPlayer::Seek(int mseconds)
{
    player->setPosition(mseconds);
}

qint64 AudioPlayer::getPosition() { return player->position(); }
qint64 AudioPlayer::getDuration() { return player->duration(); }
qint64 AudioPlayer::remainingTime() { return player->duration() - player->position(); }
bool AudioPlayer::isPlaying() { return player->playbackState() == QMediaPlayer::PlayingState; }
bool AudioPlayer::isPaused() { return player->playbackState() == QMediaPlayer::PausedState; }
bool AudioPlayer::isStopped() { return player->playbackState() == QMediaPlayer::StoppedState; }

qreal AudioPlayer::getVolume() { return audioOutput->volume(); }
void AudioPlayer::setVolume(float volume) { audioOutput->setVolume(volume); }

// Sets the steady-state volume. When animate is true, the timer moves the
// current volume towards this target in small steps; when false, the change
// is applied immediately (used when the "talk fade" option is disabled).
// durationMs > 0 forces a dedicated transition time (used by the microphone
// duck) so it does not depend on the playlist crossfade speed.
void AudioPlayer::setVolumeTarget(float volume, bool animate, int durationMs)
{
    maxVolume = qBound(0.0f, volume, 1.0f);

    // A crossfade-out has priority: it must finish and stop the player.
    if (_fadeOut)
        return;

    if (!animate || fadeFactor <= 0.0f) {
        _fadeIn = false;
        isFading = false;
        fadeStepOverride = 0.0f;
        setVolume(maxVolume);
        return;
    }

    if (durationMs > 0) {
        const float delta = qAbs(getVolume() - maxVolume);
        const int ticks = qMax(1, durationMs / 50);
        fadeStepOverride = delta > 0.0f ? delta / ticks : 0.0f;
    } else {
        fadeStepOverride = 0.0f;
    }
}

void AudioPlayer::fadeOut() { if(isPlaying()) { _fadeOut = true; _fadeIn = false; fadeStepOverride = 0.0f; } }
void AudioPlayer::fadeIn() { if(isPlaying() || isStopped()) { _fadeOut = false; _fadeIn = true; fadeStepOverride = 0.0f; } }

void AudioPlayer::fade()
{
    const float volume = getVolume();
    const float target = qBound(0.0f, maxVolume, 1.0f);
    // The setting is a factor per 500 ms; the timer runs at 50 ms. A duck
    // transition may override this with its own fixed duration.
    const float step = fadeStepOverride > 0.0f ? fadeStepOverride : fadeFactor / 10.0f;

    if (_fadeOut) {
        fadeStepOverride = 0.0f;
        isFading = true;
        const float next = volume - step;
        if (step <= 0.0f || next <= 0.001f) {
            setVolume(0.0f);
            if (isPlaying())
                Stop();
            _fadeOut = false;
            _fadeIn = false;
            isFading = false;
        } else {
            setVolume(next);
        }
        return;
    }

    if (!isPlaying()) {
        _fadeIn = false;
        isFading = false;
        fadeStepOverride = 0.0f;
        return;
    }

    if (qAbs(volume - target) <= 0.001f) {
        if (volume != target)
            setVolume(target);
        _fadeIn = false;
        isFading = false;
        fadeStepOverride = 0.0f;
        return;
    }

    if (step <= 0.0f) {
        setVolume(target);
        _fadeIn = false;
        isFading = false;
        fadeStepOverride = 0.0f;
        return;
    }

    isFading = true;
    float next = volume;
    if (target > volume)
        next = qMin(volume + step, target);
    else
        next = qMax(volume - step, target);
    setVolume(next);

    if (qAbs(next - target) <= 0.001f) {
        _fadeIn = false;
        isFading = false;
        fadeStepOverride = 0.0f;
    }
}

void AudioPlayer::setBuffer(QAudioBufferOutput *output)
{
    audioBufferOutput = output;
    player->setAudioBufferOutput(output);
}

bool AudioPlayer::isValidMediaFile(const QString &path)
{
    QFileInfo fi(path);
    if (!fi.exists() || !fi.isReadable())
        return false;

    QProcess ffprobe;
    ffprobe.start("ffprobe", {
        "-v", "error",
        "-show_entries", "format=duration",
        "-of", "default=noprint_wrappers=1:nokey=1",
        path
    });
    ffprobe.waitForFinished(5000);

    if (ffprobe.exitCode() != 0)
        return false;

    QString out = ffprobe.readAllStandardOutput().trimmed();
    if (out.isEmpty())
        return false;

    bool ok = false;
    out.toDouble(&ok);
    return ok;
}
