#include "buttonhole.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QResizeEvent>
#include <QTimer>

ButtonHole::ButtonHole(QWidget *parent) : QWidget(parent)
{
    player = new QMediaPlayer;
    audioOutput = new QAudioOutput;

    player->setAudioOutput(audioOutput);
    audioOutput->setVolume(1.0f);

    settings = new QSettings("LaraRadio", "LaraRadio", this);

    button = new QPushButton("", this);
    button->resize( width, height );

    button->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(button, &QPushButton::customContextMenuRequested, this, [=](const QPoint& pos) {
        button->setFocus(Qt::MouseFocusReason);
        emit contextMenuRequested(button->mapToGlobal(pos));
    });
    connect(button, &QPushButton::clicked, this, [=]() { buttonHoleClick(); });

    connect(player, &QMediaPlayer::mediaStatusChanged, this, [=](QMediaPlayer::MediaStatus status) {
        if (status == QMediaPlayer::EndOfMedia)
            emit playbackStopped();
    });

    QTimer *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &ButtonHole::flash);
    timer->start(300);
}

void ButtonHole::setBuffer(QAudioBufferOutput *output)
{
    player->setAudioBufferOutput(output);
}

void ButtonHole::setPositon(int newX, int newY)
{
    //button->setGeometry(newX, newY, 60, 60);
}

void ButtonHole::setBtnText(QString newText)
{
    text = newText;
    button->setText( text );
    updateAccessibility();
    updateAppearance();
}

QString ButtonHole::audioPath() const
{
    if (text.isEmpty())
        return QString();
    return settings->value("buttonhole/btn_" + text).toString();
}

void ButtonHole::setAudioPath(const QString &path)
{
    if (text.isEmpty())
        return;

    settings->setValue("buttonhole/btn_" + text, path);
    updateAccessibility();
    updateAppearance();
}

void ButtonHole::clearAudio()
{
    setAudioPath(QString());
}

bool ButtonHole::hasAudio() const
{
    return !audioPath().isEmpty();
}

void ButtonHole::updateAccessibility()
{
    const QString path = audioPath();
    const QString fileName = path.isEmpty() ? QString() : QFileInfo(path).fileName();

    if (path.isEmpty()) {
        button->setAccessibleName( tr("Cartucheira %1 — vazia").arg( text ) );
        button->setAccessibleDescription( tr("Slot vazio. Clique com o botão direito para carregar um áudio ou use Enviar para cartucheira.") );
        button->setToolTip( tr("Cartucheira %1 — vazio").arg( text ) );
        return;
    }

    button->setAccessibleName( tr("Cartucheira %1 — %2").arg( text, fileName ) );
    button->setAccessibleDescription( tr("Toca ou para %1. Arquivo: %2. Clique com o botão direito para mais opções.").arg( fileName, path ) );
    button->setToolTip( tr("Cartucheira %1 — %2\nClique para tocar ou parar").arg( text, fileName ) );
}

void ButtonHole::updateAppearance()
{
    if (player->isPlaying())
        return;

    if (hasAudio())
        button->setStyleSheet("background-color: #fc0; color: #000;");
    else
        button->setStyleSheet("");
}

void ButtonHole::buttonHoleClick()
{
    const QString path = audioPath();
    if (path.isEmpty() || !QFile::exists(path))
        return;

    player->stop();
    player->setSource( QUrl::fromLocalFile( path ) );
    player->play();
    emit playbackStarted(path);
}

void ButtonHole::buttonHoleStop()
{
    const bool wasPlaying = player->isPlaying();
    player->stop();
    updateAppearance();
    if (wasPlaying)
        emit playbackStopped();
}

void ButtonHole::buttonHoleKeyPress()
{
    if(player->isPlaying()) buttonHoleStop(); else buttonHoleClick();
}

void ButtonHole::flash()
{
    if(player->isPlaying()) {
        if(button->styleSheet()!="") {
            button->setStyleSheet("");
        } else {
            button->setStyleSheet("background-color: #fc0; color: #000;");
        }
        return;
    }

    updateAppearance();
}

void ButtonHole::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (button) {
        button->setGeometry(0, 0, QWidget::width(), QWidget::height());
        button->setFont(font());
    }
}

void ButtonHole::keyPressEvent(QKeyEvent *event){
    if(event->key() == Qt::Key_1) qDebug() << "btn 1";
}
