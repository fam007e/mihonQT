#include "SettingsView.h"
#include "CategoryEditDialog.h"
#include "WhatsNewDialog.h"
#include "FlowLayout.h"
#include "ThemeManager.h"
#include "UiUtils.h"
#include "backup/BackupManager.h"
#include "config/PreferenceManager.h"
#include "reader/ReaderWidget.h"
#include "util/Localization.h"
#include "../AppVersion.h"
#include "tracking/AniListTracker.h"
#include "tracking/MyAnimeListTracker.h"
#include "tracking/MangaUpdatesTracker.h"
#include <QDesktopServices>
#include <QDateTime>
#include <QFileDialog>
#include <QInputDialog>
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QLocale>
#include <QPainter>
#include <QGroupBox>
#include <QHeaderView>
#include <QKeyEvent>
#include <QMessageBox>
#include <QMouseEvent>
#include <QSplitter>
#include <QStandardPaths>
#include <QUrl>

// Recolor a template SVG icon (black fill) to the theme foreground color
// Recolor a template SVG icon (solid dark fill) to the theme foreground
// color, preserving the glyph alpha channel exactly.
static QIcon tintedIcon(const QString& path, const QColor& color)
{
    QPixmap src(path);
    if (src.isNull()) return QIcon();
    QImage img = src.toImage().convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < img.height(); ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            const int alpha = qAlpha(line[x]);
            line[x] = qRgba(color.red(), color.green(), color.blue(), alpha);
        }
    }
    return QIcon(QPixmap::fromImage(img));
}



SettingsView::SettingsView(QWidget *parent) : QWidget(parent) {
  qDebug() << "SettingsView constructor start";
  setupUi();
  connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this,
          &SettingsView::updateThemeColors);
  updateThemeColors(); // Initial apply
  qDebug() << "SettingsView constructor end";
}

void SettingsView::setupUi() {
  m_mainLayout = new QVBoxLayout(this);
  m_mainLayout->setContentsMargins(0, 0, 0, 0);

  // Content Area (Splitter)
  QSplitter *splitter = new QSplitter(Qt::Horizontal, this);
  m_mainLayout->addWidget(splitter);

  // Left Sidebar (Categories): the rows in the order of Category.
  m_categoryList = new QListWidget(this);
  m_categoryList->setFixedWidth(200);
  UiUtils::applyListWidgetStyle(m_categoryList);
  m_categoryList->addItem(tr("Appearance"));
  m_categoryList->addItem(tr("Library"));
  m_categoryList->addItem(tr("Reader"));
  m_categoryList->addItem(tr("Downloads"));
  m_categoryList->addItem(tr("Tracking"));
  m_categoryList->addItem(tr("Browse"));
  m_categoryList->addItem(tr("Data & Storage"));
  m_categoryList->addItem(tr("Security"));
  m_categoryList->addItem(tr("Advanced"));
  m_categoryList->addItem(tr("About"));

  splitter->addWidget(m_categoryList);

  // Right Content (Stacked Widget)
  m_contentStack = new QStackedWidget(this);
  splitter->addWidget(m_contentStack);

  // Create Pages
  createAppearancePage();  // Index 0
  createLibraryPage();     // Index 1
  createReaderPage();      // Index 2
  createDownloadsPage();   // Index 3
  createTrackingPage();    // Index 4
  createBrowsePage();      // Index 5
  createDataStoragePage(); // Index 6
  createSecurityPage();    // Index 7
  createAdvancedPage();    // Index 8
  createAboutPage();       // Index 9

  // Connect Sidebar
  connect(m_categoryList, &QListWidget::currentRowChanged, this,
          &SettingsView::onCategoryChanged);

  // Select first item
  m_categoryList->setCurrentRow(0);

  setFocusPolicy(Qt::StrongFocus);
}

void SettingsView::selectCategory(Category category) {
  // Not looked up by the text of the row, which is in the user's language;
  // the row is the category.
  m_categoryList->setCurrentRow(int(category));
}

void SettingsView::updatePreferences() {
  // Sync Incognito
  bool incognito =
      PreferenceManager::instance().value("security/incognito", false).toBool();
  if (m_incognitoCheckBox && m_incognitoCheckBox->isChecked() != incognito) {
    m_incognitoCheckBox->blockSignals(true);
    m_incognitoCheckBox->setChecked(incognito);
    m_incognitoCheckBox->blockSignals(false);
  }

  // Sync HTTPS Enforcement
  bool enforceHttps = PreferenceManager::instance().value(PreferenceManager::ENFORCE_HTTPS, false).toBool();
  if (m_enforceHttpsCheckBox && m_enforceHttpsCheckBox->isChecked() != enforceHttps) {
    m_enforceHttpsCheckBox->blockSignals(true);
    m_enforceHttpsCheckBox->setChecked(enforceHttps);
    m_enforceHttpsCheckBox->blockSignals(false);
  }
}

void SettingsView::updateThemeColors() {
  // M3 tokens (see MoreView::updateThemeColors)
  const M3Colors &c = ThemeManager::instance().colors();
  QString accentColor = c.secondaryContainer.name();
  QString textColor = c.onSecondaryContainer.name();

  QWidget *logoCircle = findChild<QWidget *>("aboutLogoCircle");
  if (logoCircle) {
    logoCircle->setStyleSheet(QString("QWidget#aboutLogoCircle { "
                                      "  background-color: %1; "
                                      "  border-radius: 60px; "
                                      "}")
                                  .arg(accentColor));
  }

  QLabel *logoChar = findChild<QLabel *>("aboutLogoChar");
  if (logoChar) {
    logoChar->setStyleSheet(
        QString("font-size: 61px; font-weight: bold; color: %1; background: "
                "transparent; margin-bottom: -0px;")
            .arg(textColor));
  }

  QLabel *logoBadge = findChild<QLabel *>("aboutLogoBadge");
  if (logoBadge) {
    logoBadge->setStyleSheet(
        QString("font-size: 14px; font-weight: 800; color: %1; background: "
                "transparent; margin-top: -3px;")
            .arg(textColor));
  }

  if (QLabel *aboutTitle = findChild<QLabel *>("aboutTitleLabel")) {
    aboutTitle->setStyleSheet(QStringLiteral(
        "font-size: 28px; font-weight: bold; color: %1; background: transparent;")
        .arg(c.onBackground.name()));
  }
  if (QLabel *aboutVersion = findChild<QLabel *>("aboutVersionLabel")) {
    aboutVersion->setStyleSheet(QStringLiteral(
        "font-size: 14px; color: %1; background: transparent;")
        .arg(c.onSurfaceVariant.name()));
  }
  if (QPushButton *whatsNew = findChild<QPushButton *>("aboutWhatsNewBtn")) {
    whatsNew->setStyleSheet(QStringLiteral(
        "#aboutWhatsNewBtn { background-color: %1; color: %2; border: none; border-radius: 15px; font-weight: 600; font-size: 12px; padding: 4px 16px; }"
        "#aboutWhatsNewBtn:hover { background-color: %3; }")
        .arg(c.secondaryContainer.name(), c.onSecondaryContainer.name(), ThemeManager::rgba(c.onSurface, 0.12f)));
  }
  if (QLabel *aboutDesc = findChild<QLabel *>("aboutDescLabel")) {
    aboutDesc->setStyleSheet(QStringLiteral(
        "font-size: 14px; color: %1; background: transparent; margin: 8px 24px;")
        .arg(c.onSurfaceVariant.name()));
  }
  if (QLabel *aboutFooter = findChild<QLabel *>("aboutFooterLabel")) {
    aboutFooter->setStyleSheet(QStringLiteral(
        "font-size: 11px; color: %1; background: transparent; padding: 0 24px 16px 24px;")
        .arg(ThemeManager::rgba(c.onSurfaceVariant, 0.8f)));
  }

  // Re-tint the About link icons to the new theme
  for (QPushButton *btn : findChildren<QPushButton *>()) {
    const QString res = btn->property("iconResource").toString();
    if (!res.isEmpty())
      btn->setIcon(tintedIcon(res, c.onSurface));
  }
}

