#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "about_dialog.h"
#include "configdialog.h"
#include "custonIconProvider.h"
#include <QMessageBox>
#include "QFileSystemModel"
#include "QTreeWidget"
#include "QAudioOutput"
#include <iostream>
#include <QTreeWidgetItem>
#include <QIODevice>
#include <QAudioInput>
#include <QAudioFormat>
#include <QMediaDevices>
#include <QAudioDevice>
#include <cmath>
#include <QTimer>
#include <QMediaPlayer>
#include <QAudioBufferOutput>
#include <QAudioBuffer>
#include <QSlider>
#include <QIcon>
#include <QApplication>
#include <QFileDialog>
#include <QRandomGenerator>
#include <QDesktopServices>
#include <QFile>
#include <QKeySequence>
#include <QAbstractButton>
#include <QShortcut>
#include <QAction>
#include <QMenu>
#include <QFileInfo>
#include <QInputDialog>
#include <QSignalBlocker>
#include <QAccessible>
#include <QLabel>
#include <QSet>
#include <QItemSelectionModel>
#include <QContextMenuEvent>
#include <QResizeEvent>
#include <QCloseEvent>
#include <QHeaderView>
#include <QTextEdit>
#include <QScreen>
#include <algorithm>


MainWindow::MainWindow(QWidget *parent): QMainWindow(parent), ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    // The original interface is an absolute-positioned 1048x599 canvas. Keep
    // that canvas as the reference size and scale it uniformly when the
    // window is resized, maximized or shown full screen.
    const int designMenuHeight = ui->menubar->height() > 0 ? ui->menubar->height() : 23;
    m_designSize = QSize(this->width(), this->height() - designMenuHeight);
    this->setMinimumSize(960, 560);
    this->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    this->setFocusPolicy(Qt::StrongFocus);
    this->setFocus();

    // Small, non-intrusive status line for edit feedback. The status bar is
    // avoided because the main window has an absolute layout.
    m_statusLabel = new QLabel(ui->centralwidget);
    m_statusLabel->setGeometry(100, 580, 230, 16);
    QFont statusFont = m_statusLabel->font();
    statusFont.setPointSizeF(7.0);
    m_statusLabel->setFont(statusFont);
    m_statusLabel->setStyleSheet("color: #ddd;");
    m_statusLabel->setAccessibleName(tr("Mensagens"));
    m_statusLabel->show();

    m_statusTimer = new QTimer(this);
    m_statusTimer->setSingleShot(true);
    connect(m_statusTimer, &QTimer::timeout, this, [=]() {
        if (m_statusLabel) m_statusLabel->clear();
    });

    // Accessible, always-visible recording indicator. It stays hidden until a
    // session recording is active; the text is also exposed to screen readers.
    m_recordingLabel = new QLabel(ui->centralwidget);
    m_recordingLabel->setObjectName(QStringLiteral("recordingLabel"));
    m_recordingLabel->setGeometry(10, 560, 310, 16);
    QFont recordingFont = m_recordingLabel->font();
    recordingFont.setPointSizeF(7.0);
    recordingFont.setBold(true);
    m_recordingLabel->setFont(recordingFont);
    m_recordingLabel->setStyleSheet("color: #ff5555;");
    m_recordingLabel->setAccessibleName(tr("Gravação da sessão"));
    m_recordingLabel->setAccessibleDescription(tr("Indicador da gravação da sessão."));
    m_recordingLabel->hide();

    m_recordingUiTimer = new QTimer(this);
    m_recordingUiTimer->setInterval(1000);
    connect(m_recordingUiTimer, &QTimer::timeout, this, &MainWindow::updateRecordingUi);

    //this->setWindowFlags(Qt::FramelessWindowHint | Qt::Window);
    //this->setAttribute(Qt::WA_TranslucentBackground);

    settings = new QSettings("LaraRadio", "LaraRadio", this);

    initConfig();
    init();
    restoreWindowState();
}

MainWindow::~MainWindow()
{
    audioplayer1.Stop();
    audioplayer2.Stop();

    delete timeplayer;
    delete timeAudioOutput;
    delete translator;
    delete ui;
}
void MainWindow::exit()
{
    this->close();
}

void MainWindow::initConfig()
{

    for(int i=1; i<=10; i++){
        if(!settings->contains("buttonhole/btn_"+QString::number(i))) settings->setValue("buttonhole/btn_"+QString::number(i), "");
    }
    if(!settings->contains("volume/volumeToTalk")) settings->setValue("volume/volumeToTalk", volumeToTalk);

    if(!settings->contains("volume/TransitionAudioTime")) settings->setValue("volume/TransitionAudioTime", startTransitionAudioTime);
    if(!settings->contains("volume/speedFade")) settings->setValue("volume/speedFade", audioplayer1.fadeFactor * 10);

    if(!settings->contains("volume/sayClock")) settings->setValue("volume/sayClock", true);
    if(!settings->contains("volume/sayClockFade")) settings->setValue("volume/sayClockFade", true);
    if(!settings->contains("volume/stopFade")) settings->setValue("volume/stopFade", true);
    if(!settings->contains("volume/talkFade")) settings->setValue("volume/talkFade", true);

    if(!settings->contains("files/defaultDir")) settings->setValue("files/defaultDir", QDir::homePath());
    if(!settings->contains("files/jingleDir")) settings->setValue("files/jingleDir", QDir::homePath());
    if(!settings->contains("files/audioTimeDir")) settings->setValue("files/audioTimeDir", QDir::homePath());

    if(!settings->contains("interface/language")) settings->setValue("interface/language", "en_US");

    // Session recording. The defaults keep the feature opt-in (manual R
    // toggle) and store the files under the user's home directory.
    if(!settings->contains("recording/directory"))
        settings->setValue("recording/directory", QDir::homePath() + "/LaraRadio/gravacoes");
    if(!settings->contains("recording/startOnPlay")) settings->setValue("recording/startOnPlay", false);
    if(!settings->contains("recording/sampleRate")) settings->setValue("recording/sampleRate", 48000);
    if(!settings->contains("recording/channels")) settings->setValue("recording/channels", 2);
    if(!settings->contains("recording/splitMinutes")) settings->setValue("recording/splitMinutes", 60);
    if(!settings->contains("recording/minFreeMb")) settings->setValue("recording/minFreeMb", 1024);
    if(!settings->contains("recording/writeLog")) settings->setValue("recording/writeLog", true);

    // The previous default (80% of the music volume during speech) was too
    // close to full volume to be heard as ducking. Existing installations
    // that never changed it are migrated once to the new default (35%).
    if(!settings->contains("volume/talkDuckMigrated")){
        bool ok = false;
        const double stored = settings->value("volume/volumeToTalk").toDouble(&ok);
        if(ok && qAbs(stored - 0.8) < 0.001)
            settings->setValue("volume/volumeToTalk", volumeToTalk);
        settings->setValue("volume/talkDuckMigrated", true);
    }
}

void MainWindow::init()
{
    m_uiReady = false;

    translator = new QTranslator(this);
    qApp->removeTranslator(translator);
    if(translator->load(":/languages/"+settings->value("interface/language", "en_US").toString()+".qm")){
        qApp->installTranslator(translator);
        ui->retranslateUi(this);
    }

    volumeToTalk = settings->value("volume/volumeToTalk", volumeToTalk).toFloat();
    startTransitionAudioTime = settings->value("volume/TransitionAudioTime", volumeToTalk).toInt();
    float factor = (float)(settings->value("volume/speedFade", audioplayer1.fadeFactor).toFloat() / 10);

    time_audio_path = settings->value("files/audioTimeDir").toString();

    audioplayer1.fadeFactor = factor;
    audioplayer2.fadeFactor = factor;



    timeplayer = new QMediaPlayer(this);
    timeAudioOutput = new QAudioOutput(this);

    timeplayer->setAudioOutput(timeAudioOutput);
    timeAudioOutput->setVolume(1.0f);

    model = new QFileSystemModel(this);
    model->setRootPath( QDir::homePath() );
    model->setIconProvider(new CustomIconProvider);

    ui->files->setModel(model);
    ui->files->setRootIndex(model->index( settings->value("files/defaultDir", QDir::homePath()).toString() ));

    ui->jingle_files->setModel(model);
    ui->jingle_files->setRootIndex(model->index( settings->value("files/jingleDir", QDir::homePath()).toString() ));

    ui->files->setSelectionMode(QAbstractItemView::ExtendedSelection);
    ui->jingle_files->setSelectionMode(QAbstractItemView::ExtendedSelection);
    ui->audio_list->setSelectionMode(QAbstractItemView::ExtendedSelection);

    ui->audio_list->header()->resizeSection(0,30);
    ui->audio_list->header()->resizeSection(1,350);

    // Session recording engine. The audio taps are installed later, after the
    // cart wall buttons exist, so every sound that goes on air can be
    // captured by the same recorder.
    m_recorder = new SessionRecorder(this);
    connect(m_recorder, &SessionRecorder::stopped, this, [this](const QString &audioPath) {
        if (m_recordingUiTimer)
            m_recordingUiTimer->stop();
        stopRecordingMicrophone();
        releaseAudioTaps();
        installAudioTaps(false);
        m_recordingAutoStarted = false;
        updateRecordingUi();
        announce(tr("Gravação encerrada: %1").arg(QFileInfo(audioPath).fileName()));
    });
    connect(m_recorder, &SessionRecorder::error, this, [this](const QString &message) {
        announce(message);
        if (m_recorder && m_recorder->isRecording())
            m_recorder->stop();
    });
    connect(m_recorder, &SessionRecorder::rotated, this, [this](const QString &newAudioPath) {
        announce(tr("Novo bloco de gravação: %1").arg(QFileInfo(newAudioPath).fileName()));
    });
    connect(timeplayer, &QMediaPlayer::mediaStatusChanged, this, &MainWindow::restoreVolumeAudio);
    connect(timeplayer, &QMediaPlayer::errorOccurred, this, [=](QMediaPlayer::Error, const QString &errorString) {
        qWarning() << "Timeplayer error:" << errorString;
        logSessionEvent("erro", QString("hora_certa=%1").arg(errorString));
        if (SayingTimer) {
            SayingTimer = false;
            current_play = (current_play + 1) % playlist.size();
            next();
        }
    });
    //connect(ui->files, &QTreeView::doubleClicked, this, &MainWindow::onFilesItemDoubleClicked);
    //connect(ui->jingle_files, &QTreeView::doubleClicked, this, &MainWindow::onJingleFilesItemDoubleClicked);
    connect(ui->audio_list, &QTreeWidget::doubleClicked, this, &MainWindow::onPlaylistItemDoubleClicked);

    m_displayTimer = new QTimer(this);
    connect(m_displayTimer, &QTimer::timeout, this, &MainWindow::updateDisplay);

    QTimer *fadeTimer = new QTimer(this);
    connect(fadeTimer, &QTimer::timeout, this, &MainWindow::flash);
    fadeTimer->start(500);

    // clock
    clock = new TimerClock();
    connect(clock,SIGNAL(updateTime(QString)),this,SLOT(updateClockLabel(QString)));
    connect(clock, &TimerClock::updateSeparateTime,this, &MainWindow::currentTimePositionClock);

    connect(ui->seeker, &QSlider::sliderMoved, this, &MainWindow::seek);
    // valueChanged also covers keyboard and accessibility changes, not only
    // mouse dragging (sliderMoved).
    connect(ui->volume_speak, &QSlider::valueChanged, this, [this](int value) {
        setVolumeSpeak(value);
    });
    connect(&audioplayer1, &AudioPlayer::update_position, this, [=](qint64 position) {
        currentTimePosition(position, 1);
    });
    connect(&audioplayer2, &AudioPlayer::update_position, this, [=](qint64 position) {
        currentTimePosition(position, 2);
    });
    connect(&audioplayer1, &AudioPlayer::mediaError, this, [=](const QString &file, const QString &err) {
        qWarning() << "Player1 error on" << file << ":" << err;
        logSessionEvent("erro", QString("player1=%1;%2").arg(file, err));
        if (isPlaying) skipToNext();
    });
    connect(&audioplayer2, &AudioPlayer::mediaError, this, [=](const QString &file, const QString &err) {
        qWarning() << "Player2 error on" << file << ":" << err;
        logSessionEvent("erro", QString("player2=%1;%2").arg(file, err));
        if (isPlaying) skipToNext();
    });
    connect(&audioplayer1, &AudioPlayer::playbackFinished, this, [=]() {
        if (isPlaying) checkAdvanceTrack();
    });
    connect(&audioplayer2, &AudioPlayer::playbackFinished, this, [=]() {
        if (isPlaying) checkAdvanceTrack();
    });

    ui->version->setText( tr("Versão: ") + QString(APP_VERSION) );
    ui->volume_speak->setValue( volumeToTalk * 100 );

    connect(ui->files, &QTreeView::clicked, this, &MainWindow::unSelectedJingle);
    connect(ui->jingle_files, &QTreeView::clicked, this, &MainWindow::unSelectedFiles);

    connect(ui->files, &QTreeView::doubleClicked, this, &MainWindow::onFilesItemDoubleClicked);
    connect(ui->jingle_files, &QTreeView::doubleClicked, this, &MainWindow::onJingleFilesItemDoubleClicked);

    ui->files->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->files, &QTreeView::customContextMenuRequested, this, &MainWindow::showFilesContextMenu);
    ui->jingle_files->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->jingle_files, &QTreeView::customContextMenuRequested, this, &MainWindow::showJingleContextMenu);

    ui->audio_list->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->audio_list, &QTreeWidget::customContextMenuRequested, this, &MainWindow::audioOptionsMenu); // use new syntax for more joy

    directoryViewer();

    connect(ui->menu_about_lara, &QAction::triggered, this, &MainWindow::showAboutDialog);
    connect(ui->actionReleases, &QAction::triggered, this, [=]() {
        QDesktopServices::openUrl(QUrl("https://lararadio.com/category/releases"));
    });
    connect(ui->actionLibs, &QAction::triggered, this, [=]() {
        QDesktopServices::openUrl(QUrl("https://lararadio.com/technologies"));
    });
    connect(ui->actionTutorial, &QAction::triggered, this, [=]() {
        QDesktopServices::openUrl(QUrl("https://lararadio.com/configuration-guide"));
    });
    connect(ui->actionContribute, &QAction::triggered, this, [=]() {
        QDesktopServices::openUrl(QUrl("https://lararadio.com/contribute"));
    });

    connect(ui->actionConfig, &QAction::triggered, this, &MainWindow::showConfigDialog);
    connect(ui->actionSair, &QAction::triggered, this, &MainWindow::exit);
    connect(ui->actionSavePlaylist, &QAction::triggered, this, &MainWindow::savePlaylist);
    connect(ui->actionLoadPlaylist, &QAction::triggered, this, &MainWindow::loadPlaylist);
    connect(ui->actionClearAudioList, &QAction::triggered, this, &MainWindow::clearPlaylist);

    // Keyboard shortcuts (also available from the "Reprodução" menu)
    connect(ui->actionPlay, &QAction::triggered, this, [=]() {
        if (isPaused) resumePlayback();
        else if (isPlaying) on_btn_stop_clicked();
        else on_btn_play_clicked();
    });
    connect(ui->actionPause, &QAction::triggered, this, [=]() {
        // P toggles pause/resume; Enter stays as play/resume.
        if (isPaused) resumePlayback();
        else pausePlayback();
    });
    connect(ui->actionResume, &QAction::triggered, this, [=]() {
        if (isPaused) resumePlayback();
        else if (!isPlaying) on_btn_play_clicked();
    });
    connect(ui->actionStop, &QAction::triggered, this, &MainWindow::on_btn_stop_clicked);
    connect(ui->actionNext, &QAction::triggered, this, &MainWindow::on_btn_next_clicked);
    connect(ui->actionTalk, &QAction::triggered, this, &MainWindow::on_btn_talk_clicked);
    // Microphone: F8 (RadioBoss style) plus the previous T shortcut.
    ui->actionTalk->setShortcuts({ QKeySequence(Qt::Key_T), QKeySequence(Qt::Key_F8) });
    connect(ui->actionAddItem, &QAction::triggered, this, &MainWindow::on_btn_add_item_clicked);
    connect(ui->actionRemoveItem, &QAction::triggered, this, &MainWindow::on_btn_remove_item_clicked);

    // Region navigation: move keyboard focus to a panel so the arrow keys
    // can be used to browse it.
    connect(ui->actionFocusJingles, &QAction::triggered, this, [=]() {
        if (!ui->jingle_files->currentIndex().isValid()) {
            QModelIndex root = ui->jingle_files->rootIndex();
            QModelIndex first = ui->jingle_files->model()->index(0, 0, root);
            if (first.isValid()) ui->jingle_files->setCurrentIndex(first);
        }
        ui->jingle_files->setFocus(Qt::ShortcutFocusReason);
    });
    connect(ui->actionFocusMusic, &QAction::triggered, this, [=]() {
        if (!ui->files->currentIndex().isValid()) {
            QModelIndex root = ui->files->rootIndex();
            QModelIndex first = ui->files->model()->index(0, 0, root);
            if (first.isValid()) ui->files->setCurrentIndex(first);
        }
        ui->files->setFocus(Qt::ShortcutFocusReason);
    });
    connect(ui->actionFocusPlaylist, &QAction::triggered, this, [=]() {
        if (!ui->audio_list->currentItem() && ui->audio_list->topLevelItemCount() > 0)
            ui->audio_list->setCurrentItem(ui->audio_list->topLevelItem(0));
        ui->audio_list->setFocus(Qt::ShortcutFocusReason);
    });
    connect(ui->actionFocusCart, &QAction::triggered, this, [=]() {
        if (buttonHole.empty())
            return;
        int slot = m_lastCartSlot;
        if (slot < 1 || slot > (int)buttonHole.size())
            slot = 1;
        focusButtonHole(slot - 1);
    });

    connect(ui->actionLanguagePTBR, &QAction::triggered, this, [=]() { changeLanguage("pt_BR"); });
    connect(ui->actionLanguageENUS, &QAction::triggered, this, [=]() { changeLanguage("en_US"); });

    buildMenus();

    // These widgets used to be children of the main window, positioned in
    // window coordinates. Parent them to the central canvas so the scaling
    // code can treat every visible element uniformly.
    const int designMenuHeight = ui->menubar->height() > 0 ? ui->menubar->height() : 23;
    vuMeterL = new VuMeter(ui->centralwidget);
    vuMeterR = new VuMeter(ui->centralwidget);
    vuMeterL->setGeometry(143, 146 - designMenuHeight, 200, 10);
    vuMeterR->setGeometry(143, 170 - designMenuHeight, 200, 10);
    vuMeterL->setAccessibleName(tr("Medidor de nível do canal esquerdo"));
    vuMeterL->setAccessibleDescription(tr("Nível de áudio do canal esquerdo."));
    vuMeterR->setAccessibleName(tr("Medidor de nível do canal direito"));
    vuMeterR->setAccessibleDescription(tr("Nível de áudio do canal direito."));
    vuMeterL->show();
    vuMeterR->show();

    for(int bi=1; bi<=10; bi++){
        ButtonHole *bh = new ButtonHole(ui->centralwidget);
        bh->setGeometry(340 + ((bi-1)*70), 574 - designMenuHeight, 60, 40);
        bh->setBtnText(QString::number( bi ));
        bh->show();

        connect(bh, &ButtonHole::contextMenuRequested, this, [=](const QPoint &globalPos) {
            showCartContextMenu(bi, globalPos);
        });
        connect(bh, &ButtonHole::playbackStarted, this, [=](const QString &path) {
            maybeStartAutomaticRecording();
            logSessionEvent("cartucheira_inicio",
                            QString("slot=%1;arquivo=%2").arg(bi).arg(path));
        });
        connect(bh, &ButtonHole::playbackStopped, this, [=]() {
            logSessionEvent("cartucheira_fim", QString("slot=%1").arg(bi));
        });

        buttonHole.push_back( bh );
    }

    // VU-only taps until a session recording is started. installAudioTaps()
    // replaces them with taps that also deliver the buffers in the recording
    // format.
    installAudioTaps(false);
    m_recordingArmed = settings->value("recording/startOnPlay", false).toBool();
    updateRecordingUi();

    // Number keys 1-9 and 0 (buttonhole 10) trigger/stop their effect
    // buttons. QShortcut is used instead of keyPressEvent so they keep
    // working even when the playlist or file lists have focus.
    for(int bi=1; bi<=10; bi++){
        QShortcut *shortcut = new QShortcut(QKeySequence(QString::number(bi % 10)), this);
        shortcut->setContext(Qt::WindowShortcut);
        shortcut->setAutoRepeat(false);
        connect(shortcut, &QShortcut::activated, this, [=]() {
            const int index = bi - 1;
            if (index >= 0 && index < (int)buttonHole.size())
                buttonHole.at(index)->buttonHoleKeyPress();
        });
    }

    // Tab navigation: follow a logical order through the main regions.
    // Read-only displays leave the focus chain, and the cart wall buttons
    // behave as a single stop navigated with the arrow keys.
    ui->current_audio->setFocusPolicy(Qt::NoFocus);
    ui->next_audio->setFocusPolicy(Qt::NoFocus);
    ui->remain_time->setFocusPolicy(Qt::NoFocus);
    ui->over_at_time->setFocusPolicy(Qt::NoFocus);

    const QList<QWidget*> tabOrder = {
        ui->files,
        ui->jingle_files,
        ui->btn_add_item,
        ui->btn_add_time_item,
        ui->btn_remove_item,
        ui->audio_list,
        ui->seeker,
        ui->btn_play,
        ui->btn_stop,
        ui->btn_next,
        ui->btn_talk,
        ui->volume_speak,
        ui->audio_clock
    };
    for (int i = 0; i + 1 < tabOrder.size(); ++i)
        QWidget::setTabOrder(tabOrder.at(i), tabOrder.at(i + 1));

    for (int i = 0; i < (int)buttonHole.size(); ++i) {
        QWidget *previous = (i == 0) ? tabOrder.last() : buttonHole.at(i - 1)->buttonWidget();
        QWidget::setTabOrder(previous, buttonHole.at(i)->buttonWidget());
        buttonHole.at(i)->buttonWidget()->installEventFilter(this);
    }

    // Close the focus ring: after the last cart wall button, Tab returns to
    // the first region (Músicas).
    if (!buttonHole.empty())
        QWidget::setTabOrder(buttonHole.back()->buttonWidget(), tabOrder.first());

    // Watch keys application-wide so Space/Enter can belong to the
    // focused button instead of the global playback shortcuts.
    qApp->installEventFilter(this);

    connect(qApp, &QApplication::focusChanged, this, [=](QWidget *, QWidget *now) {
        if (now) updateActiveRegionFromFocus();
    });

    m_activeRegion = RegionPlaylist;
    m_lastSourceRegion = RegionPlaylist;
    updateEditActions();

    ui->centralwidget->installEventFilter(this);
    captureUiScale();
    m_uiScaleReady = true;
    applyUiScale();

    m_uiReady = true;
    if (m_displayTimer) {
        m_displayTimer->start(10);
    }
}

void MainWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);

    // The final central-widget size is only known once the window is shown,
    // especially when restoring a maximized/full-screen session.
    applyUiScale();
    QTimer::singleShot(0, this, &MainWindow::applyUiScale);

    if (m_recentPlaylistLoaded) {
        return;
    }

    m_recentPlaylistLoaded = true;
    QTimer::singleShot(0, this, &MainWindow::loadRecentPlaylist);
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    applyUiScale();
}

void MainWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange)
        updateViewActions();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_recorder && m_recorder->isRecording()) {
        logSessionEvent("app_fechando", "gravacao_finalizada_ao_sair");
        stopRecording(false);
    }
    saveWindowState();
    QMainWindow::closeEvent(event);
}

void MainWindow::captureUiScale()
{
    m_uiScaleEntries.clear();
    m_uiScaleHeaders.clear();
    if (!ui || !ui->centralwidget || m_designSize.isEmpty())
        return;

    auto addEntry = [this](QWidget *widget, bool scaleIcon) {
        if (!widget)
            return;

        UiScaleEntry entry;
        entry.widget = widget;
        entry.geometry = widget->geometry();
        entry.font = widget->font();
        if (scaleIcon) {
            if (auto *button = qobject_cast<QAbstractButton *>(widget)) {
                entry.iconSize = button->iconSize();
                entry.scaleIcon = entry.iconSize.isValid();
            } else if (auto *view = qobject_cast<QAbstractItemView *>(widget)) {
                entry.iconSize = view->iconSize();
                entry.scaleIcon = entry.iconSize.isValid();
            }
        }
        m_uiScaleEntries.append(entry);
    };

    const QList<QWidget *> direct = ui->centralwidget->findChildren<QWidget *>(Qt::FindDirectChildrenOnly);
    for (QWidget *widget : direct) {
        addEntry(widget, true);
        // Only these two containers use absolute-positioned children of their
        // own. Descending into complex widgets (trees, text browsers, sliders)
        // would scale their internal children twice.
        if (widget == ui->groupBox || widget == ui->groupBox_2) {
            const QList<QWidget *> inner = widget->findChildren<QWidget *>(Qt::FindDirectChildrenOnly);
            for (QWidget *child : inner)
                addEntry(child, false);
        }
    }

    auto captureHeader = [this](QHeaderView *header) {
        if (!header)
            return;
        HeaderScaleEntry entry;
        entry.header = header;
        entry.font = header->font();
        for (int i = 0; i < header->count(); ++i)
            entry.widths.append(header->sectionSize(i));
        m_uiScaleHeaders.append(entry);
    };
    captureHeader(ui->audio_list->header());
    captureHeader(ui->files->header());
    captureHeader(ui->jingle_files->header());
}

void MainWindow::applyUiScale()
{
    if (!m_uiScaleReady || !ui || !ui->centralwidget)
        return;

    const QSize available = ui->centralwidget->size();
    if (available.width() <= 0 || available.height() <= 0 ||
        m_designSize.width() <= 0 || m_designSize.height() <= 0)
        return;

    const qreal sx = qreal(available.width()) / qreal(m_designSize.width());
    const qreal sy = qreal(available.height()) / qreal(m_designSize.height());
    const qreal scale = qMin(sx, sy);
    const int contentWidth = qRound(m_designSize.width() * scale);
    const int contentHeight = qRound(m_designSize.height() * scale);
    const int offsetX = (available.width() - contentWidth) / 2;
    const int offsetY = (available.height() - contentHeight) / 2;

    auto scaledFont = [scale](const QFont &base) {
        QFont font = base;
        if (font.pointSizeF() > 0.0)
            font.setPointSizeF(base.pointSizeF() * scale);
        else if (font.pixelSize() > 0)
            font.setPixelSize(qMax(1, qRound(base.pixelSize() * scale)));
        return font;
    };

    for (const UiScaleEntry &entry : m_uiScaleEntries) {
        QWidget *widget = entry.widget;
        if (!widget)
            continue;

        QRect geometry(qRound(entry.geometry.x() * scale),
                       qRound(entry.geometry.y() * scale),
                       qMax(1, qRound(entry.geometry.width() * scale)),
                       qMax(1, qRound(entry.geometry.height() * scale)));
        if (widget->parentWidget() == ui->centralwidget)
            geometry.translate(offsetX, offsetY);

        widget->setGeometry(geometry);

        const QFont font = scaledFont(entry.font);
        widget->setFont(font);
        if (auto *textEdit = qobject_cast<QTextEdit *>(widget)) {
            if (textEdit->document())
                textEdit->document()->setDefaultFont(font);
        }

        if (entry.scaleIcon) {
            const QSize iconSize(qMax(1, qRound(entry.iconSize.width() * scale)),
                                 qMax(1, qRound(entry.iconSize.height() * scale)));
            if (auto *button = qobject_cast<QAbstractButton *>(widget))
                button->setIconSize(iconSize);
            else if (auto *view = qobject_cast<QAbstractItemView *>(widget))
                view->setIconSize(iconSize);
        }
    }

    for (const HeaderScaleEntry &entry : m_uiScaleHeaders) {
        QHeaderView *header = entry.header;
        if (!header)
            continue;
        header->setFont(scaledFont(entry.font));
        for (int i = 0; i < entry.widths.size() && i < header->count(); ++i)
            header->resizeSection(i, qMax(1, qRound(entry.widths.at(i) * scale)));
    }
}

void MainWindow::restoreWindowState()
{
    const QByteArray geometry = settings->value("interface/windowGeometry").toByteArray();
    bool restored = false;
    if (!geometry.isEmpty())
        restored = restoreGeometry(geometry);

    if (!restored) {
        QSize desired(this->width(), this->height());
        if (QScreen *screen = QApplication::primaryScreen()) {
            const QRect available = screen->availableGeometry();
            desired.setWidth(qMin(desired.width(), available.width()));
            desired.setHeight(qMin(desired.height(), available.height()));
            desired = desired.expandedTo(minimumSize());
            resize(desired);

            const QPoint topLeft(available.center().x() - frameGeometry().width() / 2,
                                 available.center().y() - frameGeometry().height() / 2);
            move(topLeft);
        }
    }

    updateViewActions();
    applyUiScale();
}

void MainWindow::saveWindowState()
{
    if (!settings)
        return;
    // Do not persist the minimized state: a subsequent launch should open a
    // usable window, not start minimized.
    if (!isMinimized())
        settings->setValue("interface/windowGeometry", saveGeometry());
    settings->sync();
}

void MainWindow::updateViewActions()
{
    if (m_maximizeAction) {
        m_maximizeAction->setText(isMaximized() ? tr("Restaurar") : tr("Maximizar"));
        m_maximizeAction->setToolTip(isMaximized()
            ? tr("Restaurar o tamanho anterior da janela")
            : tr("Maximizar a janela"));
    }
    if (m_fullScreenAction) {
        m_fullScreenAction->setChecked(isFullScreen());
        m_fullScreenAction->setText(tr("Tela cheia"));
    }
}

void MainWindow::toggleMaximize()
{
    if (isFullScreen()) {
        m_wasMaximizedBeforeFullScreen = false;
        showMaximized();
    } else if (isMaximized()) {
        showNormal();
    } else {
        showMaximized();
    }
}

void MainWindow::toggleFullScreen()
{
    if (isFullScreen()) {
        if (m_wasMaximizedBeforeFullScreen)
            showMaximized();
        else
            showNormal();
    } else {
        m_wasMaximizedBeforeFullScreen = isMaximized();
        showFullScreen();
    }
}

void MainWindow::keyPressEvent(QKeyEvent *event){
    int key = event->key();

    // Keypad Enter: the main Return key is handled by actionResume's
    // shortcut, but the numeric keypad Enter arrives here.
    if (key == Qt::Key_Enter) {
        if (isPaused) resumePlayback();
        else if (!isPlaying) on_btn_play_clicked();
        event->accept();
        return;
    }

    if (key >= Qt::Key_0 && key <= Qt::Key_9) {
        // Kept as a fallback; the number keys are handled by QShortcut
        // above so they also work when other widgets have focus.
        int index = key - Qt::Key_1;
        if (key == Qt::Key_0) index = 9;

        if (index >= 0 && index < buttonHole.size()) {
            buttonHole.at(index)->buttonHoleKeyPress();
        }
        return;
    }

    QMainWindow::keyPressEvent(event);
}

int MainWindow::buttonHoleIndex(QObject *object) const
{
    for (int i = 0; i < (int)buttonHole.size(); ++i) {
        if (buttonHole.at(i)->buttonWidget() == object)
            return i;
    }
    return -1;
}

void MainWindow::focusButtonHole(int index)
{
    if (buttonHole.empty())
        return;

    const int count = (int)buttonHole.size();
    index = ((index % count) + count) % count;
    buttonHole.at(index)->buttonWidget()->setFocus(Qt::ShortcutFocusReason);
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    // QMainWindow can resize the central widget after MainWindow::resizeEvent
    // has already run. Scaling from the central widget's own resize event
    // keeps the canvas exact when maximizing/restoring.
    if (ui && watched == ui->centralwidget && event->type() == QEvent::Resize)
        applyUiScale();

    // Keyboard context menus (Menu/Apps key, Shift+F10) arrive either as a
    // key press or as a QContextMenuEvent with an invalid local position.
    // Route both through the menus with a sentinel position so they use the
    // current item instead of the first visible row.
    if (event->type() == QEvent::ContextMenu) {
        QContextMenuEvent *ce = static_cast<QContextMenuEvent *>(event);
        if (ce->reason() == QContextMenuEvent::Keyboard) {
            if (watched == ui->files || watched == ui->files->viewport()) {
                showFilesContextMenu(QPoint(-1, -1));
                return true;
            }
            if (watched == ui->jingle_files || watched == ui->jingle_files->viewport()) {
                showJingleContextMenu(QPoint(-1, -1));
                return true;
            }
            if (watched == ui->audio_list || watched == ui->audio_list->viewport()) {
                audioOptionsMenu(QPoint(-1, -1));
                return true;
            }
        }
    }

    if (event->type() == QEvent::KeyPress) {
        QKeyEvent *ke = static_cast<QKeyEvent *>(event);
        const bool menuKey = ke->key() == Qt::Key_Menu
            || (ke->key() == Qt::Key_F10 && (ke->modifiers() & Qt::ShiftModifier));
        if (menuKey) {
            if (watched == ui->files || watched == ui->files->viewport()) {
                showFilesContextMenu(QPoint(-1, -1));
                return true;
            }
            if (watched == ui->jingle_files || watched == ui->jingle_files->viewport()) {
                showJingleContextMenu(QPoint(-1, -1));
                return true;
            }
            if (watched == ui->audio_list || watched == ui->audio_list->viewport()) {
                audioOptionsMenu(QPoint(-1, -1));
                return true;
            }
        }
    }

    // Space and Return are window shortcuts for play/stop/resume, so they
    // would never reach a focused button. When a button of this window has
    // focus, suppress those shortcuts: Space then presses the button
    // natively and Return/Enter is pressed here.
    QWidget *focus = QApplication::focusWidget();

    // In the playlist, Enter must play the highlighted row. The global
    // Return shortcut (Reproduzir/Retomar) would otherwise consume the key
    // and start from current_play, ignoring the row the user navigated to.
    const bool playlistHasFocus = focus
        && (focus == ui->audio_list || ui->audio_list->isAncestorOf(focus));
    if (playlistHasFocus
        && (event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress)) {
        QKeyEvent *keyEvent = static_cast<QKeyEvent *>(event);
        if (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter) {
            if (event->type() == QEvent::ShortcutOverride) {
                event->accept();
                return true;
            }
            if (!playCurrentPlaylistItem()) {
                if (isPaused)
                    resumePlayback();
                else if (!isPlaying)
                    on_btn_play_clicked();
            }
            return true;
        }
    }

    QAbstractButton *focusButton = qobject_cast<QAbstractButton *>(focus);
    const bool buttonHasFocus = focusButton
        && focusButton->isEnabled()
        && focusButton->isVisible()
        && focusButton->window() == this
        && isAncestorOf(focusButton);

    if (buttonHasFocus) {
        if (event->type() == QEvent::ShortcutOverride) {
            const int key = static_cast<QKeyEvent *>(event)->key();
            if (key == Qt::Key_Space || key == Qt::Key_Return || key == Qt::Key_Enter) {
                event->accept();
                return true;
            }
        } else if (event->type() == QEvent::KeyPress) {
            const int key = static_cast<QKeyEvent *>(event)->key();
            if ((key == Qt::Key_Return || key == Qt::Key_Enter)
                && buttonHoleIndex(focusButton) < 0) {
                focusButton->click();
                return true;
            }
        }
    }

    if (event->type() == QEvent::KeyPress) {
        const int index = buttonHoleIndex(watched);

        if (index >= 0) {
            QKeyEvent *keyEvent = static_cast<QKeyEvent *>(event);

            switch (keyEvent->key()) {
            case Qt::Key_Left:
            case Qt::Key_Up:
                focusButtonHole(index - 1);
                return true;
            case Qt::Key_Right:
            case Qt::Key_Down:
                focusButtonHole(index + 1);
                return true;
            case Qt::Key_Home:
                focusButtonHole(0);
                return true;
            case Qt::Key_End:
                focusButtonHole((int)buttonHole.size() - 1);
                return true;
            case Qt::Key_Space:
            case Qt::Key_Return:
            case Qt::Key_Enter:
                buttonHole.at(index)->buttonHoleKeyPress();
                return true;
            case Qt::Key_Tab:
                ui->files->setFocus(Qt::TabFocusReason);
                return true;
            case Qt::Key_Backtab:
                ui->audio_clock->setFocus(Qt::BacktabFocusReason);
                return true;
            default:
                break;
            }
        }
    }

    return QMainWindow::eventFilter(watched, event);
}


