#include "menu_builder.h"
#include "tray_main.h"
#include "icons.h"
#include <QWidgetAction>
#include <QRegularExpression>
#include <QLoggingCategory>
#include <algorithm>

Q_LOGGING_CATEGORY(lcMenu, "traywave.menu")

MenuBuilder::MenuBuilder(TrayWave *tray, QObject *parent)
    : QObject(parent), m_tray(tray)
{
}

void MenuBuilder::applyMenuFix(QMenu *menu)
{
    menu->setWindowFlags(Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
    menu->setAttribute(Qt::WA_TranslucentBackground);
    menu->setContentsMargins(0, 0, 0, 0);
}

QAction *MenuBuilder::addAction(QMenu *menu, const QString &text,
                                const std::function<void()> &callback,
                                const QString &iconName)
{
    auto *action = menu->addAction(text);
    connect(action, &QAction::triggered, this, callback);
    if (!iconName.isEmpty()) {
        action->setIcon(Icons::getIcon(iconName, ICON_SIZE));
        action->setIconVisibleInMenu(true);
    } else {
        action->setIconVisibleInMenu(false);
    }
    return action;
}

QString MenuBuilder::getMenuCss(const QJsonObject &theme)
{
    return m_styleManager.generateMenuCss(theme);
}

QString MenuBuilder::stripEmojiPrefix(const QString &text)
{
    // PCRE2 NE podrzava \U0001F000 (regex je bio nevalidan i nista nije
    // skidao). Ispravna sintaksa za code point-e je \x{...}.
    static const QRegularExpression rx(QStringLiteral(
        "^[\\x{1F000}-\\x{1FFFF}\\x{2600}-\\x{27BF}\\x{2B00}-\\x{2BFF}"
        "\\x{FE0F}\\x{20E3}\\x{200D}]+\\s*"));
    Q_ASSERT(rx.isValid());
    QString stripped = text;
    stripped.remove(rx);
    stripped = stripped.trimmed();
    return stripped.isEmpty() ? text : stripped;
}

QMenu *MenuBuilder::buildMenu(const QString &currentStyle)
{
    auto *menu = new QMenu();
    applyMenuFix(menu);
    menu->setFixedWidth(MENU_WIDTH);

    QJsonObject theme = m_styleManager.getTheme(currentStyle);
    menu->setStyleSheet(getMenuCss(theme));

    addHeader(menu, theme);
    menu->addSeparator();

    addStationsSubmenu(menu, theme);
    menu->addSeparator();

    addStyleSubmenu(menu, theme, currentStyle);
    addSleepTimerSubmenu(menu, theme);
    menu->addSeparator();

    addSettings(menu);
    menu->addSeparator();

    addControls(menu);
    menu->addSeparator();

    addAbout(menu);
    menu->addSeparator();

    addQuit(menu);

    return menu;
}

void MenuBuilder::addHeader(QMenu *menu, const QJsonObject &theme)
{
    m_menuHeader = new MenuHeader();

    auto headerCfg = theme.value("header").toObject();
    auto itemCfg = theme.value("item").toObject();

    m_menuHeader->applyTheme(
        headerCfg.value("background").toString("transparent"),
        headerCfg.value("text_color").toString(),
        headerCfg.value("padding").toString("14px 16px"),
        headerCfg.value("border_radius").toString("0px"),
        headerCfg.value("border_bottom").toString(),
        itemCfg.value("color").toString("palette(text)")
    );

    m_menuHeader->updateContent(
        m_tray->engine()->currentStation,
        m_tray->nowPlayingArtist(),
        m_tray->nowPlayingTitle()
    );

    auto *headerAction = new QWidgetAction(menu);
    headerAction->setDefaultWidget(m_menuHeader);
    menu->addAction(headerAction);
}

void MenuBuilder::addStationsSubmenu(QMenu *menu, const QJsonObject &theme)
{
    auto *stationsMenu = new QMenu("Stations", menu);
    stationsMenu->setIcon(Icons::getIcon("radio", ICON_SIZE));
    applyMenuFix(stationsMenu);
    stationsMenu->setStyleSheet(getMenuCss(theme));
    stationsMenu->setMinimumWidth(220);

    const auto &stations = m_tray->stationsManager()->stations;
    // Abecedno po vidljivom imenu (QMap sortira po emoji kodu: ❄️ pa 🇷🇸 pa 🌀...)
    QStringList categories = stations.keys();
    std::sort(categories.begin(), categories.end(), [](const QString &a, const QString &b) {
        return QString::compare(stripEmojiPrefix(a), stripEmojiPrefix(b), Qt::CaseInsensitive) < 0;
    });
    for (const QString &category : categories) {
        const auto &stationList = stations[category];
        if (stationList.isEmpty()) continue;

        QString displayName = stripEmojiPrefix(category);
        if (displayName.length() > 25)
            displayName = displayName.left(24) + QStringLiteral("…");
        displayName.replace(QLatin1Char('&'), QStringLiteral("&&"));   // "News & Talk" (& je precica)

        auto *categoryMenu = new QMenu(displayName, stationsMenu);
        categoryMenu->setIcon(Icons::getCategoryIcon(category, ICON_SIZE));
        applyMenuFix(categoryMenu);
        categoryMenu->setStyleSheet(getMenuCss(theme));
        categoryMenu->setMinimumWidth(220);

        for (const auto &[name, url] : stationList) {
            QString displayStation = name.length() > 40 ? name.left(40) + QStringLiteral("…") : name;
            displayStation.replace(QLatin1Char('&'), QStringLiteral("&&"));
            auto *action = categoryMenu->addAction(displayStation);
            action->setIconVisibleInMenu(false);
            const QString capturedUrl = url;
            const QString capturedName = name;
            connect(action, &QAction::triggered, this, [this, capturedUrl, capturedName]() {
                m_tray->engine()->play(capturedUrl, capturedName);
            });
        }

        stationsMenu->addMenu(categoryMenu);
    }

    menu->addMenu(stationsMenu);
}

void MenuBuilder::addStyleSubmenu(QMenu *menu, const QJsonObject &theme, const QString &currentStyle)
{
    auto *styleMenu = new QMenu("Change Style", menu);
    styleMenu->setIcon(Icons::getIcon("palette", ICON_SIZE));
    applyMenuFix(styleMenu);
    styleMenu->setStyleSheet(getMenuCss(theme));

    for (const auto &styleName : m_styleManager.getThemeNames()) {
        bool isCurrent = (styleName == currentStyle);
        QString displayName = stripEmojiPrefix(m_styleManager.getThemeDisplayName(styleName));
        displayName.replace(QLatin1Char('&'), QStringLiteral("&&"));
        QString actionText = (isCurrent ? QStringLiteral("✓  ") : QString()) + displayName;

        auto *action = styleMenu->addAction(actionText);
        action->setIcon(Icons::getThemeIcon(m_styleManager.getThemeDisplayName(styleName), ICON_SIZE));
        action->setIconVisibleInMenu(true);

        const QString capturedStyle = styleName;
        connect(action, &QAction::triggered, this, [this, capturedStyle]() {
            m_tray->changeMenuStyle(capturedStyle);
        });
    }

    menu->addMenu(styleMenu);
}

void MenuBuilder::addSleepTimerSubmenu(QMenu *menu, const QJsonObject &theme)
{
    auto *sleepMenu = new QMenu("Sleep Timer", menu);
    sleepMenu->setIcon(Icons::getIcon("sleep", ICON_SIZE));
    applyMenuFix(sleepMenu);
    sleepMenu->setStyleSheet(getMenuCss(theme));

    for (int minutes : {15, 30, 45, 60}) {
        auto *action = sleepMenu->addAction(QStringLiteral("%1 minutes").arg(minutes));
        action->setIconVisibleInMenu(false);
        connect(action, &QAction::triggered, this, [this, minutes]() {
            m_tray->setSleepTimer(minutes);
        });
    }

    sleepMenu->addSeparator();
    addAction(sleepMenu, "Cancel Sleep Timer", [this]() { m_tray->cancelSleepTimer(); }, "cancel");

    menu->addMenu(sleepMenu);
}

void MenuBuilder::addSettings(QMenu *menu)
{
    addAction(menu, "Settings", [this]() { m_tray->openSettings(); }, "settings");
}

void MenuBuilder::addControls(QMenu *menu)
{
    addAction(menu, "Stop", [this]() { m_tray->engine()->stop(); }, "stop");

    // Tekst/ikonica prema STVARNOM stanju (ranije je uvek pisalo "Mute",
    // cak i kad je app krenuo utisan iz config-a)
    const bool muted = m_tray->engine()->isMuted();
    auto *muteAction = addAction(menu, muted ? "Unmute" : "Mute",
                                 [this]() { m_tray->toggleMute(); },
                                 muted ? "volume" : "mute");
    m_tray->setMuteAction(muteAction);
}

void MenuBuilder::addAbout(QMenu *menu)
{
    addAction(menu, "About", [this]() { m_tray->openAbout(); }, "about");
}

void MenuBuilder::addQuit(QMenu *menu)
{
    addAction(menu, "Quit", [this]() { m_tray->quit(); }, "power");
}

void MenuBuilder::updateHeader(const QString &station, const QString &artist, const QString &title)
{
    if (m_menuHeader)
        m_menuHeader->updateContent(station, artist, title);
}

void MenuBuilder::updateMuteAction(bool isMuted)
{
    if (auto *muteAction = m_tray->muteAction()) {
        muteAction->setText(isMuted ? "Unmute" : "Mute");
        muteAction->setIcon(Icons::getIcon(isMuted ? "volume" : "mute", ICON_SIZE));
    }
}