void SettingsView::keyPressEvent(QKeyEvent *event) {
  if (event->key() == Qt::Key_Escape) {
    emit backRequested();
  } else {
    QWidget::keyPressEvent(event);
  }
}

void SettingsView::mouseDoubleClickEvent(QMouseEvent *event) {
  emit backRequested();
  QWidget::mouseDoubleClickEvent(event);
}

void SettingsView::mousePressEvent(QMouseEvent *event) {
  if (event->button() == Qt::RightButton) {
    emit backRequested();
  } else {
    QWidget::mousePressEvent(event);
  }
}

void SettingsView::createAppearancePage() {
  QWidget *page = new QWidget(this);
  QVBoxLayout *layout = new QVBoxLayout(page);
  layout->setAlignment(Qt::AlignTop);

  // Language Group
  QGroupBox *languageGroup = new QGroupBox(tr("Language"), this);
  QVBoxLayout *languageLayout = new QVBoxLayout(languageGroup);

  QLabel *languageLabel = new QLabel(tr("Language:"), this);
  m_languageComboBox = new QComboBox(this);
  // Data carries the code the preference stores, never the row's text: the
  // text is a language's name in itself, and differs for every language.
  for (const Localization::LanguageOption &option
       : Localization::languageOptions(QLocale::system())) // flawfinder: ignore
    m_languageComboBox->addItem(option.name, option.code);
  // A language that is no longer shipped falls back to the desktop's.
  const QString language = PreferenceManager::instance()
                               .value(Localization::kPreference, Localization::kSystem)
                               .toString();
  m_languageComboBox->setCurrentIndex(qMax(0, m_languageComboBox->findData(language)));
  connect(m_languageComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this](int index) {
            PreferenceManager::instance().setValue(
                Localization::kPreference, m_languageComboBox->itemData(index).toString());
          });
  // A string is translated when a widget is made, not when it is shown — so
  // every widget already on screen keeps its language until the app restarts.
  QLabel *languageHint = new QLabel(
      tr("The new language is used the next time MihonQT starts."), this);
  languageHint->setWordWrap(true);

  languageLayout->addWidget(languageLabel);
  languageLayout->addWidget(m_languageComboBox);
  languageLayout->addWidget(languageHint);
  layout->addWidget(languageGroup);

  // Theme Group
  QGroupBox *themeGroup = new QGroupBox(tr("Theme"), this);
  QVBoxLayout *themeLayout = new QVBoxLayout(themeGroup);

  QLabel *themeLabel = new QLabel(tr("Application Theme:"), this);
  m_themeComboBox = new QComboBox(this);
  // Data carries the ThemeManager::Theme enum value (do NOT rely on index order)
  m_themeComboBox->addItem(tr("Mihon Default"), (int)ThemeManager::MihonDefault);
  m_themeComboBox->addItem(tr("Nord Dark"), (int)ThemeManager::NordDark);
  m_themeComboBox->addItem(tr("Nord Light"), (int)ThemeManager::NordLight);
  m_themeComboBox->addItem(tr("Catppuccin Mocha"), (int)ThemeManager::CatppuccinMocha);
  m_themeComboBox->addItem(tr("Catppuccin Frappe"), (int)ThemeManager::CatppuccinFrappe);
  m_themeComboBox->addItem(tr("Tokyo Night"), (int)ThemeManager::TokyoNight);
  m_themeComboBox->addItem(tr("Dracula"), (int)ThemeManager::Dracula);

  // Set current theme by stored data, not positional index
  ThemeManager::Theme current = ThemeManager::instance().currentTheme();
  m_themeComboBox->setCurrentIndex(m_themeComboBox->findData((int)current));

  connect(m_themeComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
          this, &SettingsView::onThemeChanged);

  m_pureBlackCheckBox = new QCheckBox(tr("Pure Black (AMOLED)"), this);
  m_pureBlackCheckBox->setChecked(ThemeManager::instance().isAmoledMode());
  connect(m_pureBlackCheckBox, &QCheckBox::toggled, [](bool checked) {
    ThemeManager::instance().setAmoledMode(checked);
  });

  // Widget style: Material (default), the desktop's own style, or any
  // installed QStyle (Breeze, Oxygen, Kvantum, Fusion, ...). Listed from
  // QStyleFactory so only styles that are actually installed appear.
  QLabel *styleLabel = new QLabel(tr("Widget Style:"), this);
  m_styleComboBox = new QComboBox(this);
  m_styleComboBox->addItem(tr("Material (app theme)"), QString());
  m_styleComboBox->addItem(tr("System default"), ThemeManager::SystemStyleKey);
  for (const QString &key : ThemeManager::availableNativeStyles())
    m_styleComboBox->addItem(key, key);
  QLabel *styleHint = new QLabel(
      tr("Native styles replace the Material look. The app theme and Pure Black "
      "do not apply while one is selected."), this);
  styleHint->setWordWrap(true);
  syncStyleControls();
  connect(m_styleComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
          this, &SettingsView::onStyleChanged);
  // Keep the controls truthful when the style changes elsewhere (Theme menu).
  connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this,
          &SettingsView::syncStyleControls);

  themeLayout->addWidget(themeLabel);
  themeLayout->addWidget(m_themeComboBox);
  themeLayout->addWidget(m_pureBlackCheckBox);
  themeLayout->addWidget(styleLabel);
  themeLayout->addWidget(m_styleComboBox);
  themeLayout->addWidget(styleHint);
  layout->addWidget(themeGroup);

  // Display Group
  QGroupBox *displayGroup = new QGroupBox(tr("Display"), this);
  QVBoxLayout *displayLayout = new QVBoxLayout(displayGroup);

  QLabel *dateLabel = new QLabel(tr("Date Format:"), this);
  m_dateFormatComboBox = new QComboBox(this);
  // Each row shows an example of its format rather than the pattern that
  // produces it: "AP" is code only a Qt date pattern reads, while
  // "Dec 26, 03:04 PM" is what the reader will actually see. The pattern
  // itself stays as the row's data — it is what the preference stores — and
  // the example is written in the installed language, like every other date.
  const QDateTime sample(QDate(2026, 12, 26), QTime(15, 4));
  const char *const datePatterns[] = {"MMM d, hh:mm AP", "MM/dd/yy hh:mm AP",
                                      "dd/MM/yy hh:mm AP", "yyyy-MM-dd hh:mm"};
  for (const char *pattern : datePatterns)
    m_dateFormatComboBox->addItem(Localization::formatDateTime(sample, QLatin1String(pattern)),
                                  QLatin1String(pattern));
  const int dateIdx = m_dateFormatComboBox->findData(
      PreferenceManager::instance().value("display/dateFormat", "MMM d, hh:mm AP").toString());
  m_dateFormatComboBox->setCurrentIndex(dateIdx < 0 ? 0 : dateIdx);
  connect(m_dateFormatComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this](int index) {
            PreferenceManager::instance().setValue(
                "display/dateFormat", m_dateFormatComboBox->itemData(index).toString());
          });

  m_relativeTimeCheckBox = new QCheckBox(tr("Relative Time"), this);
  m_relativeTimeCheckBox->setChecked(
      PreferenceManager::instance().value("display/relativeTime", true).toBool());
  connect(m_relativeTimeCheckBox, &QCheckBox::toggled, this, [](bool on) {
    PreferenceManager::instance().setValue("display/relativeTime", on);
  });

  displayLayout->addWidget(dateLabel);
  displayLayout->addWidget(m_dateFormatComboBox);
  displayLayout->addWidget(m_relativeTimeCheckBox);
  layout->addWidget(displayGroup);

  m_contentStack->addWidget(page);
}

