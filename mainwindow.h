#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QMediaPlayer>
#include <QTreeWidgetItem>
#include <QVector>
#include <QStringList>
#include "ui_mainwindow.h"
#include "audioplayer.h"
#include "timerclock.h"
#include "vumeter.h"
#include "buttonhole.h"
#include "sessionrecorder.h"
#include "QAudioOutput"
#include "QFileSystemModel"
#include <QProgressBar>
#include <QAudioFormat>
#include <QAudioInput>
#include <QMediaDevices>
#include <QAudioDevice>
#include <QAudioSource>
#include <QIODevice>
#include <QAudioBufferOutput>
#include <QAudioBuffer>
#include <QSettings>
#include <QCoreApplication>
#include <QKeyEvent>
#include <QShowEvent>
#include <QTranslator>
#include <QPainter>
#include <QPaintEvent>
#include "version.h"

#include "taglib/tag.h"
#include "taglib/mpegfile.h"
#include "taglib/tbytevectorstream.h"
#include "taglib/id3v2tag.h"
#include "taglib/id3v2framefactory.h"
#include "taglib/fileref.h"


typedef struct Playlist
{
    QString name = "";
    QString path = "";
    QString duration = "";
    QString type = "";
} Playlist;

struct PlaylistClipboard
{
    QVector<Playlist> items;
    QVector<int> sourceRows;
    bool cut = false;

    bool isEmpty() const { return items.isEmpty(); }
};

struct CartClipboard
{
    QString path;
    int sourceSlot = -1;
    bool cut = false;

    bool isEmpty() const { return sourceSlot < 1 || path.isEmpty(); }
};

struct EditSnapshot
{
    enum Kind { PlaylistKind, CartKind };

    Kind kind = PlaylistKind;
    std::vector<Playlist> playlist;
    QStringList cartPaths;
    int currentPlay = 0;
    int nextPlay = 0;
    QString label;
};

class QTimer;
class QAction;
class QMenu;
class QLabel;
class QHeaderView;
class QResizeEvent;
class QCloseEvent;
class QEvent;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

