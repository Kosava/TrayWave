#include "general_settings.h"
#include "ui/tray_main.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QGroupBox>

GeneralSettingsTab::GeneralSettingsTab(TrayWave *tray, QWidget *parent)
    : QWidget(parent), m_tray(tray)
{
    initUi();
    loadSleepTimerState();
}

void GeneralSettingsTab::initUi()
{
    auto *layout = new QVBoxLayout(this);

    auto *sleepGroup = new QGroupBox("Sleep Timer");
    auto *sleepLayout = new QVBoxLayout(sleepGroup);

    m_sleepEnable = new QCheckBox("Enable sleep timer");

    auto *minLayout = new QHBoxLayout;
    minLayout->addWidget(new QLabel("Stop playback after:"));
    m_sleepMinutes = new QSpinBox;
    m_sleepMinutes->setRange(1, 480);
    m_sleepMinutes->setSuffix(" min");
    m_sleepMinutes->setValue(60);
    m_sleepMinutes->setEnabled(false);
    minLayout->addWidget(m_sleepMinutes);
    minLayout->addStretch();

    m_sleepQuit = new QCheckBox("Quit application when timer expires");
    m_sleepQuit->setEnabled(false);

    connect(m_sleepEnable, &QCheckBox::stateChanged, this, &GeneralSettingsTab::updateSleepControls);

    sleepLayout->addWidget(m_sleepEnable);
    sleepLayout->addLayout(minLayout);
    sleepLayout->addWidget(m_sleepQuit);

    auto *playbackGroup = new QGroupBox("Playback");
    auto *playbackLayout = new QVBoxLayout(playbackGroup);
    auto *cfg = m_tray->engine()->config();

    m_songNotify = new QCheckBox("Show a notification when the song changes");
    m_songNotify->setChecked(cfg->getShowSongInfo());
    m_resumeLast = new QCheckBox("Resume the last station on startup (if it was playing)");
    m_resumeLast->setChecked(cfg->get("resume_last_station", true).toBool());

    playbackLayout->addWidget(m_songNotify);
    playbackLayout->addWidget(m_resumeLast);

    layout->addWidget(playbackGroup);
    layout->addWidget(sleepGroup);
    layout->addStretch();

    setStyleSheet(
        "QGroupBox { border: 2px solid #e5e7eb; border-radius: 12px; margin-top: 12px; padding-top: 15px; background-color: white; }"
        "QCheckBox { font-size: 11px; color: #374151; spacing: 8px; }"
        "QCheckBox::indicator { width: 20px; height: 20px; border-radius: 4px; border: 2px solid #d1d5db; }"
        "QCheckBox::indicator:checked { background-color: #06b6d4; border-color: #06b6d4; }"
        "QSpinBox { font-size: 11px; padding: 4px; border: 1px solid #d1d5db; border-radius: 4px; background-color: white; }"
        "QSpinBox:hover { border-color: #9ca3af; }"
    );
}

void GeneralSettingsTab::updateSleepControls(int state)
{
    bool enabled = (state == Qt::Checked);
    m_sleepMinutes->setEnabled(enabled);
    m_sleepQuit->setEnabled(enabled);
}

void GeneralSettingsTab::loadSleepTimerState()
{
    auto info = m_tray->engine()->getSleepTimerInfo();
    if (info.value("active").toBool()) {
        m_sleepEnable->setChecked(true);
        m_sleepMinutes->setValue(info.value("minutes_set").toInt());
        m_sleepQuit->setChecked(info.value("quit_on_expire").toBool());
        updateSleepControls(Qt::Checked);
    }
}

void GeneralSettingsTab::applySettings()
{
    auto *engine = m_tray->engine();
    engine->config()->setShowSongInfo(m_songNotify->isChecked());
    engine->config()->set("resume_last_station", m_resumeLast->isChecked());

    const auto info = engine->getSleepTimerInfo();
    const bool active = info.value("active").toBool();

    if (m_sleepEnable->isChecked()) {
        // Ne restartuj odbrojavanje ako se nista nije promenilo
        const bool unchanged = active
            && info.value("minutes_set").toInt() == m_sleepMinutes->value()
            && info.value("quit_on_expire").toBool() == m_sleepQuit->isChecked();
        if (!unchanged)
            engine->setSleepTimer(m_sleepMinutes->value(), m_sleepQuit->isChecked());
    } else if (active) {
        engine->cancelSleepTimer();
    }
}
