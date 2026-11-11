#pragma once
// MPRIS2 (org.mpris.MediaPlayer2) — standardni Linux interfejs za plejere.
// Daje: medijske tastere (Play/Stop/Next/Prev), Plasma "Media Player"
// widget, GNOME media kontrole, zakljucani ekran, playerctl, KDE Connect...
//
// Za radio: Pause == Stop, Next/Previous == sledeca/prethodna stanica u
// istoj kategoriji, Seek ne postoji.

#include <QObject>
#include <QDBusAbstractAdaptor>
#include <QDBusObjectPath>
#include <QStringList>
#include <QVariantMap>

class TrayWave;
class AudioEngine;

class MprisRootAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ canQuit)
    Q_PROPERTY(bool CanRaise READ canRaise)
    Q_PROPERTY(bool HasTrackList READ hasTrackList)
    Q_PROPERTY(QString Identity READ identity)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry)
    Q_PROPERTY(QStringList SupportedUriSchemes READ supportedUriSchemes)
    Q_PROPERTY(QStringList SupportedMimeTypes READ supportedMimeTypes)

public:
    explicit MprisRootAdaptor(QObject *parent, TrayWave *tray);

    bool canQuit() const { return true; }
    bool canRaise() const { return true; }   // Raise = otvori Settings
    bool hasTrackList() const { return false; }
    QString identity() const { return QStringLiteral("TrayWave"); }
    QString desktopEntry() const { return QStringLiteral("traywave"); }
    QStringList supportedUriSchemes() const { return {QStringLiteral("http"), QStringLiteral("https")}; }
    QStringList supportedMimeTypes() const;

public slots:
    void Raise();
    void Quit();

private:
    TrayWave *m_tray;
};

class MprisPlayerAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ playbackStatus)
    Q_PROPERTY(double Rate READ rate WRITE setRate)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(double Volume READ volume WRITE setVolume)
    Q_PROPERTY(qlonglong Position READ position)
    Q_PROPERTY(double MinimumRate READ rate)
    Q_PROPERTY(double MaximumRate READ rate)
    Q_PROPERTY(bool CanGoNext READ canGoNext)
    Q_PROPERTY(bool CanGoPrevious READ canGoNext)
    Q_PROPERTY(bool CanPlay READ canPlay)
    Q_PROPERTY(bool CanPause READ canPause)
    Q_PROPERTY(bool CanSeek READ canSeek)
    Q_PROPERTY(bool CanControl READ canControl)

public:
    MprisPlayerAdaptor(QObject *parent, TrayWave *tray);

    QString playbackStatus() const;
    double rate() const { return 1.0; }
    void setRate(double) {}
    QVariantMap metadata() const;
    double volume() const;
    void setVolume(double v);
    qlonglong position() const { return 0; }
    bool canGoNext() const;
    bool canPlay() const;
    bool canPause() const;
    bool canSeek() const { return false; }
    bool canControl() const { return true; }

public slots:
    void Next();
    void Previous();
    void Pause();
    void PlayPause();
    void Stop();
    void Play();
    void Seek(qlonglong offset);
    void SetPosition(const QDBusObjectPath &trackId, qlonglong position);
    void OpenUri(const QString &uri);

signals:
    void Seeked(qlonglong position);

private:
    TrayWave *m_tray;
    AudioEngine *m_engine;
};

class MprisService : public QObject
{
    Q_OBJECT
public:
    MprisService(TrayWave *tray, QObject *parent = nullptr);
    ~MprisService() override;

    bool registerService();

private:
    TrayWave *m_tray;
    MprisRootAdaptor *m_root = nullptr;
    MprisPlayerAdaptor *m_player = nullptr;
    bool m_registered = false;

    QString m_lastStatus;
    QVariantMap m_lastMetadata;
    double m_lastVolume = -1;

    void emitPlayerChanges();
    void emitPropertiesChanged(const QString &interface, const QVariantMap &changed);
};
