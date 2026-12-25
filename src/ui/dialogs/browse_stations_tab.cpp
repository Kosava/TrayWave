#include "browse_stations_tab.h"
#include "core/stations_manager.h"
#include "ui/tray_main.h"
#include "ui/menu_builder.h"
#include "ui/icons.h"
#include "core/text_sanitize.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QComboBox>
#include <QCompleter>
#include <QPushButton>
#include <QTableWidget>
#include <QHeaderView>
#include <QLabel>
#include <QFont>
#include <QLocale>
#include <QSignalBlocker>
#include <QShowEvent>

namespace {

enum Column { ColName, ColCountry, ColTags, ColFormat, ColVotes, ColPopularity, ColCount };
constexpr int ResultIndexRole = Qt::UserRole + 1;
constexpr int SortKeyRole = Qt::UserRole + 2;

// Stavka koja se sortira po numerickom/tekstualnom kljucu, ne po prikazanom tekstu
class SortItem : public QTableWidgetItem
{
public:
    SortItem(const QString &text, const QVariant &key) : QTableWidgetItem(text)
    {
        setData(SortKeyRole, key);
    }
    bool operator<(const QTableWidgetItem &other) const override
    {
        const QVariant a = data(SortKeyRole), b = other.data(SortKeyRole);
        if (a.typeId() == QMetaType::QString || b.typeId() == QMetaType::QString)
            return QString::localeAwareCompare(a.toString(), b.toString()) < 0;
        return a.toLongLong() < b.toLongLong();
    }
};

// Rezerva dok (ili ako) lista sa servera ne stigne
const QList<RadioBrowserTag> kFallbackTags = {
    {"pop", 0}, {"rock", 0}, {"news", 0}, {"dance", 0}, {"jazz", 0}, {"classical", 0},
    {"electronic", 0}, {"oldies", 0}, {"80s", 0}, {"90s", 0}, {"chillout", 0}, {"hits", 0},
    {"talk", 0}, {"country", 0}, {"house", 0}, {"top 40", 0}, {"folk", 0}, {"metal", 0},
    {"blues", 0}, {"reggae", 0}, {"hip-hop", 0}, {"ambient", 0}, {"trance", 0}, {"lounge", 0},
    {"techno", 0}, {"soul", 0}, {"rnb", 0}, {"latin", 0}, {"sport", 0}, {"christian", 0},
    {"narodna", 0}, {"turbo folk", 0}, {"pop folk", 0}, {"yugoslavia", 0},
};

const QList<RadioBrowserCountry> kFallbackCountries = {
    {"RS", "Serbia", 0}, {"HR", "Croatia", 0}, {"BA", "Bosnia and Herzegovina", 0},
    {"ME", "Montenegro", 0}, {"MK", "North Macedonia", 0}, {"SI", "Slovenia", 0},
    {"DE", "Germany", 0}, {"AT", "Austria", 0}, {"CH", "Switzerland", 0}, {"US", "United States", 0},
    {"GB", "United Kingdom", 0}, {"FR", "France", 0}, {"IT", "Italy", 0}, {"ES", "Spain", 0},
    {"NL", "Netherlands", 0}, {"GR", "Greece", 0}, {"HU", "Hungary", 0}, {"RO", "Romania", 0},
    {"BG", "Bulgaria", 0}, {"PL", "Poland", 0}, {"RU", "Russia", 0}, {"TR", "Turkey", 0},
};

QString capitalized(const QString &s)
{
    return s.isEmpty() ? s : s.left(1).toUpper() + s.mid(1);
}

void makeSearchable(QComboBox *combo)
{
    // Kucanje u padajucem meniju filtrira listu ("ja" -> Jazz, "srb" -> Serbia)
    combo->setEditable(true);
    combo->setInsertPolicy(QComboBox::NoInsert);
    combo->setMaxVisibleItems(18);
    auto *completer = new QCompleter(combo->model(), combo);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    completer->setFilterMode(Qt::MatchContains);
    completer->setCompletionMode(QCompleter::PopupCompletion);
    combo->setCompleter(completer);
}

} // namespace

