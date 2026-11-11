#pragma once
#include <QWidget>
#include <QSlider>
#include <QLabel>
#include <QTimer>
#include <QJsonObject>

class AudioEngine;

class VolumePopup : public QWidget
{
    Q_OBJECT
public:
    explicit VolumePopup(AudioEngine *engine, QWidget *parent = nullptr);

    void applyTheme(const QJsonObject &theme);
    void showAtCursor();
    void showAt(const QPoint &anchor);

public slots:
    void updateSlider(int value);

protected:
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private slots:
    void onSliderChanged(int value);

private:
    AudioEngine *m_engine;
    QJsonObject m_theme;
    QSlider *m_slider;
    QLabel *m_label;
    QTimer m_hideTimer;

    void setupUi();
    void applyThemeCss();
    QColor parseColor(const QString &colorStr, const QColor &fallback) const;
    QString darkenOrLighten(const QString &bgColor) const;
};
