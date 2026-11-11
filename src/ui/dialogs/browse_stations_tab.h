#pragma once
#include <QWidget>
#include <QList>
#include <QTimer>
#include "core/radio_browser.h"

class QLineEdit;
class QComboBox;
class QPushButton;
class QTableWidget;
class QLabel;
class StationsManager;
class TrayWave;

// Settings -> "Browse": pretraga radio-browser.info po imenu, zanru i drzavi,
// sortiranje klikom na kolonu, preslusavanje i dodavanje u kategoriju.
class BrowseStationsTab : public QWidget
{
    Q_OBJECT
public:
    BrowseStationsTab(StationsManager *manager, TrayWave *tray, QWidget *parent = nullptr);

protected:
    void showEvent(QShowEvent *event) override;

private:
    StationsManager *m_manager;
    TrayWave *m_tray;
    RadioBrowserClient *m_client;
    QList<RadioBrowserStation> m_results;
    QTimer m_searchDebounce;
    bool m_firstShow = true;

    QLineEdit *m_nameEdit;
    QComboBox *m_genreCombo;
    QComboBox *m_countryCombo;
    QPushButton *m_resetBtn;
    QTableWidget *m_table;
    QLabel *m_status;
    QPushButton *m_previewBtn;
    QPushButton *m_stopBtn;
    QComboBox *m_categoryCombo;
    QPushButton *m_addBtn;

    void initUi();
    void fillGenres(const QList<RadioBrowserTag> &tags);
    void fillCountries(const QList<RadioBrowserCountry> &countries);
    void refreshCategories();

    QString selectedGenre() const;
    QString selectedCountry() const;
    void scheduleSearch(int delayMs = 250);
    void startSearch();
    void showResults(const QList<RadioBrowserStation> &stations);
    void setStatus(const QString &text, bool error = false);

    int selectedResult() const;   // indeks u m_results (radi i posle sortiranja)
    void preview();
    void addSelected();
    void updateButtons();

    static QString flagEmoji(const QString &countryCode);
};
