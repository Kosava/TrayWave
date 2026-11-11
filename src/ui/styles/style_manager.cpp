#include "style_manager.h"
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QDir>
#include <QCoreApplication>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcStyle, "traywave.style")

StyleManager::StyleManager(QObject *parent)
    : QObject(parent)
{
    loadThemes();
}

void StyleManager::loadThemes()
{
    QStringList paths = {
        QStringLiteral(":/themes.json"),
        QDir(QCoreApplication::applicationDirPath()).filePath("themes.json"),
        QDir(QCoreApplication::applicationDirPath()).filePath("../resources/themes.json"),
        QStringLiteral("/usr/share/traywave/themes.json"),
        QStringLiteral("/usr/local/share/traywave/themes.json"),
    };
    paths.append(QDir(QCoreApplication::applicationDirPath()).filePath("../../resources/themes.json"));

    for (const auto &path : paths) {
        QFile file(path);
        if (!file.exists()) continue;
        if (!file.open(QIODevice::ReadOnly)) continue;

        QJsonParseError error;
        const QByteArray raw = file.readAll();
        auto doc = QJsonDocument::fromJson(raw, &error);
        file.close();

        if (error.error != QJsonParseError::NoError) {
            qCWarning(lcStyle) << "Failed to parse themes from" << path << error.errorString();
            continue;
        }

        QJsonObject obj = doc.object();
        for (auto it = obj.begin(); it != obj.end(); ++it)
            themes[it.key()] = it.value().toObject();
        m_order = topLevelKeys(raw);
        qCInfo(lcStyle) << "Loaded" << themes.size() << "themes from:" << path;
        return;
    }

    qCWarning(lcStyle) << "No themes.json found, using fallback";
    themes["teal"] = getFallbackTheme();
}

QJsonObject StyleManager::getFallbackTheme() const
{
    return QJsonObject{
        {"name", "Teal"},
        {"menu", QJsonObject{
            {"background", "rgba(255, 255, 255, 0.98)"},
            {"border_radius", "14px"},
            {"padding", "10px"},
            {"border", "1px solid rgba(6, 182, 212, 0.2)"}
        }},
        {"item", QJsonObject{
            {"padding", "10px 16px"},
            {"border_radius", "8px"},
            {"color", "#0f172a"},
            {"font_size", "13px"},
            {"margin", "2px 0px"},
            {"hover_background", "rgba(6, 182, 212, 0.1)"}
        }},
        {"separator", QJsonObject{
            {"height", "1px"},
            {"background", "rgba(6, 182, 212, 0.3)"},
            {"margin", "10px 0px"}
        }},
        {"header", QJsonObject{
            {"background", "#06b6d4"},
            {"padding", "14px 16px"},
            {"text_color", "white"}
        }}
    };
}

QStringList StyleManager::topLevelKeys(const QByteArray &json)
{
    // Minimalni skener: kljucevi na dubini 1, redom kojim su u fajlu
    QStringList keys;
    int depth = 0;
    bool inString = false, escape = false;
    int strStart = -1;
    QByteArray lastString;
    for (int i = 0; i < json.size(); ++i) {
        const char c = json[i];
        if (inString) {
            if (escape) { escape = false; continue; }
            if (c == '\\') { escape = true; continue; }
            if (c == '"') { inString = false; lastString = json.mid(strStart, i - strStart); }
            continue;
        }
        if (c == '"') { inString = true; strStart = i + 1; }
        else if (c == '{' || c == '[') ++depth;
        else if (c == '}' || c == ']') --depth;
        else if (c == ':' && depth == 1) keys << QString::fromUtf8(lastString);
    }
    return keys;
}

QStringList StyleManager::getThemeNames() const
{
    QStringList names;
    for (const auto &k : m_order)
        if (themes.contains(k) && !names.contains(k))
            names << k;
    for (const auto &k : themes.keys())   // fallback teme i sl.
        if (!names.contains(k))
            names << k;
    return names;
}

QString StyleManager::getThemeDisplayName(const QString &themeName) const
{
    auto it = themes.find(themeName);
    if (it == themes.end()) return themeName;
    return it->value("name").toString(themeName);
}

QJsonObject StyleManager::getTheme(const QString &themeName) const
{
    auto it = themes.find(themeName);
    if (it != themes.end()) return *it;
    if (!themes.isEmpty()) return themes.first();
    return getFallbackTheme();
}

QString StyleManager::generateMenuCss(const QJsonObject &theme) const
{
    auto menu = theme.value("menu").toObject();
    auto item = theme.value("item").toObject();
    auto sep = theme.value("separator").toObject();

    return QStringLiteral(
        "QMenu { background-color: %1; margin: 0px; padding: 0px; border: %2; border-radius: %3; }"
        "QMenu::item { padding: %4; margin: 0px; border: none; border-radius: %5; color: %6; font-size: %7; }"
        "QMenu::item:selected { background: %8; }"
        "QMenu::separator { height: 1px; margin: 4px 0px; padding: 0px; background: %9; }"
    ).arg(
        menu.value("background").toString("palette(base)"),
        menu.value("border").toString("1px solid palette(mid)"),
        menu.value("border_radius").toString("8px"),
        item.value("padding").toString("8px 16px"),
        item.value("border_radius").toString("4px"),
        item.value("color").toString("palette(text)"),
        item.value("font_size").toString("13px"),
        item.value("hover_background").toString("palette(highlight)"),
        sep.value("background").toString("palette(mid)")
    );
}

void StyleManager::reloadThemes()
{
    themes.clear();
    m_order.clear();
    loadThemes();
}