BrowseStationsTab::BrowseStationsTab(StationsManager *manager, TrayWave *tray, QWidget *parent)
    : QWidget(parent), m_manager(manager), m_tray(tray), m_client(new RadioBrowserClient(this))
{
    initUi();
    fillGenres(kFallbackTags);
    fillCountries(kFallbackCountries);
    refreshCategories();

    m_searchDebounce.setSingleShot(true);
    connect(&m_searchDebounce, &QTimer::timeout, this, &BrowseStationsTab::startSearch);

    connect(m_client, &RadioBrowserClient::searchFinished, this, &BrowseStationsTab::showResults);
    connect(m_client, &RadioBrowserClient::searchFailed, this, [this](const QString &msg) {
        setStatus(QStringLiteral("Search failed: ") + msg, true);
    });
    connect(m_client, &RadioBrowserClient::tagsLoaded, this, &BrowseStationsTab::fillGenres);
    connect(m_client, &RadioBrowserClient::countriesLoaded, this, &BrowseStationsTab::fillCountries);
    // Nove/obrisane kategorije iz Stations taba
    connect(m_manager, &StationsManager::stationsChanged, this, &BrowseStationsTab::refreshCategories);
}

QString BrowseStationsTab::flagEmoji(const QString &countryCode)
{
    if (countryCode.size() != 2)
        return {};
    QString flag;
    for (const QChar c : countryCode.toUpper()) {
        if (c < QLatin1Char('A') || c > QLatin1Char('Z'))
            return {};
        const char32_t cp = 0x1F1E6 + (c.unicode() - 'A');   // regional indicator
        flag += QString::fromUcs4(&cp, 1);
    }
    return flag;
}

