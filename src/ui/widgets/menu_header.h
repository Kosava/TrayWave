#pragma once
#include <QWidget>
#include <QLabel>

class MenuHeader : public QWidget
{
    Q_OBJECT
public:
    explicit MenuHeader(QWidget *parent = nullptr);

    void applyTheme(const QString &background, const QString &textColor,
                    const QString &padding, const QString &borderRadius,
                    const QString &borderBottom, const QString &itemColor = {});

    void updateContent(const QString &station = {},
                       const QString &artist = {},
                       const QString &title = {});

private:
    QLabel *m_stationLabel;
    QLabel *m_artistLabel;
    QLabel *m_nowPlaying;
    QString m_textColor;
    QString m_background;

    void updateLabelStyles();
    QString darkenColor(const QString &color, double factor) const;
};