void MainWindow::changeLanguage(QString lang)
{
    qApp->removeTranslator(translator);
    if(translator->load(":/languages/"+lang+".qm")){
        qApp->installTranslator(translator);
        ui->retranslateUi(this);

        retranslateMenus();
        if (m_statusLabel) m_statusLabel->setAccessibleName(tr("Mensagens"));
        for (int i = 0; i < (int)buttonHole.size(); ++i)
            buttonHole.at(i)->setBtnText(QString::number(i + 1));

        settings->setValue("interface/language", lang);
    }
}

void MainWindow::clearPlaylist()
{
    if (playlist.empty())
        return;

    beginEdit(EditSnapshot::PlaylistKind, tr("Apagar playlist"));

    audioplayer1.Reset();
    audioplayer2.Reset();
    isPlaying = false;
    isPaused = false;
    current_play = 0;
    next_play = 0;
    playlist.clear();
    updateAudioList();
    logSessionEvent("playlist_limpa");
    announce(tr("Playlist apagada."));
}

void MainWindow::announce(const QString &message)
{
    if (message.isEmpty())
        return;

    if (m_statusLabel) {
        m_statusLabel->setText(message);
        m_statusLabel->setToolTip(message);
    }
    if (m_statusTimer)
        m_statusTimer->start(6000);

    QObject *target = m_statusLabel ? static_cast<QObject *>(m_statusLabel)
                                    : static_cast<QObject *>(this);
    QAccessibleEvent event(target, QAccessible::Alert);
    QAccessible::updateAccessibility(&event);
}

void MainWindow::updateActiveRegionFromFocus()
{
    QWidget *focus = QApplication::focusWidget();
    if (!focus || focus == this)
        return;

    // Menus and dialogs are temporary navigation focus; keep the region
    // that was active before they opened so menu actions still target the
    // current selection.
    if (focus->window() != this || qobject_cast<QMenu *>(focus))
        return;

    if (focus == ui->files || ui->files->isAncestorOf(focus)) {
        m_activeRegion = RegionFiles;
        m_lastSourceRegion = RegionFiles;
        return;
    }
    if (focus == ui->jingle_files || ui->jingle_files->isAncestorOf(focus)) {
        m_activeRegion = RegionJingles;
        m_lastSourceRegion = RegionJingles;
        return;
    }
    if (focus == ui->audio_list || ui->audio_list->isAncestorOf(focus)) {
        m_activeRegion = RegionPlaylist;
        m_lastSourceRegion = RegionPlaylist;
        return;
    }

    const int slot = buttonHoleIndex(focus);
    if (slot >= 0) {
        m_activeRegion = RegionCart;
        m_activeCartSlot = slot + 1;
        m_lastCartSlot = m_activeCartSlot;
        return;
    }

    // Any other widget (menu bar, transport buttons, sliders, etc.) keeps
    // the last active region. Otherwise opening the menus or touching a
    // transport control would disable Editar > Enviar para even though the
    // list selection is still visible.
    if (m_activeRegion != RegionCart)
        m_activeCartSlot = -1;
}

Playlist MainWindow::makePlaylistItem(const QString &filePath, const QString &type) const
{
    Playlist item;
    item.path = filePath;
    item.duration = "--:--";

    QFileInfo info(filePath);
    if (type == "folder-music" || type == "folder-jingle" || info.isDir()) {
        item.name = info.fileName().isEmpty() ? filePath : info.fileName();
        item.type = type;
        return item;
    }

    item.name = info.completeBaseName().isEmpty() ? info.fileName() : info.completeBaseName();
    item.type = type;

    TagLib::FileRef aud(filePath.toStdString().c_str());
    if (!aud.isNull() && aud.audioProperties()) {
        const int totalSeconds = aud.audioProperties()->length();
        const int minutes = totalSeconds / 60;
        const int seconds = totalSeconds % 60;
        item.duration = QString("%1:%2").arg(minutes, 2, 10, QChar('0')).arg(seconds, 2, 10, QChar('0'));

        if (aud.tag() && aud.tag()->artist() != "" && aud.tag()->title() != "") {
            item.name = QString::fromStdString( aud.tag()->title().toCString(true) )
                      + " - "
                      + QString::fromStdString( aud.tag()->artist().toCString(true) );
        }
    }

    return item;
}

QVector<Playlist> MainWindow::selectedFileEntries(QTreeView *view, const QString &type) const
{
    QVector<Playlist> entries;
    if (!view || !view->selectionModel())
        return entries;

    QModelIndexList indexes = view->selectionModel()->selectedRows(0);
    if (indexes.isEmpty()) {
        const QModelIndexList selected = view->selectionModel()->selectedIndexes();
        for (const QModelIndex &index : selected) {
            if (index.column() == 0)
                indexes << index;
        }
    }
    if (indexes.isEmpty() && view->currentIndex().isValid())
        indexes << view->currentIndex();

    std::sort(indexes.begin(), indexes.end(), [](const QModelIndex &a, const QModelIndex &b) {
        return a.row() < b.row();
    });

    auto *fileModel = qobject_cast<QFileSystemModel *>(view->model());
    QSet<QString> seen;
    for (const QModelIndex &index : indexes) {
        if (!index.isValid())
            continue;

        const QString path = fileModel ? fileModel->filePath(index) : index.data(QFileSystemModel::FilePathRole).toString();
        if (path.isEmpty() || seen.contains(path))
            continue;
        seen.insert(path);

        const bool isDir = fileModel ? fileModel->isDir(index) : index.data(QFileSystemModel::FilePathRole).toString().isEmpty() ? false : QFileInfo(path).isDir();
        if (!isDir) {
            const QString suffix = QFileInfo(path).suffix().toLower();
            const QStringList audioSuffixes = { "mp3", "wav", "ogg", "flac", "mp4" };
            if (!audioSuffixes.contains(suffix))
                continue;
        }

        const QString entryType = isDir ? ("folder-" + type) : type;
        entries.append(makePlaylistItem(path, entryType));
    }

    return entries;
}

QVector<int> MainWindow::selectedPlaylistRows() const
{
    QVector<int> rows;
    const QList<QTreeWidgetItem *> items = ui->audio_list->selectedItems();
    for (QTreeWidgetItem *item : items) {
        if (!item)
            continue;
        const int row = ui->audio_list->indexOfTopLevelItem(item);
        if (row >= 0)
            rows.append(row);
    }

    if (rows.isEmpty() && ui->audio_list->currentItem()) {
        const int row = ui->audio_list->indexOfTopLevelItem(ui->audio_list->currentItem());
        if (row >= 0)
            rows.append(row);
    }

    std::sort(rows.begin(), rows.end());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
    return rows;
}

QVector<Playlist> MainWindow::selectedPlaylistItems() const
{
    QVector<Playlist> items;
    const QVector<int> rows = selectedPlaylistRows();
    for (int row : rows) {
        if (row >= 0 && row < (int)playlist.size())
            items.append(playlist.at(row));
    }
    return items;
}

QStringList MainWindow::selectedPlaylistPaths() const
{
    QStringList paths;
    const QVector<Playlist> items = selectedPlaylistItems();
    for (const Playlist &item : items) {
        if (!item.path.isEmpty())
            paths << item.path;
    }
    return paths;
}

QStringList MainWindow::pathsForRegion(ActiveRegion region) const
{
    if (region == RegionFiles || region == RegionJingles) {
        QTreeView *view = (region == RegionFiles) ? ui->files : ui->jingle_files;
        const QString type = (region == RegionFiles) ? "music" : "jingle";
        QStringList paths;
        for (const Playlist &entry : selectedFileEntries(view, type)) {
            if (!entry.path.isEmpty())
                paths << entry.path;
        }
        return paths;
    }
    if (region == RegionPlaylist)
        return selectedPlaylistPaths();
    if (region == RegionCart) {
        const int slot = activeCartSlot();
        if (slot >= 1 && !cartPath(slot).isEmpty())
            return QStringList() << cartPath(slot);
    }
    return QStringList();
}

QStringList MainWindow::currentSelectedPaths() const
{
    QStringList paths = pathsForRegion(m_activeRegion);
    if (!paths.isEmpty())
        return paths;

    // The active region can be stale when the menu is opened from a widget
    // that never received focus (or after a menu bar interaction). Fall back
    // to the focused list so "Enviar para" keeps working.
    QWidget *focus = QApplication::focusWidget();
    if (focus == ui->files || ui->files->isAncestorOf(focus))
        return pathsForRegion(RegionFiles);
    if (focus == ui->jingle_files || ui->jingle_files->isAncestorOf(focus))
        return pathsForRegion(RegionJingles);
    if (focus == ui->audio_list || ui->audio_list->isAncestorOf(focus))
        return pathsForRegion(RegionPlaylist);
    if (buttonHoleIndex(focus) >= 0)
        return pathsForRegion(RegionCart);

    return QStringList();
}

QStringList MainWindow::cartSourcePaths() const
{
    QStringList paths = pathsForRegion(m_activeRegion);

    // Escolher o slot de destino com o mouse/teclado muda a região ativa
    // para a cartucheira. Nesse caso a origem continua sendo a última lista
    // em que o usuário selecionou algo (Músicas, Vinhetas ou Playlist).
    if (m_activeRegion == RegionCart && m_lastSourceRegion != RegionCart
        && m_lastSourceRegion != RegionNone) {
        const QStringList listPaths = pathsForRegion(m_lastSourceRegion);
        if (!listPaths.isEmpty())
            paths = listPaths;
    }

    if (!paths.isEmpty())
        return paths;

    QWidget *focus = QApplication::focusWidget();
    if (focus == ui->files || ui->files->isAncestorOf(focus))
        return pathsForRegion(RegionFiles);
    if (focus == ui->jingle_files || ui->jingle_files->isAncestorOf(focus))
        return pathsForRegion(RegionJingles);
    if (focus == ui->audio_list || ui->audio_list->isAncestorOf(focus))
        return pathsForRegion(RegionPlaylist);
    if (buttonHoleIndex(focus) >= 0)
        return pathsForRegion(RegionCart);

    return QStringList();
}

QVector<Playlist> MainWindow::currentSelectedEntries() const
{
    if (m_activeRegion == RegionFiles)
        return selectedFileEntries(ui->files, "music");
    if (m_activeRegion == RegionJingles)
        return selectedFileEntries(ui->jingle_files, "jingle");
    if (m_activeRegion == RegionPlaylist)
        return selectedPlaylistItems();
    if (m_activeRegion == RegionCart) {
        const int slot = activeCartSlot();
        if (slot >= 1 && !cartPath(slot).isEmpty())
            return QVector<Playlist>() << makePlaylistItem(cartPath(slot), "jingle");
    }
    return QVector<Playlist>();
}

int MainWindow::playlistInsertionIndex(PlaylistInsertMode mode) const
{
    if (mode == InsertAtBeginning)
        return 0;
    if (mode == InsertAtEnd)
        return (int)playlist.size();
    if (mode == InsertAsNext) {
        if (playlist.empty())
            return 0;
        if (isPlaying && current_play >= 0)
            return std::min((int)playlist.size(), current_play + 1);
        return std::min((int)playlist.size(), std::max(0, next_play));
    }

    const QVector<int> rows = selectedPlaylistRows();
    if (!rows.isEmpty())
        return std::min((int)playlist.size(), rows.last() + 1);
    return (int)playlist.size();
}

void MainWindow::insertPlaylistItems(int index, const QVector<Playlist> &items, bool asNext,
                                     bool recordUndo, const QString &label)
{
    if (items.isEmpty())
        return;

    if (recordUndo)
        beginEdit(EditSnapshot::PlaylistKind, label.isEmpty() ? tr("Inserir na playlist") : label);

    index = std::max(0, std::min(index, (int)playlist.size()));
    const int added = items.size();
    const bool wasEmpty = playlist.empty();

    if (!wasEmpty) {
        if (index <= current_play) current_play += added;
        if (index <= next_play) next_play += added;
    }

    playlist.insert(playlist.begin() + index, items.constBegin(), items.constEnd());

    if (wasEmpty) {
        current_play = 0;
        next_play = (added > 1) ? 1 : 0;
    }
    if (asNext)
        next_play = index;

    if (!playlist.empty()) {
        current_play = std::max(0, std::min(current_play, (int)playlist.size() - 1));
        next_play = std::max(0, std::min(next_play, (int)playlist.size() - 1));
    }

    // Pass "jump" when inserting as next, otherwise updateAudioList()
    // would recalculate next_play as current_play + 1 and lose it.
    updateAudioList(asNext);

    if (!playlist.empty() && asNext && next_play >= 0 && next_play < (int)playlist.size())
        ui->next_audio->setText("<p align='center'>" + playlist[next_play].name + "</p>");

    QSignalBlocker blocker(ui->audio_list);
    ui->audio_list->clearSelection();
    QTreeWidgetItem *first = nullptr;
    for (int i = index; i < index + added; ++i) {
        QTreeWidgetItem *item = ui->audio_list->topLevelItem(i);
        if (!item)
            continue;
        item->setSelected(true);
        if (!first)
            first = item;
    }
    if (first) {
        ui->audio_list->setCurrentItem(first, 0, QItemSelectionModel::NoUpdate);
        ui->audio_list->scrollToItem(first);
    }

    announce(tr("%1 item(ns) adicionado(s) à playlist.").arg(added));
    updateEditActions();
}

void MainWindow::removePlaylistRows(QVector<int> rows, bool recordUndo, const QString &label)
{
    std::sort(rows.begin(), rows.end());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
    rows.erase(std::remove_if(rows.begin(), rows.end(), [&](int row) {
        return row < 0 || row >= (int)playlist.size();
    }), rows.end());

    if (rows.isEmpty())
        return;

    if (recordUndo)
        beginEdit(EditSnapshot::PlaylistKind, label.isEmpty() ? tr("Remover da playlist") : label);

    int beforeCurrent = 0;
    int beforeNext = 0;
    bool removedCurrent = false;
    bool removedNext = false;

    for (int row : rows) {
        if (row < current_play) ++beforeCurrent;
        else if (row == current_play) removedCurrent = true;

        if (row < next_play) ++beforeNext;
        else if (row == next_play) removedNext = true;
    }

    for (int i = rows.size() - 1; i >= 0; --i)
        playlist.erase(playlist.begin() + rows.at(i));

    current_play -= beforeCurrent;
    next_play -= beforeNext;

    if (playlist.empty()) {
        current_play = 0;
        next_play = 0;
        if (isPlaying) {
            audioplayer1.Reset();
            audioplayer2.Reset();
            isPlaying = false;
            isPaused = false;
        }
    } else {
        current_play = std::max(0, std::min(current_play, (int)playlist.size() - 1));
        next_play = std::max(0, std::min(next_play, (int)playlist.size() - 1));
    }

    Q_UNUSED(removedCurrent)
    Q_UNUSED(removedNext)

    updateAudioList();
    announce(tr("%1 item(ns) removido(s) da playlist.").arg(rows.size()));
    updateEditActions();
}

void MainWindow::movePlaylistRows(int direction)
{
    const QVector<int> rows = selectedPlaylistRows();
    if (rows.isEmpty() || playlist.empty() || direction == 0)
        return;

    const int first = rows.first();
    const int last = rows.last();
    if (direction < 0 && first == 0)
        return;
    if (direction > 0 && last == (int)playlist.size() - 1)
        return;

    beginEdit(EditSnapshot::PlaylistKind, tr("Mover itens da playlist"));

    auto swapIndex = [](int &value, int a, int b) {
        if (value == a) value = b;
        else if (value == b) value = a;
    };

    if (direction < 0) {
        for (int row : rows) {
            if (row <= 0)
                continue;
            std::swap(playlist[row], playlist[row - 1]);
            swapIndex(current_play, row, row - 1);
            swapIndex(next_play, row, row - 1);
        }
    } else {
        for (int i = rows.size() - 1; i >= 0; --i) {
            const int row = rows.at(i);
            if (row >= (int)playlist.size() - 1)
                continue;
            std::swap(playlist[row], playlist[row + 1]);
            swapIndex(current_play, row, row + 1);
            swapIndex(next_play, row, row + 1);
        }
    }

    updateAudioList();

    QSignalBlocker blocker(ui->audio_list);
    ui->audio_list->clearSelection();
    QTreeWidgetItem *firstItem = nullptr;
    for (int row : rows) {
        const int target = row + direction;
        QTreeWidgetItem *item = ui->audio_list->topLevelItem(target);
        if (!item)
            continue;
        item->setSelected(true);
        if (!firstItem)
            firstItem = item;
    }
    if (firstItem) {
        ui->audio_list->setCurrentItem(firstItem, 0, QItemSelectionModel::NoUpdate);
        ui->audio_list->scrollToItem(firstItem);
    }

    announce(tr("Itens movidos na playlist."));
    updateEditActions();
}