void BrowseStationsTab::initUi()
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(15, 15, 15, 15);
    layout->setSpacing(10);

    auto *title = new QLabel("Find stations on radio-browser.info");
    title->setFont(QFont(QString(), 12, QFont::Bold));
    layout->addWidget(title);

    // --- filteri: ime + zanr + drzava ---
    auto *filters = new QHBoxLayout;
    filters->setSpacing(8);

    m_nameEdit = new QLineEdit;
    m_nameEdit->setPlaceholderText(QStringLiteral("Station name (optional)"));
    m_nameEdit->setClearButtonEnabled(true);
    m_nameEdit->addAction(QIcon(Icons::getEmojiPixmap(QStringLiteral("\U0001F50D"), 14)), QLineEdit::LeadingPosition);
    m_nameEdit->setMinimumHeight(36);

    m_genreCombo = new QComboBox;
    m_genreCombo->setMinimumHeight(36);
    m_genreCombo->setMinimumWidth(190);
    makeSearchable(m_genreCombo);
    m_genreCombo->lineEdit()->setPlaceholderText("All genres");

    m_countryCombo = new QComboBox;
    m_countryCombo->setMinimumHeight(36);
    m_countryCombo->setMinimumWidth(230);
    makeSearchable(m_countryCombo);
    m_countryCombo->lineEdit()->setPlaceholderText("All countries");

    m_resetBtn = new QPushButton("Reset");
    m_resetBtn->setMinimumHeight(36);
    m_resetBtn->setToolTip("Clear all filters");

    filters->addWidget(m_nameEdit, 1);
    filters->addWidget(m_genreCombo);
    filters->addWidget(m_countryCombo);
    filters->addWidget(m_resetBtn);
    layout->addLayout(filters);

    // Kucanje imena: pretraga 600 ms posle poslednjeg slova, Enter odmah
    connect(m_nameEdit, &QLineEdit::textChanged, this, [this]() { scheduleSearch(600); });
    connect(m_nameEdit, &QLineEdit::returnPressed, this, [this]() { scheduleSearch(0); });
    // Izbor iz padajuceg menija (klikom ili Enter-om posle kucanja)
    for (QComboBox *combo : {m_genreCombo, m_countryCombo}) {
        connect(combo, &QComboBox::activated, this, [this]() { scheduleSearch(0); });
        connect(combo->lineEdit(), &QLineEdit::returnPressed, this, [this]() { scheduleSearch(0); });
        connect(combo->lineEdit(), &QLineEdit::textEdited, this, [this, combo](const QString &t) {
            if (t.isEmpty()) { combo->setCurrentIndex(0); scheduleSearch(300); }   // obrisano -> "svi"
        });
    }
    connect(m_resetBtn, &QPushButton::clicked, this, [this]() {
        QSignalBlocker b1(m_nameEdit), b2(m_genreCombo), b3(m_countryCombo);
        m_nameEdit->clear();
        m_genreCombo->setCurrentIndex(0);
        m_countryCombo->setCurrentIndex(0);
        m_genreCombo->lineEdit()->clear();
        m_countryCombo->lineEdit()->clear();
        scheduleSearch(0);
    });

    // --- rezultati ---
    m_table = new QTableWidget;
    m_table->setColumnCount(ColCount);
    m_table->setHorizontalHeaderLabels({"Station", "Country", "Genre", "Format", "Votes", "Popularity"});
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->verticalHeader()->hide();
    m_table->setWordWrap(false);
    m_table->setAlternatingRowColors(true);
    auto *hh = m_table->horizontalHeader();
    hh->setSectionResizeMode(ColName, QHeaderView::Stretch);
    hh->setSectionResizeMode(ColCountry, QHeaderView::ResizeToContents);
    hh->setSectionResizeMode(ColTags, QHeaderView::Stretch);
    hh->setSectionResizeMode(ColFormat, QHeaderView::ResizeToContents);
    hh->setSectionResizeMode(ColVotes, QHeaderView::ResizeToContents);
    hh->setSectionResizeMode(ColPopularity, QHeaderView::ResizeToContents);
    hh->setSortIndicatorShown(true);
    hh->setSectionsClickable(true);
    hh->setToolTip("Click a column to sort; click again to reverse");
    // Klik na kolonu sortira, ponovni klik obrce redosled (ugradjeno u QTableWidget)
    m_table->setSortingEnabled(true);
    m_table->sortByColumn(ColPopularity, Qt::DescendingOrder);
    layout->addWidget(m_table, 1);

    connect(m_table, &QTableWidget::itemSelectionChanged, this, &BrowseStationsTab::updateButtons);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int, int) { preview(); });

    m_status = new QLabel("Loading popular stations ...");
    m_status->setTextFormat(Qt::PlainText);   // sadrzi imena stanica sa servera
    m_status->setStyleSheet("color: #6b7280;");
    layout->addWidget(m_status);

    // --- akcije ---
    auto *actions = new QHBoxLayout;
    m_previewBtn = new QPushButton("Preview");
    m_previewBtn->setIcon(Icons::getIcon("radio", 20));
    m_previewBtn->setToolTip("Listen (double-click a row does the same)");
    m_stopBtn = new QPushButton("Stop");
    m_stopBtn->setIcon(Icons::getIcon("stop", 20));

    auto *toLabel = new QLabel("Add to:");
    m_categoryCombo = new QComboBox;
    m_categoryCombo->setEditable(true);   // moze i nova kategorija
    m_categoryCombo->setMinimumWidth(190);
    m_categoryCombo->setInsertPolicy(QComboBox::NoInsert);
    m_categoryCombo->lineEdit()->setPlaceholderText("Category ...");

    m_addBtn = new QPushButton("Add station");
    m_addBtn->setIcon(Icons::getIcon("add", 20));

    actions->addWidget(m_previewBtn);
    actions->addWidget(m_stopBtn);
    actions->addStretch();
    actions->addWidget(toLabel);
    actions->addWidget(m_categoryCombo);
    actions->addWidget(m_addBtn);
    layout->addLayout(actions);

    connect(m_previewBtn, &QPushButton::clicked, this, &BrowseStationsTab::preview);
    connect(m_stopBtn, &QPushButton::clicked, this, [this]() { m_tray->engine()->stop(); });
    connect(m_addBtn, &QPushButton::clicked, this, &BrowseStationsTab::addSelected);

    m_table->setStyleSheet(
        "QTableWidget { border: 2px solid #e5e7eb; border-radius: 10px; background: white; outline: 0;"
        "  alternate-background-color: #f8fafc; font-size: 11px; gridline-color: transparent; }"
        "QHeaderView::section { background: qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #06b6d4,stop:1 #0891b2);"
        "  color: white; font-weight: bold; padding: 8px; border: none; }"
        "QHeaderView::section:hover { background: #0e7490; }"
        "QTableWidget::item { padding: 6px; }"
        "QTableWidget::item:selected { background-color: #cffafe; color: #0c4a6e; }");
    setStyleSheet(
        "QLineEdit, QComboBox { border: 2px solid #e5e7eb; border-radius: 8px; padding: 4px 10px; background: white; }"
        "QLineEdit:focus, QComboBox:focus { border-color: #06b6d4; }"
        "QComboBox::drop-down { border: none; width: 24px; }"
        "QPushButton { background: #f3f4f6; color: #374151; border: 2px solid #e5e7eb; border-radius: 8px;"
        "  padding: 6px 14px; font-weight: bold; }"
        "QPushButton:hover { background: #e5e7eb; }"
        "QPushButton:disabled { color: #9ca3af; }");

    updateButtons();
}

