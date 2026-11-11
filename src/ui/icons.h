#pragma once
#include <QIcon>
#include <QPixmap>
#include <QString>
#include <QHash>

namespace Icons {

QIcon getIcon(const QString &name, int size = 20);
QPixmap getPixmap(const QString &name, int size = 20);
// Ikonica od emoji-ja na pocetku imena ("🎸 Rock" -> 🎸 u boji);
// bez emoji-ja (ili bez emoji fonta) -> podrazumevana SVG ikonica
QIcon getCategoryIcon(const QString &categoryName, int size = 18);
QIcon getThemeIcon(const QString &themeDisplayName, int size = 18);
QPixmap getEmojiPixmap(const QString &emoji, int size);
// Emoji na pocetku teksta ("🇷🇸 EX-YU" -> "🇷🇸"), prazno ako ga nema
QString leadingEmoji(const QString &text);
void clearCache();

} // namespace Icons
