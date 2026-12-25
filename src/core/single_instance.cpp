#include "single_instance.h"
#include <QLocalServer>
#include <QDeadlineTimer>
#include <QLocalSocket>
#include <QStandardPaths>
#include <QDir>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcInstance, "traywave.instance")

SingleInstance::SingleInstance(QObject *parent)
    : QObject(parent)
{
}

QString SingleInstance::socketPath()
{
    // RuntimeLocation je uvek privatan direktorijum korisnika (XDG_RUNTIME_DIR ili
    // /tmp/runtime-<user> sa pravima 0700 koje Qt proverava). Bez njega nema
    // single-instance moda — deljeni /tmp bi drugom korisniku dozvolio da
    // "zauzme" ime socketa.
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (dir.isEmpty())
        return {};
    return dir + QStringLiteral("/traywave.sock");
}

SingleInstance::Delivery SingleInstance::sendToRunning(const QString &command, int timeoutMs)
{
    const QString path = socketPath();
    if (path.isEmpty())
        return Delivery::NoServer;
    QLocalSocket socket;
    socket.connectToServer(path);
    if (!socket.waitForConnected(timeoutMs))
        return Delivery::NoServer;

    const QByteArray line = command.toUtf8() + '\n';
    if (socket.write(line) != line.size())
        return Delivery::Failed;
    QDeadlineTimer deadline(timeoutMs);
    while (!socket.canReadLine()) {
        if (deadline.hasExpired() || !socket.waitForReadyRead(deadline.remainingTime()))
            return Delivery::Failed;
    }
    return socket.readLine() == "ok\n" ? Delivery::Confirmed : Delivery::Failed;
}

bool SingleInstance::listen()
{
    m_server = new QLocalServer(this);
    m_server->setSocketOptions(QLocalServer::UserAccessOption);

    const QString path = socketPath();
    if (path.isEmpty())
        return false;
    if (!m_server->listen(path)) {
        // Neko vec slusa? (npr. prva instanca je bila zauzeta pa nije odgovorila
        // na vreme) -> ne otimaj joj socket
        QLocalSocket probe;
        probe.connectToServer(path);
        if (probe.waitForConnected(300)) {
            qCWarning(lcInstance) << "Another instance is listening on" << path;
            return false;
        }
        // Ostatak od srusene instance: socket fajl postoji, ali niko ne slusa
        QLocalServer::removeServer(path);
        if (!m_server->listen(path)) {
            qCWarning(lcInstance) << "Cannot listen on" << path << m_server->errorString();
            return false;
        }
    }

    connect(m_server, &QLocalServer::newConnection, this, [this]() {
        while (QLocalSocket *client = m_server->nextPendingConnection()) {
            connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
            client->setReadBufferSize(4097);
            connect(client, &QLocalSocket::readyRead, this, [this, client]() {
                if (client->bytesAvailable() > 4096) {
                    client->abort();
                    return;
                }
                while (client->canReadLine()) {
                    const QByteArray line = client->readLine().trimmed();
                    if (line.isEmpty() || line.size() > 64) {
                        client->abort();
                        return;
                    }
                    emit commandReceived(QString::fromUtf8(line));
                    client->write("ok\n");
                    client->flush();
                }
            });
        }
    });
    qCDebug(lcInstance) << "Listening on" << path;
    return true;
}