void BrowseStationsTab::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (!m_firstShow)
        return;
    m_firstShow = false;

    // Pune liste sa servera (sortirane po broju stanica) zamenjuju rezervne
    m_client->fetchTags();
    m_client->fetchCountries();

    // Pocetni prikaz: popularno u Srbiji
    const int rs = m_countryCombo->findData(QStringLiteral("RS"));
    if (rs >= 0)
        m_countryCombo->setCurrentIndex(rs);
    scheduleSearch(0);
}

// ============ Padajuci meniji ============

void BrowseStationsTab::fillGenres(const QList<RadioBrowserTag> &tags)
{
    const QString current = selectedGenre();
    QSignalBlocker block(m_genreCombo);
    m_genreCombo->clear();
    m_genreCombo->addItem("All genres", QString());
    for (const auto &t : tags) {
        const QString label = t.stationCount > 0
            ? QStringLiteral("%1  ·  %2").arg(capitalized(t.name), QLocale().toString(t.stationCount))
            : capitalized(t.name);
        m_genreCombo->addItem(label, t.name);
    }
    const int idx = current.isEmpty() ? 0 : m_genreCombo->findData(current);
    if (idx >= 0)
        m_genreCombo->setCurrentIndex(idx);
    else
        m_genreCombo->setEditText(current);   // kucani zanr koji nije na listi
    if (m_genreCombo->currentIndex() == 0)
        m_genreCombo->lineEdit()->clear();
}

void BrowseStationsTab::fillCountries(const QList<RadioBrowserCountry> &countries)
{
    const QString current = selectedCountry();
    QSignalBlocker block(m_countryCombo);
    m_countryCombo->clear();
    m_countryCombo->addItem("All countries", QString());

    // Komsiluk prvo, pa ostale po broju stanica
    static const QStringList kFirst = {"RS", "HR", "BA", "ME", "MK", "SI"};
    QList<RadioBrowserCountry> sorted = countries;
    std::stable_sort(sorted.begin(), sorted.end(), [](const auto &a, const auto &b) {
        const int ia = kFirst.indexOf(a.code), ib = kFirst.indexOf(b.code);
        if (ia != ib)
            return (ia < 0 ? 999 : ia) < (ib < 0 ? 999 : ib);
        return false;   // ostalo zadrzava redosled servera (po broju stanica)
    });

    for (const auto &c : sorted) {
        // Zastava kao ikonica: u obicnom tekstu Qt cesto crta zastave kao "R S"
        QString label = c.name;
        if (c.stationCount > 0)
            label += QStringLiteral("  ·  ") + QLocale().toString(c.stationCount);
        m_countryCombo->addItem(QIcon(Icons::getEmojiPixmap(flagEmoji(c.code), 16)), label, c.code);
        if (c.code == QLatin1String("SI"))
            m_countryCombo->insertSeparator(m_countryCombo->count());
    }
    const int idx = current.isEmpty() ? 0 : m_countryCombo->findData(current);
    m_countryCombo->setCurrentIndex(idx >= 0 ? idx : 0);
    if (m_countryCombo->currentIndex() == 0)
        m_countryCombo->lineEdit()->clear();
}

