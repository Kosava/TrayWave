#include "metadata_worker.h"
#include <QTcpSocket>
#include <QSslSocket>
#include <QUrl>
#include <QRegularExpression>
#include <QStringDecoder>
#include <QElapsedTimer>
#include <QLoggingCategory>
#include <QCoreApplication>
#include "text_sanitize.h"

Q_LOGGING_CATEGORY(lcMetadata, "traywave.metadata")

namespace {
constexpr int kSliceMs = 250;        // granularnost svih cekanja -> brz stop
constexpr int kMaxHeaderBytes = 64 * 1024;
constexpr int kMaxRedirects = 5;
// Pravi serveri koriste 8-64 KB; vece vrednosti odbijamo (zlonamerni server
// je mogao da trazi npr. 1 GB i da natera aplikaciju da ga bufferuje)
constexpr int kMaxMetaint = 1024 * 1024;
constexpr int kMaxBodyProbe = 8192;

bool isHttpUrl(const QUrl &url)
{
    return (url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https"))
           && !url.host().isEmpty();
}
}

MetadataWorker::MetadataWorker(QObject *parent)
    : QThread(parent), m_running(0)
{
}

void MetadataWorker::startWorker(const QString &url)
{
    Q_ASSERT(!isRunning());
    m_url = url;
    m_lastTitle.clear();
    // m_running se postavlja OVDE, ne u run(): inace stopWorker() pozvan pre
    // nego sto run() krene bi bio pregazen i nit bi radila zauvek.
    m_running.storeRelease(1);
    start();
}

void MetadataWorker::stopWorker()
{
    m_running.storeRelease(0);
    requestInterruption();
}

bool MetadataWorker::keepRunning() const
{
    return m_running.loadAcquire() && !isInterruptionRequested();
}

bool MetadataWorker::waitSliced(QAbstractSocket *sock, int totalMs,
                                const std::function<bool()> &step) const
{
    QElapsedTimer t;
    t.start();
    while (keepRunning() && t.elapsed() < totalMs) {
        if (step())
            return true;
        // Posle greske waitFor*() vraca false odmah -> bez ovoga bi bio busy-loop
        if (sock->state() == QAbstractSocket::UnconnectedState)
            return false;
    }
    return false;
}

void MetadataWorker::sleepInterruptible(int ms) const
{
    for (int slept = 0; slept < ms && keepRunning(); slept += 100)
        msleep(100);
}

QString MetadataWorker::sanitizeMetadata(const QString &text, int maxLen) const
{
    // kontrolni + bidi znakovi napolje, skracivanje bez cepanja emoji-ja
    return TextSanitize::clean(text, maxLen);
}

QString MetadataWorker::decodeMeta(QByteArray bytes)
{
    while (!bytes.isEmpty() && bytes.endsWith('\0'))
        bytes.chop(1);
    bytes.replace('\0', "");

    // Vecina stanica salje UTF-8, ali dosta domacih salje Windows-1250
    QStringDecoder utf8(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
    QString s = utf8.decode(bytes);
    if (!utf8.hasError())
        return s;

    QStringDecoder cp1250("windows-1250");
    if (cp1250.isValid())
        return cp1250.decode(bytes);
    return QString::fromLatin1(bytes);
}

void MetadataWorker::emitTitle(const QString &rawTitle)
{
    const QString title = sanitizeMetadata(rawTitle);
    if (title.isEmpty() || title == m_lastTitle)
        return;
    m_lastTitle = title;
    qCDebug(lcMetadata) << "Parsed:" << title;

    for (const auto &sep : {QStringLiteral(" - "), QStringLiteral(": ")}) {
        if (title.contains(sep)) {
            const auto parts = title.split(sep, Qt::KeepEmptyParts);
            emit metadataFound(parts[0].trimmed(), parts.mid(1).join(sep).trimmed());
            return;
        }
    }
    emit metadataFound(QString(), title);
}

void MetadataWorker::parseMetadata(const QString &metaString)
{
    static const QRegularExpression rx(QStringLiteral("StreamTitle='(.*?)';"));
    auto match = rx.match(metaString);
    if (!match.hasMatch()) {
        // neke stanice ne zatvaraju sa ';'
        static const QRegularExpression rx2(QStringLiteral("StreamTitle='([^']*)'"));
        match = rx2.match(metaString);
        if (!match.hasMatch())
            return;
    }
    emitTitle(match.captured(1));
}

QAbstractSocket *MetadataWorker::openSocket(const QString &urlStr)
{
    const QUrl url(urlStr);
    if (!isHttpUrl(url))
        return nullptr;   // samo http/https (npr. redirect na file:// ili ftp:// se ignorise)
    const bool useSsl = (url.scheme() == QLatin1String("https"));
    const int port = url.port(useSsl ? 443 : 80);
    const QString host = url.host();

    QString path = url.path(QUrl::FullyEncoded);
    if (path.isEmpty()) path = QStringLiteral("/");
    if (url.hasQuery()) path += QLatin1Char('?') + url.query(QUrl::FullyEncoded);

    QAbstractSocket *sock = nullptr;
    bool ok = false;
    if (useSsl) {
        auto *ssl = new QSslSocket();
        sock = ssl;
        ssl->connectToHostEncrypted(host, port);
        ok = waitSliced(ssl, 10000, [ssl] { return ssl->waitForEncrypted(kSliceMs); });
    } else {
        auto *tcp = new QTcpSocket();
        sock = tcp;
        tcp->connectToHost(host, port);
        ok = waitSliced(tcp, 10000, [tcp] { return tcp->waitForConnected(kSliceMs); });
    }

    if (!ok) {
        qCDebug(lcMetadata) << "Connection failed:" << sock->errorString();
        sock->abort();
        delete sock;
        return nullptr;
    }

    const bool defaultPort = (useSsl && port == 443) || (!useSsl && port == 80);
    const QString hostName = host.contains(QLatin1Char(':')) ? QStringLiteral("[%1]").arg(host) : host;  // IPv6
    const QString hostHeader = defaultPort ? hostName : QStringLiteral("%1:%2").arg(hostName).arg(port);
    const QByteArray request = QStringLiteral(
        "GET %1 HTTP/1.0\r\n"
        "Host: %2\r\n"
        "Icy-MetaData: 1\r\n"
        "User-Agent: TrayWave/%3\r\n"
        "Connection: close\r\n"
        "\r\n").arg(path, hostHeader, QCoreApplication::applicationVersion()).toUtf8();

    sock->write(request);
    waitSliced(sock, 5000, [sock] { return sock->waitForBytesWritten(kSliceMs); });
    return sock;
}

MetadataWorker::StreamResult MetadataWorker::readStream(QAbstractSocket *sock, const QString &baseUrl, QString &redirectUrl)
{
    auto waitRead = [this, sock](int totalMs) {
        return waitSliced(sock, totalMs, [sock] { return sock->waitForReadyRead(kSliceMs); });
    };

    // --- HTTP/ICY zaglavlja ---
    QByteArray headerData;
    while (keepRunning() && !headerData.contains("\r\n\r\n") && headerData.size() < kMaxHeaderBytes) {
        if (sock->bytesAvailable() == 0 && !waitRead(10000))
            break;
        headerData.append(sock->read(kMaxHeaderBytes - headerData.size()));   // nikad preko limita
    }
    if (!keepRunning())
        return StreamResult::Reconnect;

    const int headerEnd = headerData.indexOf("\r\n\r\n");
    QByteArray leftover = headerEnd >= 0 ? headerData.mid(headerEnd + 4) : QByteArray();
    const QString headers = QString::fromLatin1(headerData.left(headerEnd >= 0 ? headerEnd : headerData.size()));

    // Redirect (npr. streamtheworld "livestream-redirect")
    static const QRegularExpression statusRx(QStringLiteral("^\\S+\\s+(\\d{3})"));
    const int status = statusRx.match(headers).captured(1).toInt();
    if (status >= 300 && status < 400) {
        static const QRegularExpression locRx(QStringLiteral("^location:\\s*(\\S+)"),
            QRegularExpression::CaseInsensitiveOption | QRegularExpression::MultilineOption);
        const auto loc = locRx.match(headers);
        const QUrl target = loc.hasMatch() ? QUrl(baseUrl).resolved(QUrl(loc.captured(1))) : QUrl();
        if (isHttpUrl(target)) {
            redirectUrl = target.toString();
            qCDebug(lcMetadata) << "Redirect ->" << target.host();
            return StreamResult::Redirect;
        }
    }

    int metaint = 0;
    static const QRegularExpression metaintRx(QStringLiteral("icy-metaint:\\s*(\\d+)"),
                                              QRegularExpression::CaseInsensitiveOption);
    const auto metaintMatch = metaintRx.match(headers);
    if (metaintMatch.hasMatch()) {
        bool ok = false;
        metaint = metaintMatch.captured(1).toInt(&ok);
        if (!ok || metaint > kMaxMetaint) {
            qCDebug(lcMetadata) << "Refusing suspicious icy-metaint" << metaintMatch.captured(1);
            metaint = 0;
        }
    }

    static const QRegularExpression titleRx(QStringLiteral("(?:streamtitle|x-current-song):\\s*(.+)"),
                                            QRegularExpression::CaseInsensitiveOption);
    const auto titleMatch = titleRx.match(headers);
    if (titleMatch.hasMatch())
        emitTitle(titleMatch.captured(1));

    // --- Bez icy-metaint: procitaj malo tela i trazi StreamTitle, pa polling ---
    if (metaint <= 0) {
        qCDebug(lcMetadata) << "No icy-metaint, polling fallback";
        QByteArray body = leftover.left(kMaxBodyProbe);
        while (body.size() < kMaxBodyProbe && keepRunning()) {
            if (sock->bytesAvailable() == 0 && !waitRead(3000)) break;
            body.append(sock->read(kMaxBodyProbe - body.size()));
        }
        parseMetadata(QString::fromLatin1(body));
        return StreamResult::Poll;
    }

    // --- ICY petlja: [metaint bajtova audija][1 bajt duzine][duzina*16 metapodataka] ---
    // Audio deo bloka se preskace u komadima — ne drzimo ga u memoriji
    auto skipExact = [&](qint64 n) -> bool {
        const qint64 fromLeftover = qMin<qint64>(n, leftover.size());
        leftover.remove(0, fromLeftover);
        n -= fromLeftover;
        char scratch[16384];
        while (n > 0 && keepRunning()) {
            if (sock->bytesAvailable() == 0 && !waitRead(5000))
                return false;
            const qint64 got = sock->read(scratch, qMin<qint64>(n, sizeof(scratch)));
            if (got < 0)
                return false;
            n -= got;
        }
        return n == 0;
    };
    auto readExact = [&](int n) -> QByteArray {
        QByteArray buf = leftover.left(n);
        leftover.remove(0, buf.size());
        while (buf.size() < n && keepRunning()) {
            if (sock->bytesAvailable() == 0 && !waitRead(5000))
                break;
            buf.append(sock->read(n - buf.size()));
        }
        return buf;
    };

    while (keepRunning()) {
        if (!skipExact(metaint)) {
            qCDebug(lcMetadata) << "Stream interrupted, reconnecting...";
            break;
        }
        const QByteArray lengthByte = readExact(1);
        if (lengthByte.isEmpty())
            break;

        const int metaLength = static_cast<unsigned char>(lengthByte[0]) * 16;
        if (metaLength > 0) {
            const QByteArray metaBytes = readExact(metaLength);
            if (metaBytes.size() < metaLength)
                break;
            parseMetadata(decodeMeta(metaBytes));
        }
    }
    return StreamResult::Reconnect;
}

void MetadataWorker::run()
{
    QString url = m_url;
    int redirects = 0;
    qCDebug(lcMetadata) << "MetadataWorker started for:" << QUrl(url).host();

    while (keepRunning()) {
        int pauseMs = 3000;
        if (QAbstractSocket *sock = openSocket(url)) {
            QString redirect;
            switch (readStream(sock, url, redirect)) {
            case StreamResult::Redirect:
                if (++redirects > kMaxRedirects) {
                    qCDebug(lcMetadata) << "Too many redirects, giving up";
                    sock->abort();
                    delete sock;
                    return;
                }
                url = redirect;
                pauseMs = 0;
                break;
            case StreamResult::Poll:
                pauseMs = 15000;
                break;
            case StreamResult::Reconnect:
                break;
            }
            sock->abort();
            delete sock;
        }
        sleepInterruptible(pauseMs);
    }
    qCDebug(lcMetadata) << "MetadataWorker stopped";
}