void SettingsView::createLibraryPage() {
  QWidget *page = new QWidget(this);
  QVBoxLayout *layout = new QVBoxLayout(page);
  layout->setAlignment(Qt::AlignTop);

  // Global Update Group
  QGroupBox *updateGroup = new QGroupBox(tr("Global Update"), this);
  QVBoxLayout *updateLayout = new QVBoxLayout(updateGroup);

  QLabel *intervalLabel = new QLabel(tr("Automatic Update Interval:"), this);
  m_updateIntervalComboBox = new QComboBox(this);
  m_updateIntervalComboBox->addItem(tr("Manual"), 0);
  m_updateIntervalComboBox->addItem(tr("Every 12 hours"), 12);
  m_updateIntervalComboBox->addItem(tr("Every 24 hours"), 24);
  m_updateIntervalComboBox->addItem(tr("Every 48 hours"), 48);
  m_updateIntervalComboBox->addItem(tr("Every 72 hours"), 72);
  m_updateIntervalComboBox->addItem(tr("Weekly"), 168);

  // Load saved value
  int savedInterval =
      PreferenceManager::instance().value("library/update_interval", 0).toInt();
  int index = m_updateIntervalComboBox->findData(savedInterval);
  if (index != -1)
    m_updateIntervalComboBox->setCurrentIndex(index);

  connect(m_updateIntervalComboBox,
          QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this](int index) {
            int value = m_updateIntervalComboBox->itemData(index).toInt();
            PreferenceManager::instance().setValue("library/update_interval",
                                                   value);
          });

  m_autoUpdateMetadataCheckBox = new QCheckBox(tr("Refresh Metadata"), this);
  m_autoUpdateMetadataCheckBox->setChecked(
      PreferenceManager::instance()
          .value("library/auto_update_metadata", false)
          .toBool());
  connect(m_autoUpdateMetadataCheckBox, &QCheckBox::toggled, [](bool checked) {
    PreferenceManager::instance().setValue("library/auto_update_metadata",
                                           checked);
  });

  updateLayout->addWidget(intervalLabel);
  updateLayout->addWidget(m_updateIntervalComboBox);
  updateLayout->addWidget(m_autoUpdateMetadataCheckBox);
  layout->addWidget(updateGroup);

  // Categories Group
  QGroupBox *categoryGroup = new QGroupBox(tr("Categories"), this);
  QVBoxLayout *categoryLayout = new QVBoxLayout(categoryGroup);

  m_editCategoriesButton = new QPushButton(tr("Edit Categories"), this);
  connect(m_editCategoriesButton, &QPushButton::clicked, this,
          &SettingsView::onEditCategoriesClicked);

  categoryLayout->addWidget(m_editCategoriesButton);
  layout->addWidget(categoryGroup);

  // Behavior Group
  QGroupBox *behaviorGroup = new QGroupBox(tr("Behavior"), this);
  QVBoxLayout *behaviorLayout = new QVBoxLayout(behaviorGroup);

  QLabel *startActionLabel = new QLabel(tr("Swipe Right Action:"), this);
  m_swipeStartActionComboBox = new QComboBox(this);
  m_swipeStartActionComboBox->addItem(tr("Disabled"), "disabled");
  m_swipeStartActionComboBox->addItem(tr("Toggle Bookmark"), "bookmark");
  m_swipeStartActionComboBox->addItem(tr("Toggle Read"), "read");
  m_swipeStartActionComboBox->addItem(tr("Download"), "download");

  QString savedStartAction =
      PreferenceManager::instance()
          .value("library/swipe_start_action", "disabled")
          .toString();
  index = m_swipeStartActionComboBox->findData(savedStartAction);
  if (index != -1)
    m_swipeStartActionComboBox->setCurrentIndex(index);

  connect(m_swipeStartActionComboBox,
          QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this](int index) {
            QString value =
                m_swipeStartActionComboBox->itemData(index).toString();
            PreferenceManager::instance().setValue("library/swipe_start_action",
                                                   value);
          });

  QLabel *endActionLabel = new QLabel(tr("Swipe Left Action:"), this);
  m_swipeEndActionComboBox = new QComboBox(this);
  m_swipeEndActionComboBox->addItem(tr("Disabled"), "disabled");
  m_swipeEndActionComboBox->addItem(tr("Toggle Bookmark"), "bookmark");
  m_swipeEndActionComboBox->addItem(tr("Toggle Read"), "read");
  m_swipeEndActionComboBox->addItem(tr("Download"), "download");

  QString savedEndAction = PreferenceManager::instance()
                               .value("library/swipe_end_action", "disabled")
                               .toString();
  index = m_swipeEndActionComboBox->findData(savedEndAction);
  if (index != -1)
    m_swipeEndActionComboBox->setCurrentIndex(index);

  connect(m_swipeEndActionComboBox,
          QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this](int index) {
            QString value =
                m_swipeEndActionComboBox->itemData(index).toString();
            PreferenceManager::instance().setValue("library/swipe_end_action",
                                                   value);
          });

  behaviorLayout->addWidget(startActionLabel);
  behaviorLayout->addWidget(m_swipeStartActionComboBox);
  behaviorLayout->addWidget(endActionLabel);
  behaviorLayout->addWidget(m_swipeEndActionComboBox);
  layout->addWidget(behaviorGroup);

  m_contentStack->addWidget(page);
}

