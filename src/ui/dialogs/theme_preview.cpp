#include "theme_preview.h"
#include "ui/styles/theme_util.h"
#include "ui/icons.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>

ThemePreview::ThemePreview(const QString &key, const QString &displayName,
                           const QJsonObject &theme, QWidget *parent)
    : QWidget(parent), m_key(key), m_name(displayName), m_theme(theme)
{
    setFixedSize(236, 214);   // isto kao sizeHint(); bez virtuelnog poziva u konstruktoru
    setCursor(Qt::PointingHandCursor);
    setToolTip(displayName);
    setAttribute(Qt::WA_Hover);
}

void ThemePreview::setSelected(bool selected)
{
    if (m_selected == selected) return;
    m_selected = selected;
    update();
}

void ThemePreview::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton)
        emit clicked(m_key);
}

void ThemePreview::enterEvent(QEnterEvent *) { m_hover = true; update(); }
void ThemePreview::leaveEvent(QEvent *)      { m_hover = false; update(); }

void ThemePreview::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);

    const QColor accent("#06b6d4");
    const QRectF card = QRectF(rect()).adjusted(2, 2, -2, -2);

    // Podloga kartice: sahovnica-svetla povrsina da se vidi providnost tema
    QPainterPath cardPath;
    cardPath.addRoundedRect(card, 14, 14);
    p.fillPath(cardPath, m_selected ? QColor(6, 182, 212, 22) : (m_hover ? QColor(0, 0, 0, 10) : QColor(0, 0, 0, 0)));
    if (m_selected || m_hover) {
        p.setPen(QPen(m_selected ? accent : QColor(0, 0, 0, 40), m_selected ? 2.5 : 1.0));
        p.drawPath(cardPath);
    }

    // "Desktop" iza menija: blagi gradijent, kao pozadina ekrana
    const QRectF desk(card.left() + 10, card.top() + 10, card.width() - 20, 160);
    QPainterPath deskPath;
    deskPath.addRoundedRect(desk, 10, 10);
    QLinearGradient dg(desk.topLeft(), desk.bottomRight());
    dg.setColorAt(0, QColor("#cbd5e1"));
    dg.setColorAt(1, QColor("#64748b"));
    p.fillPath(deskPath, dg);

    p.save();
    p.setClipPath(deskPath);
    paintMenu(p, desk.adjusted(22, 12, -22, 14));
    p.restore();

    // Ime teme
    QFont f = font();
    f.setPointSizeF(10);
    f.setBold(m_selected);
    p.setFont(f);
    p.setPen(m_selected ? QColor("#0e7490") : QColor("#374151"));
    const QRectF nameRect(card.left() + 8, desk.bottom() + 6, card.width() - 16, 28);
    QString label = m_name;
    if (m_selected)
        label = QStringLiteral("✓  ") + label;
    p.drawText(nameRect, Qt::AlignCenter, p.fontMetrics().elidedText(label, Qt::ElideRight, int(nameRect.width())));
}

void ThemePreview::paintMenu(QPainter &p, const QRectF &area)
{
    const auto menu = m_theme.value("menu").toObject();
    const auto item = m_theme.value("item").toObject();
    const auto sep = m_theme.value("separator").toObject();
    const auto header = m_theme.value("header").toObject();

    const QString menuBorder = menu.value("border").toString();
    const double r = qMin(ThemeUtil::radius(menu.value("border_radius").toString(), 8) * 0.75, 12.0);

    // senka
    for (int i = 1; i <= 4; ++i) {
        QPainterPath sp;
        sp.addRoundedRect(area.translated(0, i), r, r);
        p.fillPath(sp, QColor(0, 0, 0, 14));
    }

    QPainterPath menuPath;
    menuPath.addRoundedRect(area, r, r);
    // providne teme ("staklo") se vide preko bele, kao u pravom meniju na svetloj pozadini
    p.fillPath(menuPath, QColor(255, 255, 255, 140));
    p.fillPath(menuPath, ThemeUtil::brush(menu.value("background").toString("white"), area, Qt::white));
    if (!menuBorder.isEmpty()) {
        p.setPen(QPen(ThemeUtil::borderColor(menuBorder, QColor(0, 0, 0, 30)),
                      qMax(1, ThemeUtil::borderWidth(menuBorder))));
        p.drawPath(menuPath);
    }

    p.save();
    p.setClipPath(menuPath);

    // --- header ---
    const QRectF hdr(area.left(), area.top(), area.width(), 40);
    p.fillRect(hdr, ThemeUtil::brush(header.value("background").toString("transparent"), hdr, Qt::transparent));
    const QString bb = header.value("border_bottom").toString();
    if (!bb.isEmpty()) {
        p.setPen(QPen(ThemeUtil::borderColor(bb, Qt::transparent), ThemeUtil::borderWidth(bb)));
        p.drawLine(QPointF(hdr.left(), hdr.bottom()), QPointF(hdr.right(), hdr.bottom()));
    }

    const QColor itemColor = ThemeUtil::color(item.value("color").toString("#111"), QColor("#111"));
    const QColor headerText = ThemeUtil::color(header.value("text_color").toString(), itemColor);

    QFont small = font();
    small.setPointSizeF(6.5);
    QFont bold = font();
    bold.setPointSizeF(8);
    bold.setBold(true);

    QColor dim = headerText;
    dim.setAlphaF(dim.alphaF() * 0.75f);
    p.setFont(small);
    p.setPen(dim);
    p.drawText(QRectF(hdr.left() + 10, hdr.top() + 5, hdr.width() - 20, 12), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("♫ Naxi Radio"));
    p.setFont(bold);
    p.setPen(headerText);
    p.drawText(QRectF(hdr.left() + 10, hdr.top() + 18, hdr.width() - 20, 16), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("Artist — Song"));

    // --- stavke ---
    const double itemH = 17;
    const double ir = qMin(ThemeUtil::radius(item.value("border_radius").toString(), 4) * 0.6, 6.0);
    const QColor sepColor = ThemeUtil::color(sep.value("background").toString(), QColor(0, 0, 0, 30));
    QFont itemFont = font();
    itemFont.setPointSizeF(7.5);
    p.setFont(itemFont);

    struct Row { const char *icon; const char *text; bool hover; bool sepAfter; };
    const Row rows[] = {
        {"radio",   "Stations",     false, true},
        {"palette", "Change Style", true,  false},
        {"sleep",   "Sleep Timer",  false, true},
        {"power",   "Quit",         false, false},
    };

    double y = hdr.bottom() + 5;
    for (const auto &row : rows) {
        const QRectF ir_rect(area.left() + 5, y, area.width() - 10, itemH);
        if (row.hover) {
            QPainterPath hp;
            hp.addRoundedRect(ir_rect, ir, ir);
            p.fillPath(hp, ThemeUtil::brush(item.value("hover_background").toString(), ir_rect, QColor(0, 0, 0, 15)));
        }
        p.drawPixmap(QPointF(ir_rect.left() + 5, ir_rect.top() + 3), Icons::getPixmap(QString::fromLatin1(row.icon), 11));
        p.setPen(itemColor);
        p.drawText(ir_rect.adjusted(22, 0, -4, 0), Qt::AlignLeft | Qt::AlignVCenter, QString::fromLatin1(row.text));
        y += itemH + 1;
        if (row.sepAfter) {
            p.setPen(QPen(sepColor, 1));
            p.drawLine(QPointF(area.left() + 8, y + 2.5), QPointF(area.right() - 8, y + 2.5));
            y += 6;
        }
    }
    p.restore();
}
