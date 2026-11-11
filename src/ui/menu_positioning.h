#pragma once
#include <QPoint>

class MenuPositioner
{
public:
    // anchor = tacka klika (koordinate od panela ili QCursor::pos())
    static QPoint calculatePosition(const QPoint &anchor, int menuHeight = 500, int menuWidth = 280);
};
