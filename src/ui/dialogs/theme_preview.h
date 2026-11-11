#pragma once
#include <QWidget>
#include <QJsonObject>

// Kartica teme: minijatura tray menija nacrtana u toj temi + ime ispod.
class ThemePreview : public QWidget
{
    Q_OBJECT
public:
    ThemePreview(const QString &key, const QString &displayName,
                 const QJsonObject &theme, QWidget *parent = nullptr);

    QString key() const { return m_key; }
    void setSelected(bool selected);
    QSize sizeHint() const override { return {236, 214}; }

signals:
    void clicked(const QString &key);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void enterEvent(QEnterEvent *) override;
    void leaveEvent(QEvent *) override;

private:
    QString m_key;
    QString m_name;
    QJsonObject m_theme;
    bool m_selected = false;
    bool m_hover = false;

    void paintMenu(class QPainter &p, const QRectF &area);
};