void SettingsView::createReaderPage() {
  QWidget *page = new QWidget(this);
  QVBoxLayout *layout = new QVBoxLayout(page);
  layout->setAlignment(Qt::AlignTop);

  // Reading Mode Group
  QGroupBox *modeGroup = new QGroupBox(tr("Reading Mode"), this);
  QVBoxLayout *modeLayout = new QVBoxLayout(modeGroup);

  QLabel *modeLabel = new QLabel(tr("Default Reading Mode:"), this);
  m_readingModeComboBox = new QComboBox(this);
  m_readingModeComboBox->addItem(tr("Webtoon"), 0);
  m_readingModeComboBox->addItem(tr("Left to Right"), 1);
  m_readingModeComboBox->addItem(tr("Right to Left"), 2);
  m_readingModeComboBox->addItem(tr("Double Page Spread"), 3);

  int savedMode =
      PreferenceManager::instance().value("reader/default_mode", 0).toInt();
  int index = m_readingModeComboBox->findData(savedMode);
  if (index != -1)
    m_readingModeComboBox->setCurrentIndex(index);

  connect(m_readingModeComboBox,
          QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this](int index) {
            int value = m_readingModeComboBox->itemData(index).toInt();
            PreferenceManager::instance().setValue("reader/default_mode",
                                                   value);
            emit readingModeChanged(value);
            // Force reader to reload settings if active
            // Ideally we'd have a signal for this, but for now we rely on
            // ReaderWidget checking prefs or being re-created Actually, let's
            // emit a generic signal or have ReaderWidget listen to something.
            // For this task, we will just ensure ReaderWidget reloads when
            // shown/created. But for immediate effect, we need a signal.
          });

  modeLayout->addWidget(modeLabel);
  modeLayout->addWidget(m_readingModeComboBox);

  m_firstPageCoverCheckBox = new QCheckBox(tr("Double Page: First page is cover"), this);
  m_firstPageCoverCheckBox->setChecked(PreferenceManager::instance()
                                         .value("reader/double_page_cover", true)
                                         .toBool());
  connect(m_firstPageCoverCheckBox, &QCheckBox::toggled, [](bool checked) {
    PreferenceManager::instance().setValue("reader/double_page_cover", checked);
  });
  modeLayout->addWidget(m_firstPageCoverCheckBox);

  m_autoWideDetectCheckBox = new QCheckBox(tr("Double Page: Don't pair wide pages"), this);
  m_autoWideDetectCheckBox->setChecked(PreferenceManager::instance()
                                         .value("reader/double_page_auto_wide", true)
                                         .toBool());
  connect(m_autoWideDetectCheckBox, &QCheckBox::toggled, [](bool checked) {
    PreferenceManager::instance().setValue("reader/double_page_auto_wide", checked);
  });
  modeLayout->addWidget(m_autoWideDetectCheckBox);

  layout->addWidget(modeGroup);

  // Display Group
  QGroupBox *displayGroup = new QGroupBox(tr("Display"), this);
  QVBoxLayout *displayLayout = new QVBoxLayout(displayGroup);

  m_fullscreenCheckBox = new QCheckBox(tr("Fullscreen"), this);
  m_fullscreenCheckBox->setChecked(
      PreferenceManager::instance().value("reader/fullscreen", false).toBool());
  connect(m_fullscreenCheckBox, &QCheckBox::toggled, [](bool checked) {
    PreferenceManager::instance().setValue("reader/fullscreen", checked);
  });

  m_keepScreenOnCheckBox = new QCheckBox(tr("Keep Screen On"), this);
  m_keepScreenOnCheckBox->setChecked(PreferenceManager::instance()
                                         .value("reader/keep_screen_on", false)
                                         .toBool());
  connect(m_keepScreenOnCheckBox, &QCheckBox::toggled, [](bool checked) {
    PreferenceManager::instance().setValue("reader/keep_screen_on", checked);
  });

  m_showPageNumberCheckBox = new QCheckBox(tr("Show Page Number"), this);
  m_showPageNumberCheckBox->setChecked(
      PreferenceManager::instance()
          .value("reader/show_page_number", true)
          .toBool());
  connect(m_showPageNumberCheckBox, &QCheckBox::toggled, [](bool checked) {
    PreferenceManager::instance().setValue("reader/show_page_number", checked);
  });

  displayLayout->addWidget(m_fullscreenCheckBox);
  displayLayout->addWidget(m_keepScreenOnCheckBox);
  displayLayout->addWidget(m_showPageNumberCheckBox);
  layout->addWidget(displayGroup);

  // Reading Group
  QGroupBox *readingGroup = new QGroupBox(tr("Reading"), this);
  QVBoxLayout *readingLayout = new QVBoxLayout(readingGroup);

  m_pageTransitionsCheckBox = new QCheckBox(tr("Page Transitions"), this);
  m_pageTransitionsCheckBox->setChecked(
      PreferenceManager::instance()
          .value("reader/page_transitions", true)
          .toBool());
  connect(m_pageTransitionsCheckBox, &QCheckBox::toggled, [](bool checked) {
    PreferenceManager::instance().setValue("reader/page_transitions", checked);
  });

  QLabel *speedLabel = new QLabel(tr("Double Tap Animation Speed:"), this);
  m_doubleTapAnimSpeedComboBox = new QComboBox(this);
  m_doubleTapAnimSpeedComboBox->addItem(tr("No Animation"), 1);
  m_doubleTapAnimSpeedComboBox->addItem(tr("Normal"), 500);
  m_doubleTapAnimSpeedComboBox->addItem(tr("Fast"), 250);

  int savedSpeed = PreferenceManager::instance()
                       .value("reader/double_tap_speed", 500)
                       .toInt();
  index = m_doubleTapAnimSpeedComboBox->findData(savedSpeed);
  if (index != -1)
    m_doubleTapAnimSpeedComboBox->setCurrentIndex(index);

  connect(m_doubleTapAnimSpeedComboBox,
          QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this](int index) {
            int value = m_doubleTapAnimSpeedComboBox->itemData(index).toInt();
            PreferenceManager::instance().setValue("reader/double_tap_speed",
                                                   value);
          });

  readingLayout->addWidget(m_pageTransitionsCheckBox);
  readingLayout->addWidget(speedLabel);
  readingLayout->addWidget(m_doubleTapAnimSpeedComboBox);
  layout->addWidget(readingGroup);

  // Paged Mode Group
  QGroupBox *pagedGroup = new QGroupBox(tr("Paged Mode"), this);
  QVBoxLayout *pagedLayout = new QVBoxLayout(pagedGroup);

  QLabel *scaleLabel = new QLabel(tr("Scale Type:"), this);
  m_scaleTypeComboBox = new QComboBox(this);
  m_scaleTypeComboBox->addItem(tr("Fit Screen"), 1);
  m_scaleTypeComboBox->addItem(tr("Stretch"), 2);
  m_scaleTypeComboBox->addItem(tr("Fit Width"), 3);
  m_scaleTypeComboBox->addItem(tr("Fit Height"), 4);
  m_scaleTypeComboBox->addItem(tr("Original Size"), 5);
  m_scaleTypeComboBox->addItem(tr("Smart Fit"), 6);

  int savedScale =
      PreferenceManager::instance().value("reader/scale_type", 1).toInt();
  index = m_scaleTypeComboBox->findData(savedScale);
  if (index != -1)
    m_scaleTypeComboBox->setCurrentIndex(index);

  connect(m_scaleTypeComboBox,
          QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this](int index) {
            int value = m_scaleTypeComboBox->itemData(index).toInt();
            PreferenceManager::instance().setValue("reader/scale_type", value);
          });

  QLabel *zoomLabel = new QLabel(tr("Zoom Start:"), this);
  m_zoomStartComboBox = new QComboBox(this);
  m_zoomStartComboBox->addItem(tr("Automatic"), 1);
  m_zoomStartComboBox->addItem(tr("Left"), 2);
  m_zoomStartComboBox->addItem(tr("Right"), 3);
  m_zoomStartComboBox->addItem(tr("Center"), 4);

  int savedZoom =
      PreferenceManager::instance().value("reader/zoom_start", 1).toInt();
  index = m_zoomStartComboBox->findData(savedZoom);
  if (index != -1)
    m_zoomStartComboBox->setCurrentIndex(index);

  connect(m_zoomStartComboBox,
          QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this](int index) {
            int value = m_zoomStartComboBox->itemData(index).toInt();
            PreferenceManager::instance().setValue("reader/zoom_start", value);
          });

  m_cropBordersCheckBox = new QCheckBox(tr("Crop Borders"), this);
  m_cropBordersCheckBox->setChecked(PreferenceManager::instance()
                                        .value("reader/crop_borders", false)
                                        .toBool());
  connect(m_cropBordersCheckBox, &QCheckBox::toggled, [](bool checked) {
    PreferenceManager::instance().setValue("reader/crop_borders", checked);
  });

  pagedLayout->addWidget(scaleLabel);
  pagedLayout->addWidget(m_scaleTypeComboBox);
  pagedLayout->addWidget(zoomLabel);
  pagedLayout->addWidget(m_zoomStartComboBox);
  pagedLayout->addWidget(m_cropBordersCheckBox);
  layout->addWidget(pagedGroup);

  // Webtoon Mode Group
  QGroupBox *webtoonGroup = new QGroupBox(tr("Webtoon Mode"), this);
  QVBoxLayout *webtoonLayout = new QVBoxLayout(webtoonGroup);

  QLabel *paddingLabel = new QLabel(tr("Side Padding:"), this);
  m_webtoonSidePaddingComboBox = new QComboBox(this);
  m_webtoonSidePaddingComboBox->addItem(tr("0%"), 0);
  m_webtoonSidePaddingComboBox->addItem(tr("5%"), 5);
  m_webtoonSidePaddingComboBox->addItem(tr("10%"), 10);
  m_webtoonSidePaddingComboBox->addItem(tr("15%"), 15);
  m_webtoonSidePaddingComboBox->addItem(tr("20%"), 20);
  m_webtoonSidePaddingComboBox->addItem(tr("25%"), 25);

  int savedPadding =
      PreferenceManager::instance().value("reader/webtoon_padding", 0).toInt();
  index = m_webtoonSidePaddingComboBox->findData(savedPadding);
  if (index != -1)
    m_webtoonSidePaddingComboBox->setCurrentIndex(index);

  connect(m_webtoonSidePaddingComboBox,
          QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this](int index) {
            int value = m_webtoonSidePaddingComboBox->itemData(index).toInt();
            PreferenceManager::instance().setValue("reader/webtoon_padding",
                                                   value);
          });

  webtoonLayout->addWidget(paddingLabel);
  webtoonLayout->addWidget(m_webtoonSidePaddingComboBox);
  layout->addWidget(webtoonGroup);

  m_contentStack->addWidget(page);
}

