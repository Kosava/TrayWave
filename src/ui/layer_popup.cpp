#include "layer_popup.h"

#ifndef TRAYWAVE_HAVE_LAYERSHELL

// Preveden bez LayerShellQt (Windows, ili Linux bez layer-shell-qt paketa):
// uvek se koristi stari Qt::Popup kod.
namespace LayerPopup {
bool isAvailable() { return false; }
void toggle(QWidget *, const QPoint &) {}
void showAgain(QWidget *) {}
} // namespace LayerPopup

#else

#include <QCoreApplication>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLoggingCategory>
#include <QMenu>
#include <QPointer>
#include <QScreen>
#include <QTimer>
#include <QWheelEvent>
#include <QWidget>
#include <QWindow>

#include <LayerShellQt/Window>
#include <wayland-client.h>

#include <algorithm>
#include <cstring>
#include <functional>

Q_LOGGING_CATEGORY(lcLayer, "traywave.layer")

namespace {

using LS = LayerShellQt::Window;

constexpr int kGap = 4;                 // razmak izmedju popup-a i panela
constexpr int kDetectTimeoutMs = 200;   // koliko cekamo da compositor javi kursor
constexpr const char *kPreparedProp = "_traywave_layerPopup";

// Da li compositor nudi zwlr_layer_shell_v1? GNOME (Mutter) ga nema; tamo bi
// LayerShellQt tiho napravio obican prozor, sto je gore od starog ponasanja.
bool compositorHasLayerShell()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    auto *app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    wl_display *display = app ? app->display() : nullptr;
    if (!display)
        return false;

    // Poseban red dogadjaja, da ne diramo Qt-ov
    wl_event_queue *queue = wl_display_create_queue(display);
    auto *wrapper = static_cast<wl_display *>(wl_proxy_create_wrapper(display));
    wl_proxy_set_queue(reinterpret_cast<wl_proxy *>(wrapper), queue);
    wl_registry *registry = wl_display_get_registry(wrapper);

    bool found = false;
    static const wl_registry_listener listener = {
        [](void *data, wl_registry *, uint32_t, const char *iface, uint32_t) {
            if (std::strcmp(iface, "zwlr_layer_shell_v1") == 0)
                *static_cast<bool *>(data) = true;
        },
        [](void *, wl_registry *, uint32_t) {},
    };
    wl_registry_add_listener(registry, &listener, &found);
    wl_display_roundtrip_queue(display, queue);

    wl_registry_destroy(registry);
    wl_proxy_wrapper_destroy(wrapper);
    wl_event_queue_destroy(queue);
    return found;
#else
    return true;   // Qt < 6.5 nema javni pristup wl_display-u; pretpostavi da ima
#endif
}

// Providni sloj preko celog ekrana: javlja poziciju kursora i hvata klik van popup-a
class Catcher : public QWidget
{
public:
    Catcher()
        : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus)
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setMouseTracking(true);
        setWindowTitle(QStringLiteral("TrayWave"));
    }

    std::function<void(const QPoint &)> pointerAt;   // lokalne koordinate
    std::function<void()> pressed;
    std::function<void(QWheelEvent *)> wheel;

protected:
    void paintEvent(QPaintEvent *) override {}   // potpuno providan
    void enterEvent(QEnterEvent *e) override
    {
        if (pointerAt) pointerAt(e->position().toPoint());
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (pointerAt) pointerAt(e->position().toPoint());
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        e->accept();
        if (pressed) pressed();
    }
    void wheelEvent(QWheelEvent *e) override
    {
        if (wheel) wheel(e);
    }
};

class Controller : public QObject
{
public:
    static Controller *instance()
    {
        static Controller *s = new Controller(qApp);
        return s;
    }

    void toggle(QWidget *popup, const QPoint &hint)
    {
        if (!popup)
            return;
        if (popup->isVisible()) {
            popup->hide();   // -> eventFilter(Hide) sakriva i hvatac
            return;
        }
        if (m_pending == popup && m_detect.isActive())
            return;          // vec se otvara
        if (m_active && m_active != popup)
            m_active->hide();

        prepare(popup);
        m_pending = popup;
        m_hint = hint;
        m_detect.start();
        showCatcher(hint);
    }

    void showAgain(QWidget *popup)
    {
        if (!popup || popup->isVisible())
            return;
        if (!m_lastScreen) {
            toggle(popup, {});
            return;
        }
        if (m_active && m_active != popup)
            m_active->hide();
        prepare(popup);
        showCatcher(m_lastAnchor);
        place(popup, m_lastScreen, &m_lastAnchor);
    }

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override
    {
        if (ev->type() == QEvent::Hide && obj == m_active) {
            m_active = nullptr;
            // Odlozeno: ako se odmah otvara drugi popup, hvatac ostaje
            QTimer::singleShot(0, this, [this]() {
                if (!m_active && !m_detect.isActive())
                    hideCatcher();
            });
        } else if (ev->type() == QEvent::KeyPress && !qobject_cast<QMenu *>(obj)
                   && static_cast<QKeyEvent *>(ev)->key() == Qt::Key_Escape) {
            static_cast<QWidget *>(obj)->hide();   // QMenu Escape obradjuje sam
            return true;
        }
        return QObject::eventFilter(obj, ev);
    }

private:
    Catcher *m_catcher = nullptr;
    QPointer<QWidget> m_active;    // popup koji je trenutno prikazan
    QPointer<QWidget> m_pending;   // popup koji ceka poziciju kursora
    QPoint m_hint;
    QTimer m_detect;
    QPoint m_lastAnchor;           // gde je bila tray ikona poslednji put
    QPointer<QScreen> m_lastScreen;

