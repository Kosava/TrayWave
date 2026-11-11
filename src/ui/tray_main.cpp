#include "tray_main.h"
#include "sni_item.h"
#include "mpris_service.h"
#include "menu_positioning.h"
#include "layer_popup.h"
#include "icons.h"
#include "core/text_sanitize.h"
#include "dialogs/style_settings_dialog.h"
#include "dialogs/about_dialog.h"
#include <QApplication>
#include <QCursor>
#include <QScreen>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QWheelEvent>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcTray, "traywave.tray")

TrayWave::TrayWave(QObject *parent)
    : QObject(parent)
{
    m_popup = new VolumePopup(&m_engine);
    m_menuBuilder = new MenuBuilder(this, this);

    m_currentStyle = loadStyle();

    setupTrayBackend();

    // Callbacks
    m_engine.onIconChanged([this]() {
        updateIcon();
        syncMuteUi();     // play() moze da ukine mute
        updateTooltip();
    });
    m_engine.onStationChanged([this]() {
        // Nema vise rebuild-a celog menija na svaki play/stop — dovoljan je header
        m_nowPlayingArtist = m_engine.currentArtist;
        m_nowPlayingTitle = m_engine.currentSong;
        m_menuBuilder->updateHeader(m_engine.currentStation, m_nowPlayingArtist, m_nowPlayingTitle);
        updateTooltip();
    });
    m_engine.onVolumeChanged([this](int) { updateTooltip(); });

    connect(&m_engine, &AudioEngine::metadataChanged, this, &TrayWave::onMetadataChanged);
    connect(&m_engine, &AudioEngine::sleepTimerChanged, this, &TrayWave::onSleepTimerChanged);
    connect(&m_engine, &AudioEngine::playbackError, this, &TrayWave::onPlaybackError);
    connect(&m_engine, &AudioEngine::connectionStateChanged, this, &TrayWave::updateTooltip);
    connect(&m_stationsManager, &StationsManager::stationsChanged, this, &TrayWave::rebuildMenu);

    updateIcon();
    rebuildMenu();
    updateTooltip();

    queryNotificationCaps();
    m_songNotifyPending.setSingleShot(true);
    connect(&m_songNotifyPending, &QTimer::timeout, this, [this]() {
        if (m_engine.currentStation.isEmpty() || m_pendingSongBody.isEmpty())
            return;   // u medjuvremenu zaustavljeno
        m_songNotifyClock.restart();
        showNotification(m_pendingSongTitle, m_pendingSongBody, 4000);
    });

    m_statusTimer.setInterval(5000);
    connect(&m_statusTimer, &QTimer::timeout, this, &TrayWave::updateTooltip);
    m_statusTimer.start();

    if (m_qtTray)
        m_qtTray->show();

    // MPRIS: medijski tasteri, Plasma media widget, zakljucani ekran...
    m_mpris = new MprisService(this, this);
    if (!m_mpris->registerService()) {
        delete m_mpris;
        m_mpris = nullptr;
    }

    // Nastavi poslednju stanicu ako je svirala kad je app ugasen.
    // Kratko kasnjenje: pri autostartu mreza cesto jos nije spremna
    // (a ako i tada nije, retry logika u AudioEngine-u to pokriva).
    auto *cfg = m_engine.config();
    if (cfg->get("resume_last_station", true).toBool()
        && cfg->get("was_playing", false).toBool()
        && m_engine.hasLastStation()) {
        QTimer::singleShot(1500, this, [this]() {
            if (m_engine.currentStation.isEmpty())
                m_engine.playLast();
        });
    }
}

