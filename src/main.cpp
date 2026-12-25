#include <QApplication>
#include <QCoreApplication>
#include <QCommandLineParser>
#include <QTimer>
#include <QLockFile>
#include "core/single_instance.h"
#include "ui/tray_main.h"

namespace {
const QList<QCommandLineOption> &commandOptions()
{
    // ime opcije == ime komande u TrayWave::handleCommand
    static const QList<QCommandLineOption> opts = {
        {"toggle",      "Play last station / stop."},
        {"play",        "Start playing (last station)."},
        {"stop",        "Stop playback."},
        {"next",        "Next station in the current category."},
        {"previous",    "Previous station in the current category."},
        {"volume-up",   "Volume +5%."},
        {"volume-down", "Volume -5%."},
        {"mute",        "Toggle mute."},
        {"menu",        "Open the tray menu."},
        {"settings",    "Open settings."},
        {"quit",        "Quit the running instance."},
    };
    return opts;
}
}

int main(int argc, char *argv[])
{
    // Korak 1: komandna linija i prosledjivanje vec pokrenutoj instanci BEZ GUI-ja,
    // da "traywave --quit" / "--volume-up" rade i iz terminala bez ekrana (SSH, TTY)
    QString command = QStringLiteral("activate");
    {
        QCoreApplication probe(argc, argv);
        probe.setApplicationName("TrayWave");
        probe.setApplicationVersion(TRAYWAVE_VERSION);

        QCommandLineParser parser;
        parser.setApplicationDescription(
            "Internet radio in your system tray.\n"
            "Commands are sent to the running instance (useful for keyboard shortcuts).");
        parser.addHelpOption();
        parser.addVersionOption();
        parser.addOptions(commandOptions());
        parser.process(probe);

        for (const auto &opt : commandOptions()) {
            if (parser.isSet(opt)) {
                command = opt.names().first();
                break;
            }
        }

        // Vec radi? Prosledi komandu i izadji (nema druge ikonice i drugog radija)
        const auto delivery = SingleInstance::sendToRunning(command);
        if (delivery == SingleInstance::Delivery::Confirmed)
            return 0;
        if (delivery == SingleInstance::Delivery::Failed) {
            qWarning() << "TrayWave did not acknowledge the command";
            return 1;
        }
        if (command == QLatin1String("quit"))
            return 0;   // nema sta da se gasi
    }

    // Korak 2: pravi GUI start
    // Force Qt rendering instead of native menus
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qputenv("QT_STYLE_OVERRIDE", "Fusion");

    QApplication app(argc, argv);
    app.setApplicationName("TrayWave");
    app.setApplicationVersion(TRAYWAVE_VERSION);
    app.setDesktopFileName("traywave");
    app.setQuitOnLastWindowClosed(false);

    SingleInstance instance;
    const QString socketPath = SingleInstance::socketPath();
    if (socketPath.isEmpty()) {
        qWarning() << "Private runtime directory unavailable, CLI disabled";
    } else {
        // Serijalizuj proveru i uklanjanje zaostalog socketa tokom starta.
        QLockFile startup(socketPath + ".lock");
        if (!startup.tryLock(1500))
            return 1;
        const auto delivery = SingleInstance::sendToRunning(command);
        if (delivery == SingleInstance::Delivery::Confirmed)
            return 0;
        if (delivery == SingleInstance::Delivery::Failed || !instance.listen())
            return 1;
    }

    TrayWave tray;
    QObject::connect(&instance, &SingleInstance::commandReceived, &tray, &TrayWave::handleCommand);

    // npr. "traywave --toggle" kad app jos ne radi: pokreni ga i izvrsi komandu
    if (command != QLatin1String("activate"))
        QTimer::singleShot(0, &tray, [&tray, command]() { tray.handleCommand(command); });

    qInfo() << "TrayWave started";
    return app.exec();
}
