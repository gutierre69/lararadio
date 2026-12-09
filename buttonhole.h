#ifndef BUTTONHOLE_H
#define BUTTONHOLE_H

#include "audioplayer.h"
#include <QMediaPlayer>
#include <QAudioOutput>
#include <QWidget>
#include <QPushButton>
#include <QSettings>
#include <QKeyEvent>

class QResizeEvent;

class ButtonHole : public QWidget
{
    Q_OBJECT

    public:
        explicit ButtonHole(QWidget *parent = nullptr);

        void setPositon(int newX, int newY);
        void setBtnText(QString newText);
        QPushButton *buttonWidget() const { return button; }

        QString slotLabel() const { return text; }
        QString audioPath() const;
        void setAudioPath(const QString &path);
        void clearAudio();
        bool hasAudio() const;
        void setBuffer(QAudioBufferOutput *output);

    signals:
        void contextMenuRequested(const QPoint &globalPos);
        void playbackStarted(const QString &path);
        void playbackStopped();

    protected:
        void keyPressEvent(QKeyEvent *event) override;
        void resizeEvent(QResizeEvent *event) override;

    public slots:
        void buttonHoleClick();
        void buttonHoleStop();
        void buttonHoleKeyPress();
        void flash();

    private:
        void updateAppearance();
        void updateAccessibility();

        QPushButton *button;

        QString text = "";
        int x = 0;
        int y = 0;
        int width = 60;
        int height = 40;

        QSettings *settings;

        QMediaPlayer *player;
        QAudioOutput *audioOutput;
};

#endif // BUTTONHOLE_H