void MainWindow::movePlaylistItemsUp()
{
    updateActiveRegionFromFocus();
    if (m_activeRegion != RegionPlaylist) {
        announce(tr("Selecione itens da playlist para mover."));
        return;
    }
    movePlaylistRows(-1);
}

void MainWindow::movePlaylistItemsDown()
{
    updateActiveRegionFromFocus();
    if (m_activeRegion != RegionPlaylist) {
        announce(tr("Selecione itens da playlist para mover."));
        return;
    }
    movePlaylistRows(1);
}

void MainWindow::duplicatePlaylistItems()
{
    updateActiveRegionFromFocus();
    if (m_activeRegion != RegionPlaylist) {
        announce(tr("Selecione itens da playlist para duplicar."));
        return;
    }

    const QVector<int> rows = selectedPlaylistRows();
    if (rows.isEmpty())
        return;

    const QVector<Playlist> items = selectedPlaylistItems();
    insertPlaylistItems(rows.last() + 1, items, false, true, tr("Duplicar itens da playlist"));
}

void MainWindow::sendEntriesToPlaylist(const QVector<Playlist> &items, PlaylistInsertMode mode)
{
    if (items.isEmpty()) {
        announce(tr("Nenhum áudio selecionado."));
        return;
    }

    insertPlaylistItems(playlistInsertionIndex(mode), items, mode == InsertAsNext,
                        true, tr("Enviar para a playlist"));
}

void MainWindow::sendPathsToPlaylist(const QStringList &paths, PlaylistInsertMode mode)
{
    QVector<Playlist> items;
    for (const QString &path : paths)
        items.append(makePlaylistItem(path, "jingle"));
    sendEntriesToPlaylist(items, mode);
}

void MainWindow::sendCurrentSelectionToPlaylist(PlaylistInsertMode mode)
{
    sendEntriesToPlaylist(currentSelectedEntries(), mode);
}

int MainWindow::focusedCartSlot() const
{
    const int index = buttonHoleIndex(QApplication::focusWidget());
    return index >= 0 ? index + 1 : -1;
}

int MainWindow::activeCartSlot() const
{
    if (m_activeRegion == RegionCart && m_activeCartSlot >= 1 && m_activeCartSlot <= 10)
        return m_activeCartSlot;
    return focusedCartSlot();
}

int MainWindow::chooseCartSlot(int initial) const
{
    bool ok = false;
    initial = std::max(1, std::min(10, initial));
    const int slot = QInputDialog::getInt(const_cast<MainWindow *>(this),
                                          tr("Enviar para cartucheira"),
                                          tr("Slot inicial (1 a 10):"),
                                          initial, 1, 10, 1, &ok);
    return ok ? slot : -1;
}

QString MainWindow::cartPath(int slot) const
{
    if (slot < 1 || slot > (int)buttonHole.size())
        return QString();
    return buttonHole.at(slot - 1)->audioPath();
}

void MainWindow::setCartPath(int slot, const QString &path, bool recordUndo, const QString &label)
{
    if (slot < 1 || slot > (int)buttonHole.size())
        return;

    if (recordUndo)
        beginEdit(EditSnapshot::CartKind, label.isEmpty() ? tr("Alterar cartucheira") : label);

    buttonHole.at(slot - 1)->setAudioPath(path);
    updateEditActions();
}

void MainWindow::refreshCartButtons()
{
    for (int i = 0; i < (int)buttonHole.size(); ++i)
        buttonHole.at(i)->setBtnText(QString::number(i + 1));
}

namespace {

// "Enviar para a cartucheira" também aceita pastas: cada pasta é expandida
// nos áudios que ela contém, em ordem alfabética. Assim selecionar uma pasta
// em Músicas/Vinhetas preenche os slots seguintes em vez de desabilitar o
// submenu.
QStringList expandAudioPaths(const QStringList &paths)
{
    const QStringList filters = { "*.mp3", "*.wav", "*.ogg", "*.flac", "*.mp4" };
    QStringList files;
    for (const QString &path : paths) {
        const QFileInfo info(path);
        if (!info.exists())
            continue;
        if (info.isFile()) {
            files << info.absoluteFilePath();
            continue;
        }
        if (info.isDir()) {
            QDir dir(info.absoluteFilePath());
            const QStringList names = dir.entryList(filters, QDir::Files, QDir::Name);
            for (const QString &name : names)
                files << dir.absoluteFilePath(name);
        }
    }
    files.removeDuplicates();
    return files;
}

} // namespace

bool MainWindow::sendPathsToCart(const QStringList &paths, int startSlot, bool recordUndo,
                                 const QString &label)
{
    const QStringList files = expandAudioPaths(paths);

    if (files.isEmpty()) {
        announce(tr("Nenhum áudio selecionado para enviar."));
        return false;
    }
    if (files.size() > 10) {
        QMessageBox::warning(this, tr("Cartucheira"),
                             tr("A cartucheira tem apenas 10 slots."));
        return false;
    }

    if (startSlot < 1)
        startSlot = chooseCartSlot(1);
    if (startSlot < 1)
        return false;

    if (startSlot + files.size() - 1 > 10) {
        QMessageBox::warning(this, tr("Cartucheira"),
                             tr("Não há slots suficientes a partir do slot %1.").arg(startSlot));
        return false;
    }

    QStringList occupied;
    for (int i = 0; i < files.size(); ++i) {
        if (!cartPath(startSlot + i).isEmpty())
            occupied << QString::number(startSlot + i);
    }

    if (!occupied.isEmpty()) {
        const auto answer = QMessageBox::question(
            this, tr("Substituir áudio"),
            tr("Os slots %1 já possuem áudio. Deseja substituir?").arg(occupied.join(", ")),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return false;
    }

    if (recordUndo)
        beginEdit(EditSnapshot::CartKind, label.isEmpty() ? tr("Enviar para a cartucheira") : label);

    for (int i = 0; i < files.size(); ++i)
        setCartPath(startSlot + i, files.at(i), false);

    announce(tr("%1 item(ns) enviado(s) para a cartucheira.").arg(files.size()));
    updateEditActions();
    return true;
}

void MainWindow::sendCurrentSelectionToCart(int slot)
{
    const QStringList paths = cartSourcePaths();
    if (paths.isEmpty()) {
        announce(tr("Nenhum áudio selecionado para enviar."));
        return;
    }

    int target = slot;
    if (target < 1) {
        const int selected = activeCartSlot();
        target = (selected >= 1) ? selected : chooseCartSlot(1);
    }
    if (target < 1)
        return;

    sendPathsToCart(paths, target, true);
}

void MainWindow::loadCartSlot(int slot)
{
    if (slot < 1 || slot > 10)
        return;

    const QString filename = QFileDialog::getOpenFileName(
        this, tr("Carregar Audio"), QDir::homePath(),
        tr("Arquivos de Audio") + " (*.mp3 *.wav *.ogg *.flac *.mp4);;");
    if (filename.isEmpty())
        return;

    setCartPath(slot, filename, true, tr("Carregar áudio na cartucheira"));
    announce(tr("Áudio carregado na cartucheira %1.").arg(slot));
}

void MainWindow::copyCartSlot(int slot)
{
    const QString path = cartPath(slot);
    if (path.isEmpty()) {
        announce(tr("A cartucheira %1 está vazia.").arg(slot));
        return;
    }

    m_cartClipboard.path = path;
    m_cartClipboard.sourceSlot = slot;
    m_cartClipboard.cut = false;
    updateEditActions();
    announce(tr("Áudio copiado da cartucheira %1.").arg(slot));
}

void MainWindow::cutCartSlot(int slot)
{
    const QString path = cartPath(slot);
    if (path.isEmpty()) {
        announce(tr("A cartucheira %1 está vazia.").arg(slot));
        return;
    }

    m_cartClipboard.path = path;
    m_cartClipboard.sourceSlot = slot;
    m_cartClipboard.cut = true;
    updateEditActions();
    announce(tr("Áudio recortado da cartucheira %1. Cole em outro slot para mover.").arg(slot));
}

void MainWindow::pasteCartSlot(int slot)
{
    if (m_cartClipboard.isEmpty()) {
        announce(tr("Nada para colar na cartucheira."));
        return;
    }
    if (slot < 1 || slot > 10) {
        announce(tr("Selecione um slot da cartucheira para colar."));
        return;
    }

    const bool moving = m_cartClipboard.cut;
    const int sourceSlot = m_cartClipboard.sourceSlot;

    if (moving && sourceSlot == slot) {
        m_cartClipboard.cut = false;
        announce(tr("O áudio já está na cartucheira %1.").arg(slot));
        return;
    }

    if (!cartPath(slot).isEmpty()) {
        const auto answer = QMessageBox::question(
            this, tr("Substituir áudio"),
            tr("A cartucheira %1 já possui áudio. Deseja substituir?").arg(slot),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return;
    }

    beginEdit(EditSnapshot::CartKind, moving ? tr("Mover áudio da cartucheira")
                                            : tr("Colar áudio na cartucheira"));
    setCartPath(slot, m_cartClipboard.path, false);
    if (moving && sourceSlot >= 1 && sourceSlot <= 10)
        setCartPath(sourceSlot, QString(), false);

    if (moving)
        m_cartClipboard = CartClipboard();

    updateEditActions();
    announce(moving ? tr("Áudio movido para a cartucheira %1.").arg(slot)
                    : tr("Áudio colado na cartucheira %1.").arg(slot));
}

void MainWindow::clearCartSlot(int slot)
{
    if (cartPath(slot).isEmpty()) {
        announce(tr("A cartucheira %1 já está vazia.").arg(slot));
        return;
    }

    setCartPath(slot, QString(), true, tr("Limpar cartucheira"));
    announce(tr("A cartucheira %1 foi limpa.").arg(slot));
}

EditSnapshot MainWindow::captureSnapshot(EditSnapshot::Kind kind, const QString &label) const
{
    EditSnapshot snapshot;
    snapshot.kind = kind;
    snapshot.label = label;

    if (kind == EditSnapshot::PlaylistKind) {
        snapshot.playlist = playlist;
        snapshot.currentPlay = current_play;
        snapshot.nextPlay = next_play;
    } else {
        for (int slot = 1; slot <= 10; ++slot)
            snapshot.cartPaths << cartPath(slot);
    }

    return snapshot;
}

void MainWindow::beginEdit(EditSnapshot::Kind kind, const QString &label)
{
    m_undoStack.append(captureSnapshot(kind, label));
    while (m_undoStack.size() > 50)
        m_undoStack.removeFirst();
    m_redoStack.clear();
    updateEditActions();
}

void MainWindow::restoreEdit(const EditSnapshot &snapshot)
{
    if (snapshot.kind == EditSnapshot::PlaylistKind) {
        playlist = snapshot.playlist;
        current_play = snapshot.currentPlay;
        next_play = snapshot.nextPlay;
        if (!playlist.empty()) {
            current_play = std::max(0, std::min(current_play, (int)playlist.size() - 1));
            next_play = std::max(0, std::min(next_play, (int)playlist.size() - 1));
        } else {
            current_play = 0;
            next_play = 0;
        }
        updateAudioList();
    } else {
        for (int slot = 1; slot <= 10; ++slot)
            setCartPath(slot, snapshot.cartPaths.value(slot - 1), false);
        refreshCartButtons();
    }

    updateEditActions();
}

void MainWindow::undoEdit()
{
    if (m_undoStack.isEmpty()) {
        announce(tr("Nada para desfazer."));
        return;
    }

    const EditSnapshot snapshot = m_undoStack.takeLast();
    m_redoStack.append(captureSnapshot(snapshot.kind, snapshot.label));
    restoreEdit(snapshot);
    announce(tr("Desfeito: %1").arg(snapshot.label));
}

void MainWindow::redoEdit()
{
    if (m_redoStack.isEmpty()) {
        announce(tr("Nada para refazer."));
        return;
    }

    const EditSnapshot snapshot = m_redoStack.takeLast();
    m_undoStack.append(captureSnapshot(snapshot.kind, snapshot.label));
    restoreEdit(snapshot);
    announce(tr("Refeito: %1").arg(snapshot.label));
}

void MainWindow::updateEditActions()
{
    if (m_undoAction) m_undoAction->setEnabled(!m_undoStack.isEmpty());
    if (m_redoAction) m_redoAction->setEnabled(!m_redoStack.isEmpty());

    const bool hasClipboard = !m_playlistClipboard.isEmpty() || !m_cartClipboard.isEmpty();
    if (m_pasteAction) m_pasteAction->setEnabled(hasClipboard);
    if (m_moveUpAction) m_moveUpAction->setEnabled(!playlist.empty());
    if (m_moveDownAction) m_moveDownAction->setEnabled(!playlist.empty());
    if (m_duplicateAction) m_duplicateAction->setEnabled(!playlist.empty());
}

void MainWindow::copySelection()
{
    updateActiveRegionFromFocus();

    if (m_activeRegion == RegionPlaylist) {
        const QVector<int> rows = selectedPlaylistRows();
        if (rows.isEmpty()) {
            announce(tr("Selecione um item da playlist para copiar."));
            return;
        }

        m_playlistClipboard.items = selectedPlaylistItems();
        m_playlistClipboard.sourceRows = rows;
        m_playlistClipboard.cut = false;
        m_cartClipboard = CartClipboard();
        updateEditActions();
        announce(tr("%1 item(ns) copiado(s) da playlist.").arg(rows.size()));
        return;
    }

    if (m_activeRegion == RegionCart) {
        const int slot = activeCartSlot();
        if (slot >= 1)
            copyCartSlot(slot);
        else
            announce(tr("Selecione uma cartucheira para copiar."));
        return;
    }

    announce(tr("Copiar arquivos do disco estará disponível em uma próxima versão."));
}

void MainWindow::cutSelection()
{
    updateActiveRegionFromFocus();

    if (m_activeRegion == RegionPlaylist) {
        const QVector<int> rows = selectedPlaylistRows();
        if (rows.isEmpty()) {
            announce(tr("Selecione um item da playlist para recortar."));
            return;
        }

        m_playlistClipboard.items = selectedPlaylistItems();
        m_playlistClipboard.sourceRows = rows;
        m_playlistClipboard.cut = true;
        m_cartClipboard = CartClipboard();
        updateEditActions();
        announce(tr("%1 item(ns) recortado(s). Cole para mover.").arg(rows.size()));
        return;
    }

    if (m_activeRegion == RegionCart) {
        const int slot = activeCartSlot();
        if (slot >= 1)
            cutCartSlot(slot);
        else
            announce(tr("Selecione uma cartucheira para recortar."));
        return;
    }

    announce(tr("Recortar arquivos do disco estará disponível em uma próxima versão."));
}

void MainWindow::pasteSelection()
{
    updateActiveRegionFromFocus();

    if (m_activeRegion == RegionCart) {
        if (m_cartClipboard.isEmpty()) {
            announce(tr("Nada para colar na cartucheira."));
            return;
        }
        pasteCartSlot(activeCartSlot());
        return;
    }

    if (m_activeRegion == RegionPlaylist) {
        if (m_playlistClipboard.isEmpty()) {
            if (!m_cartClipboard.isEmpty()) {
                sendPathsToPlaylist(QStringList() << m_cartClipboard.path, InsertAfterSelected);
                return;
            }
            announce(tr("Nada para colar na playlist."));
            return;
        }

        QVector<Playlist> items = m_playlistClipboard.items;
        QVector<int> sourceRows = m_playlistClipboard.sourceRows;
        bool cut = m_playlistClipboard.cut;
        int insertAt = playlistInsertionIndex(InsertAfterSelected);

        bool validSource = cut && !sourceRows.isEmpty();
        if (validSource) {
            for (int i = 0; i < sourceRows.size(); ++i) {
                const int row = sourceRows.at(i);
                if (row < 0 || row >= (int)playlist.size() || i >= items.size()
                    || playlist.at(row).path != items.at(i).path
                    || playlist.at(row).type != items.at(i).type
                    || playlist.at(row).name != items.at(i).name) {
                    validSource = false;
                    break;
                }
            }
        }
        if (!validSource)
            cut = false;

        if (cut) {
            for (int row : sourceRows) {
                if (row < insertAt)
                    --insertAt;
            }
            beginEdit(EditSnapshot::PlaylistKind, tr("Mover itens da playlist"));
            removePlaylistRows(sourceRows, false);
            insertPlaylistItems(insertAt, items, false, false, tr("Mover itens da playlist"));
            m_playlistClipboard = PlaylistClipboard();
        } else {
            insertPlaylistItems(insertAt, items, false, true, tr("Colar itens na playlist"));
        }

        updateEditActions();
        return;
    }

    announce(tr("Cole na playlist ou na cartucheira."));
}

void MainWindow::deleteSelection()
{
    updateActiveRegionFromFocus();

    if (m_activeRegion == RegionPlaylist) {
        const QVector<int> rows = selectedPlaylistRows();
        if (rows.isEmpty()) {
            announce(tr("Selecione um item da playlist para excluir."));
            return;
        }
        removePlaylistRows(rows, true, tr("Excluir itens da playlist"));
        return;
    }

    if (m_activeRegion == RegionCart) {
        const int slot = activeCartSlot();
        if (slot >= 1)
            clearCartSlot(slot);
        else
            announce(tr("Selecione uma cartucheira para limpar."));
        return;
    }

    announce(tr("Selecione itens da playlist ou uma cartucheira."));
}

void MainWindow::selectAllItems()
{
    updateActiveRegionFromFocus();

    if (m_activeRegion == RegionPlaylist) {
        ui->audio_list->selectAll();
        return;
    }
    if (m_activeRegion == RegionFiles) {
        ui->files->selectAll();
        return;
    }
    if (m_activeRegion == RegionJingles) {
        ui->jingle_files->selectAll();
        return;
    }

    announce(tr("Selecione a playlist, Músicas ou Vinhetas para selecionar tudo."));
}

void MainWindow::audioOptionsMenu(QPoint pos)
{
    const bool keyboardTriggered = pos == QPoint(-1, -1);
    QTreeWidgetItem *item = keyboardTriggered
        ? ui->audio_list->currentItem()
        : ui->audio_list->itemAt(pos);
    if (!item)
        return;
    const QPoint menuPos = keyboardTriggered
        ? ui->audio_list->visualItemRect(item).center()
        : pos;

    if (!item->isSelected()) {
        ui->audio_list->clearSelection();
        ui->audio_list->setCurrentItem(item);
        item->setSelected(true);
    }
    ui->audio_list->setFocus(Qt::MouseFocusReason);
    m_activeRegion = RegionPlaylist;
    m_lastSourceRegion = RegionPlaylist;

    const QModelIndex index = ui->audio_list->indexFromItem(item);
    const QStringList paths = selectedPlaylistPaths();

    QMenu menu(this);
    menu.setToolTipsVisible(true);

    QAction *playThis = menu.addAction(QIcon(":/images/icons/media-playback-start.svg"), tr("Tocar Este"));
    QAction *markHasNext = menu.addAction(QIcon(":/images/icons/go-last.svg"), tr("Marcar como Próximo"));
    QAction *monitorThis = menu.addAction(QIcon(":/images/icons/preferences-desktop-sound.svg"), tr("Pré Escuta"));
    monitorThis->setEnabled(false);
    monitorThis->setToolTip(tr("Disponível em uma próxima versão."));

    menu.addSeparator();
    QAction *cutThis = menu.addAction(QIcon(":/images/icons/edit-cut.svg"), tr("Recortar"));
    QAction *copyThis = menu.addAction(QIcon(":/images/icons/edit-copy.svg"), tr("Copiar"));
    QAction *pasteHere = menu.addAction(tr("Colar"));
    pasteHere->setEnabled(!m_playlistClipboard.isEmpty() || !m_cartClipboard.isEmpty());
    QAction *duplicateThis = menu.addAction(tr("Duplicar"));
    QAction *deleteThis = menu.addAction(QIcon(":/images/icons/edit-delete.svg"), tr("Excluir"));

    menu.addSeparator();
    QMenu *send = menu.addMenu(tr("Enviar para"));
    QMenu *cart = send->addMenu(tr("Cartucheira"));
    for (int slot = 1; slot <= 10; ++slot) {
        QAction *action = cart->addAction(tr("Slot %1").arg(slot));
        connect(action, &QAction::triggered, this, [=]() {
            sendPathsToCart(paths, slot, true);
        });
    }
    cart->addSeparator();
    QAction *choose = cart->addAction(tr("Escolher slot…"));
    connect(choose, &QAction::triggered, this, [=]() {
        const int slot = chooseCartSlot(1);
        if (slot >= 1)
            sendPathsToCart(paths, slot, true);
    });

    menu.addSeparator();
    QAction *moveUp = menu.addAction(tr("Mover para cima"));
    QAction *moveDown = menu.addAction(tr("Mover para baixo"));

    connect(playThis, &QAction::triggered, this, [=]() {
        onPlaylistItemDoubleClicked(index);
        ui->audio_list->clearSelection();
    });
    connect(markHasNext, &QAction::triggered, this, [=]() {
        next_play = index.row();
        updateAudioList(true);
    });
    connect(cutThis, &QAction::triggered, this, &MainWindow::cutSelection);
    connect(copyThis, &QAction::triggered, this, &MainWindow::copySelection);
    connect(pasteHere, &QAction::triggered, this, &MainWindow::pasteSelection);
    connect(duplicateThis, &QAction::triggered, this, &MainWindow::duplicatePlaylistItems);
    connect(deleteThis, &QAction::triggered, this, &MainWindow::deleteSelection);
    connect(moveUp, &QAction::triggered, this, &MainWindow::movePlaylistItemsUp);
    connect(moveDown, &QAction::triggered, this, &MainWindow::movePlaylistItemsDown);

    menu.exec(ui->audio_list->viewport()->mapToGlobal(menuPos));
}

void MainWindow::showFilesContextMenu(const QPoint &pos)
{
    showFileListContextMenu(ui->files, "music", pos);
}

void MainWindow::showJingleContextMenu(const QPoint &pos)
{
    showFileListContextMenu(ui->jingle_files, "jingle", pos);
}

void MainWindow::showFileListContextMenu(QTreeView *view, const QString &type, const QPoint &pos)
{
    if (!view)
        return;

    const bool keyboardTriggered = pos == QPoint(-1, -1);
    QModelIndex index = keyboardTriggered ? QModelIndex() : view->indexAt(pos);
    if (!keyboardTriggered && !index.isValid())
        return;

    QPoint menuPos = pos;
    if (keyboardTriggered) {
        index = view->currentIndex();
        if (!index.isValid())
            return;
        menuPos = view->visualRect(index).center();
    }

    if (!view->selectionModel()->isSelected(index)) {
        view->clearSelection();
        view->setCurrentIndex(index);
        view->selectionModel()->select(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
    view->setFocus(Qt::MouseFocusReason);
    m_activeRegion = (type == "music") ? RegionFiles : RegionJingles;
    m_lastSourceRegion = m_activeRegion;

    const QVector<Playlist> entries = selectedFileEntries(view, type);
    QStringList paths;
    for (const Playlist &entry : entries) {
        if (!entry.path.isEmpty())
            paths << entry.path;
    }

    QMenu menu(this);
    menu.setToolTipsVisible(true);

    QAction *add = menu.addAction(QIcon(":/images/icons/list-add.svg"), tr("Adicionar à playlist"));
    add->setEnabled(!entries.isEmpty());

    QMenu *send = menu.addMenu(tr("Enviar para"));
    QMenu *toPlaylist = send->addMenu(tr("Playlist"));
    toPlaylist->setEnabled(!entries.isEmpty());
    const QStringList modeLabels = { tr("Início"), tr("Após o selecionado"), tr("Fim"), tr("Como próximo") };
    const PlaylistInsertMode modes[4] = { InsertAtBeginning, InsertAfterSelected, InsertAtEnd, InsertAsNext };
    for (int i = 0; i < 4; ++i) {
        QAction *action = toPlaylist->addAction(modeLabels.at(i));
        connect(action, &QAction::triggered, this, [=]() {
            sendEntriesToPlaylist(entries, modes[i]);
        });
    }

    QMenu *toCart = createSlotMenu(send, paths);
    send->addMenu(toCart);

    menu.addSeparator();
    QAction *refresh = menu.addAction(tr("Atualizar listas"));
    QAction *openFolder = menu.addAction(tr("Abrir pasta"));

    connect(add, &QAction::triggered, this, [=]() {
        sendEntriesToPlaylist(entries, InsertAfterSelected);
    });
    connect(refresh, &QAction::triggered, this, &MainWindow::refreshFileLists);
    connect(openFolder, &QAction::triggered, this, [=]() {
        const QString folder = (type == "music")
            ? settings->value("files/defaultDir", QDir::homePath()).toString()
            : settings->value("files/jingleDir", QDir::homePath()).toString();
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(folder)))
            announce(tr("Não foi possível abrir a pasta."));
    });

    menu.exec(view->viewport()->mapToGlobal(menuPos));
}

void MainWindow::showCartContextMenu(int slot, const QPoint &globalPos)
{
    if (slot < 1 || slot > (int)buttonHole.size())
        return;

    m_activeRegion = RegionCart;
    m_activeCartSlot = slot;
    if (buttonHole.at(slot - 1)->buttonWidget())
        buttonHole.at(slot - 1)->buttonWidget()->setFocus(Qt::MouseFocusReason);

    const QString path = cartPath(slot);

    QMenu menu(this);
    menu.setToolTipsVisible(true);

    QAction *play = menu.addAction(QIcon(":/images/icons/media-playback-start.svg"), tr("Tocar Áudio"));
    QAction *stop = menu.addAction(QIcon(":/images/icons/media-playback-stop.svg"), tr("Parar Áudio"));
    menu.addSeparator();
    QAction *load = menu.addAction(QIcon(":/images/icons/go-bottom.svg"), tr("Carregar Áudio…"));
    QAction *copy = menu.addAction(QIcon(":/images/icons/edit-copy.svg"), tr("Copiar Áudio"));
    QAction *cut = menu.addAction(QIcon(":/images/icons/edit-cut.svg"), tr("Recortar Áudio"));
    QAction *paste = menu.addAction(tr("Colar Áudio"));
    QAction *clear = menu.addAction(QIcon(":/images/icons/edit-delete.svg"), tr("Limpar slot"));
    paste->setEnabled(!m_cartClipboard.isEmpty());
    copy->setEnabled(!path.isEmpty());
    cut->setEnabled(!path.isEmpty());
    clear->setEnabled(!path.isEmpty());

    menu.addSeparator();
    QMenu *send = menu.addMenu(tr("Enviar para a playlist"));
    send->setEnabled(!path.isEmpty());
    const QStringList modeLabels = { tr("Início"), tr("Após o selecionado"), tr("Fim"), tr("Como próximo") };
    const PlaylistInsertMode modes[4] = { InsertAtBeginning, InsertAfterSelected, InsertAtEnd, InsertAsNext };
    for (int i = 0; i < 4; ++i) {
        QAction *action = send->addAction(modeLabels.at(i));
        connect(action, &QAction::triggered, this, [=]() {
            sendPathsToPlaylist(QStringList() << path, modes[i]);
        });
    }

    QAction *openFolder = menu.addAction(tr("Abrir pasta do áudio"));
    openFolder->setEnabled(!path.isEmpty());

    connect(play, &QAction::triggered, this, [=]() {
        buttonHole.at(slot - 1)->buttonHoleClick();
    });
    connect(stop, &QAction::triggered, this, [=]() {
        buttonHole.at(slot - 1)->buttonHoleStop();
    });
    connect(load, &QAction::triggered, this, [=]() { loadCartSlot(slot); });
    connect(copy, &QAction::triggered, this, [=]() { copyCartSlot(slot); });
    connect(cut, &QAction::triggered, this, [=]() { cutCartSlot(slot); });
    connect(paste, &QAction::triggered, this, [=]() { pasteCartSlot(slot); });
    connect(clear, &QAction::triggered, this, [=]() { clearCartSlot(slot); });
    connect(openFolder, &QAction::triggered, this, [=]() {
        const QString folder = QFileInfo(path).absolutePath();
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(folder)))
            announce(tr("Não foi possível abrir a pasta."));
    });

    menu.exec(globalPos);
}

