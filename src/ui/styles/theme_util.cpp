#include "theme_util.h"
#include <QLinearGradient>
#include <QRegularExpression>
#include <algorithm>

namespace ThemeUtil {

static QColor parseSingle(QString s, bool *ok)
{
    s = s.trimmed();
    *ok = true;
    if (s.startsWith(QLatin1String("rgba(")) || s.startsWith(QLatin1String("rgb("))) {
        const int open = s.indexOf(QLatin1Char('('));
        const int close = s.lastIndexOf(QLatin1Char(')'));
        const auto parts = s.mid(open + 1, close - open - 1).split(QLatin1Char(','));
        if (parts.size() >= 3) {
            QColor c(parts[0].trimmed().toInt(), parts[1].trimmed().toInt(), parts[2].trimmed().toInt());
            if (parts.size() > 3) {
                const double a = parts[3].trimmed().toDouble();
                c.setAlphaF(a <= 1.0 ? a : std::clamp(a / 255.0, 0.0, 1.0));
            }
            return c;
        }
    } else if (s.startsWith(QLatin1Char('#')) && s.length() == 9) {
        // CSS #rrggbbaa (Qt bi ga procitao kao #aarrggbb)
        QColor c(s.left(7));
        c.setAlpha(s.mid(7, 2).toInt(nullptr, 16));
        return c;
    } else {
        QColor c = QColor::fromString(s);   // #rgb, #rrggbb, "white", ...
        if (c.isValid())
            return c;
    }
    *ok = false;
    return {};
}

// "stop:0 #fff, stop:1 rgba(1,2,3,0.5)" -> lista (pozicija, boja)
static QList<QPair<double, QColor>> parseStops(const QString &spec)
{
    QList<QPair<double, QColor>> stops;
    static const QRegularExpression rx(
        QStringLiteral("stop\\s*:\\s*([0-9.]+)\\s+(rgba?\\([^)]*\\)|#[0-9a-fA-F]+|[a-zA-Z]+)"));
    auto it = rx.globalMatch(spec);
    while (it.hasNext()) {
        const auto m = it.next();
        bool ok;
        const QColor c = parseSingle(m.captured(2), &ok);
        if (ok)
            stops.append({m.captured(1).toDouble(), c});
    }
    return stops;
}

static double coord(const QString &spec, const char *name, double def)
{
    const QRegularExpression rx(QStringLiteral("%1\\s*:\\s*([0-9.]+)").arg(QLatin1String(name)));
    const auto m = rx.match(spec);
    return m.hasMatch() ? m.captured(1).toDouble() : def;
}

QColor color(const QString &spec, const QColor &fallback)
{
    if (spec.trimmed().startsWith(QLatin1String("qlineargradient"))) {
        const auto stops = parseStops(spec);
        return stops.isEmpty() ? fallback : stops.first().second;
    }
    bool ok;
    const QColor c = parseSingle(spec, &ok);
    return ok ? c : fallback;
}

QBrush brush(const QString &spec, const QRectF &rect, const QColor &fallback)
{
    if (spec.trimmed().startsWith(QLatin1String("qlineargradient"))) {
        const auto stops = parseStops(spec);
        if (stops.isEmpty())
            return QBrush(fallback);
        // Qt QSS gradijent koristi relativne koordinate 0..1
        QLinearGradient g(rect.left() + coord(spec, "x1", 0) * rect.width(),
                          rect.top() + coord(spec, "y1", 0) * rect.height(),
                          rect.left() + coord(spec, "x2", 0) * rect.width(),
                          rect.top() + coord(spec, "y2", 1) * rect.height());
        for (const auto &[pos, c] : stops)
            g.setColorAt(std::clamp(pos, 0.0, 1.0), c);
        return QBrush(g);
    }
    return QBrush(color(spec, fallback));
}

QColor borderColor(const QString &border, const QColor &fallback)
{
    const int idx = border.indexOf(QLatin1String("solid"));
    if (idx < 0)
        return fallback;
    return color(border.mid(idx + 5), fallback);
}

int borderWidth(const QString &border)
{
    static const QRegularExpression rx(QStringLiteral("(\\d+)px"));
    const auto m = rx.match(border);
    return m.hasMatch() ? m.captured(1).toInt() : (border.isEmpty() ? 0 : 1);
}

double radius(const QString &spec, double fallback)
{
    static const QRegularExpression rx(QStringLiteral("([0-9.]+)"));
    const auto m = rx.match(spec);
    return m.hasMatch() ? m.captured(1).toDouble() : fallback;
}

double luminance(const QString &spec)
{
    const QColor c = color(spec, Qt::white);
    // pozadina sa providnoscu se vidi preko belog (vecina tema je "staklo")
    const double a = c.alphaF();
    auto ch = [a](double v) { return v * a + 1.0 * (1.0 - a); };
    return 0.299 * ch(c.redF()) + 0.587 * ch(c.greenF()) + 0.114 * ch(c.blueF());
}

} // namespace ThemeUtil
