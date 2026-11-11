#include "style_settings_dialog.h"
#include "station_manager.h"
#include "general_settings.h"
#include "browse_stations_tab.h"
#include "theme_preview.h"
#include "ui/styles/theme_util.h"
#include "ui/menu_builder.h"
#include <QGridLayout>
#include <QFrame>
#include "ui/tray_main.h"
#include "ui/styles/style_manager.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTabWidget>
#include <QPushButton>
#include <QLabel>
#include <QFont>
#include <QScrollArea>

StyleSettingsDialog::StyleSettingsDialog(StationsManager *manager, TrayWave *tray, QWidget *parent)
    : BaseDialog(parent), m_manager(manager), m_tray(tray), m_selectedStyle(tray->currentStyle())
{
    setWindowTitle("TrayWave Settings");
    setMinimumSize(1000, 700);
    setWindowIconFromFile();
    initUi();
}

void StyleSettingsDialog::initUi()
{
    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(20);

    auto *headerLayout = new QHBoxLayout;
    auto *titleLabel = new QLabel(QStringLiteral("⚙️ TrayWave Settings"));
    titleLabel->setFont(QFont(QString(), 18, QFont::Bold));
    headerLayout->addWidget(titleLabel);
    headerLayout->addStretch();
    layout->addLayout(headerLayout);

    m_generalTab = new GeneralSettingsTab(m_tray);

    auto *tabs = new QTabWidget;
    tabs->addTab(new StationManagerTab(m_manager, this), QString::fromUtf8("\xF0\x9F\x93\xBB Stations"));
    tabs->addTab(new BrowseStationsTab(m_manager, m_tray), QString::fromUtf8("\xF0\x9F\x94\x8D Browse"));
    tabs->addTab(createAppearanceTab(), QString::fromUtf8("\xF0\x9F\x8E\xA8 Appearance"));
    tabs->addTab(m_generalTab, QString::fromUtf8("\xF0\x9F\x94\xA7 General"));
    layout->addWidget(tabs);

    auto *btnLayout = new QHBoxLayout;
    btnLayout->addStretch();

    auto *closeBtn = new QPushButton("Close");
    closeBtn->setFixedSize(120, 40);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    closeBtn->setStyleSheet(
        "QPushButton { background: #e5e7eb; color: #374151; border-radius: 8px; font-weight: bold; }"
        "QPushButton:hover { background: #d1d5db; }");

    auto *applyBtn = new QPushButton("Apply");
    applyBtn->setFixedSize(120, 40);
    applyBtn->setFont(QFont(QString(), 10, QFont::Bold));
    connect(applyBtn, &QPushButton::clicked, this, &StyleSettingsDialog::applySettings);
    applyBtn->setStyleSheet(
        "QPushButton { background: qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 #06b6d4,stop:1 #0891b2); color: white; border-radius: 8px; font-weight: bold; }"
        "QPushButton:hover { background: qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 #0891b2,stop:1 #0e7490); }");

    btnLayout->addWidget(closeBtn);
    btnLayout->addWidget(applyBtn);
    layout->addLayout(btnLayout);

    setStyleSheet(
        "QDialog { background-color: #fafafa; }"
        "QTabWidget::pane { border: 2px solid #e5e7eb; border-radius: 8px; background: white; }"
        "QTabBar::tab { padding: 10px 20px; margin-right: 5px; background: #e5e7eb; border-top-left-radius: 8px; border-top-right-radius: 8px; }"
        "QTabBar::tab:selected { background: white; color: #06b6d4; font-weight: bold; }");
}

QWidget *StyleSettingsDialog::createAppearanceTab()
{
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto *content = new QWidget;
    content->setObjectName("appearanceContent");
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(20, 16, 20, 20);
    layout->setSpacing(6);

    auto *hint = new QLabel("Click a theme to apply it right away.");
    hint->setStyleSheet("color: #6b7280;");
    layout->addWidget(hint);

    const StyleManager *sm = m_tray->menuStyleManager();
    QStringList light, dark;
    for (const auto &key : sm->getThemeNames()) {
        const auto bg = sm->getTheme(key).value("menu").toObject().value("background").toString("white");
        (ThemeUtil::luminance(bg) < 0.5 ? dark : light) << key;
    }

    constexpr int kColumns = 4;
    auto addSection = [&](const QString &title, const QStringList &keys) {
        if (keys.isEmpty()) return;
        auto *label = new QLabel(QStringLiteral("%1  \u00B7  %2").arg(title).arg(keys.size()));
        label->setFont(QFont(QString(), 11, QFont::Bold));
        label->setStyleSheet("color: #374151; margin-top: 14px;");
        layout->addWidget(label);

        auto *grid = new QGridLayout;
        grid->setHorizontalSpacing(8);
        grid->setVerticalSpacing(8);
        for (int i = 0; i < keys.size(); ++i) {
            const QString &key = keys[i];
            const QString name = MenuBuilder::stripEmojiPrefix(sm->getThemeDisplayName(key));
            auto *card = new ThemePreview(key, name, sm->getTheme(key));
            card->setSelected(key == m_selectedStyle);
            connect(card, &ThemePreview::clicked, this, &StyleSettingsDialog::selectStyle);
            m_styleWidgets[key] = card;
            grid->addWidget(card, i / kColumns, i % kColumns, Qt::AlignLeft | Qt::AlignTop);
        }
        grid->setColumnStretch(kColumns, 1);
        layout->addLayout(grid);
    };

    addSection("Light themes", light);
    addSection("Dark themes", dark);
    layout->addStretch();

    content->setStyleSheet("QWidget#appearanceContent { background: white; }");
    scroll->setWidget(content);
    return scroll;
}

void StyleSettingsDialog::selectStyle(const QString &styleName)
{
    m_selectedStyle = styleName;
    for (auto it = m_styleWidgets.begin(); it != m_styleWidgets.end(); ++it)
        it.value()->setSelected(it.key() == styleName);
    // Odmah primeni (bez Apply), bez obavestenja pri svakom kliku
    if (styleName != m_tray->currentStyle())
        m_tray->changeMenuStyle(styleName, false);
}

void StyleSettingsDialog::applySettings()
{
    // Ranije se General tab nikad nije primenjivao
    if (m_generalTab)
        m_generalTab->applySettings();


    // Stanice: StationsManager::saveStations() vec emituje stationsChanged ->
    // TrayWave::rebuildMenu, pa ovde nema dodatnog rebuild-a.
    emit stationsModified();
    accept();
}