QMenu *MainWindow::createSlotMenu(QWidget *parent, const QStringList &paths)
{
    QMenu *cart = new QMenu(tr("Cartucheira"), parent);

    // O submenu fica sempre habilitado e sempre lista os 10 slots. Se nada
    // útil estiver selecionado, a ação avisa em vez de esconder o submenu.
    for (int slot = 1; slot <= 10; ++slot) {
        QAction *action = cart->addAction(tr("Slot %1").arg(slot));
        connect(action, &QAction::triggered, this, [=]() {
            sendPathsToCart(paths, slot, true);
        });
    }
    cart->addSeparator();
    QAction *choose = cart->addAction(tr("Escolher slot…"));
    connect(choose, &QAction::triggered, this, [=]() {
        const int slot = chooseCartSlot(1);
        if (slot >= 1)
            sendPathsToCart(paths, slot, true);
    });

    if (paths.isEmpty()) {
        QAction *empty = cart->addAction(tr("Nenhum áudio selecionado"));
        empty->setEnabled(false);
    }

    return cart;
}

QMenu *MainWindow::createPlaylistSlotMenu(QWidget *parent)
{
    QMenu *cart = new QMenu(tr("Enviar para cartucheira"), parent);

    auto sendToSlot = [=](int slot) {
        const QStringList paths = selectedPlaylistPaths();
        if (paths.isEmpty()) {
            announce(tr("Selecione um item da playlist para enviar."));
            return;
        }
        sendPathsToCart(paths, slot, true);
    };

    for (int slot = 1; slot <= 10; ++slot) {
        m_playlistCartSlotActions[slot - 1] = cart->addAction(tr("Slot %1").arg(slot));
        connect(m_playlistCartSlotActions[slot - 1], &QAction::triggered, this, [=]() { sendToSlot(slot); });
    }
    cart->addSeparator();
    m_playlistCartChooseAction = cart->addAction(tr("Escolher slot…"));
    connect(m_playlistCartChooseAction, &QAction::triggered, this, [=]() {
        const QStringList paths = selectedPlaylistPaths();
        if (paths.isEmpty()) {
            announce(tr("Selecione um item da playlist para enviar."));
            return;
        }
        const int slot = chooseCartSlot(1);
        if (slot >= 1)
            sendPathsToCart(paths, slot, true);
    });

    return cart;
}

QMenu *MainWindow::createSendToMenu(QWidget *parent)
{
    QMenu *send = new QMenu(tr("Enviar para"), parent);
    m_sendToMenu = send;

    m_sendToPlaylistMenu = send->addMenu(tr("Playlist"));
    const PlaylistInsertMode modes[4] = { InsertAtBeginning, InsertAfterSelected, InsertAtEnd, InsertAsNext };
    for (int i = 0; i < 4; ++i) {
        m_sendPlaylistActions[i] = m_sendToPlaylistMenu->addAction(QString());
        connect(m_sendPlaylistActions[i], &QAction::triggered, this, [=]() {
            sendCurrentSelectionToPlaylist(modes[i]);
        });
    }

    m_sendToCartMenu = send->addMenu(tr("Cartucheira"));
    m_sendCartFocusedAction = m_sendToCartMenu->addAction(QString());
    connect(m_sendCartFocusedAction, &QAction::triggered, this, [=]() {
        sendCurrentSelectionToCart(-1);
    });
    m_sendToCartMenu->addSeparator();
    for (int slot = 1; slot <= 10; ++slot) {
        m_sendCartSlotActions[slot - 1] = m_sendToCartMenu->addAction(QString());
        connect(m_sendCartSlotActions[slot - 1], &QAction::triggered, this, [=]() {
            sendCurrentSelectionToCart(slot);
        });
    }
    m_sendToCartMenu->addSeparator();
    m_sendCartChooseAction = m_sendToCartMenu->addAction(QString());
    connect(m_sendCartChooseAction, &QAction::triggered, this, [=]() {
        sendCurrentSelectionToCart(-1);
    });

    connect(send, &QMenu::aboutToShow, this, [=]() {
        updateActiveRegionFromFocus();
        if (m_sendToPlaylistMenu)
            m_sendToPlaylistMenu->setEnabled(!currentSelectedEntries().isEmpty());
        // A cartucheira é uma região fixa de 10 slots: mantenha o submenu
        // habilitado e com os slots visíveis mesmo sem seleção. A ação
        // escolhida avisa quando não há áudio para enviar.
        if (m_sendToCartMenu)
            m_sendToCartMenu->setEnabled(true);
        if (m_sendCartFocusedAction) {
            const int slot = activeCartSlot();
            m_sendCartFocusedAction->setVisible(slot >= 1);
            if (slot >= 1)
                m_sendCartFocusedAction->setText(tr("Slot em foco (%1)").arg(slot));
        }
        updateEditActions();
    });

    return send;
}

