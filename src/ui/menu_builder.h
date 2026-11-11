#pragma once
#include <QObject>
#include <QMenu>
#include <QPointer>
#include <functional>
#include "widgets/menu_header.h"
#include "styles/style_manager.h"

class TrayWave;

class MenuBuilder : public QObject
{
    Q_OBJECT
public:
    explicit MenuBuilder(TrayWave *tray, QObject *parent = nullptr);

    QMenu *buildMenu(const QString &currentStyle);
    void updateHeader(const QString &station = {},
                      const QString &artist = {},
                      const QString &title = {});
    void updateMuteAction(bool isMuted);

    MenuHeader *menuHeader() const { return m_menuHeader; }
    StyleManager *styleManager() { return &m_styleManager; }
    const StyleManager *styleManager() const { return &m_styleManager; }

    static constexpr int MENU_WIDTH = 280;
    static constexpr int ICON_SIZE = 18;

    static QString stripEmojiPrefix(const QString &text);

private:
    TrayWave *m_tray;
    StyleManager m_styleManager;
    QPointer<MenuHeader> m_menuHeader;

    void applyMenuFix(QMenu *menu);
    QAction *addAction(QMenu *menu, const QString &text,
                       const std::function<void()> &callback,
                       const QString &iconName = {});
    QString getMenuCss(const QJsonObject &theme);

    void addHeader(QMenu *menu, const QJsonObject &theme);
    void addStationsSubmenu(QMenu *menu, const QJsonObject &theme);
    void addStyleSubmenu(QMenu *menu, const QJsonObject &theme, const QString &currentStyle);
    void addSleepTimerSubmenu(QMenu *menu, const QJsonObject &theme);
    void addSettings(QMenu *menu);
    void addControls(QMenu *menu);
    void addAbout(QMenu *menu);
    void addQuit(QMenu *menu);
};
