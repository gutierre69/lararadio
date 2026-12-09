#include "configdialog.h"
#include "ui_configdialog.h"

#include <QAbstractButton>
#include <QApplication>
#include <QAudioDevice>
#include <QCheckBox>
#include <QDesktopServices>
#include <QDir>
#include <QKeyEvent>
#include <QMediaDevices>
#include <QMessageBox>
#include <QUrl>

ConfigDialog::ConfigDialog(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::ConfigDialog)
{
    ui->setupUi(this);
    setFixedSize(size());

    // Qt's own translations are not installed, so the standard buttons
    // would show "Save"/"Cancel" in English. Label them in the app language.
    if (auto *save = ui->buttonBox->button(QDialogButtonBox::Save))
        save->setText(tr("Salvar"));
    if (auto *cancel = ui->buttonBox->button(QDialogButtonBox::Cancel))
        cancel->setText(tr("Cancelar"));

    // Explicit focus order: each path field is followed by its folder button.
    setTabOrder(ui->fadeInOut, ui->speedFade);
    setTabOrder(ui->speedFade, ui->sayClock);
    setTabOrder(ui->sayClock, ui->sayClockFade);
    setTabOrder(ui->sayClockFade, ui->stopFade);
    setTabOrder(ui->stopFade, ui->talkFade);
    setTabOrder(ui->talkFade, ui->music_path);
    setTabOrder(ui->music_path, ui->btn_searchMusicPath);
    setTabOrder(ui->btn_searchMusicPath, ui->jingle_path);
    setTabOrder(ui->jingle_path, ui->btn_searchJinglePath);
    setTabOrder(ui->btn_searchJinglePath, ui->time_path);
    setTabOrder(ui->time_path, ui->btn_searchTimePath);
    setTabOrder(ui->btn_searchTimePath, ui->startOnPlay);
    setTabOrder(ui->startOnPlay, ui->recording_path);
    setTabOrder(ui->recording_path, ui->btn_searchRecordingPath);
    setTabOrder(ui->btn_searchRecordingPath, ui->recording_sampleRate);
    setTabOrder(ui->recording_sampleRate, ui->recording_channels);
    setTabOrder(ui->recording_channels, ui->recording_split);
    setTabOrder(ui->recording_split, ui->recording_minFree);
    setTabOrder(ui->recording_minFree, ui->writeLog);
    setTabOrder(ui->writeLog, ui->recording_micEnabled);
    setTabOrder(ui->recording_micEnabled, ui->recording_micDevice);
    setTabOrder(ui->recording_micDevice, ui->btn_openRecordings);
    setTabOrder(ui->btn_openRecordings, ui->buttonBox);

    // Enter activates the focused button, as in the main window.
    qApp->installEventFilter(this);

    QCoreApplication::setOrganizationName("LaraRadio");
    QCoreApplication::setApplicationName("LaraRadio");
    QSettings settings;

    ui->fadeInOut->setValue( settings.value("volume/TransitionAudioTime").toInt() );
    ui->speedFade->setValue( settings.value("volume/speedFade").toInt() );

    ui->music_path->setText( settings.value("files/defaultDir").toString() );
    ui->jingle_path->setText( settings.value("files/jingleDir").toString() );
    ui->time_path->setText( settings.value("files/audioTimeDir").toString() );

    ui->sayClock->setChecked( settings.value("volume/sayClock").toBool() );
    ui->sayClockFade->setChecked( settings.value("volume/sayClockFade").toBool() );

    ui->stopFade->setChecked( settings.value("volume/stopFade").toBool() );
    ui->talkFade->setChecked( settings.value("volume/talkFade").toBool() );

    ui->startOnPlay->setChecked( settings.value("recording/startOnPlay", false).toBool() );
    ui->recording_path->setText( settings.value("recording/directory",
        QDir::homePath() + "/LaraRadio/gravacoes").toString() );
    ui->recording_sampleRate->clear();
    ui->recording_sampleRate->addItem(tr("44.100 Hz"), 44100);
    ui->recording_sampleRate->addItem(tr("48.000 Hz"), 48000);
    int sampleRateIndex = ui->recording_sampleRate->findData(
        settings.value("recording/sampleRate", 48000).toInt());
    if (sampleRateIndex >= 0)
        ui->recording_sampleRate->setCurrentIndex(sampleRateIndex);
    ui->recording_channels->clear();
    ui->recording_channels->addItem(tr("Mono"), 1);
    ui->recording_channels->addItem(tr("Estéreo"), 2);
    int channelsIndex = ui->recording_channels->findData(
        settings.value("recording/channels", 2).toInt());
    if (channelsIndex >= 0)
        ui->recording_channels->setCurrentIndex(channelsIndex);
    ui->recording_split->setValue( settings.value("recording/splitMinutes", 60).toInt() );
    ui->recording_minFree->setValue( settings.value("recording/minFreeMb", 1024).toInt() );
    ui->writeLog->setChecked( settings.value("recording/writeLog", true).toBool() );

    ui->recording_micEnabled->setChecked(
        settings.value("recording/micEnabled", true).toBool() );
    ui->recording_micDevice->clear();
    ui->recording_micDevice->addItem(tr("Padrão do sistema"), QString());
    const QList<QAudioDevice> inputs = QMediaDevices::audioInputs();
    for (const QAudioDevice &device : inputs) {
        ui->recording_micDevice->addItem(device.description(),
                                         QString::fromUtf8(device.id()));
    }
    int micIndex = ui->recording_micDevice->findData(
        settings.value("recording/micDevice").toString());
    if (micIndex < 0)
        micIndex = 0;
    ui->recording_micDevice->setCurrentIndex(micIndex);
    ui->recording_micDevice->setEnabled(ui->recording_micEnabled->isChecked());
    if (inputs.isEmpty()) {
        ui->recording_micDevice->setEnabled(false);
        ui->recording_micEnabled->setToolTip(
            tr("Nenhum dispositivo de entrada de áudio foi encontrado.") );
    }
    connect(ui->recording_micEnabled, &QCheckBox::toggled,
            ui->recording_micDevice, &QWidget::setEnabled);

    connect(ui->buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
}

ConfigDialog::~ConfigDialog()
{
    delete ui;
}

void ConfigDialog::accept()
{
    settings.setValue("volume/TransitionAudioTime", ui->fadeInOut->value());
    settings.setValue("volume/speedFade", ui->speedFade->value());
    settings.setValue("files/defaultDir", ui->music_path->text());
    settings.setValue("files/jingleDir", ui->jingle_path->text());
    settings.setValue("files/audioTimeDir", ui->time_path->text());
    settings.setValue("volume/sayClock", ui->sayClock->isChecked());
    settings.setValue("volume/sayClockFade", ui->sayClockFade->isChecked());
    settings.setValue("volume/stopFade", ui->stopFade->isChecked());
    settings.setValue("volume/talkFade", ui->talkFade->isChecked());

    settings.setValue("recording/startOnPlay", ui->startOnPlay->isChecked());
    settings.setValue("recording/directory", ui->recording_path->text().trimmed());
    settings.setValue("recording/sampleRate",
                      ui->recording_sampleRate->currentData().toInt());
    settings.setValue("recording/channels",
                      ui->recording_channels->currentData().toInt());
    settings.setValue("recording/splitMinutes", ui->recording_split->value());
    settings.setValue("recording/minFreeMb", ui->recording_minFree->value());
    settings.setValue("recording/writeLog", ui->writeLog->isChecked());
    settings.setValue("recording/micEnabled", ui->recording_micEnabled->isChecked());
    settings.setValue("recording/micDevice", ui->recording_micDevice->currentData().toString());

    this->close();
}

void ConfigDialog::on_btn_searchMusicPath_clicked()
{
    QString dir = QFileDialog::getExistingDirectory(this, tr("Selecionar pasta de músicas"), QDir::homePath());
    if (!dir.isEmpty()) {
        ui->music_path->setText(dir);
    }
}

void ConfigDialog::on_btn_searchJinglePath_clicked()
{
    QString dir = QFileDialog::getExistingDirectory(this, tr("Selecionar pasta de vinhetas"), QDir::homePath());
    if (!dir.isEmpty()) {
        ui->jingle_path->setText(dir);
    }
}

void ConfigDialog::on_btn_searchTimePath_clicked()
{
    QString dir = QFileDialog::getExistingDirectory(this, tr("Selecionar pasta de Locução de Hora"), settings.value("files/audioTimeDir", QDir::homePath()).toString());
    if (!dir.isEmpty()) {
        ui->time_path->setText(dir);
    }
}

void ConfigDialog::on_btn_searchRecordingPath_clicked()
{
    const QString current = ui->recording_path->text().isEmpty()
        ? QDir::homePath()
        : ui->recording_path->text();
    QString dir = QFileDialog::getExistingDirectory(this, tr("Selecionar pasta das gravações"), current);
    if (!dir.isEmpty()) {
        ui->recording_path->setText(dir);
    }
}

void ConfigDialog::on_btn_openRecordings_clicked()
{
    QString dir = ui->recording_path->text().trimmed();
    if (dir.isEmpty())
        dir = QDir::homePath() + "/LaraRadio/gravacoes";
    QDir().mkpath(dir);
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(dir))) {
        QMessageBox::warning(this, tr("Gravações"),
                             tr("Não foi possível abrir a pasta de gravações."));
    }
}

bool ConfigDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(event)->key();
        QWidget *focus = QApplication::focusWidget();
        QAbstractButton *button = qobject_cast<QAbstractButton *>(focus);

        if (button && button->window() == this && button->isEnabled()
            && (key == Qt::Key_Return || key == Qt::Key_Enter)) {
            button->click();
            return true;
        }
    }

    return QDialog::eventFilter(watched, event);
}
