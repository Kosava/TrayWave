#include "station_manager.h"
#include "core/stations_manager.h"
#include "ui/icons.h"
#include "ui/menu_builder.h"
#include "core/text_sanitize.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QFont>
#include <QFrame>
#include <QHeaderView>
#include <QAbstractItemView>
#include <QMessageBox>
#include <QInputDialog>
#include <QTableWidgetItem>
#include <QSignalBlocker>
#include <algorithm>

// Potvrda sa obicnim tekstom: ime stanice moze stici sa interneta (Browse)
static bool confirm(QWidget *parent, const QString &text)
{
    QMessageBox box(QMessageBox::Question, QStringLiteral("Confirm"), text,
                    QMessageBox::Yes | QMessageBox::No, parent);
    box.setTextFormat(Qt::PlainText);
    box.setDefaultButton(QMessageBox::No);
    return box.exec() == QMessageBox::Yes;
}

// === EditStationDialog ===

EditStationDialog::EditStationDialog(const QString &name, const QString &url,
                                     const QString &category, const QStringList &allCategories,
                                     QWidget *parent)
    : BaseDialog(parent)
{
    setWindowTitle(name.isEmpty() ? "Add Station" : "Edit Station");
    setFixedSize(520, 380);
    setWindowIconFromFile();
    initUi(name, url, category, allCategories);
}

void EditStationDialog::initUi(const QString &name, const QString &url,
                               const QString &category, const QStringList &allCategories)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(25, 20, 25, 20);
    layout->setSpacing(15);

    auto *title = new QLabel(name.isEmpty() ? "Add Station" : "Edit Station");
    title->setFont(QFont(QString(), 16, QFont::Bold));
    title->setStyleSheet("color: #1f2937;");
    layout->addWidget(title);

    auto *sep = new QFrame;
    sep->setFrameShape(QFrame::HLine);
    sep->setStyleSheet("background: #e5e7eb; height: 1px; border: none;");
    layout->addWidget(sep);

    layout->addWidget(new QLabel("Station Name"));
    m_nameInput = new QLineEdit(name);
    m_nameInput->setPlaceholderText("Enter station name...");
    m_nameInput->setMinimumHeight(38);
    layout->addWidget(m_nameInput);

    layout->addWidget(new QLabel("Stream URL"));
    m_urlInput = new QLineEdit(url);
    m_urlInput->setPlaceholderText("https://stream.example.com/radio");
    m_urlInput->setMinimumHeight(38);
    layout->addWidget(m_urlInput);

    layout->addWidget(new QLabel("Category"));
    m_categoryCombo = new QComboBox;
    m_categoryCombo->addItems(allCategories);
    m_categoryCombo->setMinimumHeight(38);
    int idx = m_categoryCombo->findText(category);
    if (idx >= 0) m_categoryCombo->setCurrentIndex(idx);
    layout->addWidget(m_categoryCombo);

    layout->addStretch();

    auto *btnLayout = new QHBoxLayout;
    btnLayout->addStretch();

    auto *cancelBtn = new QPushButton("Cancel");
    cancelBtn->setFixedSize(100, 38);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);

    auto *saveBtn = new QPushButton("Save");
    saveBtn->setFixedSize(100, 38);
    saveBtn->setIcon(Icons::getIcon("save", 20));
    saveBtn->setDefault(true);
    connect(saveBtn, &QPushButton::clicked, this, &EditStationDialog::validateAndAccept);

    btnLayout->addWidget(cancelBtn);
    btnLayout->addWidget(saveBtn);
    layout->addLayout(btnLayout);

    setStyleSheet(
        "QDialog { background-color: #f9fafb; }"
        "QLabel { color: #374151; background: transparent; }"
        "QLineEdit { border: 2px solid #e5e7eb; border-radius: 8px; padding: 8px 12px; font-size: 11px; background: white; }"
        "QLineEdit:focus { border-color: #06b6d4; background: #f0f9ff; }"
        "QComboBox { border: 2px solid #e5e7eb; border-radius: 8px; padding: 8px 12px; font-size: 11px; background: white; }"
        "QPushButton { background: #f3f4f6; color: #374151; border: 2px solid #e5e7eb; border-radius: 8px; font-weight: bold; }"
        "QPushButton:hover { background: #e5e7eb; }"
    );
}

void EditStationDialog::validateAndAccept()
{
    if (m_nameInput->text().trimmed().isEmpty()) {
        QMessageBox::warning(this, "Error", "Station name cannot be empty!");
        return;
    }
    QString url = m_urlInput->text().trimmed();
    if (url.isEmpty()) {
        QMessageBox::warning(this, "Error", "Stream URL cannot be empty!");
        return;
    }
    if (!url.startsWith("http://") && !url.startsWith("https://")) {
        QMessageBox::warning(this, "Error", "URL must start with http:// or https://");
        return;
    }
    accept();
}

