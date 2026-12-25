#pragma once
#include <QWidget>
#include <QCheckBox>
#include <QSpinBox>

class TrayWave;

class GeneralSettingsTab : public QWidget
{
    Q_OBJECT
public:
    explicit GeneralSettingsTab(TrayWave *tray, QWidget *parent = nullptr);
    void applySettings();

private:
    TrayWave *m_tray;
    QCheckBox *m_sleepEnable;
    QSpinBox *m_sleepMinutes;
    QCheckBox *m_sleepQuit;
    QCheckBox *m_songNotify;
    QCheckBox *m_resumeLast;

    void initUi();
    void loadSleepTimerState();

private slots:
    void updateSleepControls(bool enabled);
};
