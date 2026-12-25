#pragma once
#include <QWidget>
#include <QListWidget>
#include <QTableWidget>
#include <QPushButton>
#include <QDialog>
#include <QLineEdit>
#include <QComboBox>
#include "base_dialog.h"

class StationsManager;

class EditStationDialog : public BaseDialog
{
    Q_OBJECT
public:
    EditStationDialog(const QString &name, const QString &url,
                      const QString &category, const QStringList &allCategories,
                      QWidget *parent = nullptr);
    struct Values { QString name, url, category; };
    Values getValues() const;
private:
    QLineEdit *m_nameInput;
    QLineEdit *m_urlInput;
    QComboBox *m_categoryCombo;
    void initUi(const QString &name, const QString &url,
                const QString &category, const QStringList &allCategories);
private slots:
    void validateAndAccept();
};

class StationManagerTab : public QWidget
{
    Q_OBJECT
public:
    explicit StationManagerTab(StationsManager *manager, QWidget *settingsDialog, QWidget *parent = nullptr);
private:
    StationsManager *m_manager;
    QWidget *m_settingsDialog;
    QListWidget *m_categoriesList;
    QTableWidget *m_stationsTable;
    QPushButton *m_addCatBtn, *m_removeCatBtn;
    QPushButton *m_addStationBtn, *m_editStationBtn, *m_removeStationBtn;
    QString m_currentCategory;
    int m_currentStationIndex = -1;
    void initUi();
    // Ponovo ucitava listu i vraca selekciju (ranije je uvek skakalo na prvu kategoriju)
    bool saveChanges();
    void loadCategories(const QString &selectCategory = {}, int selectRow = -1);
    void selectStationRow(int row);
    void updateButtonStates();
private slots:
    void onCategorySelected(QListWidgetItem *current, QListWidgetItem *previous);
    void onStationSelected(int row, int col);
    void addCategory();
    void removeCategory();
    void addStation();
    void editStation();
    void removeStation();
};