EditStationDialog::Values EditStationDialog::getValues() const
{
    return {m_nameInput->text().trimmed(), m_urlInput->text().trimmed(), m_categoryCombo->currentText()};
}

// === StationManagerTab ===

StationManagerTab::StationManagerTab(StationsManager *manager, QWidget *settingsDialog, QWidget *parent)
    : QWidget(parent), m_manager(manager), m_settingsDialog(settingsDialog)
{
    initUi();
    loadCategories();
    // Spoljne promene (npr. Browse tab doda stanicu) -> osvezi, zadrzi selekciju
    connect(m_manager, &StationsManager::stationsChanged, this, [this]() {
        loadCategories(m_currentCategory, m_currentStationIndex);
    });
}

void StationManagerTab::initUi()
{
    auto *mainLayout = new QHBoxLayout(this);
    mainLayout->setSpacing(15);
    mainLayout->setContentsMargins(15, 15, 15, 15);

    // Left: Categories
    auto *leftWidget = new QWidget;
    leftWidget->setMaximumWidth(220);
    auto *leftLayout = new QVBoxLayout(leftWidget);
    leftLayout->setContentsMargins(0, 0, 0, 0);

    auto *catLabel = new QLabel("Categories");
    catLabel->setFont(QFont(QString(), 12, QFont::Bold));
    leftLayout->addWidget(catLabel);

    m_categoriesList = new QListWidget;
    m_categoriesList->setIconSize(QSize(18, 18));
    connect(m_categoriesList, &QListWidget::currentItemChanged, this, &StationManagerTab::onCategorySelected);
    leftLayout->addWidget(m_categoriesList);

    auto *catBtnLayout = new QHBoxLayout;
    m_addCatBtn = new QPushButton;
    m_addCatBtn->setIcon(Icons::getIcon("add", 20));
    m_addCatBtn->setToolTip("Add category");
    m_addCatBtn->setFixedSize(32, 32);
    connect(m_addCatBtn, &QPushButton::clicked, this, &StationManagerTab::addCategory);

    m_removeCatBtn = new QPushButton;
    m_removeCatBtn->setIcon(Icons::getIcon("delete", 20));
    m_removeCatBtn->setToolTip("Remove category");
    m_removeCatBtn->setFixedSize(32, 32);
    connect(m_removeCatBtn, &QPushButton::clicked, this, &StationManagerTab::removeCategory);

    catBtnLayout->addWidget(m_addCatBtn);
    catBtnLayout->addWidget(m_removeCatBtn);
    catBtnLayout->addStretch();
    leftLayout->addLayout(catBtnLayout);

    // Right: Stations table
    auto *rightWidget = new QWidget;
    auto *rightLayout = new QVBoxLayout(rightWidget);
    rightLayout->setContentsMargins(0, 0, 0, 0);

    auto *staLabel = new QLabel("Stations");
    staLabel->setFont(QFont(QString(), 12, QFont::Bold));
    rightLayout->addWidget(staLabel);

    m_stationsTable = new QTableWidget;
    m_stationsTable->setColumnCount(2);
    m_stationsTable->setHorizontalHeaderLabels({"Station Name", "Stream URL"});
    m_stationsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_stationsTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_stationsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_stationsTable->horizontalHeader()->setStretchLastSection(true);
    m_stationsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_stationsTable->verticalHeader()->hide();
    // currentCellChanged hvata i navigaciju tastaturom, ne samo klik
    connect(m_stationsTable, &QTableWidget::currentCellChanged, this,
            [this](int row, int col, int, int) { onStationSelected(row, col); });
    connect(m_stationsTable, &QTableWidget::cellDoubleClicked, this, [this](int, int) { editStation(); });
    rightLayout->addWidget(m_stationsTable);

    auto *staBtnLayout = new QHBoxLayout;
    m_addStationBtn = new QPushButton("Add");
    m_addStationBtn->setIcon(Icons::getIcon("add", 20));
    connect(m_addStationBtn, &QPushButton::clicked, this, &StationManagerTab::addStation);

    m_editStationBtn = new QPushButton("Edit");
    m_editStationBtn->setIcon(Icons::getIcon("edit", 20));
    m_editStationBtn->setEnabled(false);
    connect(m_editStationBtn, &QPushButton::clicked, this, &StationManagerTab::editStation);

    m_removeStationBtn = new QPushButton("Remove");
    m_removeStationBtn->setIcon(Icons::getIcon("delete", 20));
    m_removeStationBtn->setEnabled(false);
    connect(m_removeStationBtn, &QPushButton::clicked, this, &StationManagerTab::removeStation);

    staBtnLayout->addWidget(m_addStationBtn);
    staBtnLayout->addWidget(m_editStationBtn);
    staBtnLayout->addWidget(m_removeStationBtn);
    staBtnLayout->addStretch();
    rightLayout->addLayout(staBtnLayout);

    mainLayout->addWidget(leftWidget);
    mainLayout->addWidget(rightWidget, 1);

    m_stationsTable->setStyleSheet(
        "QTableWidget { border: 2px solid #e5e7eb; border-radius: 10px; background: white; font-size: 11px; outline: 0; }"
        "QHeaderView::section { background: qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #06b6d4,stop:1 #0891b2); color: white; font-weight: bold; padding: 10px; border: none; }"
        "QTableWidget::item { padding: 10px; border-bottom: 1px solid #f3f4f6; }"
        "QTableWidget::item:selected { background-color: #dbeafe; color: #0c4a6e; }"
    );
    m_categoriesList->setStyleSheet(
        "QListWidget { border: 2px solid #e5e7eb; border-radius: 10px; background: white; font-size: 11px; padding: 4px; outline: 0; }"
        "QListWidget::item:focus { border: none; }"
        "QListWidget::item { padding: 10px 12px; border-radius: 6px; margin: 2px 0; }"
        "QListWidget::item:selected { background: qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 #06b6d4,stop:1 #0891b2); color: white; font-weight: bold; }"
    );
}

