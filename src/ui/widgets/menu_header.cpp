#include "menu_header.h"
#include <QVBoxLayout>
#include "core/text_sanitize.h"

MenuHeader::MenuHeader(QWidget *parent)
    : QWidget(parent), m_textColor("white"), m_background("#06b6d4")
{
    setFixedHeight(90);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 10, 16, 10);
    layout->setSpacing(2);
    m_stationLabel = new QLabel(QString::fromUtf8("\xF0\x9F\x8E\xB5 TrayWave Radio"));
    m_artistLabel = new QLabel();
    m_nowPlaying = new QLabel("No station playing");
    // Naslov pesme dolazi sa servera stanice: nikad ga ne tumaci kao HTML
    for (QLabel *l : {m_stationLabel, m_artistLabel, m_nowPlaying})
        l->setTextFormat(Qt::PlainText);
    layout->addWidget(m_stationLabel);
    layout->addWidget(m_artistLabel);
    layout->addWidget(m_nowPlaying);
}

void MenuHeader::applyTheme(const QString &background, const QString &textColor,
                            const QString &, const QString &borderRadius,
                            const QString &borderBottom, const QString &itemColor)
{
    // Header ima svoju boju teksta (npr. beo tekst na teal pozadini);
    // boja stavki je samo rezerva ako tema ne zada text_color
    m_textColor = textColor.isEmpty() ? itemColor : textColor;
    m_background = background;
    const QString bb = borderBottom.isEmpty() ? QString() : QStringLiteral("border-bottom: %1;").arg(borderBottom);
    // QSS border-radius prima jednu vrednost ("10px 10px 0 0" -> "10px")
    const QString radius = borderRadius.section(QLatin1Char(' '), 0, 0, QString::SectionSkipEmpty);
    const QString bg = background.trimmed().startsWith(QLatin1String("qlineargradient"))
        ? background
        : QStringLiteral("qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 %1, stop:1 %2)")
              .arg(background, darkenColor(background, 0.08));
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(QStringLiteral("MenuHeader { background: %1; border-radius: %2; %3 }")
                  .arg(bg, radius.isEmpty() ? QStringLiteral("0px") : radius, bb));
    updateLabelStyles();
}

QString MenuHeader::darkenColor(const QString &color, double factor) const
{
    if (color.startsWith('#') && color.length() == 7) {
        bool ok;
        int r = int(color.mid(1, 2).toInt(&ok, 16) * (1.0 - factor));
        int g = int(color.mid(3, 2).toInt(&ok, 16) * (1.0 - factor));
        int b = int(color.mid(5, 2).toInt(&ok, 16) * (1.0 - factor));
        return QStringLiteral("#%1%2%3").arg(r, 2, 16, QChar('0')).arg(g, 2, 16, QChar('0')).arg(b, 2, 16, QChar('0'));
    }
    return color;
}

void MenuHeader::updateLabelStyles()
{
    m_stationLabel->setStyleSheet(QStringLiteral("QLabel { font-size: 10px; color: %1; background: transparent; }").arg(m_textColor));
    m_artistLabel->setStyleSheet(QStringLiteral("QLabel { font-size: 14px; font-weight: bold; color: %1; background: transparent; }").arg(m_textColor));
    m_nowPlaying->setStyleSheet(QStringLiteral("QLabel { font-size: 12px; font-style: italic; color: %1; background: transparent; }").arg(m_textColor));
}

void MenuHeader::updateContent(const QString &station, const QString &artist, const QString &title)
{
    using TextSanitize::elide;
    if (!station.isEmpty()) {
        m_stationLabel->setText(QString::fromUtf8("\xF0\x9F\x8E\xB5 ") + elide(station, 33));
        m_artistLabel->setText(elide(artist, 29));
        if (!title.isEmpty())
            m_nowPlaying->setText(QStringLiteral("\u266A ") + elide(title, 31));
        else if (!artist.isEmpty())
            m_nowPlaying->clear();
        else
            m_nowPlaying->setText(QStringLiteral("\u266A Now playing..."));
    } else {
        m_stationLabel->setText(QString::fromUtf8("\xF0\x9F\x8E\xB5 TrayWave Radio"));
        m_artistLabel->clear();
        m_nowPlaying->setText("No station playing");
    }
}