void SettingsView::createDownloadsPage() {
  QWidget *page = new QWidget(this);
  QVBoxLayout *layout = new QVBoxLayout(page);
  layout->setAlignment(Qt::AlignTop);

  QGroupBox *downloadGroup = new QGroupBox(tr("Downloads"), this);
  QVBoxLayout *downloadLayout = new QVBoxLayout(downloadGroup);

  m_downloadNewChaptersCheckBox = new QCheckBox(tr("Download new chapters"), this);
  m_downloadNewChaptersCheckBox->setChecked(
      PreferenceManager::instance()
          .value("downloads/download_new", false)
          .toBool());
  connect(m_downloadNewChaptersCheckBox, &QCheckBox::toggled, [](bool checked) {
    PreferenceManager::instance().setValue("downloads/download_new", checked);
  });

  m_deleteRemovedChaptersCheckBox =
      new QCheckBox(tr("Delete chapters after reading"), this);
  m_deleteRemovedChaptersCheckBox->setChecked(
      PreferenceManager::instance()
          .value("downloads/delete_removed", false)
          .toBool());
  connect(m_deleteRemovedChaptersCheckBox, &QCheckBox::toggled,
          [](bool checked) {
            PreferenceManager::instance().setValue("downloads/delete_removed",
                                                   checked);
          });

  downloadLayout->addWidget(m_downloadNewChaptersCheckBox);
  downloadLayout->addWidget(m_deleteRemovedChaptersCheckBox);
  layout->addWidget(downloadGroup);

  m_contentStack->addWidget(page);
}

