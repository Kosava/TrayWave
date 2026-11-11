#pragma once
#include <QDialog>
#include <QLabel>

class BaseDialog : public QDialog
{
    Q_OBJECT
public:
    explicit BaseDialog(QWidget *parent = nullptr);

protected:
    bool setWindowIconFromFile(const QString &iconName = "traywave-playing.png");
    QString findLocalIcon(const QString &iconName) const;
    void setFallbackLogo(QLabel *label, int size = 48);
};