TrayWave::~TrayWave()
{
    // Redosled je bitan: AudioEngine se unistava POSLE stringova i ostalih
    // clanova ove klase. Bez ovoga ~AudioEngine -> stop() -> callback ->
    // rebuildMenu() nad vec unistenim clanovima (UB / crash na izlazu).
    m_engine.clearCallbacks();
    disconnect(&m_engine, nullptr, this, nullptr);
    disconnect(&m_stationsManager, nullptr, this, nullptr);
    m_statusTimer.stop();

    delete m_mpris;
    m_mpris = nullptr;
    m_engine.stopForShutdown();   // ne brise "was_playing" -> nastavak pri sledecem startu

    delete m_qtTray;
    m_qtTray = nullptr;
    delete m_sni;
    m_sni = nullptr;
    delete m_popup;
    delete m_contextMenu;
    delete m_menu;
}

// ============ Tray backend ============

void TrayWave::setupTrayBackend()
{
    if (qEnvironmentVariableIsEmpty("TRAYWAVE_NO_SNI") && SniItem::isHostAvailable()) {
        m_sni = new SniItem(this);
        if (m_sni->registerItem()) {
            connect(m_sni, &SniItem::activated, this, [this](const QPoint &p) { showMenu(p); });
            connect(m_sni, &SniItem::contextMenuRequested, this, [this](const QPoint &p) { showContextMenu(p); });
            connect(m_sni, &SniItem::secondaryActivated, this, [this](const QPoint &p) { showVolumePopup(p); });
            connect(m_sni, &SniItem::scrolled, this, &TrayWave::handleScroll);
            qCInfo(lcTray) << "Using StatusNotifierItem backend (scroll supported)";
            return;
        }
        delete m_sni;
        m_sni = nullptr;
    }

    qCInfo(lcTray) << "Using QSystemTrayIcon fallback backend";
    m_qtTray = new QSystemTrayIcon(this);
    connect(m_qtTray, &QSystemTrayIcon::activated, this, &TrayWave::onTrayActivated);
    // XEmbed tray ikonica (bez SNI) prosledjuje QWheelEvent samom QSystemTrayIcon objektu
    m_qtTray->installEventFilter(this);
}

void TrayWave::setTrayIcon(const QIcon &icon)
{
    if (m_sni)
        m_sni->setIcon(icon);
    else if (m_qtTray)
        m_qtTray->setIcon(icon);
}

void TrayWave::setTrayToolTip(const QStringList &lines)
{
    if (m_sni) {
        // Telo SNI tooltip-a: Plasma ga prikazuje kao HTML (<br/>), a GTK paneli
        // (sfwbar, waybar...) kao Pango markup, koji ne zna <br> pa ceo tooltip
        // pukne. Escape je potreban u oba slucaja (stanica "Rock & Roll").
        static const bool htmlHost =
            qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains(QLatin1String("KDE"), Qt::CaseInsensitive);
        QStringList escaped;
        for (const auto &l : lines)
            escaped << l.toHtmlEscaped();
        m_sni->setToolTip(QStringLiteral("TrayWave"),
                          escaped.join(htmlHost ? QStringLiteral("<br/>") : QStringLiteral("\n")));
    } else if (m_qtTray) {
        m_qtTray->setToolTip(TextSanitize::richSafe(QStringLiteral("TrayWave\n") + lines.join(QLatin1Char('\n'))));
    }
}

void TrayWave::queryNotificationCaps()
{
    // Ako server podrzava "body-markup", telo se tumaci kao HTML podskup
    // (linkovi, slike) -> tekst sa stanice tada mora biti escape-ovan
    auto msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.Notifications"),
        QStringLiteral("/org/freedesktop/Notifications"),
        QStringLiteral("org.freedesktop.Notifications"),
        QStringLiteral("GetCapabilities"));
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<QStringList> reply = *w;
        if (reply.isValid())
            m_notifyBodyMarkup = reply.value().contains(QStringLiteral("body-markup"));
        w->deleteLater();
    });
}