QString BrowseStationsTab::selectedGenre() const
{
    const QString text = m_genreCombo->currentText().trimmed();
    if (text.isEmpty())
        return {};
    // Izabrano sa liste -> tacan tag; inace ono sto je korisnik ukucao
    const int idx = m_genreCombo->findText(text, Qt::MatchFixedString);
    if (idx >= 0)
        return m_genreCombo->itemData(idx).toString();
    return text.section(QStringLiteral("·"), 0, 0).trimmed().toLower();
}

QString BrowseStationsTab::selectedCountry() const
{
    const QString text = m_countryCombo->currentText().trimmed();
    if (text.isEmpty())
        return {};
    const int idx = m_countryCombo->findText(text, Qt::MatchFixedString);
    if (idx >= 0)
        return m_countryCombo->itemData(idx).toString();
    // Ukucano "srbija"/"serbia"/"rs" -> potrazi po imenu ili kodu
    for (int i = 1; i < m_countryCombo->count(); ++i) {
        const QString code = m_countryCombo->itemData(i).toString();
        if (code.compare(text, Qt::CaseInsensitive) == 0
            || m_countryCombo->itemText(i).contains(text, Qt::CaseInsensitive))
            return code;
    }
    return text.size() == 2 ? text.toUpper() : QString();
}

// ============ Pretraga ============

void BrowseStationsTab::scheduleSearch(int delayMs)
{
    m_searchDebounce.start(delayMs);
}

void BrowseStationsTab::startSearch()
{
    RadioBrowserQuery q;
    q.name = m_nameEdit->text().trimmed();
    q.tag = selectedGenre();
    q.countryCode = selectedCountry();

    QStringList what;
    if (!q.name.isEmpty()) what << QStringLiteral("“%1”").arg(q.name);
    if (!q.tag.isEmpty()) what << capitalized(q.tag);
    if (!q.countryCode.isEmpty()) what << q.countryCode;
    setStatus(what.isEmpty() ? QStringLiteral("Loading the most popular stations ...")
                             : QStringLiteral("Searching ") + what.join(QStringLiteral(" + ")) + QStringLiteral(" ..."));
    m_client->search(q);
}

void BrowseStationsTab::showResults(const QList<RadioBrowserStation> &stations)
{
    m_results = stations;

    // Tokom punjenja sortiranje mora biti iskljuceno (inace se redovi mesaju)
    const int sortCol = m_table->horizontalHeader()->sortIndicatorSection();
    const Qt::SortOrder sortOrder = m_table->horizontalHeader()->sortIndicatorOrder();
    m_table->setSortingEnabled(false);
    m_table->clearContents();
    m_table->setRowCount(stations.size());

    const QLocale loc;
    for (int i = 0; i < stations.size(); ++i) {
        const auto &s = stations[i];

        auto *nameItem = new SortItem(s.name, s.name.toLower());
        nameItem->setToolTip(TextSanitize::richSafe(s.url));
        nameItem->setData(ResultIndexRole, i);
        m_table->setItem(i, ColName, nameItem);

        auto *countryItem = new SortItem(s.countryCode,
                                         s.countryCode.isEmpty() ? QStringLiteral("~") : s.countryCode);
        countryItem->setIcon(QIcon(Icons::getEmojiPixmap(flagEmoji(s.countryCode), 16)));
        countryItem->setToolTip(TextSanitize::richSafe(s.country));
        m_table->setItem(i, ColCountry, countryItem);

        QStringList shownTags;
        for (const auto &t : s.tags.mid(0, 3))
            shownTags << capitalized(t);
        auto *tagsItem = new SortItem(shownTags.join(QStringLiteral(", ")),
                                      shownTags.isEmpty() ? QStringLiteral("~") : shownTags.first().toLower());
        tagsItem->setToolTip(TextSanitize::richSafe(s.tags.join(QStringLiteral(", "))));
        m_table->setItem(i, ColTags, tagsItem);

        QString fmt = s.codec;
        if (s.bitrate > 0)
            fmt += QStringLiteral(" %1k").arg(s.bitrate);
        m_table->setItem(i, ColFormat, new SortItem(fmt.trimmed(), s.bitrate));

        auto *votesItem = new SortItem(loc.toString(s.votes), s.votes);
        votesItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_table->setItem(i, ColVotes, votesItem);

        auto *popItem = new SortItem(loc.toString(s.clickCount), s.clickCount);
        popItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        popItem->setToolTip("Listeners in the last 24 h (radio-browser clicks)");
        m_table->setItem(i, ColPopularity, popItem);
    }

    m_table->setSortingEnabled(true);
    m_table->sortByColumn(sortCol, sortOrder);   // zadrzi korisnikov izbor sortiranja
    m_table->scrollToTop();

    if (stations.isEmpty())
        setStatus("No stations found. Try another genre or country.");
    else
        setStatus(QStringLiteral("%1 station(s). Click a column to sort, double-click a station to listen.")
                      .arg(stations.size()));
    updateButtons();
}

