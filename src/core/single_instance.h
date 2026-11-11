#pragma once
// Jedna instanca po korisniku preko QLocalServer-a (Unix socket).
// Druga pokrenuta instanca salje komandu prvoj i odmah izlazi.
#include <QObject>
#include <QString>

class QLocalServer;

class SingleInstance : public QObject
{
    Q_OBJECT
public:
    explicit SingleInstance(QObject *parent = nullptr);

    // $XDG_RUNTIME_DIR/traywave.sock (po korisniku)
    static QString socketPath();
    // true = postoji pokrenuta instanca i primila je komandu
    static bool sendToRunning(const QString &command, int timeoutMs = 1500);

    bool listen();

signals:
    void commandReceived(const QString &command);

private:
    QLocalServer *m_server = nullptr;   // pravi se jednom u listen()
};