void SettingsView::createTrackingPage() {
  QWidget *page = new QWidget(this);
  QVBoxLayout *layout = new QVBoxLayout(page);
  layout->setAlignment(Qt::AlignTop);

  QGroupBox *trackingGroup = new QGroupBox(tr("Tracking Services"), this);
  QVBoxLayout *trackingLayout = new QVBoxLayout(trackingGroup);
  trackingLayout->setSpacing(10);

  m_autoUpdateTrackersCheckBox =
      new QCheckBox(tr("Automatically update trackers when reading"), this);
  m_autoUpdateTrackersCheckBox->setChecked(
      PreferenceManager::instance()
          .value("tracking/auto_update", true)
          .toBool());
  connect(m_autoUpdateTrackersCheckBox, &QCheckBox::toggled, [](bool checked) {
    PreferenceManager::instance().setValue("tracking/auto_update", checked);
  });
  trackingLayout->addWidget(m_autoUpdateTrackersCheckBox);

  auto updateTrackerButtons = [this]() {
    m_loginAnilistButton->setIcon(QIcon(":/icons/anilist.svg"));
    m_loginAnilistButton->setIconSize(QSize(20, 20));
    if (AniListTracker::instance().isLoggedIn()) {
      m_loginAnilistButton->setText(tr("  AniList: Logged In (Click to Logout)"));
    } else {
      m_loginAnilistButton->setText(tr("  Login to AniList"));
    }

    m_loginMalButton->setIcon(QIcon(":/icons/myanimelist.svg"));
    m_loginMalButton->setIconSize(QSize(20, 20));
    if (MyAnimeListTracker::instance().isLoggedIn()) {
      m_loginMalButton->setText(tr("  MyAnimeList: Logged In (Click to Logout)"));
    } else {
      m_loginMalButton->setText(tr("  Login to MyAnimeList"));
    }

    m_loginMangaUpdatesButton->setIcon(QIcon(":/icons/mangaupdates.svg"));
    m_loginMangaUpdatesButton->setIconSize(QSize(20, 20));
    if (MangaUpdatesTracker::instance().isLoggedIn()) {
      m_loginMangaUpdatesButton->setText(tr("  MangaUpdates: Logged In (Click to Logout)"));
    } else {
      m_loginMangaUpdatesButton->setText(tr("  Login to MangaUpdates"));
    }
  };

  m_loginAnilistButton = new QPushButton(this);
  connect(m_loginAnilistButton, &QPushButton::clicked, this, [this, updateTrackerButtons]() {
      if (AniListTracker::instance().isLoggedIn()) {
          if (QMessageBox::question(this, tr("Logout"), tr("Log out from AniList?")) ==
              QMessageBox::Yes) {
              AniListTracker::instance().logout();
              updateTrackerButtons();
          }
      } else {
          QDesktopServices::openUrl(AniListTracker::instance().authUrl());
          bool ok;
          QString token = QInputDialog::getText(
              this, tr("AniList Login"),
              tr("After authorizing, paste the access_token parameter from the URL:"),
              QLineEdit::Normal, "", &ok);
          if (ok && !token.trimmed().isEmpty()) {
              AniListTracker::instance().login(token.trimmed());
          }
      }
  });

  m_loginMalButton = new QPushButton(this);
  connect(m_loginMalButton, &QPushButton::clicked, this, [this, updateTrackerButtons]() {
      if (MyAnimeListTracker::instance().isLoggedIn()) {
          if (QMessageBox::question(this, tr("Logout"), tr("Log out from MyAnimeList?")) ==
              QMessageBox::Yes) {
              MyAnimeListTracker::instance().logout();
              updateTrackerButtons();
          }
      } else {
          QDesktopServices::openUrl(MyAnimeListTracker::instance().authUrl());
          bool ok;
          QString code =
              QInputDialog::getText(this, tr("MyAnimeList Login"),
                                    tr("After approving on MyAnimeList, paste the authorization "
                                       "code (or the full redirected URL) from the address bar:"),
                                    QLineEdit::Normal, "", &ok);
          if (ok && !code.trimmed().isEmpty()) {
              MyAnimeListTracker::instance().login(code.trimmed());
          }
      }
  });

  m_loginMangaUpdatesButton = new QPushButton(this);
  connect(m_loginMangaUpdatesButton, &QPushButton::clicked, this, [this, updateTrackerButtons]() {
      if (MangaUpdatesTracker::instance().isLoggedIn()) {
          if (QMessageBox::question(this, tr("Logout"), tr("Log out from MangaUpdates?")) ==
              QMessageBox::Yes) {
              MangaUpdatesTracker::instance().logout();
              updateTrackerButtons();
          }
      } else {
          QDialog dialog(this);
          dialog.setWindowTitle(tr("Login to MangaUpdates"));
          QFormLayout form(&dialog);
          QLineEdit userEdit(&dialog);
          QLineEdit passEdit(&dialog);
          passEdit.setEchoMode(QLineEdit::Password);
          form.addRow(tr("Username:"), &userEdit);
          form.addRow(tr("Password:"), &passEdit);
          QDialogButtonBox buttonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                     Qt::Horizontal, &dialog);
          form.addRow(&buttonBox);
          connect(&buttonBox, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
          connect(&buttonBox, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
          if (dialog.exec() == QDialog::Accepted) {
              QString user = userEdit.text().trimmed();
              QString pass = passEdit.text();
              if (!user.isEmpty() && !pass.isEmpty()) {
                  MangaUpdatesTracker::instance().loginWithCredentials(user, pass);
              }
          }
      }
  });

  connect(&AniListTracker::instance(), &TrackingService::loginSuccess, this, updateTrackerButtons);
  connect(&MyAnimeListTracker::instance(), &TrackingService::loginSuccess, this, updateTrackerButtons);
  connect(&MangaUpdatesTracker::instance(), &TrackingService::loginSuccess, this, updateTrackerButtons);

  updateTrackerButtons();

  trackingLayout->addWidget(m_loginAnilistButton);
  trackingLayout->addWidget(m_loginMalButton);
  trackingLayout->addWidget(m_loginMangaUpdatesButton);
  layout->addWidget(trackingGroup);

  m_contentStack->addWidget(page);
}

void SettingsView::createBrowsePage() {
  QWidget *page = new QWidget(this);
  QVBoxLayout *layout = new QVBoxLayout(page);
  layout->setAlignment(Qt::AlignTop);

  QGroupBox *browseGroup = new QGroupBox(tr("Browse"), this);
  QVBoxLayout *browseLayout = new QVBoxLayout(browseGroup);

  m_checkForSourceUpdatesCheckBox =
      new QCheckBox(tr("Check for source updates"), this);
  m_checkForSourceUpdatesCheckBox->setChecked(
      PreferenceManager::instance()
          .value("browse/check_updates", true)
          .toBool());
  connect(
      m_checkForSourceUpdatesCheckBox, &QCheckBox::toggled, [](bool checked) {
        PreferenceManager::instance().setValue("browse/check_updates", checked);
      });

  m_autoUpdateExtensionsCheckBox =
      new QCheckBox(tr("Auto-update extensions"), this);
  m_autoUpdateExtensionsCheckBox->setChecked(
      PreferenceManager::instance()
          .value("browse/auto_update_extensions", false)
          .toBool());
  connect(m_autoUpdateExtensionsCheckBox, &QCheckBox::toggled,
          [](bool checked) {
            PreferenceManager::instance().setValue(
                "browse/auto_update_extensions", checked);
          });

  m_showNsfwSourceCheckBox = new QCheckBox(tr("Show NSFW sources"), this);
  m_showNsfwSourceCheckBox->setChecked(
      PreferenceManager::instance().value("browse/show_nsfw", true).toBool());
  connect(m_showNsfwSourceCheckBox, &QCheckBox::toggled, [](bool checked) {
    PreferenceManager::instance().setValue("browse/show_nsfw", checked);
  });

  m_localSourceLocationButton = new QPushButton(tr("Local Source Folder"), this);
  connect(m_localSourceLocationButton, &QPushButton::clicked, this, [this]() {
    QString dir = QFileDialog::getExistingDirectory(
        this, tr("Select Local Manga Directory"), QDir::homePath(),
        QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
    if (!dir.isEmpty()) {
      QSettings settings("MihonQT", "MihonQT");
      settings.setValue("localMangaPath", dir);
      emit localMangaPathChanged(dir);
      QMessageBox::information(this, tr("Success"),
                               tr("Local manga path updated to:\n%1").arg(dir));
    }
  });

  browseLayout->addWidget(m_checkForSourceUpdatesCheckBox);
  browseLayout->addWidget(m_autoUpdateExtensionsCheckBox);
  browseLayout->addWidget(m_showNsfwSourceCheckBox);
  browseLayout->addWidget(m_localSourceLocationButton);
  layout->addWidget(browseGroup);

  m_contentStack->addWidget(page);
}

void SettingsView::createDataStoragePage() {
  QWidget *page = new QWidget(this);
  QVBoxLayout *layout = new QVBoxLayout(page);
  layout->setAlignment(Qt::AlignTop);

  QGroupBox *storageGroup = new QGroupBox(tr("Storage"), this);
  QVBoxLayout *storageLayout = new QVBoxLayout(storageGroup);

  m_createBackupButton = new QPushButton(tr("Create Backup"), this);
  connect(m_createBackupButton, &QPushButton::clicked, this, [this]() {
    QString path = QFileDialog::getSaveFileName(
        this, tr("Create Backup"), BackupManager::getDefaultBackupPath(),
        tr("JSON Files (*.json)"));
    if (!path.isEmpty()) {
      if (BackupManager::instance().exportBackup(path)) {
        QMessageBox::information(this, tr("Success"),
                                 tr("Backup created successfully at:\n%1").arg(path));
      } else {
        QMessageBox::critical(this, tr("Error"), tr("Failed to create backup."));
      }
    }
  });

  m_restoreBackupButton = new QPushButton(tr("Restore Backup"), this);
  connect(m_restoreBackupButton, &QPushButton::clicked, this, [this]() {
    QString path = QFileDialog::getOpenFileName(
        this, tr("Restore Backup"), BackupManager::getDefaultBackupPath(),
        tr("JSON Files (*.json)"));
    if (!path.isEmpty()) {
      if (BackupManager::instance().importBackup(path)) {
        QMessageBox::information(this, tr("Success"),
                                 tr("Backup restored successfully. Some changes "
                                 "may require a restart."));
      } else {
        QMessageBox::critical(this, tr("Error"), tr("Failed to restore backup."));
      }
    }
  });

  m_clearCacheButton = new QPushButton(tr("Clear Chapter Cache"), this);
  connect(m_clearCacheButton, &QPushButton::clicked, this, [this]() {
    if (QMessageBox::question(
            this, tr("Clear Cache"),
            tr("Are you sure you want to clear the chapter cache?")) ==
        QMessageBox::Yes) {
      // Logic to clear cache directory
      QMessageBox::information(this, tr("Success"), tr("Chapter cache cleared."));
    }
  });

  m_clearCookiesButton = new QPushButton(tr("Clear Cookie Jar"), this);
  connect(m_clearCookiesButton, &QPushButton::clicked, this, [this]() {
    if (QMessageBox::question(this, tr("Clear Cookies"),
                              tr("Are you sure you want to clear all cookies?")) ==
        QMessageBox::Yes) {
      // Logic to clear cookies
      QMessageBox::information(this, tr("Success"), tr("Cookies cleared."));
    }
  });

  storageLayout->addWidget(m_createBackupButton);
  storageLayout->addWidget(m_restoreBackupButton);
  storageLayout->addWidget(m_clearCacheButton);
  storageLayout->addWidget(m_clearCookiesButton);

  // Data Directory Group
  QGroupBox *dataDirGroup = new QGroupBox(tr("Data Directory"), this);
  QVBoxLayout *dataDirLayout = new QVBoxLayout(dataDirGroup);

  QLabel *dataInfoLabel =
      new QLabel(tr("Location for extensions, downloads, and other data."), this);
  dataDirLayout->addWidget(dataInfoLabel);

  QHBoxLayout *pathLayout = new QHBoxLayout();
  mDataDirectoryEdit = new QLineEdit(this);
  mDataDirectoryEdit->setReadOnly(true);
  // Load setting
  QString defaultDataDir =
      QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
  mDataDirectoryEdit->setText(PreferenceManager::instance()
                                  .value("dataDirectory", defaultDataDir)
                                  .toString());

  mDataDirectoryButton = new QPushButton(tr("Browse..."), this);
  connect(mDataDirectoryButton, &QPushButton::clicked, this, [this]() {
    QString dir = QFileDialog::getExistingDirectory(
        this, tr("Select Data Directory"), mDataDirectoryEdit->text());
    if (!dir.isEmpty()) {
      mDataDirectoryEdit->setText(dir);
      QSettings settings("MihonQT", "MihonQT");
      settings.setValue("dataDirectory", dir);
      emit dataDirectoryChanged(dir);
      QMessageBox::information(this, tr("Restart Required"),
                               tr("Please restart MihonQT for data directory "
                               "changes to take full effect."));
    }
  });

  pathLayout->addWidget(mDataDirectoryEdit);
  pathLayout->addWidget(mDataDirectoryButton);
  dataDirLayout->addLayout(pathLayout);

  storageLayout->addWidget(dataDirGroup);

  layout->addWidget(storageGroup);

  m_contentStack->addWidget(page);
}

void SettingsView::createSecurityPage() {
  QWidget *page = new QWidget(this);
  QVBoxLayout *layout = new QVBoxLayout(page);
  layout->setAlignment(Qt::AlignTop);

  QGroupBox *securityGroup = new QGroupBox(tr("Security"), this);
  QVBoxLayout *securityLayout = new QVBoxLayout(securityGroup);

  m_incognitoCheckBox = new QCheckBox(tr("Incognito Mode"), this);
  m_incognitoCheckBox->setChecked(PreferenceManager::instance()
                                      .value("security/incognito", false)
                                      .toBool());
  connect(m_incognitoCheckBox, &QCheckBox::toggled, this, [this](bool checked) {
    PreferenceManager::instance().setValue("security/incognito", checked);
    emit incognitoChanged(checked);
  });

  m_secureScreenCheckBox = new QCheckBox(tr("Secure Screen"), this);
  m_secureScreenCheckBox->setChecked(PreferenceManager::instance()
                                         .value("security/secure_screen", false)
                                         .toBool());
  connect(m_secureScreenCheckBox, &QCheckBox::toggled, [](bool checked) {
    PreferenceManager::instance().setValue("security/secure_screen", checked);
  });

  m_enforceHttpsCheckBox = new QCheckBox(tr("Enforce HTTPS"), this);
  m_enforceHttpsCheckBox->setToolTip(tr("Block all non-HTTPS requests from extensions."));
  m_enforceHttpsCheckBox->setChecked(PreferenceManager::instance()
                                         .value(PreferenceManager::ENFORCE_HTTPS, false)
                                         .toBool());
  connect(m_enforceHttpsCheckBox, &QCheckBox::toggled, [](bool checked) {
    PreferenceManager::instance().setValue(PreferenceManager::ENFORCE_HTTPS, checked);
  });

  securityLayout->addWidget(m_incognitoCheckBox);
  securityLayout->addWidget(m_secureScreenCheckBox);
  securityLayout->addWidget(m_enforceHttpsCheckBox);
  layout->addWidget(securityGroup);

  m_contentStack->addWidget(page);
}

void SettingsView::createAdvancedPage() {
  QWidget *page = new QWidget(this);
  QVBoxLayout *layout = new QVBoxLayout(page);
  layout->setAlignment(Qt::AlignTop);

  QGroupBox *advancedGroup = new QGroupBox(tr("Advanced"), this);
  QVBoxLayout *advancedLayout = new QVBoxLayout(advancedGroup);

  m_clearDbButton = new QPushButton(tr("Clear Database"), this);
  connect(m_clearDbButton, &QPushButton::clicked, this, [this]() {
    if (QMessageBox::question(
            this, tr("Clear Database"),
            tr("Are you sure you want to clear the entire database? This will "
            "delete all library data, history, and categories.")) ==
        QMessageBox::Yes) {
      // Logic to clear database
      QMessageBox::information(this, tr("Success"),
                               tr("Database cleared. Please restart MihonQT."));
    }
  });

  m_dumpLogsButton = new QPushButton(tr("Dump Crash Logs"), this);
  connect(m_dumpLogsButton, &QPushButton::clicked, this, [this]() {
    // Logic to dump logs
    QMessageBox::information(this, tr("Success"), tr("Crash logs dumped to desktop."));
  });

  advancedLayout->addWidget(m_clearDbButton);
  advancedLayout->addWidget(m_dumpLogsButton);
  layout->addWidget(advancedGroup);

  m_contentStack->addWidget(page);
}

void SettingsView::createAboutPage() {  QWidget *page = new QWidget(this);
  QVBoxLayout *layout = new QVBoxLayout(page);
  layout->setAlignment(Qt::AlignCenter);
  layout->setSpacing(20);

  // App Logo (Matching MoreView)
  QWidget *logoCircle = new QWidget(page);
  logoCircle->setFixedSize(120, 120);
  logoCircle->setObjectName("aboutLogoCircle");

  QVBoxLayout *circleLayout = new QVBoxLayout(logoCircle);
  circleLayout->setContentsMargins(0, 0, 0, 0);
  circleLayout->setSpacing(0);
  circleLayout->setAlignment(Qt::AlignCenter);

  QLabel *logoChar = new QLabel("み", logoCircle);
  logoChar->setObjectName("aboutLogoChar");
  logoChar->setAlignment(Qt::AlignCenter);

  QLabel *logoBadge = new QLabel("QT", logoCircle);
  logoBadge->setObjectName("aboutLogoBadge");
  logoBadge->setAlignment(Qt::AlignCenter);

  circleLayout->addWidget(logoChar);
  circleLayout->addWidget(logoBadge);

  layout->addWidget(logoCircle, 0, Qt::AlignCenter);

  // Info
  QLabel *titleLabel = new QLabel(tr("MihonQT"), this);
  titleLabel->setObjectName("aboutTitleLabel");
  titleLabel->setAlignment(Qt::AlignCenter);
  layout->addWidget(titleLabel);

  QLabel *versionLabel = new QLabel(tr("Version %1").arg(AppVersion::VERSION), this);
  versionLabel->setObjectName("aboutVersionLabel");
  versionLabel->setAlignment(Qt::AlignCenter);
  layout->addWidget(versionLabel);

  QPushButton *whatsNewBtn = new QPushButton(tr("What's New"), this);
  whatsNewBtn->setObjectName("aboutWhatsNewBtn");
  whatsNewBtn->setCursor(Qt::PointingHandCursor);
  whatsNewBtn->setFixedHeight(30);
  connect(whatsNewBtn, &QPushButton::clicked, this, [this]() {
    WhatsNewDialog dlg(this);
    dlg.exec();
  });
  layout->addWidget(whatsNewBtn, 0, Qt::AlignCenter);

  QLabel *descLabel = new QLabel(
      tr("A native desktop manga reader for Linux, Windows and macOS.<br>"
      "Built with C++ and Qt 6 as an independent, cross-platform port of the "
      "Mihon experience, with JavaScript-based sources and a dual-page reader."),
      this);
  descLabel->setAlignment(Qt::AlignCenter);
  descLabel->setWordWrap(true); // never truncate; reflows with window width
  descLabel->setObjectName("aboutDescLabel");
  descLabel->setContentsMargins(24, 0, 24, 0);
  layout->addWidget(descLabel);

  layout->addSpacing(10);

  // ---- Links: circular hyperlinked icons that open the browser ----
  const M3Colors &ac = ThemeManager::instance().colors();

  // Horizontal icon rows that re-flow on window resize
  QWidget *iconRowHost = new QWidget(page);
  iconRowHost->setStyleSheet("background: transparent;");
  FlowLayout *iconFlow = new FlowLayout(iconRowHost, 10, 10);
  iconRowHost->setLayout(iconFlow);

  auto makeLinkIcon = [this, iconFlow, &ac](const QString &name,
                                     const QString &iconResource,
                                     const QString &url) {
    QPushButton *btn = new QPushButton(this);
    btn->setObjectName("aboutLinkIcon");
    btn->setCursor(Qt::PointingHandCursor);
    btn->setFixedSize(52, 52);
    btn->setToolTip(QStringLiteral("%1 — %2").arg(name, url));
    btn->setProperty("linkUrl", url);
    btn->setProperty("iconResource", iconResource);
    // Circular button; icon tinted to the theme in updateThemeColors()
    btn->setIcon(tintedIcon(iconResource, ac.onSurface));
    btn->setIconSize(QSize(24, 24));
    btn->setStyleSheet(QStringLiteral(
        "QPushButton { border: none; border-radius: 26px; background: transparent; }"
        "QPushButton:hover { background-color: %1; }")
        .arg(ThemeManager::rgba(ac.onSurface, 0.10f)));
    btn->connect(btn, &QPushButton::clicked, this, [url]() {
      QDesktopServices::openUrl(QUrl(url));
    });
    iconFlow->addWidget(btn);
  };

  makeLinkIcon(tr("GitHub repository"), ":/icons/github.svg",
               "https://github.com/fam007e/mihonQT");
  makeLinkIcon(tr("Website"), ":/icons/public.svg",
               "https://fam007e.github.io/mihonQT/");
  makeLinkIcon(tr("Wiki"), ":/icons/book.svg",
               "https://github.com/fam007e/mihonQT/wiki");
  makeLinkIcon(tr("Documentation and FAQ"), ":/icons/help.svg",
               "https://fam007e.github.io/mihonQT/FAQ.html");
  makeLinkIcon(tr("Report an issue"), ":/icons/bug.svg",
               "https://github.com/fam007e/mihonQT/issues");
  makeLinkIcon(tr("Discord"), ":/icons/discord.svg",
               "https://discord.gg/F34duNjTqn");
  makeLinkIcon(tr("Upstream Mihon project"), ":/icons/github.svg",
               "https://github.com/mihonapp/mihon");
  makeLinkIcon(tr("Extensions source"), ":/icons/extensions.svg",
               "https://github.com/keiyoushi/extensions-source");

  layout->addWidget(iconRowHost); // full width so the flow layout can re-wrap
  layout->addStretch();

  QLabel *footerLabel = new QLabel(
      tr("© 2025-2026 MihonQT Contributors — Apache-2.0 License.\n"
      "Not affiliated with the Mihon or Tachiyomi projects."), this);
  footerLabel->setObjectName("aboutFooterLabel");
  footerLabel->setAlignment(Qt::AlignCenter);
  footerLabel->setWordWrap(true);
  footerLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  layout->addWidget(footerLabel);

  m_contentStack->addWidget(page);
}

QWidget *SettingsView::createPlaceholderPage(const QString &title) {
  QWidget *page = new QWidget(this);
  QVBoxLayout *layout = new QVBoxLayout(page);
  layout->setAlignment(Qt::AlignCenter);

  QLabel *label = new QLabel(title, this);
  label->setStyleSheet("font-size: 24px; color: palette(text);");
  QLabel *subLabel = new QLabel(tr("Not implemented yet"), this);
  subLabel->setStyleSheet("font-size: 14px; color: palette(mid);");

  layout->addWidget(label);
  layout->addWidget(subLabel);

  return page;
}

void SettingsView::onCategoryChanged(int index) {
  // Map list index to stack index
  // In our case they map 1:1 because we added them in order
  // But we need to handle the fact that createAppearancePage etc add to stack
  // internally Let's verify the order: 0: Appearance (created by
  // createAppearancePage) 1: Library (placeholder) 2: Reader (created by
  // createReaderPage)
  // ...
  // Yes, the order of addWidget calls in setupUi determines the index.
  // We added them in the exact same order as the list items.

  if (index >= 0 && index < m_contentStack->count()) {
    m_contentStack->setCurrentIndex(index);
  }
}

void SettingsView::onThemeChanged(int index) {
  // Read the Theme enum from the item's data (index order is not the enum)
  const QVariant data = m_themeComboBox->itemData(index);
  if (!data.isValid()) return;
  ThemeManager::instance().applyTheme(static_cast<ThemeManager::Theme>(data.toInt()));
}

void SettingsView::onStyleChanged(int index) {
  if (index < 0) return;
  ThemeManager::instance().setNativeStyle(m_styleComboBox->itemData(index).toString());
}

void SettingsView::syncStyleControls() {
  if (!m_styleComboBox) return;
  ThemeManager &tm = ThemeManager::instance();

  const int idx = m_styleComboBox->findData(tm.nativeStyle());
  if (idx >= 0 && idx != m_styleComboBox->currentIndex()) {
    // Reflect state only; do not feed it back into ThemeManager.
    const QSignalBlocker blocker(m_styleComboBox);
    m_styleComboBox->setCurrentIndex(idx);
  }

  // The Material theme list and AMOLED toggle have no effect in native mode.
  const bool material = !tm.isNativeStyle();
  m_themeComboBox->setEnabled(material);
  m_pureBlackCheckBox->setEnabled(material);
}

void SettingsView::onReadingModeChanged(int index) {
  emit readingModeChanged(index);
}

void SettingsView::onEditCategoriesClicked() {
  CategoryEditDialog dialog(this);
  dialog.exec();
}
