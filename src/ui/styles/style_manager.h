#pragma once
#include <QObject>
#include <QJsonObject>
#include <QString>
#include <QMap>

class StyleManager : public QObject
{
    Q_OBJECT
public:
    explicit StyleManager(QObject *parent = nullptr);

    QStringList getThemeNames() const;
    QString getThemeDisplayName(const QString &themeName) const;
    QJsonObject getTheme(const QString &themeName) const;
    QString generateMenuCss(const QJsonObject &theme) const;
    void reloadThemes();

    QMap<QString, QJsonObject> themes;

private:
    QStringList m_order;   // redosled iz themes.json (QJsonObject ga sortira)
    static QStringList topLevelKeys(const QByteArray &json);
    void loadThemes();
    QJsonObject getFallbackTheme() const;
};