    explicit Controller(QObject *parent)
        : QObject(parent)
    {
        m_detect.setSingleShot(true);
        m_detect.setInterval(kDetectTimeoutMs);
        connect(&m_detect, &QTimer::timeout, this, &Controller::detectTimedOut);
        connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() {
            delete m_catcher;
            m_catcher = nullptr;
        });
    }

    // Pretvara widget u layer povrsinu (jednom po widget-u)
    void prepare(QWidget *popup)
    {
        if (popup->property(kPreparedProp).toBool())
            return;

        // Prvo zastavice, pa winId(): setWindowFlags() bi kasnije ponovo
        // napravio QWindow i izgubio layer-shell podesavanja.
        popup->setWindowFlags(Qt::Tool | Qt::FramelessWindowHint);
        popup->winId();

        auto *ls = LS::get(popup->windowHandle());
        ls->setLayer(LS::LayerOverlay);   // iznad hvataca (koji je u Top sloju)
        ls->setKeyboardInteractivity(LS::KeyboardInteractivityOnDemand);
        ls->setExclusiveZone(0);          // ne preklapa panel koji rezervise prostor
        ls->setScope(QStringLiteral("traywave-popup"));

        popup->installEventFilter(this);
        if (auto *menu = qobject_cast<QMenu *>(popup)) {
            // QMenu van Qt::Popup rezima se ne zatvara uvek sam posle izbora
            connect(menu, &QMenu::triggered, menu, &QWidget::hide);
        }
        popup->setProperty(kPreparedProp, true);
    }

    void ensureCatcher()
    {
        if (m_catcher)
            return;
        m_catcher = new Catcher;
        m_catcher->winId();

        auto *ls = LS::get(m_catcher->windowHandle());
        ls->setLayer(LS::LayerTop);
        ls->setAnchors(LS::Anchors(LS::AnchorTop | LS::AnchorBottom | LS::AnchorLeft | LS::AnchorRight));
        ls->setExclusiveZone(-1);   // ceo ekran, i preko panela
        ls->setKeyboardInteractivity(LS::KeyboardInteractivityNone);
        ls->setScope(QStringLiteral("traywave-catcher"));
#ifdef TRAYWAVE_LAYERSHELL_HAS_ACTIVATE_ON_SHOW
        ls->setActivateOnShow(false);
#endif
        // Ekran bira compositor (onaj na kom je kursor)
#ifdef TRAYWAVE_LAYERSHELL_HAS_ACTIVE_SCREEN
        ls->setWantsToBeOnActiveScreen(true);
#else
        ls->setScreenConfiguration(LS::ScreenFromCompositor);
#endif

        m_catcher->pointerAt = [this](const QPoint &local) { pointerDetected(local); };
        m_catcher->pressed = [this]() {
            if (m_active) {
                m_active->hide();
            } else {
                m_detect.stop();
                m_pending = nullptr;
                hideCatcher();
            }
        };
        m_catcher->wheel = [this](QWheelEvent *e) {
            // Npr. skrol bilo gde dok je otvoren popup za jacinu zvuka
            if (m_active)
                QCoreApplication::sendEvent(m_active, e);
        };
    }

    void showCatcher(const QPoint &near)
    {
        ensureCatcher();
        if (m_catcher->isVisible())
            return;
        QScreen *screen = near.isNull() ? nullptr : QGuiApplication::screenAt(near);
        if (!screen)
            screen = m_lastScreen ? m_lastScreen.data() : QGuiApplication::primaryScreen();
        if (screen)
            m_catcher->setGeometry(screen->geometry());   // compositor ionako odredi pravu velicinu
        m_catcher->show();
    }

    void hideCatcher()
    {
        if (m_catcher)
            m_catcher->hide();
    }

    QScreen *catcherScreen() const
    {
        QScreen *s = (m_catcher && m_catcher->windowHandle()) ? m_catcher->windowHandle()->screen() : nullptr;
        return s ? s : QGuiApplication::primaryScreen();
    }

    // Compositor je poslao poziciju kursora (pointer enter / pomeranje)
    void pointerDetected(const QPoint &local)
    {
        if (!m_detect.isActive())
            return;
        m_detect.stop();
        QScreen *screen = catcherScreen();
        const QPoint global = screen->geometry().topLeft() + local;
        qCDebug(lcLayer) << "Cursor at" << global << "on" << screen->name();
        open(screen, &global);
    }

    // Compositor nije javio kursor: koordinate panela, pa poslednja poznata pozicija
    void detectTimedOut()
    {
        QScreen *screen = nullptr;
        if (!m_hint.isNull())
            screen = QGuiApplication::screenAt(m_hint);
        if (screen) {
            qCDebug(lcLayer) << "No cursor position, using panel hint" << m_hint;
            open(screen, &m_hint);
        } else if (m_lastScreen) {
            const QPoint last = m_lastAnchor;
            open(m_lastScreen, &last);
        } else {
            qCDebug(lcLayer) << "No position known, using bottom-right corner";
            open(catcherScreen(), nullptr);
        }
    }

    void open(QScreen *screen, const QPoint *anchor)
    {
        QWidget *popup = m_pending;
        m_pending = nullptr;
        if (!popup) {
            hideCatcher();
            return;
        }
        if (anchor) {
            m_lastAnchor = *anchor;
            m_lastScreen = screen;
        }
        place(popup, screen, anchor);
    }

    // Popup ide uz onu ivicu ekrana koja je najbliza tray ikoni (tu je panel),
    // centriran na ikonu. Bez pozicije: donji desni ugao.
    void place(QWidget *popup, QScreen *screen, const QPoint *anchor)
    {
        auto *ls = LS::get(popup->windowHandle());
        popup->adjustSize();
        const QSize size = popup->size();
        const QRect geo = screen->geometry();

        LS::Anchors anchors;
        QMargins margins;      // (levo, gore, desno, dole)
        QPoint topLeft;        // gde Qt "misli" da je popup (za podmenije)

        if (anchor) {
            const QPoint p = *anchor;
            const int dl = p.x() - geo.left();
            const int dr = geo.right() - p.x();
            const int dt = p.y() - geo.top();
            const int db = geo.bottom() - p.y();
            const int nearest = std::min({dl, dr, dt, db});
            // Kursor je otprilike na sredini panela -> procena debljine panela.
            // Koristi se samo za Qt-ovu predstavu o poziciji; pravo mesto
            // odredjuje compositor (exclusive zone panela).
            const int panel = std::clamp(2 * nearest, 0, 96);

            if (nearest == db || nearest == dt) {
                const bool bottom = nearest == db;
                const int x = std::clamp(p.x() - geo.left() - size.width() / 2,
                                         kGap, std::max(kGap, geo.width() - size.width() - kGap));
                anchors = LS::Anchors(LS::AnchorLeft | (bottom ? LS::AnchorBottom : LS::AnchorTop));
                margins = bottom ? QMargins(x, 0, 0, kGap) : QMargins(x, kGap, 0, 0);
                topLeft = QPoint(geo.left() + x,
                                 bottom ? geo.bottom() + 1 - panel - kGap - size.height()
                                        : geo.top() + panel + kGap);
            } else {
                const bool right = nearest == dr;
                const int y = std::clamp(p.y() - geo.top() - size.height() / 2,
                                         kGap, std::max(kGap, geo.height() - size.height() - kGap));
                anchors = LS::Anchors(LS::AnchorTop | (right ? LS::AnchorRight : LS::AnchorLeft));
                margins = right ? QMargins(0, y, kGap, 0) : QMargins(kGap, y, 0, 0);
                topLeft = QPoint(right ? geo.right() + 1 - panel - kGap - size.width()
                                       : geo.left() + panel + kGap,
                                 geo.top() + y);
            }
        } else {
            anchors = LS::Anchors(LS::AnchorBottom | LS::AnchorRight);
            margins = QMargins(0, 0, kGap, kGap);
            topLeft = geo.bottomRight() + QPoint(1, 1) - QPoint(size.width() + kGap, size.height() + kGap);
        }

#ifdef TRAYWAVE_LAYERSHELL_HAS_ACTIVE_SCREEN
        ls->setScreen(screen);
#else
        popup->windowHandle()->setScreen(screen);
#endif
        ls->setAnchors(anchors);
        ls->setMargins(margins);

        m_active = popup;
        if (auto *menu = qobject_cast<QMenu *>(popup)) {
            menu->popup(topLeft);   // aboutToShow, resetovanje stanja menija...
        } else {
            popup->move(topLeft);
            popup->show();
        }
        popup->raise();
        popup->activateWindow();
    }
};

} // namespace

namespace LayerPopup {

bool isAvailable()
{
    static const bool available = []() {
        if (!QGuiApplication::platformName().startsWith(QLatin1String("wayland")))
            return false;
        if (!qEnvironmentVariableIsEmpty("TRAYWAVE_NO_LAYERSHELL"))
            return false;
        const bool ok = compositorHasLayerShell();
        qCInfo(lcLayer) << (ok ? "Wayland: tray popups use wlr-layer-shell"
                               : "Wayland: compositor has no wlr-layer-shell, using Qt::Popup");
        return ok;
    }();
    return available;
}

void toggle(QWidget *popup, const QPoint &hint)
{
    if (isAvailable())
        Controller::instance()->toggle(popup, hint);
}

void showAgain(QWidget *popup)
{
    if (isAvailable())
        Controller::instance()->showAgain(popup);
}

} // namespace LayerPopup

#endif // TRAYWAVE_HAVE_LAYERSHELL
