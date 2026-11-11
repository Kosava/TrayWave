#include "sni_item.h"
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusServiceWatcher>
#include <QImage>
#include <QtEndian>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcSni, "traywave.sni")

static const QString kWatcherService = QStringLiteral("org.kde.StatusNotifierWatcher");
static const QString kWatcherPath = QStringLiteral("/StatusNotifierWatcher");
static const QString kItemPath = QStringLiteral("/StatusNotifierItem");

// ============ D-Bus marshalling: (iiay) i (sa(iiay)ss) ============

QDBusArgument &operator<<(QDBusArgument &arg, const SniIconPixmap &p)
{
    arg.beginStructure();
    arg << p.width << p.height << p.bytes;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, SniIconPixmap &p)
{
    arg.beginStructure();
    arg >> p.width >> p.height >> p.bytes;
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const SniToolTip &t)
{
    arg.beginStructure();
    arg << t.iconName << t.iconPixmap << t.title << t.description;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, SniToolTip &t)
{
    arg.beginStructure();
    arg >> t.iconName >> t.iconPixmap >> t.title >> t.description;
    arg.endStructure();
    return arg;
}

// ============ Adaptor ============

SniAdaptor::SniAdaptor(SniItem *item)
    : QDBusAbstractAdaptor(item), m_item(item)
{
    setAutoRelaySignals(false);
}

SniIconPixmapList SniAdaptor::iconPixmap() const { return m_item->m_iconPixmaps; }
SniToolTip SniAdaptor::toolTip() const { return m_item->m_toolTip; }

void SniAdaptor::ContextMenu(int x, int y)       { emit m_item->contextMenuRequested(QPoint(x, y)); }
void SniAdaptor::Activate(int x, int y)          { emit m_item->activated(QPoint(x, y)); }
void SniAdaptor::SecondaryActivate(int x, int y) { emit m_item->secondaryActivated(QPoint(x, y)); }

void SniAdaptor::Scroll(int delta, const QString &orientation)
{
    const Qt::Orientation o = orientation.compare(QLatin1String("horizontal"), Qt::CaseInsensitive) == 0
                                  ? Qt::Horizontal : Qt::Vertical;
    // Spec ne kaze koji znak je "nagore". Plasma salje Qt angleDelta
    // (nagore > 0), a GTK paneli (sfwbar, waybar...) GDK smer (nagore = -1).
    // Signal scrolled() uvek koristi Qt konvenciju: nagore > 0.
    static const bool upIsPositive =
        qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains(QLatin1String("KDE"), Qt::CaseInsensitive);
    emit m_item->scrolled(upIsPositive ? delta : -delta, o);
}

// ============ SniItem ============

SniItem::SniItem(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<SniIconPixmap>();
    qDBusRegisterMetaType<SniIconPixmapList>();
    qDBusRegisterMetaType<SniToolTip>();

    m_adaptor = new SniAdaptor(this);
    m_toolTip.title = QStringLiteral("TrayWave");

    m_toolTipSignal.setSingleShot(true);
    m_toolTipSignal.setInterval(150);
    connect(&m_toolTipSignal, &QTimer::timeout, m_adaptor, &SniAdaptor::NewToolTip);
}

SniItem::~SniItem()
{
    if (m_registered) {
        auto bus = QDBusConnection::sessionBus();
        bus.unregisterObject(kItemPath);
        bus.unregisterService(m_service);
    }
}

bool SniItem::isHostAvailable()
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface())
        return false;
    return bus.interface()->isServiceRegistered(kWatcherService).value();
}

bool SniItem::registerItem()
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;

    static int s_instance = 0;
    m_service = QStringLiteral("org.kde.StatusNotifierItem-%1-%2")
                    .arg(QCoreApplication::applicationPid()).arg(++s_instance);

    if (!bus.registerService(m_service)) {
        qCWarning(lcSni) << "Cannot register service" << m_service << bus.lastError().message();
        return false;
    }
    if (!bus.registerObject(kItemPath, this, QDBusConnection::ExportAdaptors)) {
        qCWarning(lcSni) << "Cannot register object" << bus.lastError().message();
        bus.unregisterService(m_service);
        return false;
    }
    m_registered = true;

    // Ako se plasmashell/panel restartuje, ponovo se prijavi
    m_watcher = new QDBusServiceWatcher(kWatcherService, bus,
                                        QDBusServiceWatcher::WatchForRegistration, this);
    connect(m_watcher, &QDBusServiceWatcher::serviceRegistered, this, [this]() {
        qCDebug(lcSni) << "StatusNotifierWatcher (re)appeared, re-registering";
        registerWithWatcher();
    });

    registerWithWatcher();
    return true;
}

void SniItem::registerWithWatcher()
{
    auto msg = QDBusMessage::createMethodCall(kWatcherService, kWatcherPath, kWatcherService,
                                              QStringLiteral("RegisterStatusNotifierItem"));
    msg << m_service;
    QDBusConnection::sessionBus().asyncCall(msg);
    qCDebug(lcSni) << "Registered with watcher as" << m_service;
}

SniIconPixmapList SniItem::toPixmaps(const QIcon &icon)
{
    SniIconPixmapList list;
    if (icon.isNull())
        return list;

    QList<int> seen;
    for (int size : {16, 22, 24, 32, 48, 64, 128}) {
        QImage img = icon.pixmap(size, size).toImage();
        if (img.isNull())
            continue;
        img = img.convertToFormat(QImage::Format_ARGB32);
        if (seen.contains(img.width()))
            continue;
        seen.append(img.width());

        SniIconPixmap p;
        p.width = img.width();
        p.height = img.height();
        p.bytes.resize(qsizetype(p.width) * p.height * 4);
        auto *dst = reinterpret_cast<quint32 *>(p.bytes.data());
        for (int y = 0; y < img.height(); ++y) {
            const auto *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
            for (int x = 0; x < img.width(); ++x)
                *dst++ = qToBigEndian<quint32>(line[x]);   // SNI trazi network byte order
        }
        list.append(p);
    }
    return list;
}

void SniItem::setIcon(const QIcon &icon)
{
    m_iconPixmaps = toPixmaps(icon);
    emit m_adaptor->NewIcon();
}

void SniItem::setToolTip(const QString &title, const QString &richDescription)
{
    if (m_toolTip.title == title && m_toolTip.description == richDescription)
        return;
    m_toolTip.title = title;
    m_toolTip.description = richDescription;
    if (!m_toolTipSignal.isActive())
        m_toolTipSignal.start();   // panel cita najnoviji tekst kad stigne signal
}
