#pragma once
// Pomocne funkcije za tekst koji dolazi SPOLJA (radio stream, radio-browser.info,
// D-Bus). Takav tekst se nikad ne sme tumaciti kao HTML/markup.
#include <QString>

namespace TextSanitize {

// Uklanja kontrolne znakove (C0/C1, DEL) i Unicode bidi "override" znakove
// (U+202A-202E, U+2066-2069) kojima se tekst moze vizuelno lazirati,
// sabija razmake i skracuje na maxLen (bez cepanja emoji-ja na pola).
QString clean(const QString &text, int maxLen = 200);

// Skracuje na maxLen vidljivih znakova uz "…", ne cepa surrogate parove
QString elide(const QString &text, int maxLen);

// Za mesta koja automatski prepoznaju rich text (QToolTip, QLabel sa
// Qt::AutoText, balon poruke): tekst sa "<...>" se prikazuje doslovno.
QString richSafe(const QString &text);

// Za tela obavestenja na serverima koji podrzavaju "body-markup"
inline QString markupEscape(const QString &text) { return text.toHtmlEscaped(); }

} // namespace TextSanitize
