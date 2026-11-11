#include "volume_popup.h"
#include "core/audio_engine.h"
#include "styles/theme_util.h"
#include <QVBoxLayout>
#include <QGuiApplication>
#include <QScreen>
#include <QCursor>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>

VolumePopup::VolumePopup(AudioEngine *engine, QWidget *parent)
    : QWidget(parent), m_engine(engine)
{
    setupUi();

    m_hideTimer.setSingleShot(true);
    m_hideTimer.setInterval(3000);
    connect(&m_hideTimer, &QTimer::timeout, this, &QWidget::hide);

    m_engine->onVolumeChanged([this](int v) { updateSlider(v); });
    applyThemeCss();
}

void VolumePopup::setupUi()
{
    setWindowFlags(Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setFixedSize(64, 200);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 14, 12, 14);
    layout->setSpacing(8);

    m_label = new QLabel(QString::number(m_engine->getVolume()));
    m_label->setAlignment(Qt::AlignCenter);
    m_label->setFixedHeight(26);

    m_slider = new QSlider(Qt::Vertical);
    m_slider->setRange(0, 100);
    m_slider->setValue(m_engine->getVolume());
    connect(m_slider, &QSlider::valueChanged, this, &VolumePopup::onSliderChanged);

    layout->addWidget(m_label);
    layout->addWidget(m_slider, 1, Qt::AlignHCenter);

    setObjectName("volumePopup");
}

void VolumePopup::applyTheme(const QJsonObject &theme)
{
    m_theme = theme;
    applyThemeCss();
    update();
}

void VolumePopup::applyThemeCss()
{
    auto menu = m_theme.value("menu").toObject();
    auto header = m_theme.value("header").toObject();
    auto item = m_theme.value("item").toObject();

    const QString bgSpec = menu.value("background").toString("rgba(30, 30, 30, 0.97)");
    const QString bg = ThemeUtil::color(bgSpec, QColor(30, 30, 30)).name(QColor::HexArgb);
    QColor accentColor = ThemeUtil::color(header.value("background").toString("#06b6d4"), QColor("#06b6d4"));
    // Providni header (macOS, Ocean...) bi dao nevidljiv klizac -> boja teksta
    if (accentColor.alphaF() < 0.5f)
        accentColor = ThemeUtil::color(item.value("color").toString(), QColor("#06b6d4"));
    accentColor.setAlpha(255);
    const QString accent = accentColor.name();
    const QString textColor = ThemeUtil::color(item.value("color").toString("#f0f0f0"), QColor("#f0f0f0")).name(QColor::HexArgb);
    const QString grooveBg = darkenOrLighten(bgSpec);

    setStyleSheet(QStringLiteral(
        "QWidget#volumePopup { background: transparent; }"
        "QLabel { font-size: 13px; font-weight: bold; color: %1; background: transparent; }"
        "QSlider::groove:vertical { width: 6px; background: %2; border-radius: 3px; }"
        "QSlider::sub-page:vertical { background: %2; border-radius: 3px; }"
        "QSlider::add-page:vertical { background: %3; border-radius: 3px; }"
        "QSlider::handle:vertical {"
        "  width: 18px; height: 18px; background: %3;"
        "  border: 2px solid %4; border-radius: 9px; margin: 0 -6px;"
        "}"
        "QSlider::handle:vertical:hover { border: 2px solid %1; }"
    ).arg(textColor, grooveBg, accent, bg));
}

QString VolumePopup::darkenOrLighten(const QString &bgColor) const
{
    const QColor base = ThemeUtil::color(bgColor, QColor(128, 128, 128));
    QString s = base.name();
    int r = 128, g = 128, b = 128;
    bool parsed = false;

    if (s.startsWith("rgba(") || s.startsWith("rgb(")) {
        auto parts = s.mid(s.indexOf('(') + 1).chopped(1).split(',');
        if (parts.size() >= 3) {
            r = parts[0].trimmed().toInt();
            g = parts[1].trimmed().toInt();
            b = parts[2].trimmed().toInt();
            parsed = true;
        }
    } else if (s.startsWith('#') && (s.length() == 7 || s.length() == 9)) {
        r = s.mid(1, 2).toInt(nullptr, 16);
        g = s.mid(3, 2).toInt(nullptr, 16);
        b = s.mid(5, 2).toInt(nullptr, 16);
        parsed = true;
    }

    if (parsed) {
        int brightness = (r * 299 + g * 587 + b * 114) / 1000;
        if (brightness > 128)
            return QStringLiteral("rgba(%1,%2,%3,0.5)")
                .arg(qMax(r - 40, 0)).arg(qMax(g - 40, 0)).arg(qMax(b - 40, 0));
        return QStringLiteral("rgba(%1,%2,%3,0.4)")
            .arg(qMin(r + 60, 255)).arg(qMin(g + 60, 255)).arg(qMin(b + 60, 255));
    }
    return "rgba(128, 128, 128, 0.35)";
}