void TrayWave::showNotification(const QString &title, const QString &text, int msecs)
{
    if (m_qtTray) {
        // Qt-ov balon (bez SNI) prepoznaje rich text -> prikazi doslovno
        m_qtTray->showMessage(title, TextSanitize::richSafe(text), QSystemTrayIcon::Information, msecs);
        return;
    }

    // SNI rezim: org.freedesktop.Notifications direktno (isto sto Qt radi interno)
    auto msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.Notifications"),
        QStringLiteral("/org/freedesktop/Notifications"),
        QStringLiteral("org.freedesktop.Notifications"),
        QStringLiteral("Notify"));

    QVariantMap hints;
    hints.insert(QStringLiteral("desktop-entry"), QStringLiteral("traywave"));
    hints.insert(QStringLiteral("transient"), true);

    msg << QStringLiteral("TrayWave")        // app_name
        << m_notifyId                        // replaces_id -> nova zamenjuje staru
        << QStringLiteral("audio-radio")     // app_icon
        << title                             // summary je po specifikaciji obican tekst
        << (m_notifyBodyMarkup ? TextSanitize::markupEscape(text) : text)
        << QStringList()                     // actions
        << hints
        << qint32(msecs);

    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<quint32> reply = *w;
        if (reply.isValid())
            m_notifyId = reply.value();
        w->deleteLater();
    });
}

void TrayWave::notifySong(const QString &station, const QString &body)
{
    // Stanica koja menja naslov svakih par stotina ms ne sme da zatrpa ekran:
    // najvise jedno obavestenje na 5 s, a poslednja pesma se prikaze posle pauze
    constexpr int kCooldownMs = 5000;
    m_pendingSongTitle = station;
    m_pendingSongBody = body;
    if (!m_songNotifyClock.isValid() || m_songNotifyClock.elapsed() >= kCooldownMs) {
        m_songNotifyPending.stop();
        m_songNotifyClock.restart();
        showNotification(station, body, 4000);
    } else if (!m_songNotifyPending.isActive()) {
        m_songNotifyPending.start(int(kCooldownMs - m_songNotifyClock.elapsed()));
    }
}

// ============ Configuration ============

QString TrayWave::loadStyle()
{
    // Stil sada stoji u ~/.config/traywave/config.json (kljuc "style").
    // Jednokratna migracija iz starog ~/.traywave_style.json:
    auto *cfg = m_engine.config();
    if (!cfg->contains("style")) {
        const QString legacy = QDir::homePath() + "/.traywave_style.json";
        QFile file(legacy);
        if (file.open(QIODevice::ReadOnly)) {
            const auto doc = QJsonDocument::fromJson(file.readAll());
            file.close();
            const QString style = doc.object().value("style").toString();
            if (!style.isEmpty()) {
                cfg->set("style", style);
                QFile::remove(legacy);
                qCInfo(lcTray) << "Migrated style from" << legacy;
            }
        }
    }
    return cfg->get("style", QStringLiteral("teal")).toString();
}

void TrayWave::saveStyle(const QString &styleName)
{
    m_engine.config()->set("style", styleName);
}

// ============ Menu Management ============

void TrayWave::rebuildMenu()
{
    if (m_rebuildingMenu) return;
    m_rebuildingMenu = true;
    doRebuildMenu();
    m_rebuildingMenu = false;
}

void TrayWave::doRebuildMenu()
{
    qCDebug(lcTray) << "Rebuilding menu with style:" << m_currentStyle;

    if (m_menu) {
        // Samo deleteLater — clear() bi odmah obrisao akcije, a rebuild moze
        // biti pozvan dok je neka od njih jos u triggered() handleru.
        m_menu->hide();
        m_menu->deleteLater();
        m_menu = nullptr;
    }
    m_muteAction = nullptr;

    m_menu = m_menuBuilder->buildMenu(m_currentStyle);

    QJsonObject theme = m_menuBuilder->styleManager()->getTheme(m_currentStyle);
    m_popup->applyTheme(theme);

    // Context meni: stari se brise (ranije je curio na svaki rebuild)
    QMenu *oldContext = m_contextMenu;
    m_contextMenu = buildContextMenu(theme);
    if (m_qtTray)
        m_qtTray->setContextMenu(m_contextMenu);
    if (oldContext) {
        oldContext->hide();
        oldContext->deleteLater();
    }
}

