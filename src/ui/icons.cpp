#include "icons.h"
#include <QPainter>
#include <QSvgRenderer>
#include <QGuiApplication>
#include <QScreen>
#include <QFont>
#include <QFontMetricsF>
#include <QRegularExpression>

namespace Icons {

// Kljuc je (ime ikonice, velicina). Ranije je bio prefiks SVG stringa od 40
// karaktera, koji je identican za SVE ikonice -> sve su dobijale istu sliku.
static QHash<QPair<QString, int>, QPixmap> s_cache;

// SVG data map — R"SVG(...)SVG" delimiter, jer SVG sadrzi )" (npr. url(#sg)")
static const QHash<QString, QString> &svgMap()
{
    static const QHash<QString, QString> m = {
        {"stop", R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">
          <defs><radialGradient id="sg" cx="40%" cy="35%" r="65%">
            <stop offset="0%" stop-color="#f87171"/><stop offset="100%" stop-color="#b91c1c"/>
          </radialGradient></defs>
          <rect x="4" y="4" width="16" height="16" rx="3" fill="url(#sg)"/>
          <rect x="8" y="8" width="8" height="8" rx="1" fill="white" opacity="0.9"/>
        </svg>)SVG"},

        {"power", R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">
          <defs><linearGradient id="pg" x1="0%" y1="0%" x2="100%" y2="100%">
            <stop offset="0%" stop-color="#9ca3af"/><stop offset="100%" stop-color="#4b5563"/>
          </linearGradient></defs>
          <circle cx="12" cy="12" r="9" fill="url(#pg)"/>
          <path d="M12 6v6" stroke="white" stroke-width="2.5" stroke-linecap="round"/>
          <path d="M8.5 8A5.5 5.5 0 1 0 15.5 8" stroke="white" stroke-width="2" stroke-linecap="round" fill="none"/>
        </svg>)SVG"},

        {"settings", R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">
          <defs><linearGradient id="setg" x1="0%" y1="0%" x2="100%" y2="100%">
            <stop offset="0%" stop-color="#60a5fa"/><stop offset="100%" stop-color="#2563eb"/>
          </linearGradient></defs>
          <circle cx="12" cy="12" r="10" fill="url(#setg)"/>
          <circle cx="12" cy="12" r="3" fill="white"/>
          <g stroke="white" stroke-width="2" stroke-linecap="round">
            <line x1="12" y1="4.5" x2="12" y2="6.5"/><line x1="12" y1="17.5" x2="12" y2="19.5"/>
            <line x1="4.5" y1="12" x2="6.5" y2="12"/><line x1="17.5" y1="12" x2="19.5" y2="12"/>
            <line x1="6.7" y1="6.7" x2="8.1" y2="8.1"/><line x1="15.9" y1="15.9" x2="17.3" y2="17.3"/>
            <line x1="17.3" y1="6.7" x2="15.9" y2="8.1"/><line x1="8.1" y1="15.9" x2="6.7" y2="17.3"/>
          </g>
        </svg>)SVG"},

        {"edit", R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">
          <defs><linearGradient id="eg" x1="0%" y1="0%" x2="100%" y2="100%">
            <stop offset="0%" stop-color="#34d399"/><stop offset="100%" stop-color="#059669"/>
          </linearGradient></defs>
          <circle cx="12" cy="12" r="10" fill="url(#eg)"/>
          <path d="M8 16l1.5-4L15 6.5l2.5 2.5L12 14.5z" fill="white" opacity="0.95"/>
        </svg>)SVG"},

        {"add", R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">
          <defs><linearGradient id="ag" x1="0%" y1="0%" x2="100%" y2="100%">
            <stop offset="0%" stop-color="#22d3ee"/><stop offset="100%" stop-color="#0891b2"/>
          </linearGradient></defs>
          <circle cx="12" cy="12" r="10" fill="url(#ag)"/>
          <line x1="12" y1="7" x2="12" y2="17" stroke="white" stroke-width="2.5" stroke-linecap="round"/>
          <line x1="7" y1="12" x2="17" y2="12" stroke="white" stroke-width="2.5" stroke-linecap="round"/>
        </svg>)SVG"},

        {"delete", R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">
          <defs><linearGradient id="dg" x1="0%" y1="0%" x2="100%" y2="100%">
            <stop offset="0%" stop-color="#f87171"/><stop offset="100%" stop-color="#dc2626"/>
          </linearGradient></defs>
          <circle cx="12" cy="12" r="10" fill="url(#dg)"/>
          <path d="M8 8l8 8M16 8l-8 8" stroke="white" stroke-width="2.2" stroke-linecap="round"/>
        </svg>)SVG"},

        {"save", R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">
          <defs><linearGradient id="savg" x1="0%" y1="0%" x2="100%" y2="100%">
            <stop offset="0%" stop-color="#a78bfa"/><stop offset="100%" stop-color="#7c3aed"/>
          </linearGradient></defs>
          <circle cx="12" cy="12" r="10" fill="url(#savg)"/>
          <rect x="8" y="7" width="8" height="6" rx="1" fill="white" opacity="0.9"/>
          <rect x="10" y="13" width="4" height="4" rx="1" fill="white" opacity="0.8"/>
        </svg>)SVG"},

        {"mute", R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">
          <defs><linearGradient id="mg" x1="0%" y1="0%" x2="100%" y2="100%">
            <stop offset="0%" stop-color="#fbbf24"/><stop offset="100%" stop-color="#d97706"/>
          </linearGradient></defs>
          <circle cx="12" cy="12" r="10" fill="url(#mg)"/>
          <path d="M7 10v4h3l4 3V7L10 10z" fill="white"/>
          <line x1="16" y1="9" x2="20" y2="15" stroke="white" stroke-width="2" stroke-linecap="round"/>
          <line x1="20" y1="9" x2="16" y2="15" stroke="white" stroke-width="2" stroke-linecap="round"/>
        </svg>)SVG"},

        {"volume", R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">
          <defs><linearGradient id="vg" x1="0%" y1="0%" x2="100%" y2="100%">
            <stop offset="0%" stop-color="#34d399"/><stop offset="100%" stop-color="#059669"/>
          </linearGradient></defs>
          <circle cx="12" cy="12" r="10" fill="url(#vg)"/>
          <path d="M6 10v4h3l4 3V7l-4 3z" fill="white"/>
          <path d="M15 9.5a3 3 0 0 1 0 5" stroke="white" stroke-width="1.5" fill="none"/>
          <path d="M17 7.5a6 6 0 0 1 0 9" stroke="white" stroke-width="1.5" fill="none"/>
        </svg>)SVG"},

        {"about", R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">
          <defs><linearGradient id="abg" x1="0%" y1="0%" x2="100%" y2="100%">
            <stop offset="0%" stop-color="#818cf8"/><stop offset="100%" stop-color="#6366f1"/>
          </linearGradient></defs>
          <circle cx="12" cy="12" r="10" fill="url(#abg)"/>
          <text x="12" y="17" font-size="14" font-weight="bold" fill="white" text-anchor="middle" font-family="serif">i</text>
        </svg>)SVG"},

        {"radio", R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">
          <defs><linearGradient id="rg" x1="0%" y1="0%" x2="100%" y2="100%">
            <stop offset="0%" stop-color="#06b6d4"/><stop offset="100%" stop-color="#0891b2"/>
          </linearGradient></defs>
          <rect x="3" y="8" width="18" height="12" rx="3" fill="url(#rg)"/>
          <circle cx="9" cy="14" r="3" fill="white" opacity="0.9"/>
          <circle cx="9" cy="14" r="1" fill="url(#rg)"/>
          <rect x="14" y="11" width="5" height="1.5" rx="0.75" fill="white" opacity="0.7"/>
          <rect x="14" y="14" width="4" height="1.5" rx="0.75" fill="white" opacity="0.5"/>
          <line x1="7" y1="4" x2="14" y2="8" stroke="url(#rg)" stroke-width="2" stroke-linecap="round"/>
        </svg>)SVG"},

        {"palette", R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">
          <defs><linearGradient id="palg" x1="0%" y1="0%" x2="100%" y2="100%">
            <stop offset="0%" stop-color="#f472b6"/><stop offset="100%" stop-color="#ec4899"/>
          </linearGradient></defs>
          <circle cx="12" cy="12" r="10" fill="url(#palg)"/>
          <circle cx="9" cy="9" r="2" fill="#fbbf24"/><circle cx="15" cy="9" r="2" fill="#34d399"/>
          <circle cx="9" cy="15" r="2" fill="#60a5fa"/><circle cx="15" cy="15" r="2" fill="white"/>
        </svg>)SVG"},

        {"sleep", R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">
          <defs><linearGradient id="slg" x1="0%" y1="0%" x2="100%" y2="100%">
            <stop offset="0%" stop-color="#a78bfa"/><stop offset="100%" stop-color="#7c3aed"/>
          </linearGradient></defs>
          <circle cx="12" cy="12" r="10" fill="url(#slg)"/>
          <path d="M15 8a5 5 0 1 1-5 7 4 4 0 0 0 5-7z" fill="white" opacity="0.9"/>
          <text x="16" y="9" font-size="6" fill="white" font-weight="bold">Z</text>
          <text x="18" y="7" font-size="5" fill="white" opacity="0.7" font-weight="bold">z</text>
        </svg>)SVG"},

        {"cancel", R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">
          <defs><linearGradient id="cg" x1="0%" y1="0%" x2="100%" y2="100%">
            <stop offset="0%" stop-color="#f87171"/><stop offset="100%" stop-color="#ef4444"/>
          </linearGradient></defs>
          <circle cx="12" cy="12" r="10" fill="url(#cg)"/>
          <circle cx="12" cy="12" r="6" fill="none" stroke="white" stroke-width="2"/>
          <line x1="8" y1="12" x2="16" y2="12" stroke="white" stroke-width="2" stroke-linecap="round"/>
        </svg>)SVG"},

        {"folder", R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">
          <defs><linearGradient id="fg" x1="0%" y1="0%" x2="100%" y2="100%">
            <stop offset="0%" stop-color="#fbbf24"/><stop offset="100%" stop-color="#f59e0b"/>
          </linearGradient></defs>
          <path d="M3 7V19a2 2 0 0 0 2 2h14a2 2 0 0 0 2-2V9a2 2 0 0 0-2-2h-6l-2-2H5a2 2 0 0 0-2 2z" fill="url(#fg)"/>
        </svg>)SVG"},
    };
    return m;
}

static qreal deviceRatio()
{
    if (auto *screen = QGuiApplication::primaryScreen())
        return screen->devicePixelRatio();
    return 1.0;
}

static QPixmap renderSvg(const QString &name, const QString &svgString, int size)
{
    const auto key = qMakePair(name, size);
    auto it = s_cache.constFind(key);
    if (it != s_cache.constEnd())
        return *it;

    // Renderuj u punoj rezoluciji ekrana (ostro na HiDPI)
    const qreal dpr = deviceRatio();
    const int px = qRound(size * dpr);

    QSvgRenderer renderer(svgString.toUtf8());
    QPixmap pixmap(px, px);
    pixmap.fill(Qt::transparent);
    {
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        renderer.render(&painter);
    }
    pixmap.setDevicePixelRatio(dpr);

    s_cache.insert(key, pixmap);
    return pixmap;
}

QIcon getIcon(const QString &name, int size)
{
    const auto &map = svgMap();
    auto it = map.constFind(name);
    if (it == map.constEnd())
        return QIcon();
    return QIcon(renderSvg(name, *it, size));
}

QPixmap getPixmap(const QString &name, int size)
{
    const auto &map = svgMap();
    auto it = map.constFind(name);
    if (it == map.constEnd())
        return QPixmap();
    return renderSvg(name, *it, size);
}

QString leadingEmoji(const QString &text)
{
    // Isti opseg kao MenuBuilder::stripEmojiPrefix: piktogrami, zastave
    // (regional indicators), simboli, varijacioni selektor i ZWJ sekvence
    static const QRegularExpression rx(QStringLiteral(
        "^[\\x{1F000}-\\x{1FFFF}\\x{2600}-\\x{27BF}\\x{2B00}-\\x{2BFF}"
        "\\x{FE0F}\\x{20E3}\\x{200D}]+"));
    const auto m = rx.match(text.trimmed());
    return m.hasMatch() ? m.captured(0) : QString();
}

static QFont emojiFont(int pixelSize)
{
    QFont f;
    // Prvo pravi emoji font u boji; Qt ce sam pasti na sistemski fallback
    f.setFamilies({QStringLiteral("Noto Color Emoji"), QStringLiteral("Twemoji"),
                   QStringLiteral("JoyPixels"), QStringLiteral("Segoe UI Emoji"),
                   QStringLiteral("Apple Color Emoji")});
    f.setPixelSize(pixelSize);
    f.setStyleStrategy(QFont::PreferAntialias);
    return f;
}

static bool emojiSupported(const QString &emoji)
{
    const QFont f = emojiFont(32);
    const QFontMetricsF fm(f);
    for (const char32_t cp : emoji.toUcs4()) {
        if (cp == 0xFE0F || cp == 0x200D || cp == 0x20E3)
            continue;
        if (!fm.inFontUcs4(cp))
            return false;   // nema glifa -> bio bi "tofu" kvadratic
    }
    return true;
}

QPixmap getEmojiPixmap(const QString &emoji, int size)
{
    static QHash<QPair<QString, int>, QPixmap> cache;
    const auto key = qMakePair(emoji, size);
    if (auto it = cache.constFind(key); it != cache.constEnd())
        return *it;

    QPixmap result;
    if (!emoji.isEmpty() && emojiSupported(emoji)) {
        const qreal dpr = deviceRatio();
        const int px = qRound(size * dpr);
        // Color emoji fontovi (CBDT) imaju bitmape ~109-136px; crtamo
        // veliko pa skaliramo -> ostro i centrirano na svakoj velicini
        const int big = 128;
        QPixmap canvas(big, big);
        canvas.fill(Qt::transparent);
        {
            QPainter p(&canvas);
            p.setRenderHint(QPainter::Antialiasing);
            p.setRenderHint(QPainter::TextAntialiasing);
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.setFont(emojiFont(int(big * 0.78)));
            p.drawText(QRect(0, 0, big, big), Qt::AlignCenter, emoji);
        }
        // Iseci providne ivice da emoji bude iste velicine kao SVG ikonice
        const QImage img = canvas.toImage();
        int l = big, t = big, r = -1, b = -1;
        for (int y = 0; y < big; ++y) {
            const auto *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
            for (int x = 0; x < big; ++x) {
                if (qAlpha(line[x]) > 8) {
                    l = std::min(l, x); r = std::max(r, x);
                    t = std::min(t, y); b = std::max(b, y);
                }
            }
        }
        if (r >= l && b >= t) {
            const QImage cropped = img.copy(QRect(QPoint(l, t), QPoint(r, b)));
            QPixmap out(px, px);
            out.fill(Qt::transparent);
            QPainter p(&out);
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            const QImage scaled = cropped.scaled(px, px, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            p.drawImage((px - scaled.width()) / 2, (px - scaled.height()) / 2, scaled);
            p.end();
            out.setDevicePixelRatio(dpr);
            result = out;
        }
    }
    cache.insert(key, result);
    return result;
}

QIcon getCategoryIcon(const QString &categoryName, int size)
{
    const QPixmap pm = getEmojiPixmap(leadingEmoji(categoryName), size);
    return pm.isNull() ? getIcon("radio", size) : QIcon(pm);
}

QIcon getThemeIcon(const QString &themeDisplayName, int size)
{
    const QPixmap pm = getEmojiPixmap(leadingEmoji(themeDisplayName), size);
    return pm.isNull() ? getIcon("palette", size) : QIcon(pm);
}

void clearCache()
{
    s_cache.clear();
}

} // namespace Icons