QColor VolumePopup::parseColor(const QString &colorStr, const QColor &fallback) const
{
    QString s = colorStr.trimmed();
    if (s.startsWith("rgba(")) {
        auto parts = s.mid(5, s.length() - 6).split(',');
        if (parts.size() >= 3) {
            int r = parts[0].trimmed().toInt();
            int g = parts[1].trimmed().toInt();
            int b = parts[2].trimmed().toInt();
            int a = 255;
            if (parts.size() > 3) {
                // CSS alpha je 0..1, ali prihvati i 0..255
                const float av = parts[3].trimmed().toFloat();
                a = av <= 1.0f ? int(av * 255) : qBound(0, int(av), 255);
            }
            return QColor(r, g, b, a);
        }
    } else if (s.startsWith("rgb(")) {
        auto parts = s.mid(4, s.length() - 5).split(',');
        if (parts.size() >= 3)
            return QColor(parts[0].trimmed().toInt(), parts[1].trimmed().toInt(), parts[2].trimmed().toInt());
    } else if (s.startsWith('#')) {
        QColor c(s.left(7));
        if (s.length() == 9) c.setAlpha(s.mid(7, 2).toInt(nullptr, 16));
        return c;
    }
    return fallback;
}

void VolumePopup::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    auto menu = m_theme.value("menu").toObject();
    QString bgStr = menu.value("background").toString("rgba(30, 30, 30, 0.97)");
    QString radiusStr = menu.value("border_radius").toString("14px");
    QString borderStr = menu.value("border").toString();

    double radius = radiusStr.remove("px").trimmed().toDouble();
    if (radius <= 0) radius = 14.0;

    QColor shadowColor(0, 0, 0, 40);
    for (int i = 0; i < 3; ++i) {
        QPainterPath sp;
        sp.addRoundedRect(2 + i, 2 + i, width() - 4, height() - 4, radius, radius);
        painter.fillPath(sp, shadowColor);
    }

    QPainterPath path;
    const QRectF r(0, 0, width() - 2, height() - 2);
    path.addRoundedRect(r, radius, radius);
    // radi i sa "white", #hex i qlineargradient pozadinama
    painter.fillPath(path, ThemeUtil::brush(bgStr, r, QColor(30, 30, 30, 247)));

    if (!borderStr.isEmpty() && borderStr.contains("solid")) {
        painter.setPen(QPen(ThemeUtil::borderColor(borderStr, QColor(128, 128, 128, 80)),
                            qMax(1, ThemeUtil::borderWidth(borderStr))));
        painter.drawPath(path);
    }
}

void VolumePopup::onSliderChanged(int value)
{
    m_engine->setVolume(value);
    m_label->setText(QString::number(value));
    m_hideTimer.start();
}

void VolumePopup::updateSlider(int value)
{
    m_slider->blockSignals(true);
    m_slider->setValue(value);
    m_label->setText(QString::number(value));
    m_slider->blockSignals(false);
}

void VolumePopup::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    m_hideTimer.start();
}

void VolumePopup::wheelEvent(QWheelEvent *event)
{
    int delta = event->angleDelta().y() > 0 ? 5 : -5;
    m_engine->changeVolume(delta);
    m_hideTimer.start();
    event->accept();
}

void VolumePopup::mousePressEvent(QMouseEvent *event)
{
    if (!m_slider->geometry().contains(event->pos()))
        hide();
    QWidget::mousePressEvent(event);
}

void VolumePopup::enterEvent(QEnterEvent *)
{
    m_hideTimer.stop();
}

void VolumePopup::leaveEvent(QEvent *)
{
    m_hideTimer.start();
}

void VolumePopup::showAtCursor()
{
    showAt(QCursor::pos());
}

void VolumePopup::showAt(const QPoint &anchor)
{
    if (auto *screen = QGuiApplication::screenAt(anchor)) {
        QRect geo = screen->availableGeometry();
        int x = anchor.x() - width() / 2;
        int y = (anchor.y() > geo.bottom() - 100) ? anchor.y() - height() - 10
                                                  : anchor.y() + 10;
        x = qBound(geo.left() + 5, x, geo.right() - width() - 5);
        y = qBound(geo.top() + 5, y, geo.bottom() - height() - 5);
        move(x, y);
    } else {
        move(anchor.x() - width() / 2, anchor.y() - height() - 10);
    }

    show();
    raise();
    activateWindow();
}
