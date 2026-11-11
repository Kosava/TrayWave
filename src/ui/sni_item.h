#pragma once
// Minimalna implementacija org.kde.StatusNotifierItem preko QtDBus-a.
//
// Zasto ne QSystemTrayIcon: Qt-ov SNI adapter (QStatusNotifierItemAdaptor)
// prima Scroll() od panela ali ga namerno ignorise — zato skrol po tray
// ikoni nikad ne stize do aplikacije. Ovde Scroll() emitujemo kao signal.
//
// Radi sa: KDE Plasma, GNOME (AppIndicator ekstenzija), XFCE (SNI plugin),
// LXQt, waybar, itd. Ako nema StatusNotifierWatcher-a, TrayWave pada
// nazad na QSystemTrayIcon.

#include <QObject>
#include <QIcon>
#include <QPoint>
#include <QList>
#include <QByteArray>
#include <QDBusArgument>
#include <QDBusAbstractAdaptor>
#include <QDBusObjectPath>
#include <QTimer>

struct SniIconPixmap {
    int width = 0;
    int height = 0;
    QByteArray bytes;   // ARGB32, network byte order
};
using SniIconPixmapList = QList<SniIconPixmap>;

struct SniToolTip {
    QString iconName;
    SniIconPixmapList iconPixmap;
    QString title;
    QString description;
};

Q_DECLARE_METATYPE(SniIconPixmap)
Q_DECLARE_METATYPE(SniToolTip)

QDBusArgument &operator<<(QDBusArgument &arg, const SniIconPixmap &p);
const QDBusArgument &operator>>(const QDBusArgument &arg, SniIconPixmap &p);
QDBusArgument &operator<<(QDBusArgument &arg, const SniToolTip &t);
const QDBusArgument &operator>>(const QDBusArgument &arg, SniToolTip &t);

class SniAdaptor;
class QDBusServiceWatcher;

class SniItem : public QObject
{
    Q_OBJECT
public:
    explicit SniItem(QObject *parent = nullptr);
    ~SniItem() override;

    // Da li panel/host podrzava SNI (postoji org.kde.StatusNotifierWatcher)
    static bool isHostAvailable();

    // Registruje servis na session bus-u i prijavljuje se watcher-u
    bool registerItem();

    void setIcon(const QIcon &icon);
    void setToolTip(const QString &title, const QString &richDescription);

signals:
    void activated(const QPoint &pos);            // levi klik
    void secondaryActivated(const QPoint &pos);   // srednji klik
    void contextMenuRequested(const QPoint &pos); // desni klik
    void scrolled(int delta, Qt::Orientation orientation);   // delta > 0 = nagore

private:
    friend class SniAdaptor;

    SniAdaptor *m_adaptor = nullptr;
    QDBusServiceWatcher *m_watcher = nullptr;
    QString m_service;
    bool m_registered = false;

    SniIconPixmapList m_iconPixmaps;
    SniToolTip m_toolTip;
    QTimer m_toolTipSignal;   // grupise NewToolTip (skrol jacine salje desetine izmena)

    void registerWithWatcher();
    static SniIconPixmapList toPixmaps(const QIcon &icon);
};

// D-Bus interfejs org.kde.StatusNotifierItem (property-ji + metode koje panel zove)
class SniAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierItem")

    Q_PROPERTY(QString Category READ category)
    Q_PROPERTY(QString Id READ id)
    Q_PROPERTY(QString Title READ title)
    Q_PROPERTY(QString Status READ status)
    Q_PROPERTY(int WindowId READ windowId)
    Q_PROPERTY(QString IconThemePath READ emptyString)
    Q_PROPERTY(QString IconName READ emptyString)
    Q_PROPERTY(SniIconPixmapList IconPixmap READ iconPixmap)
    Q_PROPERTY(QString OverlayIconName READ emptyString)
    Q_PROPERTY(SniIconPixmapList OverlayIconPixmap READ emptyPixmaps)
    Q_PROPERTY(QString AttentionIconName READ emptyString)
    Q_PROPERTY(SniIconPixmapList AttentionIconPixmap READ emptyPixmaps)
    Q_PROPERTY(QString AttentionMovieName READ emptyString)
    Q_PROPERTY(SniToolTip ToolTip READ toolTip)
    Q_PROPERTY(bool ItemIsMenu READ itemIsMenu)
    // Namerno BEZ "Menu" property-ja (DBusMenu). Ranije je bio "/NO_DBUSMENU":
    // Plasma to prepoznaje, ali sfwbar i neki drugi paneli ga shvate kao pravu
    // putanju, traze meni sa nje i nikad ne pozovu ContextMenu() -> desni klik
    // nije radio nista. Bez property-ja svi paneli zovu ContextMenu(x, y).

public:
    explicit SniAdaptor(SniItem *item);

    QString category() const { return QStringLiteral("ApplicationStatus"); }
    QString id() const { return QStringLiteral("traywave"); }
    QString title() const { return QStringLiteral("TrayWave"); }
    QString status() const { return QStringLiteral("Active"); }
    int windowId() const { return 0; }
    QString emptyString() const { return {}; }
    SniIconPixmapList iconPixmap() const;
    SniIconPixmapList emptyPixmaps() const { return {}; }
    SniToolTip toolTip() const;
    bool itemIsMenu() const { return false; }  // levi klik -> Activate, ne meni

public slots:
    void ContextMenu(int x, int y);
    void Activate(int x, int y);
    void SecondaryActivate(int x, int y);
    void Scroll(int delta, const QString &orientation);

signals:
    void NewTitle();
    void NewIcon();
    void NewAttentionIcon();
    void NewOverlayIcon();
    void NewToolTip();
    void NewStatus(const QString &status);

private:
    SniItem *m_item;
};