protected:
    void keyPressEvent(QKeyEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void paintEvent(QPaintEvent *) override;
    void showEvent(QShowEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

#ifdef LARARADIO_TESTING
public:
    int currentPlayForTest() const { return current_play; }
    int nextPlayForTest() const { return next_play; }
    bool isPlayingForTest() const { return isPlaying; }
    float player1VolumeForTest() { return audioplayer1.getVolume(); }
    float player2VolumeForTest() { return audioplayer2.getVolume(); }
    float player1MaxVolumeForTest() const { return audioplayer1.maxVolume; }
    float player2MaxVolumeForTest() const { return audioplayer2.maxVolume; }
    bool talkingForTest() const { return Talking; }
    void setTalkVolumeForTest(float volume) { volumeToTalk = volume; }
    QString statusTextForTest() const { return m_statusLabel ? m_statusLabel->text() : QString(); }
    void setTalkFadeForTest(bool enabled)
    {
        settings->setValue("volume/talkFade", enabled);
        settings->sync();
    }
    QSize designSizeForTest() const { return m_designSize; }
    bool uiScaleReadyForTest() const { return m_uiScaleReady; }
    void saveWindowStateForTest() { saveWindowState(); }
    bool recordingForTest() const { return m_recorder && m_recorder->isRecording(); }
    QString recordingPathForTest() const { return m_recorder ? m_recorder->audioPath() : QString(); }
    QString recordingLogPathForTest() const { return m_recorder ? m_recorder->logPath() : QString(); }
    void startRecordingForTest() { startRecording(false); }
    void stopRecordingForTest() { stopRecording(true); }
    void toggleRecordingForTest() { toggleRecording(); }
    bool recordingArmedForTest() const { return m_recordingArmed; }
    void armRecordingForTest() { m_recordingArmed = true; }
    void triggerAutomaticRecordingForTest() { maybeStartAutomaticRecording(); }
#endif

public slots:
    void directoryViewer();
    void initConfig();
    void init();
    void exit();
    void next();
    void restoreVolumeAudio(QMediaPlayer::MediaStatus state);
    void updateAudioList(bool jump = false);
    void currentTimePosition(qint64 progress, int playerid);
    void currentTimePositionClock(QTime time);
    void updateClockLabel(QString text_time);
    void seek(int mseconds);
    void setVolumeSpeak(float volume);
    void saveConfig(QString file, QString field, QString value);
    void savePlaylist();
    void loadPlaylist();
    void loadRecentPlaylist();
    void clearPlaylist();
    void skipToNext();
    void checkAdvanceTrack();
    void pausePlayback();
    void resumePlayback();

private slots:
    void on_btn_play_clicked();
    void on_btn_stop_clicked();
    void on_btn_next_clicked();
    void on_audio_clock_clicked();
    void on_btn_add_time_item_clicked();
    void on_btn_remove_item_clicked();
    void on_btn_add_item_clicked();
    void on_btn_talk_clicked();
    void onFilesItemDoubleClicked(const QModelIndex &index);
    void onJingleFilesItemDoubleClicked(const QModelIndex &index);
    void onPlaylistItemDoubleClicked(const QModelIndex &index);
    void playPlaylistRow(int row, bool force = false);
    bool playCurrentPlaylistItem();
    void stopPlaylistAtEnd();
    void updateDisplay();
    void flash();
    void applyTalkVolume(bool allowImmediate = true);

    void changeLanguage(QString lang);
    void audioOptionsMenu(QPoint pos);

    void unSelectedJingle();
    void unSelectedFiles();

    void showAboutDialog();
    void showConfigDialog();

    void showFilesContextMenu(const QPoint &pos);
    void showJingleContextMenu(const QPoint &pos);
    void showCartContextMenu(int slot, const QPoint &globalPos);

    void undoEdit();
    void redoEdit();
    void cutSelection();
    void copySelection();
    void pasteSelection();
    void deleteSelection();
    void selectAllItems();

    void movePlaylistItemsUp();
    void movePlaylistItemsDown();
    void duplicatePlaylistItems();

    void refreshFileLists();
    void openMusicFolder();
    void openJingleFolder();

    void toggleRecording();
    void updateRecordingUi();
    void openRecordingsFolder();
private:
    enum ActiveRegion { RegionNone, RegionFiles, RegionJingles, RegionPlaylist, RegionCart };
    enum PlaylistInsertMode { InsertAtBeginning, InsertAfterSelected, InsertAtEnd, InsertAsNext };

    QAudioFormat getAudioFormat();
    void calculateRMS(const QAudioBuffer &buffer);
    int buttonHoleIndex(QObject *object) const;
    void focusButtonHole(int index);

    Playlist makePlaylistItem(const QString &filePath, const QString &type) const;
    QVector<Playlist> selectedFileEntries(QTreeView *view, const QString &type) const;
    QVector<int> selectedPlaylistRows() const;
    QVector<Playlist> selectedPlaylistItems() const;
    QStringList selectedPlaylistPaths() const;
    QStringList pathsForRegion(ActiveRegion region) const;
    QStringList currentSelectedPaths() const;
    QStringList cartSourcePaths() const;
    QVector<Playlist> currentSelectedEntries() const;

    int playlistInsertionIndex(PlaylistInsertMode mode) const;
    void insertPlaylistItems(int index, const QVector<Playlist> &items, bool asNext,
                             bool recordUndo, const QString &label = QString());
    void removePlaylistRows(QVector<int> rows, bool recordUndo, const QString &label = QString());
    void movePlaylistRows(int direction);
    void sendEntriesToPlaylist(const QVector<Playlist> &items, PlaylistInsertMode mode);
    void sendPathsToPlaylist(const QStringList &paths, PlaylistInsertMode mode);
    void sendCurrentSelectionToPlaylist(PlaylistInsertMode mode);
    void sendCurrentSelectionToCart(int slot);

    int focusedCartSlot() const;
    int activeCartSlot() const;
    int chooseCartSlot(int initial) const;
    QString cartPath(int slot) const;
    void setCartPath(int slot, const QString &path, bool recordUndo, const QString &label = QString());
    void refreshCartButtons();
    bool sendPathsToCart(const QStringList &paths, int startSlot, bool recordUndo,
                         const QString &label = QString());
    void loadCartSlot(int slot);
    void copyCartSlot(int slot);
    void cutCartSlot(int slot);
    void pasteCartSlot(int slot);
    void clearCartSlot(int slot);

    void beginEdit(EditSnapshot::Kind kind, const QString &label);
    EditSnapshot captureSnapshot(EditSnapshot::Kind kind, const QString &label) const;
    void restoreEdit(const EditSnapshot &snapshot);
    void updateEditActions();

    void showFileListContextMenu(QTreeView *view, const QString &type, const QPoint &pos);
    void updateActiveRegionFromFocus();
    void buildMenus();
    void retranslateMenus();
    QMenu *createSendToMenu(QWidget *parent);
    QMenu *createSlotMenu(QWidget *parent, const QStringList &paths);
    QMenu *createPlaylistSlotMenu(QWidget *parent);
    void announce(const QString &message);

    // Session recording: the audio tap is rebuilt with the recording format
    // when the recording starts and restored to the VU-only format when it
    // ends. The output of LaraRadio (music, jingles, time announcement and
    // cart wall) is always captured; the microphone is captured separately
    // from the input device while the microphone is on (T/F8).
    bool startRecording(bool automatic);
    void stopRecording(bool userInitiated);
    void maybeStartAutomaticRecording();
    void installAudioTaps(bool recording);
    void releaseAudioTaps();
    bool startRecordingMicrophone(QString *errorMessage);
    void stopRecordingMicrophone();
    void readRecordingMicrophone();
    void logSessionEvent(const QString &event, const QString &details = QString());
    QString recordingsDirectory() const;
    QString recordingStatusText() const;

    // Window sizing: the original UI uses absolute coordinates inside a
    // 1048x599 canvas. The canvas is scaled uniformly to the available area
    // so the window can be resized, maximized and shown full screen without
    // breaking the layout or the accessibility tree.
    struct UiScaleEntry
    {
        QWidget *widget = nullptr;
        QRect geometry;
        QFont font;
        QSize iconSize;
        bool scaleIcon = false;
    };
    struct HeaderScaleEntry
    {
        QHeaderView *header = nullptr;
        QFont font;
        QVector<int> widths;
    };
    void captureUiScale();
    void applyUiScale();
    void restoreWindowState();
    void saveWindowState();
    void updateViewActions();
    void toggleMaximize();
    void toggleFullScreen();

    Ui::MainWindow *ui;
    AudioPlayer audioplayer1;
    AudioPlayer audioplayer2;
    QMediaPlayer *timeplayer;
    QAudioOutput *timeAudioOutput;
    std::vector<Playlist> playlist;

    QFileSystemModel *model;

    QTranslator* translator;

    TimerClock *clock;
    QString SayTimeAudio;

    QAudioDevice* inputDevice;
    QProgressBar* progressBar;
    QAudioSource* audioSource;
    QIODevice* audioInputDevice;
    int currentVU = 0;

    int current_play = 0;
    int next_play = 0;
    bool repeat = true;
    bool isPlaying = false;
    bool isPaused = false;


    QSettings *settings;

    float volumeToTalk = 0.35f;

    int startTransitionAudioTime = 5;

    bool SayingTimer = false;
    bool Talking = false;

    QString time_audio_path = QDir::homePath();

    const QString config_path = QDir::homePath() + "/.config/LaraRadio";

    int currentVU_L = 0;
    int currentVU_R = 0;
    VuMeter *vuMeterL;
    VuMeter *vuMeterR;

    // ButtonHole *buttonHole;
    std::vector<ButtonHole*> buttonHole;

    bool m_uiReady = false;
    bool m_recentPlaylistLoaded = false;
    QTimer *m_displayTimer = nullptr;
    int m_silenceMs = 0;

    PlaylistClipboard m_playlistClipboard;
    CartClipboard m_cartClipboard;
    QVector<EditSnapshot> m_undoStack;
    QVector<EditSnapshot> m_redoStack;
    ActiveRegion m_activeRegion = RegionPlaylist;
    ActiveRegion m_lastSourceRegion = RegionNone;
    int m_activeCartSlot = -1;
    int m_lastCartSlot = 1;

    QLabel *m_statusLabel = nullptr;
    QTimer *m_statusTimer = nullptr;

    QAction *m_undoAction = nullptr;
    QAction *m_redoAction = nullptr;
    QAction *m_cutAction = nullptr;
    QAction *m_copyAction = nullptr;
    QAction *m_pasteAction = nullptr;
    QAction *m_deleteAction = nullptr;
    QAction *m_selectAllAction = nullptr;
    QAction *m_moveUpAction = nullptr;
    QAction *m_moveDownAction = nullptr;
    QAction *m_duplicateAction = nullptr;
    QAction *m_refreshAction = nullptr;
    QAction *m_openMusicFolderAction = nullptr;
    QAction *m_openJingleFolderAction = nullptr;

    QMenu *m_viewMenu = nullptr;
    QAction *m_maximizeAction = nullptr;
    QAction *m_fullScreenAction = nullptr;
    bool m_wasMaximizedBeforeFullScreen = false;

    QSize m_designSize;
    bool m_uiScaleReady = false;
    QVector<UiScaleEntry> m_uiScaleEntries;
    QVector<HeaderScaleEntry> m_uiScaleHeaders;

    QMenu *m_sendToMenu = nullptr;
    QMenu *m_sendToPlaylistMenu = nullptr;
    QMenu *m_sendToCartMenu = nullptr;
    QAction *m_sendPlaylistActions[4] = { nullptr, nullptr, nullptr, nullptr };
    QAction *m_sendCartSlotActions[10] = { nullptr, nullptr, nullptr, nullptr, nullptr,
                                           nullptr, nullptr, nullptr, nullptr, nullptr };
    QAction *m_sendCartFocusedAction = nullptr;
    QAction *m_sendCartChooseAction = nullptr;

    QMenu *m_playlistCartMenu = nullptr;
    QAction *m_playlistCartSlotActions[10] = { nullptr, nullptr, nullptr, nullptr, nullptr,
                                               nullptr, nullptr, nullptr, nullptr, nullptr };
    QAction *m_playlistCartChooseAction = nullptr;

    SessionRecorder *m_recorder = nullptr;
    QAudioBufferOutput *m_musicTap1 = nullptr;
    QAudioBufferOutput *m_musicTap2 = nullptr;
    QAudioBufferOutput *m_timeTap = nullptr;
    QVector<QAudioBufferOutput *> m_cartTaps;
    QAudioSource *m_recordingMicSource = nullptr;
    QIODevice *m_recordingMicDevice = nullptr;
    QAudioFormat m_recordingMicFormat;
    QLabel *m_recordingLabel = nullptr;
    QTimer *m_recordingUiTimer = nullptr;
    QMenu *m_sessionMenu = nullptr;
    QAction *m_recordAction = nullptr;
    QAction *m_openRecordingsAction = nullptr;
    QAction *m_recordingStatusAction = nullptr;
    bool m_recordingArmed = false;
    bool m_recordingAutoStarted = false;
};
#endif // MAINWINDOW_H
