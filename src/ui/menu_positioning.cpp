#include "menu_positioning.h"
#include <QGuiApplication>
#include <QScreen>
#include <algorithm>

QPoint MenuPositioner::calculatePosition(const QPoint &anchor, int menuHeight, int menuWidth)
{
    auto *screen = QGuiApplication::screenAt(anchor);
    if (!screen) screen = QGuiApplication::primaryScreen();

    QRect screenGeo = screen->availableGeometry();
    menuHeight = std::min(menuHeight, screenGeo.height() - 50);

    int distFromRight = screenGeo.right() - anchor.x();
    int distFromBottom = screenGeo.bottom() - anchor.y();

    int x, y;

    if (distFromBottom < 150) {
        // Tray na dnu
        y = screenGeo.bottom() - menuHeight;
        x = (distFromRight < 400) ? screenGeo.right() - menuWidth
                                  : anchor.x() - menuWidth / 2;
    } else if (distFromRight < 200) {
        x = screenGeo.right() - menuWidth;
        y = anchor.y() - menuHeight / 2;
    } else {
        x = anchor.x() - menuWidth / 2;
        y = (anchor.y() > screenGeo.center().y()) ? anchor.y() - menuHeight - 10
                                                  : anchor.y() + 10;
    }

    x = std::clamp(x, screenGeo.left(), std::max(screenGeo.left(), screenGeo.right() - menuWidth));
    y = std::clamp(y, screenGeo.top(), std::max(screenGeo.top(), screenGeo.bottom() - menuHeight));

    return QPoint(x, y);
}