void MainWindow::buildMenus()
{
    m_undoAction = new QAction(QIcon(":/images/icons/document-revert.png"), tr("Desfazer"), this);
    m_undoAction->setShortcut(QKeySequence::Undo);
    connect(m_undoAction, &QAction::triggered, this, &MainWindow::undoEdit);

    m_redoAction = new QAction(QIcon(":/images/icons/go-next.svg"), tr("Refazer"), this);
    m_redoAction->setShortcuts({ QKeySequence::Redo, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z) });
    connect(m_redoAction, &QAction::triggered, this, &MainWindow::redoEdit);

    m_cutAction = new QAction(QIcon(":/images/icons/edit-cut.svg"), tr("Recortar"), this);
    m_cutAction->setShortcut(QKeySequence::Cut);
    connect(m_cutAction, &QAction::triggered, this, &MainWindow::cutSelection);

    m_copyAction = new QAction(QIcon(":/images/icons/edit-copy.svg"), tr("Copiar"), this);
    m_copyAction->setShortcut(QKeySequence::Copy);
    connect(m_copyAction, &QAction::triggered, this, &MainWindow::copySelection);

    m_pasteAction = new QAction(tr("Colar"), this);
    m_pasteAction->setShortcut(QKeySequence::Paste);
    connect(m_pasteAction, &QAction::triggered, this, &MainWindow::pasteSelection);

    m_deleteAction = new QAction(QIcon(":/images/icons/edit-delete.svg"), tr("Excluir"), this);
    m_deleteAction->setShortcuts({ QKeySequence(Qt::Key_Delete),
                                   QKeySequence(Qt::SHIFT | Qt::Key_Delete) });
    connect(m_deleteAction, &QAction::triggered, this, &MainWindow::deleteSelection);

    m_selectAllAction = new QAction(tr("Selecionar tudo"), this);
    m_selectAllAction->setShortcut(QKeySequence::SelectAll);
    connect(m_selectAllAction, &QAction::triggered, this, &MainWindow::selectAllItems);

    m_moveUpAction = new QAction(tr("Mover para cima"), this);
    connect(m_moveUpAction, &QAction::triggered, this, &MainWindow::movePlaylistItemsUp);

    m_moveDownAction = new QAction(tr("Mover para baixo"), this);
    connect(m_moveDownAction, &QAction::triggered, this, &MainWindow::movePlaylistItemsDown);

    m_duplicateAction = new QAction(tr("Duplicar"), this);
    m_duplicateAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_D));
    connect(m_duplicateAction, &QAction::triggered, this, &MainWindow::duplicatePlaylistItems);

    m_refreshAction = new QAction(tr("Atualizar listas"), this);
    m_refreshAction->setShortcut(QKeySequence(Qt::Key_F5));
    connect(m_refreshAction, &QAction::triggered, this, &MainWindow::refreshFileLists);

    m_openMusicFolderAction = new QAction(tr("Abrir pasta de músicas"), this);
    connect(m_openMusicFolderAction, &QAction::triggered, this, &MainWindow::openMusicFolder);

    m_openJingleFolderAction = new QAction(tr("Abrir pasta de vinhetas"), this);
    connect(m_openJingleFolderAction, &QAction::triggered, this, &MainWindow::openJingleFolder);

    QAction *before = ui->menuLanguage->menuAction();
    ui->menuEditar->insertAction(before, m_undoAction);
    ui->menuEditar->insertAction(before, m_redoAction);
    ui->menuEditar->insertSeparator(before);
    ui->menuEditar->insertAction(before, m_cutAction);
    ui->menuEditar->insertAction(before, m_copyAction);
    ui->menuEditar->insertAction(before, m_pasteAction);
    ui->menuEditar->insertAction(before, m_deleteAction);
    ui->menuEditar->insertAction(before, m_duplicateAction);
    ui->menuEditar->insertAction(before, m_selectAllAction);
    ui->menuEditar->insertSeparator(before);
    ui->menuEditar->insertMenu(before, createSendToMenu(ui->menuEditar));
    ui->menuEditar->insertSeparator(before);

    QAction *fileBefore = ui->actionSair;
    ui->menuArquivo->insertAction(fileBefore, m_openMusicFolderAction);
    ui->menuArquivo->insertAction(fileBefore, m_openJingleFolderAction);
    ui->menuArquivo->insertAction(fileBefore, m_refreshAction);
    ui->menuArquivo->insertSeparator(fileBefore);

    ui->menuLista->addSeparator();
    ui->menuLista->addAction(m_moveUpAction);
    ui->menuLista->addAction(m_moveDownAction);
    ui->menuLista->addAction(m_duplicateAction);
    m_playlistCartMenu = createPlaylistSlotMenu(ui->menuLista);
    ui->menuLista->addMenu(m_playlistCartMenu);

    // Window size controls. The original application locked the window at
    // 1048x622; these actions expose the window manager's maximize/restore
    // and full-screen states without breaking the absolute layout.
    m_viewMenu = new QMenu(tr("Exibir"), this);
    m_maximizeAction = new QAction(tr("Maximizar"), this);
    m_maximizeAction->setShortcut(QKeySequence(QStringLiteral("Alt+F10")));
    m_maximizeAction->setShortcutContext(Qt::WindowShortcut);
    m_maximizeAction->setToolTip(tr("Maximizar a janela"));
    connect(m_maximizeAction, &QAction::triggered, this, &MainWindow::toggleMaximize);

    m_fullScreenAction = new QAction(tr("Tela cheia"), this);
    m_fullScreenAction->setShortcut(QKeySequence(QStringLiteral("F11")));
    m_fullScreenAction->setShortcutContext(Qt::WindowShortcut);
    m_fullScreenAction->setCheckable(true);
    m_fullScreenAction->setToolTip(tr("Mostrar a janela em tela cheia"));
    connect(m_fullScreenAction, &QAction::triggered, this, &MainWindow::toggleFullScreen);

    m_viewMenu->addAction(m_maximizeAction);
    m_viewMenu->addAction(m_fullScreenAction);
    ui->menubar->insertMenu(ui->menuAjuda->menuAction(), m_viewMenu);

    // Session recording controls. R is a toggle, like Audacity: the first
    // press starts the recording and the same key finalizes it.
    m_sessionMenu = new QMenu(tr("Sessão"), this);
    m_recordAction = new QAction(tr("Iniciar gravação"), this);
    m_recordAction->setShortcut(QKeySequence(Qt::Key_R));
    m_recordAction->setShortcutContext(Qt::WindowShortcut);
    m_recordAction->setCheckable(true);
    m_recordAction->setToolTip(tr("Inicia a gravação da sessão (R)"));
    connect(m_recordAction, &QAction::triggered, this, &MainWindow::toggleRecording);

    m_openRecordingsAction = new QAction(tr("Abrir pasta de gravações"), this);
    connect(m_openRecordingsAction, &QAction::triggered, this, &MainWindow::openRecordingsFolder);

    m_recordingStatusAction = new QAction(tr("Gravação parada"), this);
    m_recordingStatusAction->setEnabled(false);

    m_sessionMenu->addAction(m_recordAction);
    m_sessionMenu->addAction(m_openRecordingsAction);
    m_sessionMenu->addSeparator();
    m_sessionMenu->addAction(m_recordingStatusAction);
    ui->menubar->insertMenu(m_viewMenu->menuAction(), m_sessionMenu);

    retranslateMenus();
    updateEditActions();
}

void MainWindow::retranslateMenus()
{
    if (m_undoAction) m_undoAction->setText(tr("Desfazer"));
    if (m_redoAction) m_redoAction->setText(tr("Refazer"));
    if (m_cutAction) m_cutAction->setText(tr("Recortar"));
    if (m_copyAction) m_copyAction->setText(tr("Copiar"));
    if (m_pasteAction) m_pasteAction->setText(tr("Colar"));
    if (m_deleteAction) m_deleteAction->setText(tr("Excluir"));
    if (m_selectAllAction) m_selectAllAction->setText(tr("Selecionar tudo"));
    if (m_moveUpAction) m_moveUpAction->setText(tr("Mover para cima"));
    if (m_moveDownAction) m_moveDownAction->setText(tr("Mover para baixo"));
    if (m_duplicateAction) m_duplicateAction->setText(tr("Duplicar"));
    if (m_refreshAction) m_refreshAction->setText(tr("Atualizar listas"));
    if (m_openMusicFolderAction) m_openMusicFolderAction->setText(tr("Abrir pasta de músicas"));
    if (m_openJingleFolderAction) m_openJingleFolderAction->setText(tr("Abrir pasta de vinhetas"));

    if (m_viewMenu) m_viewMenu->setTitle(tr("Exibir"));
    if (m_fullScreenAction) {
        m_fullScreenAction->setText(tr("Tela cheia"));
        m_fullScreenAction->setToolTip(tr("Mostrar a janela em tela cheia"));
    }
    updateViewActions();

    if (m_sessionMenu) m_sessionMenu->setTitle(tr("Sessão"));
    if (m_openRecordingsAction)
        m_openRecordingsAction->setText(tr("Abrir pasta de gravações"));
    updateRecordingUi();

    if (m_sendToMenu) m_sendToMenu->setTitle(tr("Enviar para"));
    if (m_sendToPlaylistMenu) m_sendToPlaylistMenu->setTitle(tr("Playlist"));
    if (m_sendToCartMenu) m_sendToCartMenu->setTitle(tr("Cartucheira"));
    const QStringList modeLabels = { tr("Início"), tr("Após o selecionado"), tr("Fim"), tr("Como próximo") };
    for (int i = 0; i < 4; ++i) {
        if (m_sendPlaylistActions[i])
            m_sendPlaylistActions[i]->setText(modeLabels.at(i));
    }
    for (int i = 0; i < 10; ++i) {
        if (m_sendCartSlotActions[i])
            m_sendCartSlotActions[i]->setText(tr("Slot %1").arg(i + 1));
    }
    if (m_sendCartChooseAction) m_sendCartChooseAction->setText(tr("Escolher slot…"));
    if (m_sendCartFocusedAction) {
        const int slot = activeCartSlot();
        m_sendCartFocusedAction->setText(slot >= 1 ? tr("Slot em foco (%1)").arg(slot)
                                                  : tr("Slot em foco"));
    }

    if (m_playlistCartMenu) m_playlistCartMenu->setTitle(tr("Enviar para cartucheira"));
    for (int i = 0; i < 10; ++i) {
        if (m_playlistCartSlotActions[i])
            m_playlistCartSlotActions[i]->setText(tr("Slot %1").arg(i + 1));
    }
    if (m_playlistCartChooseAction)
        m_playlistCartChooseAction->setText(tr("Escolher slot…"));
}

void MainWindow::refreshFileLists()
{
    const QString musicDir = settings->value("files/defaultDir", QDir::homePath()).toString();
    const QString jingleDir = settings->value("files/jingleDir", QDir::homePath()).toString();
    ui->files->setRootIndex(model->index(musicDir));
    ui->jingle_files->setRootIndex(model->index(jingleDir));
    announce(tr("Listas atualizadas."));
}

void MainWindow::openMusicFolder()
{
    const QString folder = settings->value("files/defaultDir", QDir::homePath()).toString();
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(folder)))
        announce(tr("Não foi possível abrir a pasta."));
}

void MainWindow::openJingleFolder()
{
    const QString folder = settings->value("files/jingleDir", QDir::homePath()).toString();
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(folder)))
        announce(tr("Não foi possível abrir a pasta."));
}

void MainWindow::unSelectedJingle()
{
    ui->jingle_files->selectionModel()->clearSelection();
    ui->jingle_files->selectionModel()->clearCurrentIndex();
}
void MainWindow::unSelectedFiles()
{
    ui->files->selectionModel()->clearSelection();
    ui->files->selectionModel()->clearCurrentIndex();
}

void MainWindow::seek(int mseconds)
{
    if(audioplayer1.isPlaying()) audioplayer1.Seek(mseconds);
    if(audioplayer2.isPlaying()) audioplayer2.Seek(mseconds);
}

void MainWindow::updateClockLabel(QString text_time)
{
    ui->audio_clock->setText(text_time);

    SayTimeAudio = text_time;
    SayTimeAudio = SayTimeAudio.remove(":");

    QString hour_str = SayTimeAudio.left(2);

        /// adjust time for not 24 hours
        int hour = hour_str.toInt();
            if(hour>12) hour = hour - 12;
            hour_str = QString::number(hour);

        if(hour<10)
            SayTimeAudio = "0"+hour_str+SayTimeAudio.right(4);
        else
            SayTimeAudio = hour_str+SayTimeAudio.right(4);

    SayTimeAudio = SayTimeAudio.left(4);
}

void MainWindow::on_btn_remove_item_clicked()
{
    const QVector<int> rows = selectedPlaylistRows();
    if (rows.isEmpty())
        return;
    removePlaylistRows(rows, true, tr("Remover da playlist"));
}

void MainWindow::on_btn_add_item_clicked()
{
    QVector<Playlist> entries;
    if (m_activeRegion == RegionJingles)
        entries = selectedFileEntries(ui->jingle_files, "jingle");
    if (entries.isEmpty())
        entries = selectedFileEntries(ui->files, "music");
    if (entries.isEmpty())
        entries = selectedFileEntries(ui->jingle_files, "jingle");

    if (entries.isEmpty()) {
        announce(tr("Nenhum áudio selecionado."));
        return;
    }

    sendEntriesToPlaylist(entries, InsertAfterSelected);
}

void MainWindow::on_btn_talk_clicked()
{
    Talking = !Talking;
    ui->btn_talk->setStyleSheet(Talking ? "background-color: red;" : "");
    if (Talking) {
        logSessionEvent("microfone_ligado",
                        QString("volume_fala=%1").arg(qRound(volumeToTalk * 100.0f)));
        announce(tr("Microfone ligado. Volume da música reduzido para %1%.")
                     .arg(qRound(volumeToTalk * 100.0f)));
    } else {
        logSessionEvent("microfone_desligado");
        announce(tr("Microfone desligado. Volume da música restaurado."));
    }
    applyTalkVolume();
}

void MainWindow::setVolumeSpeak(float volume)
{
    volumeToTalk = qBound(0.0f, volume / 100.0f, 1.0f);
    settings->setValue("volume/volumeToTalk", QString::number(volumeToTalk));
    if (Talking) {
        announce(tr("Volume da música durante a fala: %1%.")
                     .arg(qRound(volumeToTalk * 100.0f)));
        applyTalkVolume();
    }
}

// Applies the microphone ducking level to the music players. When the
// "talk fade" option is enabled the volume moves smoothly to the target;
// otherwise it changes immediately. A microphone toggle uses a short,
// dedicated fade (300 ms) so it is clearly audible regardless of the
// playlist crossfade speed. New tracks keep the normal crossfade
// (allowImmediate=false), so this never disables it.
void MainWindow::applyTalkVolume(bool allowImmediate)
{
    if (!settings)
        return;

    const bool fade = settings->value("volume/talkFade", true).toBool();
    const float target = Talking ? volumeToTalk : 1.0f;
    const int durationMs = allowImmediate ? 300 : -1;

    auto apply = [&](AudioPlayer &player) {
        // An idle player produces no sound now. Store the level immediately
        // so the next track starts already ducked instead of at full volume.
        if (!player.isPlaying() || !fade)
            player.setVolumeTarget(target, false);
        else
            player.setVolumeTarget(target, true, durationMs);
    };
    apply(audioplayer1);
    apply(audioplayer2);
}

void MainWindow::on_audio_clock_clicked()
{
    QString say_audio = time_audio_path+"/"+SayTimeAudio+".mp3";

    maybeStartAutomaticRecording();
    logSessionEvent("hora_certa_manual", say_audio);

    timeplayer->setSource(QUrl::fromLocalFile(say_audio));

    if(
        audioplayer1.isFadingOut() == false
        && audioplayer2.isFadingOut() == false
    ){
        if(audioplayer1.isPlaying()) audioplayer1.setVolume(0.5);
        if(audioplayer2.isPlaying()) audioplayer2.setVolume(0.5);
    }

    timeAudioOutput->setVolume(1);
    timeplayer->play();
}

void MainWindow::currentTimePosition(qint64 progress, int playerid)
{
    if(!isPlaying)
        return;

        qint64 totalDuration = 0;
        qint64 currentPosition = 0;
        qint64 remainingDuration = 0;

        if(audioplayer1.isPlaying() && audioplayer1.maxVolume>0){
            remainingDuration = audioplayer1.remainingTime();

            ui->seeker->setMaximum( audioplayer1.getDuration() );
            ui->seeker->setValue( audioplayer1.getPosition() );
        }
        if(audioplayer2.isPlaying() && audioplayer2.maxVolume>0){
            remainingDuration = audioplayer2.remainingTime();

            ui->seeker->setMaximum( audioplayer2.getDuration() );
            ui->seeker->setValue( audioplayer2.getPosition() );
        }

        qint64 seconds = (remainingDuration / 1000) % 60;
        qint64 minutes = (remainingDuration / 1000) / 60;

        if(
            minutes==0
            && seconds==startTransitionAudioTime
            && !audioplayer1.isFadingOut()
            && !audioplayer2.isFadingOut()
            && (playlist[current_play].type=="music" || playlist[current_play].type=="folder-music")
        ) {
            current_play += 1;
            if(current_play>(playlist.size()-1)) current_play = 0;
            next();

            if(audioplayer1.isPlaying()) audioplayer1.isFading=true;
            if(audioplayer2.isPlaying()) audioplayer2.isFading=true;
        }

        // update remain time
        QString formattedTime = QString("<p align='center'>%1:%2</p>").arg(minutes, 2, 10, QChar('0')).arg(seconds, 2, 10, QChar('0'));
        ui->remain_time->setText(formattedTime);

}
void MainWindow::currentTimePositionClock(QTime time)
{
    if (!isPlaying)
        return;

        qint64 remainingDuration = 0;

        if(audioplayer1.isPlaying() && audioplayer1.maxVolume>0)
            remainingDuration = audioplayer1.remainingTime();

        if(audioplayer2.isPlaying() && audioplayer2.maxVolume>0)
            remainingDuration = audioplayer2.remainingTime();

        QTime endTime = time.addSecs(remainingDuration / 1000);

        // update remain time clock
        QString formattedTime = QString("<p align='center'>%1</p>").arg(endTime.toString("HH:mm:ss"));
        ui->over_at_time->setText(formattedTime);

}

void MainWindow::onFilesItemDoubleClicked(const QModelIndex &index)
{
    if (!index.isValid() || model->isDir(index))
        return;

    m_activeRegion = RegionFiles;
    m_lastSourceRegion = RegionFiles;
    sendEntriesToPlaylist(QVector<Playlist>() << makePlaylistItem(model->filePath(index), "music"),
                          InsertAtEnd);
}

void MainWindow::onJingleFilesItemDoubleClicked(const QModelIndex &index)
{
    if (!index.isValid() || model->isDir(index))
        return;

    m_activeRegion = RegionJingles;
    m_lastSourceRegion = RegionJingles;
    sendEntriesToPlaylist(QVector<Playlist>() << makePlaylistItem(model->filePath(index), "jingle"),
                          InsertAtEnd);
}

