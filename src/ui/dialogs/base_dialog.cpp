#include "base_dialog.h"
#include <QDir>
#include <QFile>
#include <QCoreApplication>
#include <QIcon>
#include <QFont>

BaseDialog::BaseDialog(QWidget *parent) : QDialog(parent) {}

bool BaseDialog::setWindowIconFromFile(const QString &iconName)
{
    QString path = findLocalIcon(iconName);
    if (!path.isEmpty()) {
        QIcon icon(path);
        if (!icon.isNull()) { setWindowIcon(icon); return true; }
    }
    QIcon fb = QIcon::fromTheme("audio-x-generic");
    if (!fb.isNull()) { setWindowIcon(fb); return true; }
    return false;
}

QString BaseDialog::findLocalIcon(const QString &iconName) const
{
    QStringList paths = {
        QStringLiteral(":/icons/") + iconName,
        QDir(QCoreApplication::applicationDirPath()).filePath("../resources/icons/" + iconName),
        QDir(QCoreApplication::applicationDirPath()).filePath("../../resources/icons/" + iconName),
        QDir(QCoreApplication::applicationDirPath()).filePath("resources/icons/" + iconName),
        QStringLiteral("/usr/share/traywave/icons/") + iconName,
        QStringLiteral("/usr/local/share/traywave/icons/") + iconName,
        QDir::homePath() + "/.local/share/traywave/icons/" + iconName,
    };
    for (const auto &p : paths)
        if (QFile::exists(p)) return p;
    return {};
}

void BaseDialog::setFallbackLogo(QLabel *label, int size)
{
    label->setText(QString::fromUtf8("\xF0\x9F\x8E\xB5"));
    label->setFont(QFont(QString(), size / 2));
    label->setFixedSize(size + 2, size + 2);
    label->setAlignment(Qt::AlignCenter);
}
