#include "text_sanitize.h"
#include <Qt>
#include <QTextDocument>

namespace TextSanitize {

static bool isUnsafe(char32_t c)
{
    if (c < 0x20 || (c >= 0x7F && c <= 0x9F))
        return true;                                  // kontrolni znakovi
    if ((c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069))
        return true;                                  // bidi override/isolate
    if (c == 0xFFFE || c == 0xFFFF)
        return true;
    return false;
}

QString elide(const QString &text, int maxLen)
{
    if (maxLen <= 0)
        return {};
    const QList<uint> cps = text.toUcs4();
    if (cps.size() <= maxLen)
        return text;
    QList<uint> head = cps.mid(0, maxLen - 1);
    // ne ostavljaj "polovinu" ZWJ sekvence ili zastave na kraju
    while (!head.isEmpty() && (head.last() == 0x200D || head.last() == 0xFE0F))
        head.removeLast();
    return QString::fromUcs4(reinterpret_cast<const char32_t *>(head.constData()), head.size())
           + QChar(0x2026);
}

QString clean(const QString &text, int maxLen)
{
    QString out;
    out.reserve(qMin(text.size(), maxLen * 2 + 8));
    bool lastSpace = false;
    for (const char32_t c : text.toUcs4()) {
        const bool space = (c == ' ' || c == '\t' || c == '\n' || c == '\r');
        if (space) {
            if (!lastSpace && !out.isEmpty())
                out += QLatin1Char(' ');
            lastSpace = true;
            continue;
        }
        if (isUnsafe(c))
            continue;
        out += QString::fromUcs4(&c, 1);
        lastSpace = false;
        if (out.size() > maxLen * 4)   // grubo ogranicenje pre konacnog skracivanja
            break;
    }
    return elide(out.trimmed(), maxLen);
}

QString richSafe(const QString &text)
{
    if (!Qt::mightBeRichText(text))
        return text;
    // "<qt>" forsira rich-text rezim, a escape osigurava da se sve vidi doslovno
    QString escaped = text.toHtmlEscaped();
    escaped.replace(QLatin1Char('\n'), QStringLiteral("<br>"));
    return QStringLiteral("<qt>") + escaped + QStringLiteral("</qt>");
}

} // namespace TextSanitize
