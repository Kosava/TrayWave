#pragma once
// Tumacenje boja iz themes.json: "#rrggbb", "#rrggbbaa", "rgba(r,g,b,a)",
// "rgb(r,g,b)", imenovane boje ("white") i "qlineargradient(...)".
#include <QBrush>
#include <QColor>
#include <QRectF>
#include <QString>

namespace ThemeUtil {

// Jedna boja; za gradijent vraca boju prvog stop-a
QColor color(const QString &spec, const QColor &fallback = Qt::transparent);
// Cetka za crtanje; gradijent se rasteze preko 'rect'
QBrush brush(const QString &spec, const QRectF &rect, const QColor &fallback = Qt::transparent);
// "1px solid rgba(...)" -> boja i debljina
QColor borderColor(const QString &border, const QColor &fallback = Qt::transparent);
int borderWidth(const QString &border);
// "12px" ili "10px 10px 0 0" -> 12 / 10
double radius(const QString &spec, double fallback = 0.0);
// Prosecna svetlina pozadine (0..1), za podelu na svetle/tamne teme
double luminance(const QString &spec);

} // namespace ThemeUtil