void MainWindow::onPlaylistItemDoubleClicked(const QModelIndex &index)
{
    playPlaylistRow(index.row(), true);
}

void MainWindow::playPlaylistRow(int row, bool force)
{
    if (row < 0 || row >= (int)playlist.size())
        return;

    if (!force) {
        // Enter on the row that is already playing should not restart it;
        // if it is paused, Enter resumes from the same position.
        if (isPaused && row == current_play) {
            resumePlayback();
            return;
        }
        if (isPlaying && !isPaused && row == current_play)
            return;
    }

    current_play = row;
    isPlaying = true;
    next();
}

bool MainWindow::playCurrentPlaylistItem()
{
    QTreeWidgetItem *item = ui->audio_list->currentItem();
    if (!item)
        return false;

    const int row = ui->audio_list->indexOfTopLevelItem(item);
    if (row < 0 || row >= (int)playlist.size())
        return false;

    playPlaylistRow(row);
    return true;
}

void MainWindow::stopPlaylistAtEnd()
{
    logSessionEvent("playlist_fim");
    audioplayer1.Reset();
    audioplayer2.Reset();
    if (timeplayer->playbackState() != QMediaPlayer::StoppedState)
        timeplayer->stop();

    isPlaying = false;
    isPaused = false;
    SayingTimer = false;
    next_play = -1;

    currentVU_L = 0;
    currentVU_R = 0;
    if (vuMeterL) vuMeterL->setLevel(currentVU_L);
    if (vuMeterR) vuMeterR->setLevel(currentVU_R);

    updateAudioList();
    announce(tr("Fim da playlist."));
}

void MainWindow::directoryViewer()
{
    model->setHeaderData(0, Qt::Vertical, tr("Nome"));
    ui->files->setModel(model);
    ui->files->hideColumn(1);
    ui->files->hideColumn(2);
    ui->files->hideColumn(3);

    ui->jingle_files->setModel(model);
    ui->jingle_files->hideColumn(1);
    ui->jingle_files->hideColumn(2);
    ui->jingle_files->hideColumn(3);
}

void MainWindow::on_btn_play_clicked()
{
    if(playlist.size()==0)
        return;
    next();
}

void MainWindow::on_btn_stop_clicked()
{
    if(playlist.size()==0 && !audioplayer1.isPlaying() && !audioplayer2.isPlaying() && !isPaused)
        return;

    logSessionEvent("playlist_parada");
    audioplayer1.Reset();
    audioplayer2.Reset();

    isPlaying = false;
    isPaused = false;

    updateAudioList();

    current_play = 0;
    next_play = 0;

    currentVU_L = 0;
    currentVU_R = 0;
    vuMeterL->setLevel(currentVU_L);
    vuMeterR->setLevel(currentVU_R);
}

void MainWindow::on_btn_next_clicked()
{
    if(playlist.size()==0)
        return;

    if(!audioplayer1.isPlaying() && !audioplayer2.isPlaying() && !isPaused && !isPlaying)
        return;

    if(audioplayer1.isFadingOut()==false && audioplayer2.isFadingOut()==false){
        int target = next_play;

        // No explicit "Marcar como Próximo" and no following item: stop at
        // the end instead of wrapping to the first track.
        if (target < 0 || target >= (int)playlist.size()) {
            target = current_play + 1;
            if (target >= (int)playlist.size()) {
                stopPlaylistAtEnd();
                return;
            }
        }

        current_play = target;
        next();
    }
}

void MainWindow::pausePlayback()
{
    bool anyPlaying = audioplayer1.isPlaying() || audioplayer2.isPlaying()
        || timeplayer->playbackState() == QMediaPlayer::PlayingState;

    if (!anyPlaying || isPaused)
        return;

    if (audioplayer1.isPlaying()) audioplayer1.Pause();
    if (audioplayer2.isPlaying()) audioplayer2.Pause();
    if (timeplayer->playbackState() == QMediaPlayer::PlayingState) timeplayer->pause();

    isPaused = true;
    m_silenceMs = 0;
    logSessionEvent("pausa");
}

void MainWindow::resumePlayback()
{
    if (!isPaused)
        return;

    if (audioplayer1.isPaused()) audioplayer1.Play();
    if (audioplayer2.isPaused()) audioplayer2.Play();
    if (timeplayer->playbackState() == QMediaPlayer::PausedState) timeplayer->play();

    isPaused = false;
    m_silenceMs = 0;
    logSessionEvent("retomada");
}

void MainWindow::restoreVolumeAudio(QMediaPlayer::MediaStatus state)
{
    if(state==QMediaPlayer::EndOfMedia && isPlaying){

        if(
            audioplayer1.isFadingOut() == false
            && audioplayer2.isFadingOut() == false
        ){
            if(audioplayer1.isPlaying()) audioplayer1.setVolume(audioplayer1.maxVolume); else audioplayer1.setVolume(0);
            if(audioplayer2.isPlaying()) audioplayer2.setVolume(audioplayer2.maxVolume); else audioplayer2.setVolume(0);
        }

        if(SayingTimer){
            SayingTimer = false;
            if (current_play + 1 >= (int)playlist.size()) {
                stopPlaylistAtEnd();
                return;
            }
            current_play += 1;
            next();
        }
    }
}

void MainWindow::skipToNext()
{
    if (playlist.size() == 0) return;

    if (current_play + 1 >= (int)playlist.size()) {
        stopPlaylistAtEnd();
        return;
    }

    audioplayer1.Reset();
    audioplayer2.Reset();

    current_play += 1;
    next();
}

void MainWindow::checkAdvanceTrack()
{
    if (!isPlaying || playlist.size() == 0) return;
    if (audioplayer1.isStopped() && audioplayer2.isStopped() && !SayingTimer) {
        if (current_play + 1 >= (int)playlist.size()) {
            stopPlaylistAtEnd();
            return;
        }
        current_play += 1;
        next();
    }
}

void MainWindow::next()
{
    // Discard a paused track before starting a new one, otherwise the
    // players would be left in PausedState and nothing would play.
    if (isPaused){
        isPaused = false;
        if (timeplayer->playbackState() != QMediaPlayer::StoppedState)
            timeplayer->stop();
        SayingTimer = false;
        audioplayer1.Reset();
        audioplayer2.Reset();
    }

    if(playlist.size()>0){
        if (current_play >= (int)playlist.size()) current_play = 0;
        if (current_play < 0) current_play = 0;
        if(SayingTimer==false){
            isPlaying = true;
            maybeStartAutomaticRecording();

            if(audioplayer1.isPlaying()) audioplayer1.fadeOut();
            if(audioplayer2.isPlaying()) audioplayer2.fadeOut();

            QString type = playlist[ current_play ].type;
            QString path = playlist[ current_play ].path;

            if(type=="folder-music" || type=="folder-jingle"){

                QDir audioDir( path );
                QStringList filters;
                filters << "*.mp3" << "*.wav" << "*.ogg" << "*.flac" << "*.mp4"; // Add other formats as needed
                QStringList audioFiles = audioDir.entryList(filters, QDir::Files);


                if (!audioFiles.isEmpty()) {
                    int randomIndex = QRandomGenerator::global()->bounded(audioFiles.size());
                    QString selectedFile = audioFiles.at(randomIndex);
                    path = audioDir.absoluteFilePath(selectedFile);

                    if(type=="folder-music")  type = "music";
                    if(type=="folder-jingle")  type = "jingle";


                }


            }

            if (type == "music" || type == "jingle") {
                logSessionEvent("faixa_inicio",
                                QString("tipo=%1;nome=%2;arquivo=%3")
                                    .arg(type, playlist[current_play].name, path));
            }

            if(type=="music"){
                if(audioplayer2.isPlaying()){
                    audioplayer1.addMedia( path );
                    audioplayer1.Play();
                    audioplayer1.fadeIn();

                } else if(
                    (audioplayer1.isPlaying())
                    || (
                        audioplayer1.isStopped()
                        && audioplayer2.isStopped()
                        )
                    ){
                    audioplayer2.addMedia( path );
                    audioplayer2.Play();
                    audioplayer2.fadeIn();
                }
            }

            if(type=="jingle"){

                if(audioplayer2.isPlaying()){
                    audioplayer1.addMedia( path );
                    audioplayer1.maxVolume = 1.0f;
                    audioplayer1.setVolume( audioplayer1.maxVolume );
                    audioplayer1.Play();

                } else if(
                    (audioplayer1.isPlaying())
                    || (
                        audioplayer1.isStopped()
                        && audioplayer2.isStopped()
                        )
                    ){
                    audioplayer2.addMedia( path );
                    audioplayer2.maxVolume = 1.0f;
                    audioplayer2.setVolume( audioplayer2.maxVolume );
                    audioplayer2.Play();
                }
            }
        }

        if(playlist[ current_play ].type=="time" && SayingTimer==false){
            QString say_audio = time_audio_path+"/"+SayTimeAudio+".mp3";

            if (QFile::exists(say_audio)) {
                logSessionEvent("hora_certa", say_audio);
                timeplayer->setSource(QUrl::fromLocalFile(say_audio));
                timeAudioOutput->setVolume(1);
                timeplayer->play();
                SayingTimer=true;
            } else {
                qWarning() << "Time audio not found:" << say_audio << "- skipping time item";
                // File doesn't exist: don't set SayingTimer, don't advance.
                // The flash() watchdog will see both players stopped with
                // isPlaying && !SayingTimer and advance naturally.
            }
        }

    } else {
        std::cout << "nothing" << std::endl;
    }

    // Keep the microphone ducking level when the next item starts.
    applyTalkVolume(false);
    updateAudioList();
}

void MainWindow::updateAudioList(bool jump)
{
    int index = ui->audio_list->currentIndex().row();
    QList<int> selectedRows;
    const QList<QTreeWidgetItem *> selectedItems = ui->audio_list->selectedItems();
    for (QTreeWidgetItem *item : selectedItems) {
        if (!item)
            continue;
        const int row = ui->audio_list->indexOfTopLevelItem(item);
        if (row >= 0)
            selectedRows.append(row);
    }
    ui->audio_list->clear();

    // Guard: playlist can be empty (e.g. cleared/removed while playing)
    if (!playlist.empty() && current_play >= 0 && current_play < (int)playlist.size())
        ui->current_audio->setText( "<p align='center'>"+playlist[ current_play ].name+"</p>" );
    else
        ui->current_audio->setText( "<p align='center'></p>" );

    if(!playlist.empty() && playlist.size()>current_play){
        if (!jump) {
            next_play = current_play + 1;
            if (next_play >= (int)playlist.size())
                next_play = -1;
        }

        if (next_play >= 0 && next_play < (int)playlist.size())
            ui->next_audio->setText("<p align='center'>" + playlist[next_play].name + "</p>");
        else
            ui->next_audio->setText("<p align='center'></p>");
    } else if (!jump) {
        next_play = -1;
        ui->next_audio->setText("<p align='center'></p>");
    }

    for(auto& playlist_item : playlist){
        QTreeWidgetItem *item = new QTreeWidgetItem(ui->audio_list);

        if(playlist_item.type=="music")
            item->setIcon(0, QIcon(":/images/icons/audio-x-generic.png"));

        if(playlist_item.type=="jingle")
            item->setIcon(0, QIcon(":/images/icons/audio-x-mpegurl.png"));

        if(playlist_item.type=="time")
            item->setIcon(0, QIcon(":/images/icons/clock.svg"));

        if(playlist_item.type=="folder-music" || playlist_item.type=="folder-jingle")
            item->setIcon(0, QIcon(":/images/icons/folder.png"));

        item->setText(1, playlist_item.type=="time"?tr(playlist_item.name.toLocal8Bit()):playlist_item.name);
        item->setText(2, playlist_item.duration);

        for(int i=0; i<3; i++){
            QBrush bgcolor = QBrush(QColor(0, 0, 0));
            if(playlist_item.type=="music") bgcolor = QBrush(QColor(2, 28, 0));
            if(playlist_item.type=="jingle") bgcolor = QBrush(QColor(23, 12, 0));
            if(playlist_item.type=="time") bgcolor = QBrush(QColor(23, 23, 23));

            item->setBackground(i,bgcolor);
            item->setForeground(i,Qt::white);

        }
    }

    if(isPlaying){
        // Guard: current_play/next_play can go stale if the playlist was
        // edited while playing — topLevelItem() returns nullptr for an
        // invalid row, and dereferencing it is a segfault.
        QTreeWidgetItem *curItem = (current_play >= 0 && current_play < playlist.size())
            ? ui->audio_list->topLevelItem(current_play) : nullptr;
        QTreeWidgetItem *nextItem = (next_play >= 0 && next_play < playlist.size())
            ? ui->audio_list->topLevelItem(next_play) : nullptr;

        for(int i=0; i<3; i++){
            if (curItem) {
                curItem->setBackground(i,QBrush(QColor(5, 223, 114)));
                curItem->setForeground(i,Qt::black);
            }
            if (nextItem && next_play!=current_play){
                nextItem->setForeground(i,Qt::white);
                nextItem->setBackground(i,QBrush(QColor(255, 100, 103)));
            }
        }
    }

    // Restore multi-selection after rebuilding the list. Calling the plain
    // setCurrentItem() would clear it, which breaks copy/cut of several items.
    {
        QSignalBlocker blocker(ui->audio_list);
        ui->audio_list->clearSelection();
        for (int row : selectedRows) {
            QTreeWidgetItem *item = ui->audio_list->topLevelItem(row);
            if (item)
                item->setSelected(true);
        }
        QTreeWidgetItem *current = ui->audio_list->topLevelItem(index);
        if (current) {
            if (selectedRows.isEmpty())
                ui->audio_list->setCurrentItem(current);
            else
                ui->audio_list->setCurrentItem(current, 0, QItemSelectionModel::NoUpdate);
        }
    }
}

void MainWindow::on_btn_add_time_item_clicked()
{
    playlist.push_back({tr("Hora Certa"), "", "--:--",  "time"});
    updateAudioList();
}

void MainWindow::updateDisplay() {
    if (!m_uiReady || !ui || !vuMeterL || !vuMeterR) {
        return;
    }

    vuMeterL->setLevel(currentVU_L);
    vuMeterR->setLevel(currentVU_R);

    // Silence / audio failure watchdog
    // If a player reports PlayingState but no audio reaches the VU meter
    // for SILENCE_TIMEOUT ms, treat it as a failure and skip the track.
    if (isPlaying) {
        const int SILENCE_TIMEOUT = 10000; // 10 seconds
        bool vuActive = (currentVU_L > 0 || currentVU_R > 0);

        if (!isPaused && !audioplayer1.isFading && !audioplayer2.isFading && !vuActive) {
            m_silenceMs += 10; // displayTimer interval
            if (m_silenceMs >= SILENCE_TIMEOUT) {
                qWarning() << "Silence watchdog: no audio for" << SILENCE_TIMEOUT
                           << "ms — skipping track";
                m_silenceMs = 0;
                skipToNext();
            }
        } else {
            m_silenceMs = 0;
        }
    } else {
        m_silenceMs = 0;
    }
}

void MainWindow::flash()
{
    if(Talking){
        if(ui->btn_talk->styleSheet()!=""){
            ui->btn_talk->setStyleSheet("");
        } else {
            ui->btn_talk->setStyleSheet("background-color: red;");
        }
    }

    if(audioplayer1.isFadingOut() || audioplayer2.isFadingOut()){
        if(ui->btn_next->styleSheet()!=""){
            ui->btn_next->setStyleSheet("");
        } else {
            ui->btn_next->setStyleSheet("background-color: black;");
        }
    }

    if(audioplayer1.isFadingOut()==false && audioplayer2.isFadingOut()==false){
        ui->btn_next->setStyleSheet("");
    }

    if(isPaused){
        ui->groupBox->setStyleSheet("QGroupBox:title {background-color: orange;}");
    } else if(isPlaying){
        ui->groupBox->setStyleSheet("QGroupBox:title {background-color: red;}");
    } else {
        ui->groupBox->setStyleSheet("");
    }
}

void MainWindow::calculateRMS(const QAudioBuffer &buffer)
{
    const int channels = buffer.format().channelCount();
    if (channels < 1 || channels > 2)
        return;

    const void *raw = buffer.constData<void>();
    const int samples = buffer.sampleCount();

    double sumL = 0.0, sumR = 0.0;

    /* ---------- 16‑bit signed -------------------- */
    if (buffer.format().sampleFormat() == QAudioFormat::Int16) {
        const qint16 *s = static_cast<const qint16 *>(raw);
        for (int i = 0; i < samples; i += channels) {
            double l = static_cast<double>(s[i]) / 32768.0;
            sumL += l * l;

            if (channels == 2) {
                double r = static_cast<double>(s[i + 1]) / 32768.0;
                sumR += r * r;
            }
        }
    }
    /* ---------- 32‑bit float --------------------- */
    else if (buffer.format().sampleFormat() == QAudioFormat::Float) {
        const float *s = static_cast<const float *>(raw);
        for (int i = 0; i < samples; i += channels) {
            double l = static_cast<double>(s[i]);
            sumL += l * l;

            if (channels == 2) {
                double r = static_cast<double>(s[i + 1]);
                sumR += r * r;
            }
        }
    } else {
        return;
    }

    int frames = samples / channels;
    double rmsL = std::sqrt(sumL / frames);
    double rmsR = (channels == 2) ? std::sqrt(sumR / frames) : rmsL;

    auto toVU = [](double rms) -> int {
        if (rms <= 0.0)
            return 0;
        double db = 20.0 * std::log10(rms);
        /* map -60 dB → 0    0 dB → 33 */
         return std::clamp(static_cast<int>(33.0 * (db + 60.0) / 60.0), 0, 33);
    };

    currentVU_L = toVU(rmsL);
    currentVU_R = toVU(rmsR);
}



