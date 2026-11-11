#include "about_dialog.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QFrame>
#include <QFont>
#include <QPixmap>
#include <QCoreApplication>

AboutDialog::AboutDialog(QWidget *parent)
    : BaseDialog(parent)
{
    setWindowTitle("About TrayWave");
    setFixedSize(400, 500);
    setModal(true);
    setWindowIconFromFile();
    initUi();
}

void AboutDialog::initUi()
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(30, 30, 30, 30);
    layout->setSpacing(15);

    auto *titleLayout = new QHBoxLayout;

    auto *logoLabel = new QLabel;
    QString iconPath = findLocalIcon("traywave-playing.png");
    QPixmap pixmap(iconPath);
    if (!iconPath.isEmpty() && !pixmap.isNull())
        logoLabel->setPixmap(pixmap.scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    else
        setFallbackLogo(logoLabel, 64);
    logoLabel->setFixedSize(70, 70);
    logoLabel->setAlignment(Qt::AlignCenter);
    titleLayout->addWidget(logoLabel);

    auto *titleContainer = new QVBoxLayout;
    auto *title = new QLabel("TrayWave");
    title->setFont(QFont(QString(), 24, QFont::Bold));
    title->setStyleSheet("color: #06b6d4;");

    auto *subtitle = new QLabel("Radio player for your system tray");
    subtitle->setFont(QFont(QString(), 10));
    subtitle->setStyleSheet("color: #6b7280;");

    titleContainer->addWidget(title);
    titleContainer->addWidget(subtitle);
    titleLayout->addLayout(titleContainer);
    layout->addLayout(titleLayout);

    auto *sep = new QFrame;
    sep->setFrameShape(QFrame::HLine);
    sep->setStyleSheet("border: 1px solid #e5e7eb; margin: 15px 0px;");
    layout->addWidget(sep);

    auto *info = new QLabel(QStringLiteral(
        "<div style='font-size: 11px; color: #374151; line-height: 1.6;'>"
        "<p><b>Version:</b> %1 (C++ Port)</p>"
        "<p><b>Description:</b> A modern system tray radio player with support for "
        "multiple stations and custom styles.</p>"
        "<p><b>Features:</b></p>"
        "<ul>"
        "<li>Stream online radio stations</li>"
        "<li>Customizable menu styles</li>"
        "<li>Sleep timer functionality</li>"
        "<li>Song notifications</li>"
        "<li>Station management</li>"
        "</ul>"
        "<p><b>Controls:</b></p>"
        "<ul>"
        "<li>Left click: Menu &nbsp;|&nbsp; Right click: Quick menu</li>"
        "<li>Mouse wheel over tray icon: Adjust volume</li>"
        "<li>Middle / double click: Volume slider</li>"
        "</ul>"
        "</div>"
    ).arg(QCoreApplication::applicationVersion()));
    info->setWordWrap(true);
    info->setTextFormat(Qt::RichText);
    layout->addWidget(info);

    auto *license = new QLabel(QString::fromUtf8("\xC2\xA9 2024 TrayWave. Released under MIT License."));
    license->setFont(QFont(QString(), 8));
    license->setStyleSheet("color: #9ca3af; margin-top: 15px;");
    license->setAlignment(Qt::AlignCenter);
    layout->addWidget(license);

    auto *closeBtn = new QPushButton("Close");
    closeBtn->setFixedSize(120, 35);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    closeBtn->setStyleSheet(
        "QPushButton { background-color: #06b6d4; color: white; border-radius: 6px; font-weight: bold; }"
        "QPushButton:hover { background-color: #0891b2; }");

    auto *btnLayout = new QHBoxLayout;
    btnLayout->addStretch();
    btnLayout->addWidget(closeBtn);
    btnLayout->addStretch();
    layout->addLayout(btnLayout);

    setStyleSheet("QDialog { background-color: #fafafa; } QLabel { background-color: transparent; }");
}
