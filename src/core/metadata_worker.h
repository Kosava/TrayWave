#pragma once
#include <QThread>
#include <QString>
#include <QAtomicInt>
#include <functional>

class QAbstractSocket;

class MetadataWorker : public QThread
{
    Q_OBJECT
public:
    explicit MetadataWorker(QObject *parent = nullptr);

    // Postavlja URL i pokrece nit. Pozivati samo kad nit NE radi
    // (posle stopWorker() + wait()).
    void startWorker(const QString &url);
    // Signalizira kraj; nit izlazi za najvise ~250 ms.
    void stopWorker();

signals:
    void metadataFound(const QString &artist, const QString &title);

protected:
    void run() override;

private:
    enum class StreamResult { Reconnect, Poll, Redirect };

    QString m_url;            // pise se samo pre start(), cita samo nit
    QAtomicInt m_running;
    QString m_lastTitle;      // koristi samo nit

    bool keepRunning() const;
    bool waitSliced(QAbstractSocket *sock, int totalMs, const std::function<bool()> &step) const;
    void sleepInterruptible(int ms) const;

    QAbstractSocket *openSocket(const QString &url);
    StreamResult readStream(QAbstractSocket *sock, const QString &baseUrl, QString &redirectUrl);

    void parseMetadata(const QString &metaString);
    void emitTitle(const QString &title);
    static QString decodeMeta(QByteArray bytes);
    QString sanitizeMetadata(const QString &text, int maxLen = 200) const;
};