void MainWindow::saveConfig(QString file, QString field, QString value)
{

    settings->setValue(field, value);
}

void MainWindow::showAboutDialog()
{
    AboutDialog aboutDialog;
    aboutDialog.setWindowTitle(tr("Sobre o LaraRadio"));

    QRect parentRect = this->geometry();
    int x = parentRect.center().x() - aboutDialog.width() / 2;
    int y = parentRect.center().y() - aboutDialog.height() / 2;
    aboutDialog.move(x, y);

    aboutDialog.exec();
}

void MainWindow::showConfigDialog()
{
    ConfigDialog configDialog;
    configDialog.setWindowTitle(tr("Configurar"));

    QRect parentRect = this->geometry();
    int x = parentRect.center().x() - configDialog.width() / 2;
    int y = parentRect.center().y() - configDialog.height() / 2;
    configDialog.move(x, y);

    configDialog.exec();

    // The dialog writes the settings directly. When no recording is in
    // progress, re-arm the automatic start so the new option takes effect
    // without restarting LaraRadio.
    if (settings)
        settings->sync();
    if (!m_recorder || !m_recorder->isRecording()) {
        m_recordingArmed = settings
            && settings->value("recording/startOnPlay", false).toBool();
        updateRecordingUi();
    }
}

QString MainWindow::recordingsDirectory() const
{
    QString dir = settings
        ? settings->value("recording/directory").toString().trimmed()
        : QString();
    if (dir.isEmpty())
        dir = QDir::homePath() + "/LaraRadio/gravacoes";
    return dir;
}

QString MainWindow::recordingStatusText() const
{
    if (!m_recorder || !m_recorder->isRecording())
        return m_recordingArmed ? tr("Aguardando o primeiro play") : tr("Gravação parada");

    const qint64 totalSeconds = m_recorder->elapsedMs() / 1000;
    const qint64 hours = totalSeconds / 3600;
    const qint64 minutes = (totalSeconds / 60) % 60;
    const qint64 seconds = totalSeconds % 60;
    return tr("Gravando %1:%2:%3")
        .arg(hours, 2, 10, QChar('0'))
        .arg(minutes, 2, 10, QChar('0'))
        .arg(seconds, 2, 10, QChar('0'));
}

void MainWindow::toggleRecording()
{
    if (m_recorder && m_recorder->isRecording())
        stopRecording(true);
    else {
        m_recordingArmed = false;
        startRecording(false);
    }
}

bool MainWindow::startRecording(bool automatic)
{
    if (!m_recorder)
        return false;
    if (m_recorder->isRecording())
        return true;

    const int sampleRate = settings->value("recording/sampleRate", 48000).toInt();
    const int channels = settings->value("recording/channels", 2).toInt();
    const int splitMinutes = settings->value("recording/splitMinutes", 60).toInt();
    const int minFreeMb = settings->value("recording/minFreeMb", 1024).toInt();
    const bool writeLog = settings->value("recording/writeLog", true).toBool();

    m_recordingAutoStarted = automatic;
    QString error;
    if (!m_recorder->start(recordingsDirectory(), splitMinutes, minFreeMb,
                           sampleRate, channels, writeLog, &error)) {
        m_recordingAutoStarted = false;
        updateRecordingUi();
        return false;
    }

    installAudioTaps(true);
    updateRecordingUi();
    if (m_recordingUiTimer)
        m_recordingUiTimer->start();

    const bool micRequested = settings
        && settings->value("recording/micEnabled", true).toBool();
    QString micError;
    const bool micStarted = micRequested
        ? startRecordingMicrophone(&micError)
        : false;

    const QString fileName = QFileInfo(m_recorder->audioPath()).fileName();
    QString message = automatic
        ? tr("Gravação automática iniciada: %1").arg(fileName)
        : tr("Gravação iniciada: %1").arg(fileName);
    if (micRequested && !micStarted) {
        message += QLatin1Char(' ')
            + (micError.isEmpty()
                   ? tr("Microfone indisponível; a gravação continua sem voz.")
                   : tr("Microfone indisponível (%1); a gravação continua sem voz.")
                         .arg(micError));
    }
    announce(message);
    return true;
}

void MainWindow::stopRecording(bool userInitiated)
{
    if (userInitiated)
        m_recordingArmed = false;

    if (!m_recorder || !m_recorder->isRecording()) {
        stopRecordingMicrophone();
        updateRecordingUi();
        return;
    }

    stopRecordingMicrophone();
    m_recorder->stop();
}

bool MainWindow::startRecordingMicrophone(QString *errorMessage)
{
    stopRecordingMicrophone();
    if (!m_recorder || !m_recorder->isRecording())
        return false;

    QAudioDevice device = QMediaDevices::defaultAudioInput();
    const QString savedId = settings
        ? settings->value("recording/micDevice").toString()
        : QString();
    if (!savedId.isEmpty()) {
        bool found = false;
        const QList<QAudioDevice> inputs = QMediaDevices::audioInputs();
        for (const QAudioDevice &candidate : inputs) {
            if (QString::fromUtf8(candidate.id()) == savedId) {
                device = candidate;
                found = true;
                break;
            }
        }
        if (!found)
            logSessionEvent("erro", "microfone_configurado_nao_encontrado");
    }

    if (device.isNull()) {
        const QString message = tr("Nenhum dispositivo de entrada de áudio encontrado.");
        if (errorMessage) *errorMessage = message;
        logSessionEvent("erro", "microfone_indisponivel");
        return false;
    }

    // Prefer the recording format so no conversion is needed. Some input
    // devices only accept their own preferred format; the recorder handles
    // that case with linear resampling.
    QAudioFormat format = m_recorder->format();
    if (!device.isFormatSupported(format))
        format = device.preferredFormat();
    if (!format.isValid() || format.sampleRate() <= 0 || format.channelCount() <= 0) {
        const QString message = tr("O microfone %1 não informou um formato válido.")
                                    .arg(device.description());
        if (errorMessage) *errorMessage = message;
        logSessionEvent("erro", "microfone_formato_invalido");
        return false;
    }

    m_recordingMicSource = new QAudioSource(device, format, this);
    m_recordingMicFormat = format;
    m_recordingMicDevice = m_recordingMicSource->start();
    if (!m_recordingMicDevice) {
        const QString message = tr("Não foi possível abrir o microfone %1.")
                                    .arg(device.description());
        if (errorMessage) *errorMessage = message;
        logSessionEvent("erro", QString("microfone_falhou;dispositivo=%1")
                                     .arg(device.description()));
        delete m_recordingMicSource;
        m_recordingMicSource = nullptr;
        m_recordingMicFormat = QAudioFormat();
        return false;
    }

    connect(m_recordingMicDevice, &QIODevice::readyRead,
            this, &MainWindow::readRecordingMicrophone);
    logSessionEvent("microfone_captura_iniciada",
                    QString("dispositivo=%1;taxa=%2;canais=%3;formato=%4")
                        .arg(device.description())
                        .arg(format.sampleRate())
                        .arg(format.channelCount())
                        .arg(int(format.sampleFormat())));
    return true;
}

void MainWindow::stopRecordingMicrophone()
{
    const bool wasActive = m_recordingMicSource != nullptr;
    if (m_recordingMicDevice)
        disconnect(m_recordingMicDevice, nullptr, this, nullptr);
    if (m_recordingMicSource) {
        m_recordingMicSource->stop();
        delete m_recordingMicSource;
        m_recordingMicSource = nullptr;
    }
    m_recordingMicDevice = nullptr;
    m_recordingMicFormat = QAudioFormat();
    if (wasActive)
        logSessionEvent("microfone_captura_encerrada");
}

void MainWindow::readRecordingMicrophone()
{
    if (!m_recordingMicDevice)
        return;

    // Always drain the device so a long silence does not accumulate data.
    const QByteArray data = m_recordingMicDevice->readAll();
    if (data.isEmpty())
        return;

    // The microphone only goes to the file while it is on air (T/F8), like
    // the ducking of the music. When it is off, the samples are discarded.
    if (!Talking || !m_recorder || !m_recorder->isRecording())
        return;

    const QAudioBuffer buffer(data, m_recordingMicFormat);
    if (buffer.isValid())
        m_recorder->addAudio(SessionRecorder::Microphone, buffer, 1.0f);
}

void MainWindow::maybeStartAutomaticRecording()
{
    if (!m_recordingArmed || !m_recorder || m_recorder->isRecording())
        return;

    if (!settings || !settings->value("recording/startOnPlay", false).toBool()) {
        m_recordingArmed = false;
        updateRecordingUi();
        return;
    }

    // Start only once: after the first play the recording stays on until the
    // user presses R again or closes LaraRadio.
    m_recordingArmed = false;
    startRecording(true);
}

void MainWindow::releaseAudioTaps()
{
    audioplayer1.setBuffer(nullptr);
    audioplayer2.setBuffer(nullptr);
    if (timeplayer)
        timeplayer->setAudioBufferOutput(nullptr);
    for (ButtonHole *hole : buttonHole) {
        if (hole)
            hole->setBuffer(nullptr);
    }

    delete m_musicTap1;
    m_musicTap1 = nullptr;
    delete m_musicTap2;
    m_musicTap2 = nullptr;
    delete m_timeTap;
    m_timeTap = nullptr;
    qDeleteAll(m_cartTaps);
    m_cartTaps.clear();
}

void MainWindow::installAudioTaps(bool recording)
{
    releaseAudioTaps();

    QAudioFormat format;
    if (recording && m_recorder)
        format = m_recorder->format();

    auto makeTap = [this, &format]() -> QAudioBufferOutput * {
        if (format.isValid())
            return new QAudioBufferOutput(format, this);
        return new QAudioBufferOutput(this);
    };
    auto connectVU = [this](QAudioBufferOutput *tap) {
        connect(tap, &QAudioBufferOutput::audioBufferReceived,
                this, &MainWindow::calculateRMS);
    };
    auto connectMusic = [this, recording, &connectVU](QAudioBufferOutput *tap,
                                                      AudioPlayer *player,
                                                      SessionRecorder::Source source) {
        connectVU(tap);
        if (!recording)
            return;
        connect(tap, &QAudioBufferOutput::audioBufferReceived, this,
                [this, player, source](const QAudioBuffer &buffer) {
            if (m_recorder && m_recorder->isRecording())
                m_recorder->addAudio(source, buffer, float(player->getVolume()));
        });
    };
    auto connectAux = [this, recording, &connectVU](QAudioBufferOutput *tap, float gain,
                                                    int source) {
        connectVU(tap);
        if (!recording)
            return;
        connect(tap, &QAudioBufferOutput::audioBufferReceived, this,
                [this, gain, source](const QAudioBuffer &buffer) {
            if (m_recorder && m_recorder->isRecording())
                m_recorder->addAudio(source, buffer, gain);
        });
    };

    m_musicTap1 = makeTap();
    m_musicTap2 = makeTap();
    m_timeTap = makeTap();

    audioplayer1.setBuffer(m_musicTap1);
    audioplayer2.setBuffer(m_musicTap2);
    if (timeplayer)
        timeplayer->setAudioBufferOutput(m_timeTap);

    connectMusic(m_musicTap1, &audioplayer1, SessionRecorder::MusicLeft);
    connectMusic(m_musicTap2, &audioplayer2, SessionRecorder::MusicRight);
    connectAux(m_timeTap, timeAudioOutput ? float(timeAudioOutput->volume()) : 1.0f,
               SessionRecorder::Auxiliary);

    for (int i = 0; i < int(buttonHole.size()); ++i) {
        ButtonHole *hole = buttonHole.at(i);
        if (!hole)
            continue;
        QAudioBufferOutput *tap = makeTap();
        m_cartTaps.append(tap);
        hole->setBuffer(tap);
        connectAux(tap, 1.0f, SessionRecorder::CartBase + i);
    }
}

void MainWindow::logSessionEvent(const QString &event, const QString &details)
{
    if (m_recorder && m_recorder->isRecording())
        m_recorder->logEvent(event, details);
}

void MainWindow::openRecordingsFolder()
{
    const QString dir = recordingsDirectory();
    if (!QDir().mkpath(dir)) {
        announce(tr("Não foi possível criar a pasta de gravações: %1").arg(dir));
        return;
    }
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(dir)))
        announce(tr("Não foi possível abrir a pasta de gravações."));
    else
        announce(tr("Pasta de gravações: %1").arg(dir));
}

void MainWindow::updateRecordingUi()
{
    const bool recording = m_recorder && m_recorder->isRecording();

    if (m_recordAction) {
        m_recordAction->setChecked(recording);
        m_recordAction->setText(recording ? tr("Parar gravação")
                                          : tr("Iniciar gravação"));
        m_recordAction->setToolTip(recording ? tr("Finaliza a gravação da sessão (R)")
                                             : tr("Inicia a gravação da sessão (R)"));
    }

    if (m_recordingStatusAction)
        m_recordingStatusAction->setText(recordingStatusText());

    if (m_recordingLabel) {
        if (recording) {
            const qint64 totalSeconds = m_recorder->elapsedMs() / 1000;
            const qint64 hours = totalSeconds / 3600;
            const qint64 minutes = (totalSeconds / 60) % 60;
            const qint64 seconds = totalSeconds % 60;
            const QString elapsed = QString("%1:%2:%3")
                .arg(hours, 2, 10, QChar('0'))
                .arg(minutes, 2, 10, QChar('0'))
                .arg(seconds, 2, 10, QChar('0'));
            m_recordingLabel->setText(tr("● Gravando %1").arg(elapsed));
            m_recordingLabel->setAccessibleName(tr("Gravando sessão"));
            m_recordingLabel->setAccessibleDescription(
                tr("A gravação da sessão está em andamento. Duração: %1.").arg(elapsed));
            m_recordingLabel->show();
        } else {
            m_recordingLabel->hide();
            m_recordingLabel->setText(QString());
        }
    }

    if (m_recordingUiTimer) {
        if (recording && !m_recordingUiTimer->isActive())
            m_recordingUiTimer->start();
        else if (!recording && m_recordingUiTimer->isActive())
            m_recordingUiTimer->stop();
    }
}

void MainWindow::savePlaylist()
{
    QString filename = QFileDialog::getSaveFileName(this, tr("Salvar Arquivo"), QDir::homePath()+"/playlist.txt", tr("Arquivos de Texto")+" (*.txt);;"+tr("Todos os arquivos")+" (*.*)");

    if (!filename.isEmpty()) {
        QFile file(filename);
        if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream out(&file);
            for(auto& playlist_item : playlist){
                out << playlist_item.name << "|" << playlist_item.path << "|" << playlist_item.duration << "|" << playlist_item.type << "\n";
            }
            file.close();
            QMessageBox::information(this, tr("Sucesso"), tr("Sua playlist foi salva o com sucesso!"));

            settings->setValue("files/recent", filename);
            logSessionEvent("playlist_salva", filename);
        } else {
            QMessageBox::critical(this, tr("Erro"), tr("Não foi possível salvar a playlist."));
        }
    }
}

void MainWindow::loadRecentPlaylist()
{
    QString recentFile = settings->value("files/recent").toString();
    if(recentFile!=""){
        QFile file(recentFile);
        if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            playlist.clear();

            QTextStream in(&file);
            while (!in.atEnd()) {
                QString row = in.readLine();
                QStringList column = row.split('|');
                if (column.size() == 4) {
                    QString filename = column[0].trimmed();
                    QString filepath = column[1].trimmed();
                    QString duration = column[2].trimmed();
                    QString type = column[3].trimmed();

                    playlist.push_back({filename, filepath, duration, type});
                }
            }
            updateAudioList();
            file.close();
            logSessionEvent("playlist_carregada", recentFile);
        } else {
            QMessageBox::critical(this, tr("Erro"), tr("Não foi possível carregar a playlist."));
        }
    }
}

void MainWindow::loadPlaylist()
{
    if(isPlaying){
        QMessageBox::information(this, tr("Opss"), tr("Não é possivel carregar estando NO AR."));
        return;
    }
    QString filename = QFileDialog::getOpenFileName(this, tr("Carregar Playlist"), QDir::homePath(), tr("Arquivos de Texto")+" (*.txt);;"+tr("Todos os arquivos")+" (*.*)");

    if (!filename.isEmpty()) {

        QFile file(filename);
        if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            playlist.clear();


            QTextStream in(&file);
            while (!in.atEnd()) {
                QString row = in.readLine();
                QStringList column = row.split('|');
                if (column.size() == 4) {
                    QString filename = column[0].trimmed();
                    QString filepath = column[1].trimmed();
                    QString duration = column[2].trimmed();
                    QString type = column[3].trimmed();

                    playlist.push_back({filename, filepath, duration, type});
                }
            }
            updateAudioList();
            file.close();

            on_btn_stop_clicked();

            ui->audio_list->clearSelection();
            ui->audio_list->clearFocus();
            ui->audio_list->selectionModel()->clearCurrentIndex();

            settings->setValue("files/recent", filename);
            logSessionEvent("playlist_carregada", filename);
        } else {
            QMessageBox::critical(this, tr("Erro"), tr("Não foi possível carregar a playlist."));
        }
    }
}

void MainWindow::paintEvent(QPaintEvent *)
{
    // QPainter p(this);
    // p.setRenderHint(QPainter::Antialiasing);

    // QBrush brush(QColor("#2d283c"));
    // p.setBrush(brush);
    // p.setPen(Qt::NoPen);

    // QRect rect = this->rect();
    // p.drawRoundedRect(rect, 15, 15);
}
