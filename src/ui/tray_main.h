#pragma once
#include <QObject>
#include <QSystemTrayIcon>
#include <QMenu>
#include <QAction>
#include <QTimer>
#include <QElapsedTimer>
#include <QJsonObject>

#include "core/audio_engine.h"
#include "core/stations_manager.h"
#include "volume_popup.h"
#include "menu_builder.h"

class SniItem;
class MprisService;

class TrayWave : public QObject
{
    Q_OBJECT
public:
    explicit TrayWave(QObject *parent = nullptr);
    ~TrayWave() override;

    // Accessors for MenuBuilder and dialogs
    AudioEngine *engine() { return &m_engine; }
    StationsManager *stationsManager() { return &m_stationsManager; }
    QString nowPlayingArtist() const { return m_nowPlayingArtist; }
    QString nowPlayingTitle() const { return m_nowPlayingTitle; }
    QString currentStyle() const { return m_currentStyle; }
    const StyleManager *menuStyleManager() const { return m_menuBuilder->styleManager(); }

    QAction *muteAction() const { return m_muteAction; }
    void setMuteAction(QAction *action) { m_muteAction = action; }

    // Public actions (called by MenuBuilder)
    void changeMenuStyle(const QString &styleName, bool notify = true);
    void setSleepTimer(int minutes);
    void cancelSleepTimer();
    void openSettings();
    void openAbout();
    void toggleMute();
    void quit();
    void rebuildMenu();

    void showNotification(const QString &title, const QString &text, int msecs = 2000);

    // Kontrole koje koriste MPRIS, CLI (--toggle, --next...) i meni
    void togglePlayback();
    void playAdjacentStation(int direction);   // +1 sledeca, -1 prethodna (u istoj kategoriji)
    bool hasStations() const;
    QString stationIconPath() const;

public slots:
    // Komanda od druge pokrenute instance ili iz CLI-ja
    void handleCommand(const QString &command);

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private slots:
    void onTrayActivated(QSystemTrayIcon::ActivationReason reason);
    void onMetadataChanged(const QString &artist, const QString &title);
    void onSleepTimerChanged(bool isActive, int minutesLeft);
    void onPlaybackError(const QString &station, const QString &message);
    void updateTooltip();

private:
    StationsManager m_stationsManager;
    AudioEngine m_engine;
    VolumePopup *m_popup = nullptr;
    MenuBuilder *m_menuBuilder = nullptr;

    // Tray backend: SNI (sa skrolom) ili QSystemTrayIcon (fallback)
    SniItem *m_sni = nullptr;
    QSystemTrayIcon *m_qtTray = nullptr;
    quint32 m_notifyId = 0;
    bool m_notifyBodyMarkup = true;   // pretpostavi najgore dok server ne odgovori
    QElapsedTimer m_songNotifyClock;  // ogranicenje: jedno obavestenje o pesmi na 5 s
    QTimer m_songNotifyPending;       // zakasnelo obavestenje za poslednju pesmu
    QString m_pendingSongTitle, m_pendingSongBody;
    MprisService *m_mpris = nullptr;

    QMenu *m_menu = nullptr;
    QMenu *m_contextMenu = nullptr;
    QAction *m_muteAction = nullptr;
    QAction *m_ctxMuteAction = nullptr;

    QString m_currentStyle;
    QString m_nowPlayingArtist;
    QString m_nowPlayingTitle;

    bool m_sleepTimerActive = false;
    int m_sleepMinutesLeft = 0;

    QTimer m_statusTimer;
    QElapsedTimer m_scrollThrottle;
    bool m_rebuildingMenu = false;

    void setupTrayBackend();
    void setTrayIcon(const QIcon &icon);
    void setTrayToolTip(const QStringList &lines);

    void doRebuildMenu();
    QMenu *buildContextMenu(const QJsonObject &theme);
    void showMenu(const QPoint &anchor);
    void showContextMenu(const QPoint &anchor);
    void showVolumePopup(const QPoint &anchor);
    QPoint cursorAnchor() const;
    void handleScroll(int delta, Qt::Orientation orientation);
    void syncMuteUi();
    void showVolumeOsd();
    void queryNotificationCaps();
    void notifySong(const QString &station, const QString &body);
    void updateIcon();
    QString findIconPath(const QString &iconName) const;

    QString loadStyle();
    void saveStyle(const QString &styleName);
};
