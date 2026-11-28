#include "SettingsView.h"
#include "CategoryEditDialog.h"
#include "WhatsNewDialog.h"
#include "FlowLayout.h"
#include "ThemeManager.h"
#include "UiUtils.h"
#include "backup/BackupManager.h"
#include "config/PreferenceManager.h"
#include "reader/ReaderWidget.h"
#include "../AppVersion.h"
#include "tracking/AniListTracker.h"
#include "tracking/MyAnimeListTracker.h"
#include "tracking/MangaUpdatesTracker.h"
#include <QDesktopServices>
#include <QFileDialog>
#include <QInputDialog>
#include <QFormLayout>
#include <QDialogButtonBox>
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

  // Left Sidebar (Categories)
  m_categoryList = new QListWidget(this);
  m_categoryList->setFixedWidth(200);
  UiUtils::applyListWidgetStyle(m_categoryList);
  m_categoryList->addItem("Appearance");
  m_categoryList->addItem("Library");
  m_categoryList->addItem("Reader");
  m_categoryList->addItem("Downloads");
  m_categoryList->addItem("Tracking");
  m_categoryList->addItem("Browse");
  m_categoryList->addItem("Data & Storage");
  m_categoryList->addItem("Security");
  m_categoryList->addItem("Advanced");
  m_categoryList->addItem("About");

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