void BrowseStationsTab::setStatus(const QString &text, bool error)
{
    m_status->setText(text);
    m_status->setStyleSheet(error ? "color: #dc2626;" : "color: #6b7280;");
}

// ============ Akcije ============

void BrowseStationsTab::refreshCategories()
{
    const QString current = m_categoryCombo->currentText();
    QSignalBlocker block(m_categoryCombo);
    m_categoryCombo->clear();
    for (const auto &cat : m_manager->stations.keys())
        m_categoryCombo->addItem(Icons::getCategoryIcon(cat, 16),
                                 MenuBuilder::stripEmojiPrefix(cat), cat);  // data = pravo ime
    const int idx = m_categoryCombo->findText(current);
    if (idx >= 0)
        m_categoryCombo->setCurrentIndex(idx);
    else if (!current.isEmpty())
        m_categoryCombo->setEditText(current);
}

int BrowseStationsTab::selectedResult() const
{
    const auto rows = m_table->selectionModel()->selectedRows();
    if (rows.isEmpty())
        return -1;
    const QTableWidgetItem *item = m_table->item(rows.first().row(), ColName);
    if (!item)
        return -1;
    const int idx = item->data(ResultIndexRole).toInt();
    return (idx >= 0 && idx < m_results.size()) ? idx : -1;
}

void BrowseStationsTab::updateButtons()
{
    const bool has = selectedResult() >= 0;
    m_previewBtn->setEnabled(has);
    m_addBtn->setEnabled(has);
}

void BrowseStationsTab::preview()
{
    const int r = selectedResult();
    if (r < 0) return;
    const auto &s = m_results[r];
    m_tray->engine()->play(s.url, s.name);
    m_client->registerClick(s.uuid);
    setStatus(QStringLiteral("▶ Playing: %1").arg(s.name));
}

void BrowseStationsTab::addSelected()
{
    const int r = selectedResult();
    if (r < 0) return;
    const auto &s = m_results[r];

    // Postojeca kategorija -> pravo ime (sa emoji-jem) iz data; nova -> uneti tekst
    QString category = m_categoryCombo->currentText().trimmed();
    const int idx = m_categoryCombo->findText(category);
    if (idx >= 0)
        category = m_categoryCombo->itemData(idx).toString();
    if (category.isEmpty()) {
        setStatus("Choose or type a category first.", true);
        return;
    }

    for (const auto &existing : m_manager->stations.value(category)) {
        if (existing.second == s.url) {
            setStatus(QStringLiteral("“%1” is already in this category.").arg(s.name), true);
            return;
        }
    }

    m_manager->addStation(category, s.name, s.url);
    if (!m_manager->saveStations()) {
        setStatus("Could not save stations. Changes were reverted.", true);
        return;
    }
    m_client->registerClick(s.uuid);
    setStatus(QStringLiteral("✓ Added “%1” to %2").arg(s.name, MenuBuilder::stripEmojiPrefix(category)));
}
