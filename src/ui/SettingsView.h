#ifndef SETTINGSVIEW_H
#define SETTINGSVIEW_H
#pragma once

#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QComboBox>
#include <QCheckBox>
#include <QListWidget>
#include <QStackedWidget>
#include <QLineEdit>

class SettingsView : public QWidget
{
    Q_OBJECT
public:
    // A settings page. A category is named by what it is, never by the text
    // its row shows: that text is translated, and a caller's name for it is not.
    enum class Category {
        Appearance, Library, Reader, Downloads, Tracking, Browse, DataStorage, Security, Advanced,
        About
    };

    explicit SettingsView(QWidget *parent = nullptr);
    void selectCategory(Category category);

public slots:
    void updatePreferences();
    void updateThemeColors();

signals:
    void backRequested();
    void readingModeChanged(int mode);
    void localMangaPathChanged(const QString& newPath);
    void dataDirectoryChanged(const QString& newPath);
    void incognitoChanged(bool enabled);
    void downloadedOnlyChanged(bool enabled);



protected:
    void keyPressEvent(QKeyEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private slots:
    void onThemeChanged(int index);
    void onStyleChanged(int index);
    void syncStyleControls();
    void onReadingModeChanged(int index);
    void onCategoryChanged(int index);
    void onEditCategoriesClicked();

private:
    void setupUi();
    void createAppearancePage();
    void createLibraryPage();
    void createReaderPage();
    void createDownloadsPage();
    void createTrackingPage();
    void createBrowsePage();
    void createDataStoragePage();
    void createSecurityPage();
    void createAdvancedPage();
    void createAboutPage();
    QWidget* createPlaceholderPage(const QString& title);

    QVBoxLayout *m_mainLayout;
    QListWidget *m_categoryList;
    QStackedWidget *m_contentStack;

    // Language widgets
    QComboBox *m_languageComboBox = nullptr;

    // Appearance widgets
    QComboBox *m_themeComboBox;
    QComboBox *m_styleComboBox = nullptr;
    QCheckBox *m_pureBlackCheckBox;

    // Display widgets
    QComboBox *m_dateFormatComboBox;
    QCheckBox *m_relativeTimeCheckBox;

    // Library widgets
    QComboBox *m_updateIntervalComboBox;
    QCheckBox *m_autoUpdateMetadataCheckBox;
    QComboBox *m_swipeStartActionComboBox;
    QComboBox *m_swipeEndActionComboBox;
    QPushButton *m_editCategoriesButton;

    // Reader widgets
    QComboBox *m_readingModeComboBox;
    QComboBox *m_doubleTapAnimSpeedComboBox;
    QCheckBox *m_fullscreenCheckBox;
    QCheckBox *m_keepScreenOnCheckBox;
    QCheckBox *m_showPageNumberCheckBox;
    QCheckBox *m_pageTransitionsCheckBox;
    QCheckBox *m_firstPageCoverCheckBox;
    QCheckBox *m_autoWideDetectCheckBox;

    // Paged Mode widgets
    QComboBox *m_scaleTypeComboBox;
    QComboBox *m_zoomStartComboBox;
    QCheckBox *m_cropBordersCheckBox;

    // Webtoon Mode widgets
    QComboBox *m_webtoonSidePaddingComboBox;

    // Downloads widgets
    QCheckBox *m_downloadNewChaptersCheckBox;
    QCheckBox *m_deleteRemovedChaptersCheckBox;

    // Tracking widgets
    QCheckBox *m_autoUpdateTrackersCheckBox;
    QPushButton *m_loginMalButton;
    QPushButton *m_loginAnilistButton;
    QPushButton *m_loginMangaUpdatesButton;

    // Browse widgets
    QCheckBox *m_checkForSourceUpdatesCheckBox;
    QCheckBox *m_autoUpdateExtensionsCheckBox;
    QCheckBox *m_showNsfwSourceCheckBox;
    QPushButton *m_localSourceLocationButton;

    // Data & Storage widgets
    QPushButton *m_createBackupButton;
    QPushButton *m_restoreBackupButton;
    QPushButton *m_clearCacheButton;
    QPushButton *m_clearCookiesButton;
    QLineEdit *mDataDirectoryEdit;
    QPushButton *mDataDirectoryButton;
    // Security widgets
    QCheckBox *m_incognitoCheckBox;
    QCheckBox *m_secureScreenCheckBox;
    QCheckBox *m_enforceHttpsCheckBox;

    // Advanced widgets
    QPushButton *m_clearDbButton;
    QPushButton *m_dumpLogsButton;
};


#endif // SETTINGSVIEW_H