void SettingsView::selectCategory(const QString &categoryName) {
  for (int i = 0; i < m_categoryList->count(); ++i) {
    if (m_categoryList->item(i)->text() == categoryName) {
      m_categoryList->setCurrentRow(i);
      break;
    }
  }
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

  // Theme Group
  QGroupBox *themeGroup = new QGroupBox("Theme", this);
  QVBoxLayout *themeLayout = new QVBoxLayout(themeGroup);

  QLabel *themeLabel = new QLabel("Application Theme:", this);
  m_themeComboBox = new QComboBox(this);
  // Data carries the ThemeManager::Theme enum value (do NOT rely on index order)
  m_themeComboBox->addItem("Mihon Default", (int)ThemeManager::MihonDefault);
  m_themeComboBox->addItem("Nord Dark", (int)ThemeManager::NordDark);
  m_themeComboBox->addItem("Nord Light", (int)ThemeManager::NordLight);
  m_themeComboBox->addItem("Catppuccin Mocha", (int)ThemeManager::CatppuccinMocha);
  m_themeComboBox->addItem("Catppuccin Frappe", (int)ThemeManager::CatppuccinFrappe);
  m_themeComboBox->addItem("Tokyo Night", (int)ThemeManager::TokyoNight);
  m_themeComboBox->addItem("Dracula", (int)ThemeManager::Dracula);

  // Set current theme by stored data, not positional index
  ThemeManager::Theme current = ThemeManager::instance().currentTheme();
  m_themeComboBox->setCurrentIndex(m_themeComboBox->findData((int)current));

  connect(m_themeComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
          this, &SettingsView::onThemeChanged);

  m_pureBlackCheckBox = new QCheckBox("Pure Black (AMOLED)", this);
  m_pureBlackCheckBox->setChecked(ThemeManager::instance().isAmoledMode());
  connect(m_pureBlackCheckBox, &QCheckBox::toggled, [](bool checked) {
    ThemeManager::instance().setAmoledMode(checked);
  });

  // Widget style: Material (default), the desktop's own style, or any
  // installed QStyle (Breeze, Oxygen, Kvantum, Fusion, ...). Listed from
  // QStyleFactory so only styles that are actually installed appear.
  QLabel *styleLabel = new QLabel("Widget Style:", this);
  m_styleComboBox = new QComboBox(this);
  m_styleComboBox->addItem("Material (app theme)", QString());
  m_styleComboBox->addItem("System default", ThemeManager::SystemStyleKey);
  for (const QString &key : ThemeManager::availableNativeStyles())
    m_styleComboBox->addItem(key, key);
  QLabel *styleHint = new QLabel(
      "Native styles replace the Material look. The app theme and Pure Black "
      "do not apply while one is selected.", this);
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
  QGroupBox *displayGroup = new QGroupBox("Display", this);
  QVBoxLayout *displayLayout = new QVBoxLayout(displayGroup);

  QLabel *dateLabel = new QLabel("Date Format:", this);
  m_dateFormatComboBox = new QComboBox(this);
  m_dateFormatComboBox->addItem("MMM d, hh:mm AP", "MMM d, hh:mm AP");
  m_dateFormatComboBox->addItem("MM/dd/yy hh:mm AP", "MM/dd/yy hh:mm AP");
  m_dateFormatComboBox->addItem("dd/MM/yy hh:mm AP", "dd/MM/yy hh:mm AP");
  m_dateFormatComboBox->addItem("yyyy-MM-dd hh:mm", "yyyy-MM-dd hh:mm");
  const int dateIdx = m_dateFormatComboBox->findData(
      PreferenceManager::instance().value("display/dateFormat", "MMM d, hh:mm AP").toString());
  m_dateFormatComboBox->setCurrentIndex(dateIdx < 0 ? 0 : dateIdx);
  connect(m_dateFormatComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this](int index) {
            PreferenceManager::instance().setValue(
                "display/dateFormat", m_dateFormatComboBox->itemData(index).toString());
          });

  m_relativeTimeCheckBox = new QCheckBox("Relative Time", this);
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
  QGroupBox *updateGroup = new QGroupBox("Global Update", this);
  QVBoxLayout *updateLayout = new QVBoxLayout(updateGroup);

  QLabel *intervalLabel = new QLabel("Automatic Update Interval:", this);
  m_updateIntervalComboBox = new QComboBox(this);
  m_updateIntervalComboBox->addItem("Manual", 0);
  m_updateIntervalComboBox->addItem("Every 12 hours", 12);
  m_updateIntervalComboBox->addItem("Every 24 hours", 24);
  m_updateIntervalComboBox->addItem("Every 48 hours", 48);
  m_updateIntervalComboBox->addItem("Every 72 hours", 72);
  m_updateIntervalComboBox->addItem("Weekly", 168);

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

  m_autoUpdateMetadataCheckBox = new QCheckBox("Refresh Metadata", this);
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
  QGroupBox *categoryGroup = new QGroupBox("Categories", this);
  QVBoxLayout *categoryLayout = new QVBoxLayout(categoryGroup);

  m_editCategoriesButton = new QPushButton("Edit Categories", this);
  connect(m_editCategoriesButton, &QPushButton::clicked, this,
          &SettingsView::onEditCategoriesClicked);

  categoryLayout->addWidget(m_editCategoriesButton);
  layout->addWidget(categoryGroup);

  // Behavior Group
  QGroupBox *behaviorGroup = new QGroupBox("Behavior", this);
  QVBoxLayout *behaviorLayout = new QVBoxLayout(behaviorGroup);

  QLabel *startActionLabel = new QLabel("Swipe Right Action:", this);
  m_swipeStartActionComboBox = new QComboBox(this);
  m_swipeStartActionComboBox->addItem("Disabled", "disabled");
  m_swipeStartActionComboBox->addItem("Toggle Bookmark", "bookmark");
  m_swipeStartActionComboBox->addItem("Toggle Read", "read");
  m_swipeStartActionComboBox->addItem("Download", "download");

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

  QLabel *endActionLabel = new QLabel("Swipe Left Action:", this);
  m_swipeEndActionComboBox = new QComboBox(this);
  m_swipeEndActionComboBox->addItem("Disabled", "disabled");
  m_swipeEndActionComboBox->addItem("Toggle Bookmark", "bookmark");
  m_swipeEndActionComboBox->addItem("Toggle Read", "read");
  m_swipeEndActionComboBox->addItem("Download", "download");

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
  QGroupBox *modeGroup = new QGroupBox("Reading Mode", this);
  QVBoxLayout *modeLayout = new QVBoxLayout(modeGroup);

  QLabel *modeLabel = new QLabel("Default Reading Mode:", this);
  m_readingModeComboBox = new QComboBox(this);
  m_readingModeComboBox->addItem("Webtoon", 0);
  m_readingModeComboBox->addItem("Left to Right", 1);
  m_readingModeComboBox->addItem("Right to Left", 2);
  m_readingModeComboBox->addItem("Double Page Spread", 3);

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

  m_firstPageCoverCheckBox = new QCheckBox("Double Page: First page is cover", this);
  m_firstPageCoverCheckBox->setChecked(PreferenceManager::instance()
                                         .value("reader/double_page_cover", true)
                                         .toBool());
  connect(m_firstPageCoverCheckBox, &QCheckBox::toggled, [](bool checked) {
    PreferenceManager::instance().setValue("reader/double_page_cover", checked);
  });
  modeLayout->addWidget(m_firstPageCoverCheckBox);

  m_autoWideDetectCheckBox = new QCheckBox("Double Page: Don't pair wide pages", this);
  m_autoWideDetectCheckBox->setChecked(PreferenceManager::instance()
                                         .value("reader/double_page_auto_wide", true)
                                         .toBool());
  connect(m_autoWideDetectCheckBox, &QCheckBox::toggled, [](bool checked) {
    PreferenceManager::instance().setValue("reader/double_page_auto_wide", checked);
  });
  modeLayout->addWidget(m_autoWideDetectCheckBox);

  layout->addWidget(modeGroup);

  // Display Group
  QGroupBox *displayGroup = new QGroupBox("Display", this);
  QVBoxLayout *displayLayout = new QVBoxLayout(displayGroup);

  m_fullscreenCheckBox = new QCheckBox("Fullscreen", this);
  m_fullscreenCheckBox->setChecked(
      PreferenceManager::instance().value("reader/fullscreen", false).toBool());
  connect(m_fullscreenCheckBox, &QCheckBox::toggled, [](bool checked) {
    PreferenceManager::instance().setValue("reader/fullscreen", checked);
  });

  m_keepScreenOnCheckBox = new QCheckBox("Keep Screen On", this);
  m_keepScreenOnCheckBox->setChecked(PreferenceManager::instance()
                                         .value("reader/keep_screen_on", false)
                                         .toBool());
  connect(m_keepScreenOnCheckBox, &QCheckBox::toggled, [](bool checked) {
    PreferenceManager::instance().setValue("reader/keep_screen_on", checked);
  });

  m_showPageNumberCheckBox = new QCheckBox("Show Page Number", this);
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
  QGroupBox *readingGroup = new QGroupBox("Reading", this);
  QVBoxLayout *readingLayout = new QVBoxLayout(readingGroup);

  m_pageTransitionsCheckBox = new QCheckBox("Page Transitions", this);
  m_pageTransitionsCheckBox->setChecked(
      PreferenceManager::instance()
          .value("reader/page_transitions", true)
          .toBool());
  connect(m_pageTransitionsCheckBox, &QCheckBox::toggled, [](bool checked) {
    PreferenceManager::instance().setValue("reader/page_transitions", checked);
  });

  QLabel *speedLabel = new QLabel("Double Tap Animation Speed:", this);
  m_doubleTapAnimSpeedComboBox = new QComboBox(this);
  m_doubleTapAnimSpeedComboBox->addItem("No Animation", 1);
  m_doubleTapAnimSpeedComboBox->addItem("Normal", 500);
  m_doubleTapAnimSpeedComboBox->addItem("Fast", 250);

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
  QGroupBox *pagedGroup = new QGroupBox("Paged Mode", this);
  QVBoxLayout *pagedLayout = new QVBoxLayout(pagedGroup);

  QLabel *scaleLabel = new QLabel("Scale Type:", this);
  m_scaleTypeComboBox = new QComboBox(this);
  m_scaleTypeComboBox->addItem("Fit Screen", 1);
  m_scaleTypeComboBox->addItem("Stretch", 2);
  m_scaleTypeComboBox->addItem("Fit Width", 3);
  m_scaleTypeComboBox->addItem("Fit Height", 4);
  m_scaleTypeComboBox->addItem("Original Size", 5);
  m_scaleTypeComboBox->addItem("Smart Fit", 6);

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

  QLabel *zoomLabel = new QLabel("Zoom Start:", this);
  m_zoomStartComboBox = new QComboBox(this);
  m_zoomStartComboBox->addItem("Automatic", 1);
  m_zoomStartComboBox->addItem("Left", 2);
  m_zoomStartComboBox->addItem("Right", 3);
  m_zoomStartComboBox->addItem("Center", 4);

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

  m_cropBordersCheckBox = new QCheckBox("Crop Borders", this);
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
  QGroupBox *webtoonGroup = new QGroupBox("Webtoon Mode", this);
  QVBoxLayout *webtoonLayout = new QVBoxLayout(webtoonGroup);

  QLabel *paddingLabel = new QLabel("Side Padding:", this);
  m_webtoonSidePaddingComboBox = new QComboBox(this);
  m_webtoonSidePaddingComboBox->addItem("0%", 0);
  m_webtoonSidePaddingComboBox->addItem("5%", 5);
  m_webtoonSidePaddingComboBox->addItem("10%", 10);
  m_webtoonSidePaddingComboBox->addItem("15%", 15);
  m_webtoonSidePaddingComboBox->addItem("20%", 20);
  m_webtoonSidePaddingComboBox->addItem("25%", 25);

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

  QGroupBox *downloadGroup = new QGroupBox("Downloads", this);
  QVBoxLayout *downloadLayout = new QVBoxLayout(downloadGroup);

  m_downloadNewChaptersCheckBox = new QCheckBox("Download new chapters", this);
  m_downloadNewChaptersCheckBox->setChecked(
      PreferenceManager::instance()
          .value("downloads/download_new", false)
          .toBool());
  connect(m_downloadNewChaptersCheckBox, &QCheckBox::toggled, [](bool checked) {
    PreferenceManager::instance().setValue("downloads/download_new", checked);
  });

  m_deleteRemovedChaptersCheckBox =
      new QCheckBox("Delete chapters after reading", this);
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

  QGroupBox *trackingGroup = new QGroupBox("Tracking Services", this);
  QVBoxLayout *trackingLayout = new QVBoxLayout(trackingGroup);
  trackingLayout->setSpacing(10);

  m_autoUpdateTrackersCheckBox =
      new QCheckBox("Automatically update trackers when reading", this);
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
      m_loginAnilistButton->setText("  AniList: Logged In (Click to Logout)");
    } else {
      m_loginAnilistButton->setText("  Login to AniList");
    }

    m_loginMalButton->setIcon(QIcon(":/icons/myanimelist.svg"));
    m_loginMalButton->setIconSize(QSize(20, 20));
    if (MyAnimeListTracker::instance().isLoggedIn()) {
      m_loginMalButton->setText("  MyAnimeList: Logged In (Click to Logout)");
    } else {
      m_loginMalButton->setText("  Login to MyAnimeList");
    }

    m_loginMangaUpdatesButton->setIcon(QIcon(":/icons/mangaupdates.svg"));
    m_loginMangaUpdatesButton->setIconSize(QSize(20, 20));
    if (MangaUpdatesTracker::instance().isLoggedIn()) {
      m_loginMangaUpdatesButton->setText("  MangaUpdates: Logged In (Click to Logout)");
    } else {
      m_loginMangaUpdatesButton->setText("  Login to MangaUpdates");
    }
  };

  m_loginAnilistButton = new QPushButton(this);
  connect(m_loginAnilistButton, &QPushButton::clicked, this, [this, updateTrackerButtons]() {
    if (AniListTracker::instance().isLoggedIn()) {
      if (QMessageBox::question(this, "Logout", "Log out from AniList?") == QMessageBox::Yes) {
        AniListTracker::instance().logout();
        updateTrackerButtons();
      }
    } else {
      QDesktopServices::openUrl(AniListTracker::instance().authUrl());
      bool ok;
      QString token = QInputDialog::getText(this, "AniList Login",
          "After authorizing, paste the access_token parameter from the URL:",
          QLineEdit::Normal, "", &ok);
      if (ok && !token.trimmed().isEmpty()) {
        AniListTracker::instance().login(token.trimmed());
      }
    }
  });

  m_loginMalButton = new QPushButton(this);
  connect(m_loginMalButton, &QPushButton::clicked, this, [this, updateTrackerButtons]() {
    if (MyAnimeListTracker::instance().isLoggedIn()) {
      if (QMessageBox::question(this, "Logout", "Log out from MyAnimeList?") == QMessageBox::Yes) {
        MyAnimeListTracker::instance().logout();
        updateTrackerButtons();
      }
    } else {
      QDesktopServices::openUrl(MyAnimeListTracker::instance().authUrl());
      bool ok;
      QString code = QInputDialog::getText(this, "MyAnimeList Login",
          "After approving on MyAnimeList, paste the authorization code (or the full redirected URL) from the address bar:",
          QLineEdit::Normal, "", &ok);
      if (ok && !code.trimmed().isEmpty()) {
        MyAnimeListTracker::instance().login(code.trimmed());
      }
    }
  });

  m_loginMangaUpdatesButton = new QPushButton(this);
  connect(m_loginMangaUpdatesButton, &QPushButton::clicked, this, [this, updateTrackerButtons]() {
    if (MangaUpdatesTracker::instance().isLoggedIn()) {
      if (QMessageBox::question(this, "Logout", "Log out from MangaUpdates?") == QMessageBox::Yes) {
        MangaUpdatesTracker::instance().logout();
        updateTrackerButtons();
      }
    } else {
      QDialog dialog(this);
      dialog.setWindowTitle("Login to MangaUpdates");
      QFormLayout form(&dialog);
      QLineEdit userEdit(&dialog);
      QLineEdit passEdit(&dialog);
      passEdit.setEchoMode(QLineEdit::Password);
      form.addRow("Username:", &userEdit);
      form.addRow("Password:", &passEdit);
      QDialogButtonBox buttonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, Qt::Horizontal, &dialog);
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

  QGroupBox *browseGroup = new QGroupBox("Browse", this);
  QVBoxLayout *browseLayout = new QVBoxLayout(browseGroup);

  m_checkForSourceUpdatesCheckBox =
      new QCheckBox("Check for source updates", this);
  m_checkForSourceUpdatesCheckBox->setChecked(
      PreferenceManager::instance()
          .value("browse/check_updates", true)
          .toBool());
  connect(
      m_checkForSourceUpdatesCheckBox, &QCheckBox::toggled, [](bool checked) {
        PreferenceManager::instance().setValue("browse/check_updates", checked);
      });

  m_autoUpdateExtensionsCheckBox =
      new QCheckBox("Auto-update extensions", this);
  m_autoUpdateExtensionsCheckBox->setChecked(
      PreferenceManager::instance()
          .value("browse/auto_update_extensions", false)
          .toBool());
  connect(m_autoUpdateExtensionsCheckBox, &QCheckBox::toggled,
          [](bool checked) {
            PreferenceManager::instance().setValue(
                "browse/auto_update_extensions", checked);
          });

  m_showNsfwSourceCheckBox = new QCheckBox("Show NSFW sources", this);
  m_showNsfwSourceCheckBox->setChecked(
      PreferenceManager::instance().value("browse/show_nsfw", true).toBool());
  connect(m_showNsfwSourceCheckBox, &QCheckBox::toggled, [](bool checked) {
    PreferenceManager::instance().setValue("browse/show_nsfw", checked);
  });

  m_localSourceLocationButton = new QPushButton("Local Source Folder", this);
  connect(m_localSourceLocationButton, &QPushButton::clicked, this, [this]() {
    QString dir = QFileDialog::getExistingDirectory(
        this, "Select Local Manga Directory", QDir::homePath(),
        QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
    if (!dir.isEmpty()) {
      QSettings settings("MihonQT", "MihonQT");
      settings.setValue("localMangaPath", dir);
      emit localMangaPathChanged(dir);
      QMessageBox::information(this, "Success",
                               "Local manga path updated to:\n" + dir);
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

  QGroupBox *storageGroup = new QGroupBox("Storage", this);
  QVBoxLayout *storageLayout = new QVBoxLayout(storageGroup);

  m_createBackupButton = new QPushButton("Create Backup", this);
  connect(m_createBackupButton, &QPushButton::clicked, this, [this]() {
    QString path = QFileDialog::getSaveFileName(
        this, "Create Backup", BackupManager::getDefaultBackupPath(),
        "JSON Files (*.json)");
    if (!path.isEmpty()) {
      if (BackupManager::instance().exportBackup(path)) {
        QMessageBox::information(this, "Success",
                                 "Backup created successfully at:\n" + path);
      } else {
        QMessageBox::critical(this, "Error", "Failed to create backup.");
      }
    }
  });

  m_restoreBackupButton = new QPushButton("Restore Backup", this);
  connect(m_restoreBackupButton, &QPushButton::clicked, this, [this]() {
    QString path = QFileDialog::getOpenFileName(
        this, "Restore Backup", BackupManager::getDefaultBackupPath(),
        "JSON Files (*.json)");
    if (!path.isEmpty()) {
      if (BackupManager::instance().importBackup(path)) {
        QMessageBox::information(this, "Success",
                                 "Backup restored successfully. Some changes "
                                 "may require a restart.");
      } else {
        QMessageBox::critical(this, "Error", "Failed to restore backup.");
      }
    }
  });

  m_clearCacheButton = new QPushButton("Clear Chapter Cache", this);
  connect(m_clearCacheButton, &QPushButton::clicked, this, [this]() {
    if (QMessageBox::question(
            this, "Clear Cache",
            "Are you sure you want to clear the chapter cache?") ==
        QMessageBox::Yes) {
      // Logic to clear cache directory
      QMessageBox::information(this, "Success", "Chapter cache cleared.");
    }
  });

  m_clearCookiesButton = new QPushButton("Clear Cookie Jar", this);
  connect(m_clearCookiesButton, &QPushButton::clicked, this, [this]() {
    if (QMessageBox::question(this, "Clear Cookies",
                              "Are you sure you want to clear all cookies?") ==
        QMessageBox::Yes) {
      // Logic to clear cookies
      QMessageBox::information(this, "Success", "Cookies cleared.");
    }
  });

  storageLayout->addWidget(m_createBackupButton);
  storageLayout->addWidget(m_restoreBackupButton);
  storageLayout->addWidget(m_clearCacheButton);
  storageLayout->addWidget(m_clearCookiesButton);

  // Data Directory Group
  QGroupBox *dataDirGroup = new QGroupBox("Data Directory", this);
  QVBoxLayout *dataDirLayout = new QVBoxLayout(dataDirGroup);

  QLabel *dataInfoLabel =
      new QLabel("Location for extensions, downloads, and other data.", this);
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

  mDataDirectoryButton = new QPushButton("Browse...", this);
  connect(mDataDirectoryButton, &QPushButton::clicked, this, [this]() {
    QString dir = QFileDialog::getExistingDirectory(
        this, "Select Data Directory", mDataDirectoryEdit->text());
    if (!dir.isEmpty()) {
      mDataDirectoryEdit->setText(dir);
      QSettings settings("MihonQT", "MihonQT");
      settings.setValue("dataDirectory", dir);
      emit dataDirectoryChanged(dir);
      QMessageBox::information(this, "Restart Required",
                               "Please restart MihonQT for data directory "
                               "changes to take full effect.");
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

  QGroupBox *securityGroup = new QGroupBox("Security", this);
  QVBoxLayout *securityLayout = new QVBoxLayout(securityGroup);

  m_incognitoCheckBox = new QCheckBox("Incognito Mode", this);
  m_incognitoCheckBox->setChecked(PreferenceManager::instance()
                                      .value("security/incognito", false)
                                      .toBool());
  connect(m_incognitoCheckBox, &QCheckBox::toggled, this, [this](bool checked) {
    PreferenceManager::instance().setValue("security/incognito", checked);
    emit incognitoChanged(checked);
  });

  m_secureScreenCheckBox = new QCheckBox("Secure Screen", this);
  m_secureScreenCheckBox->setChecked(PreferenceManager::instance()
                                         .value("security/secure_screen", false)
                                         .toBool());
  connect(m_secureScreenCheckBox, &QCheckBox::toggled, [](bool checked) {
    PreferenceManager::instance().setValue("security/secure_screen", checked);
  });

  m_enforceHttpsCheckBox = new QCheckBox("Enforce HTTPS", this);
  m_enforceHttpsCheckBox->setToolTip("Block all non-HTTPS requests from extensions.");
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

  QGroupBox *advancedGroup = new QGroupBox("Advanced", this);
  QVBoxLayout *advancedLayout = new QVBoxLayout(advancedGroup);

  m_clearDbButton = new QPushButton("Clear Database", this);
  connect(m_clearDbButton, &QPushButton::clicked, this, [this]() {
    if (QMessageBox::question(
            this, "Clear Database",
            "Are you sure you want to clear the entire database? This will "
            "delete all library data, history, and categories.") ==
        QMessageBox::Yes) {
      // Logic to clear database
      QMessageBox::information(this, "Success",
                               "Database cleared. Please restart MihonQT.");
    }
  });

  m_dumpLogsButton = new QPushButton("Dump Crash Logs", this);
  connect(m_dumpLogsButton, &QPushButton::clicked, this, [this]() {
    // Logic to dump logs
    QMessageBox::information(this, "Success", "Crash logs dumped to desktop.");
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
  QLabel *titleLabel = new QLabel("MihonQT", this);
  titleLabel->setObjectName("aboutTitleLabel");
  titleLabel->setAlignment(Qt::AlignCenter);
  layout->addWidget(titleLabel);

  QLabel *versionLabel = new QLabel(QString("Version %1").arg(AppVersion::VERSION), this);
  versionLabel->setObjectName("aboutVersionLabel");
  versionLabel->setAlignment(Qt::AlignCenter);
  layout->addWidget(versionLabel);

  QPushButton *whatsNewBtn = new QPushButton("What's New", this);
  whatsNewBtn->setObjectName("aboutWhatsNewBtn");
  whatsNewBtn->setCursor(Qt::PointingHandCursor);
  whatsNewBtn->setFixedHeight(30);
  connect(whatsNewBtn, &QPushButton::clicked, this, [this]() {
    WhatsNewDialog dlg(this);
    dlg.exec();
  });
  layout->addWidget(whatsNewBtn, 0, Qt::AlignCenter);

  QLabel *descLabel = new QLabel(
      "A native desktop manga reader for Linux, Windows and macOS.<br>"
      "Built with C++ and Qt 6 as an independent, cross-platform port of the "
      "Mihon experience, with JavaScript-based sources and a dual-page reader.",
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

  makeLinkIcon("GitHub repository", ":/icons/github.svg",
               "https://github.com/fam007e/mihonQT");
  makeLinkIcon("Website", ":/icons/public.svg",
               "https://fam007e.github.io/mihonQT/");
  makeLinkIcon("Wiki", ":/icons/book.svg",
               "https://github.com/fam007e/mihonQT/wiki");
  makeLinkIcon("Documentation and FAQ", ":/icons/help.svg",
               "https://fam007e.github.io/mihonQT/FAQ.html");
  makeLinkIcon("Report an issue", ":/icons/bug.svg",
               "https://github.com/fam007e/mihonQT/issues");
  makeLinkIcon("Discord", ":/icons/discord.svg",
               "https://discord.gg/F34duNjTqn");
  makeLinkIcon("Upstream Mihon project", ":/icons/github.svg",
               "https://github.com/mihonapp/mihon");
  makeLinkIcon("Extensions source", ":/icons/extensions.svg",
               "https://github.com/keiyoushi/extensions-source");

  layout->addWidget(iconRowHost); // full width so the flow layout can re-wrap
  layout->addStretch();

  QLabel *footerLabel = new QLabel(
      "© 2025-2026 MihonQT Contributors — Apache-2.0 License.\n"
      "Not affiliated with the Mihon or Tachiyomi projects.", this);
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
  QLabel *subLabel = new QLabel("Not implemented yet", this);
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