QMenu *TrayWave::buildContextMenu(const QJsonObject &theme)
{
    auto *menu = new QMenu;
    menu->setWindowFlags(Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
    menu->setAttribute(Qt::WA_TranslucentBackground);
    menu->setStyleSheet(m_menuBuilder->styleManager()->generateMenuCss(theme));

    constexpr int SZ = MenuBuilder::ICON_SIZE;

    auto *stopAction = menu->addAction(Icons::getIcon("stop", SZ), "Stop");
    stopAction->setIconVisibleInMenu(true);
    connect(stopAction, &QAction::triggered, &m_engine, &AudioEngine::stop);

    m_ctxMuteAction = menu->addAction(QString());
    m_ctxMuteAction->setIconVisibleInMenu(true);
    connect(m_ctxMuteAction, &QAction::triggered, this, &TrayWave::toggleMute);

    menu->addSeparator();

    auto *quitAction = menu->addAction(Icons::getIcon("power", SZ), "Quit");
    quitAction->setIconVisibleInMenu(true);
    connect(quitAction, &QAction::triggered, this, &TrayWave::quit);

    connect(menu, &QObject::destroyed, this, [this, menu]() {
        if (m_contextMenu == menu) {
            m_contextMenu = nullptr;
            m_ctxMuteAction = nullptr;
        }
    });

    syncMuteUi();
    return menu;
}

void TrayWave::syncMuteUi()
{
    const bool muted = m_engine.isMuted();
    m_menuBuilder->updateMuteAction(muted);
    if (m_ctxMuteAction) {
        m_ctxMuteAction->setText(muted ? "Unmute" : "Mute");
        m_ctxMuteAction->setIcon(Icons::getIcon(muted ? "volume" : "mute", MenuBuilder::ICON_SIZE));
    }
}

void TrayWave::changeMenuStyle(const QString &styleName, bool notify)
{
    if (styleName == m_currentStyle) return;

    qCDebug(lcTray) << "Changing style:" << m_currentStyle << "->" << styleName;
    m_currentStyle = styleName;
    saveStyle(styleName);

    const bool menuWasVisible = m_menu && m_menu->isVisible();
    rebuildMenu();

    if (notify) {
        QString displayName = m_menuBuilder->styleManager()->getThemeDisplayName(styleName);
        showNotification("Style Changed", QStringLiteral("✓ ") + displayName, 1000);
    }

    if (menuWasVisible) {
        QTimer::singleShot(100, this, [this]() {
            if (LayerPopup::isAvailable())
                LayerPopup::showAgain(m_menu);   // isto mesto, uz tray ikonu
            else
                showMenu(QCursor::pos());
        });
    }
}

// ============ Icon Management ============

QString TrayWave::findIconPath(const QString &iconName) const
{
    const QString appDir = QCoreApplication::applicationDirPath();
    QStringList paths = {
        QStringLiteral(":/icons/") + iconName,
        QDir(appDir).filePath("../resources/icons/" + iconName),
        QDir(appDir).filePath("../../resources/icons/" + iconName),
        QDir(appDir).filePath("resources/icons/" + iconName),
        QDir(appDir).filePath("../share/traywave/icons/" + iconName),
        QDir::homePath() + "/.local/share/traywave/icons/" + iconName,
        QStringLiteral("/usr/share/traywave/icons/") + iconName,
        QStringLiteral("/usr/local/share/traywave/icons/") + iconName,
    };

    for (const auto &p : paths) {
        if (QFile::exists(p))
            return p;
    }
    return {};
}

void TrayWave::updateIcon()
{
    QString iconName, fallback;

    if (m_engine.isMuted()) {
        iconName = "traywave-muted.png";
        fallback = "audio-volume-muted";
    } else if (m_engine.isPlaying()) {
        iconName = "traywave-playing.png";
        fallback = "audio-radio";
    } else {
        iconName = "traywave-stopped.png";
        fallback = "audio-card";
    }

    for (const QString &name : {iconName, QString(iconName).replace(".png", ".svg")}) {
        const QString path = findIconPath(name);
        if (!path.isEmpty()) {
            QIcon icon(path);
            if (!icon.isNull()) {
                setTrayIcon(icon);
                return;
            }
        }
    }

    QIcon fallbackIcon = QIcon::fromTheme(fallback, QIcon::fromTheme("audio-radio"));
    if (fallbackIcon.isNull())
        fallbackIcon = Icons::getIcon("radio", 64);
    setTrayIcon(fallbackIcon);
}

// ============ Menu Display ============

QPoint TrayWave::cursorAnchor() const
{
    // Na Wayland-u QCursor::pos() ne zna gde je kursor van nasih prozora;
    // tamo poziciju odredjuje LayerPopup
    return LayerPopup::isAvailable() ? QPoint() : QCursor::pos();
}

void TrayWave::showMenu(const QPoint &anchor)
{
    if (!m_menu) return;
    if (LayerPopup::isAvailable()) {
        LayerPopup::toggle(m_menu, anchor);
        return;
    }
    if (m_menu->isVisible()) {
        m_menu->close();
        return;
    }

    m_menu->adjustSize();
    int menuHeight = m_menu->sizeHint().height();
    QPoint position = MenuPositioner::calculatePosition(anchor, menuHeight, MenuBuilder::MENU_WIDTH);
    m_menu->popup(position);
}

void TrayWave::showContextMenu(const QPoint &anchor)
{
    if (!m_contextMenu) return;
    if (LayerPopup::isAvailable()) {
        LayerPopup::toggle(m_contextMenu, anchor);
        return;
    }
    m_contextMenu->adjustSize();
    const QSize hint = m_contextMenu->sizeHint();
    m_contextMenu->popup(MenuPositioner::calculatePosition(anchor, hint.height(), hint.width()));
}

void TrayWave::showVolumePopup(const QPoint &anchor)
{
    if (LayerPopup::isAvailable())
        LayerPopup::toggle(m_popup, anchor);
    else if (anchor.isNull())
        m_popup->showAtCursor();
    else
        m_popup->showAt(anchor);
}

// ============ Event Handlers ============

void TrayWave::onTrayActivated(QSystemTrayIcon::ActivationReason reason)
{
    switch (reason) {
    case QSystemTrayIcon::Trigger:
        showMenu(cursorAnchor());
        break;
    case QSystemTrayIcon::DoubleClick:
    case QSystemTrayIcon::MiddleClick:
        showVolumePopup(cursorAnchor());
        break;
    default:
        break;
    }
}

void TrayWave::handleScroll(int delta, Qt::Orientation orientation)
{
    if (orientation != Qt::Vertical || delta == 0)
        return;

    // Touchpad salje puno malih dogadjaja — ogranici na jedan korak / 40 ms
    if (m_scrollThrottle.isValid() && m_scrollThrottle.elapsed() < 40)
        return;
    m_scrollThrottle.restart();

    if (m_engine.isMuted() && delta > 0)
        toggleMute();   // skrol nagore ukida mute

    m_engine.changeVolume(delta > 0 ? 5 : -5);
    // tooltip se osvezava kroz onVolumeChanged callback; Plasma ga
    // prikazuje uzivo ako je kursor iznad ikonice
}

bool TrayWave::eventFilter(QObject *obj, QEvent *event)
{
    if (obj == m_qtTray && event->type() == QEvent::Wheel) {
        auto *we = static_cast<QWheelEvent *>(event);
        const QPoint d = we->angleDelta();
        if (d.y() != 0)
            handleScroll(d.y(), Qt::Vertical);
        else
            handleScroll(d.x(), Qt::Horizontal);
        return true;
    }
    return QObject::eventFilter(obj, event);
}

void TrayWave::onMetadataChanged(const QString &artist, const QString &title)
{
    m_nowPlayingArtist = artist;
    m_nowPlayingTitle = title;
    updateTooltip();
    m_menuBuilder->updateHeader(m_engine.currentStation, artist, title);

    // Obavestenje o pesmi (About ga je obecavao, ali nikad nije bilo implementirano)
    if (!title.isEmpty() && !m_engine.currentStation.isEmpty() && m_engine.getShowSongInfo()) {
        const QString body = artist.isEmpty()
            ? title
            : artist + QStringLiteral(" \u2014 ") + title;
        notifySong(m_engine.currentStation, QStringLiteral("\u266A ") + body);
    }
}

void TrayWave::onPlaybackError(const QString &station, const QString &message)
{
    // Ranije: los stream je tiho "svirao" tisinu, bez ikakve poruke
    showNotification(QStringLiteral("Playback failed"),
                     station + QStringLiteral("\n") + message, 5000);
}

void TrayWave::onSleepTimerChanged(bool isActive, int minutesLeft)
{
    m_sleepTimerActive = isActive;
    m_sleepMinutesLeft = minutesLeft;
    updateTooltip();
}

// ============ UI Actions ============

void TrayWave::openSettings()
{
    if (m_menu && m_menu->isVisible())
        m_menu->close();

    // Odlozeno: akcija iz menija koja nas je pozvala mora prvo da zavrsi
    // svoj triggered(), jer rebuild tokom exec()-a brise taj meni.
    QTimer::singleShot(0, this, [this]() {
        static bool s_open = false;
        if (s_open) return;
        s_open = true;
        StyleSettingsDialog dialog(&m_stationsManager, this);
        dialog.exec();
        s_open = false;
    });
}

void TrayWave::openAbout()
{
    // Bez parent-a: ranije je parent bio m_menu, koji rebuild moze da obrise
    // dok je dijalog otvoren (npr. kad istekne sleep timer) -> crash.
    QTimer::singleShot(0, this, []() {
        static bool s_open = false;
        if (s_open) return;
        s_open = true;
        AboutDialog dialog(nullptr);
        dialog.exec();
        s_open = false;
    });
}

void TrayWave::setSleepTimer(int minutes)
{
    m_engine.setSleepTimer(minutes, false);
    showNotification("Sleep Timer",
                     QStringLiteral("⏰ Radio will stop in %1 minutes").arg(minutes));
}

void TrayWave::cancelSleepTimer()
{
    m_engine.cancelSleepTimer();
    showNotification("Sleep Timer", QStringLiteral("❌ Sleep timer cancelled"));
}

void TrayWave::toggleMute()
{
    m_engine.toggleMute();   // -> onIconChanged -> updateIcon + syncMuteUi + tooltip
}

void TrayWave::updateTooltip()
{
    QStringList lines;
    if (!m_engine.currentStation.isEmpty()) {
        lines << (m_engine.isReconnecting() ? QStringLiteral("Reconnecting: ")
                                            : QStringLiteral("Playing: ")) + m_engine.currentStation;
        if (!m_nowPlayingTitle.isEmpty()) {
            lines << (m_nowPlayingArtist.isEmpty()
                          ? m_nowPlayingTitle
                          : m_nowPlayingArtist + QStringLiteral(" - ") + m_nowPlayingTitle);
        }
    } else {
        lines << QStringLiteral("Stopped");
    }

    if (m_sleepTimerActive && m_sleepMinutesLeft > 0)
        lines << QStringLiteral("⏰ Sleep timer: ") + QString::number(m_sleepMinutesLeft) + QStringLiteral(" min left");

    // Bez ulancanog .arg(): naslov pesme sa "%2" bi bio zamenjen
    lines << QStringLiteral("Volume: ") + QString::number(m_engine.getVolume()) + QLatin1Char('%')
                 + (m_engine.isMuted() ? QStringLiteral(" (Muted)") : QString());

    setTrayToolTip(lines);
}

void TrayWave::quit()
{
    m_engine.stopForShutdown();
    QApplication::quit();
}

// ============ Kontrole (MPRIS / CLI) ============

bool TrayWave::hasStations() const
{
    for (const auto &list : m_stationsManager.stations)
        if (!list.isEmpty())
            return true;
    return false;
}

QString TrayWave::stationIconPath() const
{
    return findIconPath(QStringLiteral("traywave-playing.png"));
}

void TrayWave::togglePlayback()
{
    if (!m_engine.currentStation.isEmpty()) {
        m_engine.stop();
        return;
    }
    if (!m_engine.playLast())
        playAdjacentStation(+1);   // nema poslednje -> prva stanica
}

void TrayWave::playAdjacentStation(int direction)
{
    const auto &all = m_stationsManager.stations;
    QString url = m_engine.currentUrl;
    if (url.isEmpty())
        url = m_engine.getLastStation().value("url").toString();

    // Krecemo se unutar kategorije (zanra) trenutne stanice, sa wrap-around-om
    for (auto it = all.cbegin(); it != all.cend(); ++it) {
        const StationList &list = it.value();
        for (int i = 0; i < list.size(); ++i) {
            if (list[i].second == url) {
                const int n = list.size();
                const Station &next = list[((i + direction) % n + n) % n];
                m_engine.play(next.second, next.first);
                return;
            }
        }
    }
    // Trenutna stanica nije u listi (npr. preview iz pretrage) -> prva dostupna
    for (const auto &list : all) {
        if (!list.isEmpty()) {
            m_engine.play(list.first().second, list.first().first);
            return;
        }
    }
}

void TrayWave::showVolumeOsd()
{
    // Za CLI/precice nema hover tooltip-a, pa je kratko obavestenje jedini feedback
    const QString text = m_engine.isMuted()
        ? QStringLiteral("Muted")
        : QStringLiteral("Volume: ") + QString::number(m_engine.getVolume()) + QLatin1Char('%');
    showNotification(QStringLiteral("TrayWave"), text, 1200);
}

void TrayWave::handleCommand(const QString &command)
{
    qCDebug(lcTray) << "Command:" << command;
    if (command == QLatin1String("toggle")) {
        togglePlayback();
    } else if (command == QLatin1String("play")) {
        if (m_engine.currentStation.isEmpty())
            togglePlayback();
    } else if (command == QLatin1String("stop")) {
        m_engine.stop();
    } else if (command == QLatin1String("next")) {
        playAdjacentStation(+1);
    } else if (command == QLatin1String("previous")) {
        playAdjacentStation(-1);
    } else if (command == QLatin1String("mute")) {
        toggleMute();
        showVolumeOsd();
    } else if (command == QLatin1String("volume-up")) {
        if (m_engine.isMuted()) toggleMute();
        m_engine.changeVolume(+5);
        showVolumeOsd();
    } else if (command == QLatin1String("volume-down")) {
        m_engine.changeVolume(-5);
        showVolumeOsd();
    } else if (command == QLatin1String("menu")) {
        showMenu(cursorAnchor());
    } else if (command == QLatin1String("settings")) {
        openSettings();
    } else if (command == QLatin1String("quit")) {
        quit();
    } else if (command == QLatin1String("activate")) {   // korisnik je ponovo pokrenuo app
        showNotification(QStringLiteral("TrayWave"),
                         QStringLiteral("Already running \u2014 use the tray icon"), 2500);
    } else {
        qCWarning(lcTray) << "Ignoring unknown command" << command.left(40);
    }
}
