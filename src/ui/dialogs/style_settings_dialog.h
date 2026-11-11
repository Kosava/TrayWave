#pragma once
#include "base_dialog.h"
#include <QMap>

class StationsManager;
class TrayWave;
class QWidget;
class GeneralSettingsTab;
class ThemePreview;

class StyleSettingsDialog : public BaseDialog
{
    Q_OBJECT
public:
    StyleSettingsDialog(StationsManager *manager, TrayWave *tray, QWidget *parent = nullptr);

signals:
    void stationsModified();

private:
    StationsManager *m_manager;
    TrayWave *m_tray;
    QString m_selectedStyle;
    QMap<QString, ThemePreview *> m_styleWidgets;
    GeneralSettingsTab *m_generalTab = nullptr;

    void initUi();
    QWidget *createAppearanceTab();
    void selectStyle(const QString &styleName);

private slots:
    void applySettings();
};