void StationManagerTab::loadCategories(const QString &selectCategory, int selectRow)
{
    const QString target = selectCategory.isEmpty() ? m_currentCategory : selectCategory;

    {
        QSignalBlocker block(m_categoriesList);
        m_categoriesList->clear();
        // Abecedno po vidljivom imenu, isto kao u tray meniju
        QStringList cats = m_manager->stations.keys();
        std::sort(cats.begin(), cats.end(), [](const QString &x, const QString &y) {
            return QString::compare(MenuBuilder::stripEmojiPrefix(x), MenuBuilder::stripEmojiPrefix(y),
                                    Qt::CaseInsensitive) < 0;
        });
        for (const auto &cat : cats) {
            const int count = m_manager->stations.value(cat).size();
            // Emoji kao ikonica u boji, cisto ime kao tekst; pravo ime (kljuc) u UserRole
            auto *item = new QListWidgetItem(Icons::getCategoryIcon(cat, 18),
                                             MenuBuilder::stripEmojiPrefix(cat));
            item->setData(Qt::UserRole, cat);
            item->setToolTip(QStringLiteral("%1 station(s)").arg(count));
            m_categoriesList->addItem(item);
        }
    }

    if (m_categoriesList->count() == 0) {
        onCategorySelected(nullptr, nullptr);
        return;
    }

    int row = 0;
    if (!target.isEmpty()) {
        for (int i = 0; i < m_categoriesList->count(); ++i) {
            if (m_categoriesList->item(i)->data(Qt::UserRole).toString() == target) {
                row = i;
                break;
            }
        }
    }
    {
        QSignalBlocker block(m_categoriesList);
        m_categoriesList->setCurrentRow(row);
    }
    onCategorySelected(m_categoriesList->currentItem(), nullptr);
    selectStationRow(selectRow);
}

void StationManagerTab::selectStationRow(int row)
{
    if (row >= 0 && row < m_stationsTable->rowCount()) {
        m_stationsTable->setCurrentCell(row, 0);
        m_stationsTable->scrollToItem(m_stationsTable->item(row, 0));
    }
    m_currentStationIndex = (row >= 0 && row < m_stationsTable->rowCount()) ? row : -1;
    updateButtonStates();
}

void StationManagerTab::onCategorySelected(QListWidgetItem *current, QListWidgetItem *)
{
    QSignalBlocker block(m_stationsTable);
    if (!current) {
        m_currentCategory.clear();
        m_stationsTable->setRowCount(0);
        m_currentStationIndex = -1;
        updateButtonStates();
        return;
    }
    m_currentCategory = current->data(Qt::UserRole).toString();
    const auto stationList = m_manager->stations.value(m_currentCategory);

    m_stationsTable->clearContents();
    m_stationsTable->setRowCount(stationList.size());
    for (int i = 0; i < stationList.size(); ++i) {
        m_stationsTable->setItem(i, 0, new QTableWidgetItem(stationList[i].first));

        const QString url = stationList[i].second;
        auto *urlItem = new QTableWidgetItem(url.length() > 50 ? url.left(47) + "..." : url);
        urlItem->setToolTip(TextSanitize::richSafe(url));
        urlItem->setData(Qt::UserRole, url);
        m_stationsTable->setItem(i, 1, urlItem);
    }
    m_stationsTable->setCurrentCell(-1, -1);
    m_currentStationIndex = -1;
    updateButtonStates();
}

void StationManagerTab::onStationSelected(int row, int)
{
    m_currentStationIndex = row;
    updateButtonStates();
}

void StationManagerTab::updateButtonStates()
{
    const bool has = m_currentStationIndex >= 0;
    m_editStationBtn->setEnabled(has);
    m_removeStationBtn->setEnabled(has);
    m_addStationBtn->setEnabled(!m_currentCategory.isEmpty());
    m_removeCatBtn->setEnabled(!m_currentCategory.isEmpty());
}

bool StationManagerTab::saveChanges()
{
    if (m_manager->saveStations())
        return true;
    loadCategories(m_currentCategory, m_currentStationIndex);
    QMessageBox::warning(m_settingsDialog, "Save failed",
                         "Could not save stations. Changes were reverted.");
    return false;
}

void StationManagerTab::addCategory()
{
    bool ok;
    QString name = QInputDialog::getText(m_settingsDialog, "Add Category", "Category name:",
                                         QLineEdit::Normal, {}, &ok).trimmed();
    if (!ok || name.isEmpty())
        return;
    if (m_manager->addCategory(name)) {
        if (!saveChanges()) return;
        loadCategories(name);   // odmah selektuj novu kategoriju
    } else {
        QMessageBox::warning(m_settingsDialog, "Error", "Category already exists!");
    }
}

void StationManagerTab::removeCategory()
{
    auto *current = m_categoriesList->currentItem();
    if (!current) return;
    const int row = m_categoriesList->currentRow();
    if (confirm(m_settingsDialog, QStringLiteral("Remove \u201C%1\u201D and all its stations?").arg(current->text()))) {
        // susedna kategorija (kako je prikazana) postaje izabrana, umesto skoka na vrh
        QListWidgetItem *neighbour = m_categoriesList->item(row + 1);
        if (!neighbour)
            neighbour = m_categoriesList->item(row - 1);
        const QString next = neighbour ? neighbour->data(Qt::UserRole).toString() : QString();
        const QString removed = current->data(Qt::UserRole).toString();
        m_manager->removeCategory(removed);
        if (!saveChanges()) return;
        loadCategories(next);
    }
}

void StationManagerTab::addStation()
{
    if (m_currentCategory.isEmpty()) {
        QMessageBox::warning(m_settingsDialog, "Error", "Please select a category first!");
        return;
    }
    EditStationDialog dlg("", "", m_currentCategory, m_manager->stations.keys(), m_settingsDialog);
    if (dlg.exec() == QDialog::Accepted) {
        const auto v = dlg.getValues();
        m_manager->addStation(v.category, v.name, v.url);
        if (!saveChanges()) return;
        loadCategories(v.category, m_manager->stations.value(v.category).size() - 1);
    }
}

void StationManagerTab::editStation()
{
    if (m_currentStationIndex < 0 || m_currentCategory.isEmpty()) return;
    const int index = m_currentStationIndex;
    const auto list = m_manager->stations.value(m_currentCategory);
    if (index >= list.size()) return;

    // Prave vrednosti iz modela, ne iz (skracenog) teksta u tabeli
    const QString curName = list[index].first;
    const QString curUrl = list[index].second;

    EditStationDialog dlg(curName, curUrl, m_currentCategory, m_manager->stations.keys(), m_settingsDialog);
    if (dlg.exec() != QDialog::Accepted)
        return;

    const auto v = dlg.getValues();
    int newRow = index;
    if (v.category != m_currentCategory) {
        // Po INDEKSU: removeStationByName je brisao prvu stanicu sa istim imenom,
        // sto je pogresno kad postoje duplikati
        newRow = m_manager->moveStation(m_currentCategory, index, v.category, v.name, v.url);
    } else {
        m_manager->updateStation(m_currentCategory, index, v.name, v.url);
    }
    if (!saveChanges()) return;
    loadCategories(v.category, newRow);
}

void StationManagerTab::removeStation()
{
    if (m_currentStationIndex < 0 || m_currentCategory.isEmpty()) return;
    const int index = m_currentStationIndex;
    auto *nameItem = m_stationsTable->item(index, 0);
    if (!nameItem) return;
    if (confirm(m_settingsDialog, QStringLiteral("Remove \u201C%1\u201D?").arg(nameItem->text()))) {
        m_manager->removeStation(m_currentCategory, index);
        if (!saveChanges()) return;
        const int remaining = m_manager->stations.value(m_currentCategory).size();
        loadCategories(m_currentCategory, qMin(index, remaining - 1));
    }
}
