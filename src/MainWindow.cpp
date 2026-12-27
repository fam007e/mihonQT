#include "MainWindow.h"
#include "database/DatabaseManager.h"
#include "database/MangaRepository.h"
#include "database/ChapterRepository.h"
#include "model/Manga.h"
#include "model/ChapterSort.h"
#include <QStandardPaths>
#include <QDir>

#include "source/LocalSource.h"
#include "source/ExtensionManager.h"
#include "ui/SourceListView.h"
#include "ui/MangaListView.h"
#include "ui/LibraryView.h"
#include "backup/BackupManager.h"
#include "ui/UpdatesView.h"
#include "ui/HistoryView.h"
#include "ui/MangaDetailsView.h"
#include "ui/SettingsView.h"
#include "ui/ThemeManager.h"
#include "ui/SidebarWidget.h"
#include "ui/MoreView.h"
#include "ui/ExtensionManagerView.h"
#include "ui/DownloadView.h"
#include "ui/StatisticsView.h"
#include "ui/CategoryEditDialog.h"
#include "ui/OnboardingDialog.h"
#include "ui/WhatsNewDialog.h"
#include "AppVersion.h"
#include <QTimer>

#include <QMenuBar>
#include <QShortcut>
#include <QMessageBox>
#include <QDesktopServices>
#include <QUrl>
#include <QDebug>
#include <QVBoxLayout>
#include <QSettings>
#include <QDateTime>
#include <QKeyEvent>
#include <QLineEdit>
#include <QApplication>
#include <QListWidget>
#include "ui/UiUtils.h"
#include "config/PreferenceManager.h"
#include "ui/UpdateDialog.h"

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_sourceManager(new SourceManager(this))
    , m_rootStack(new QStackedWidget(this)) // Root stack: Dashboard, Reader
    , m_dashboardWidget(new QWidget(this))  // Holds Sidebar + Content Stack
    , m_contentStack(new QStackedWidget(this)) // Content stack: Library, Updates, History, Browse, Details, Settings
    , m_jsEngine(new QJSEngine(this))
    , m_networkManager(new NetworkAccessManager(m_jsEngine, this))
{
    // Database setup
    if (QSqlDatabase::database().isOpen()) {
        qDebug() << "MainWindow: Database connection established.";
    } else {
        qDebug() << "MainWindow: Failed to establish database connection.";
        QMessageBox::critical(this, tr("Database Error"),
                              tr("Failed to establish database connection."));
    }

    // --- Initialize Sources ---
    QSettings settings("MihonQT", "MihonQT");
    QString localMangaPath = settings.value("localMangaPath", "").toString();
    LocalSource *localSource = new LocalSource(localMangaPath, this);
    m_sourceManager->addSource(localSource);

    // Load extensions from configured data location
    QString defaultDataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QString dataPath = settings.value("dataDirectory", defaultDataDir).toString();
    QString extensionsPath = dataPath + "/extensions";


    // Ensure directory exists
    QDir dir(extensionsPath);
    if (!dir.exists()) {
        dir.mkpath(".");
    }

    m_sourceManager->loadExtensions(extensionsPath, m_jsEngine, m_networkManager);

    // Also load from current working directory or application directory if different
    QString localExt = QDir::current().filePath("extensions");
    if (QDir(localExt).exists() && QDir(localExt).canonicalPath() != dir.canonicalPath()) {
        m_sourceManager->loadExtensions(localExt, m_jsEngine, m_networkManager);
    }

    // Hot-load installed/updated extensions without an app restart: the
    // extension manager reports the pkg, we (re)load its file from the
    // primary extensions directory and refresh the Browse > Sources list.
    connect(&ExtensionManager::instance(), &ExtensionManager::extensionInstalled, this,
            [this, extensionsPath](const QString& pkg) {
                QString extPath = extensionsPath + "/" + pkg + ".js";
                if (QFile::exists(extPath)) {
                    m_sourceManager->loadSingleExtension(extPath, m_jsEngine, m_networkManager);
                    m_sourceListView->refreshSources();
                }
            });






    // --- Initialize Components ---

    // 1. Library View
    m_libraryView = new LibraryView(this);
    connect(m_libraryView, &LibraryView::mangaSelected, this, &MainWindow::onMangaSelected);

    // 2. Browse View (Source List + Source Browse View)
    m_browseStack = new QStackedWidget(this);
    m_sourceListView = new SourceListView(m_sourceManager, this);
    m_sourceBrowseView = new SourceBrowseView(this);

    m_browseStack->addWidget(m_sourceListView);
    m_browseStack->addWidget(m_sourceBrowseView);

    connect(m_sourceListView, &SourceListView::sourceSelected, this, &MainWindow::onSourceSelected);
    connect(m_sourceBrowseView, &SourceBrowseView::mangaSelected, this, &MainWindow::onMangaSelected);
    connect(m_sourceBrowseView, &SourceBrowseView::backRequested, this, &MainWindow::showSourceList);

    // 3. New Views
    m_updatesView = new UpdatesView(this);
    m_historyView = new HistoryView(this);

    connect(m_libraryView, &LibraryView::mangaSelected, this, &MainWindow::onMangaSelected);
    connect(m_libraryView, &LibraryView::backRequested, this, &MainWindow::onBackRequested);
    connect(m_updatesView, &UpdatesView::chapterSelected, this, [this](long mangaId, long chapterId) {
        showReader(mangaId, chapterId);
    });
    connect(m_historyView, &HistoryView::resumeReading, this, [this](long mangaId, long chapterId) {
        showReader(mangaId, chapterId);
    });
    // Clicking a history entry's cover/title opens the manga details screen.
    connect(m_historyView, &HistoryView::mangaSelected, this, [this](long mangaId) {
        const Manga manga = DatabaseManager::instance().mangaRepository().getMangaById(mangaId);
        if (manga.id() > 0) onMangaSelected(manga);
    });


    m_mangaDetailsView = new MangaDetailsView(this);
    connect(m_mangaDetailsView, &MangaDetailsView::chapterSelected, this, &MainWindow::onChapterSelected);
    connect(m_mangaDetailsView, &MangaDetailsView::chaptersRefreshRequested,
            this, &MainWindow::refreshChaptersFromSource);
    connect(&m_refreshWatcher, &QFutureWatcher<QList<SChapter>>::finished,
            this, &MainWindow::onChaptersRefreshFinished);
    connect(m_mangaDetailsView, &MangaDetailsView::backRequested, this, &MainWindow::onBackRequested);
    connect(m_mangaDetailsView, &MangaDetailsView::libraryStatusChanged, m_libraryView, &LibraryView::refreshLibrary);

    // A finished backup restore (JSON or Mihon Android .tachibk) refreshes the
    // library so newly restored favorites show up right away.
    connect(&BackupManager::instance(), &BackupManager::importComplete,
            m_libraryView, &LibraryView::refreshLibrary);

    // 5. Reader View
    m_readerWidget = new ReaderWidget(m_sourceManager, this);
    connect(m_readerWidget, &ReaderWidget::navigateBack, this, &MainWindow::onBackRequested);
    connect(m_readerWidget, &ReaderWidget::requestNextChapter, this, &MainWindow::onRequestNextChapter);
    connect(m_readerWidget, &ReaderWidget::requestPreviousChapter, this, &MainWindow::onRequestPreviousChapter);

    // 6. Settings and More Views
    m_moreView = new MoreView(this);
    m_settingsView = new SettingsView(this);
    m_extensionManagerView = new ExtensionManagerView(this);
    m_downloadView = new DownloadView(this);
    m_statisticsView = new StatisticsView(this);

    connect(m_moreView, &MoreView::settingsRequested, this, [this]() {
        if (m_contentStack->currentIndex() < 5) {
            m_lastContentIndex = m_contentStack->currentIndex();
        }
        m_contentStack->setCurrentWidget(m_settingsView);
    });
    connect(m_moreView, &MoreView::checkUpdatesRequested, this, [this]() {
        UpdateDialog::checkForUpdates(this, /*silent=*/false);
    });
    connect(m_moreView, &MoreView::extensionsRequested, this, &MainWindow::onExtensionsRequested);
    connect(m_moreView, &MoreView::downloadsRequested, this, &MainWindow::onDownloadQueueRequested);
    connect(m_moreView, &MoreView::categoriesRequested, this, &MainWindow::onCategoriesRequested);
    connect(m_moreView, &MoreView::statisticsRequested, this, &MainWindow::onStatisticsRequested);
    connect(m_moreView, &MoreView::dataStorageRequested, this, &MainWindow::onDataStorageRequested);
    connect(m_moreView, &MoreView::aboutRequested, this, &MainWindow::onAboutRequested);
    connect(m_moreView, &MoreView::helpRequested, this, &MainWindow::onHelpRequested);
    connect(m_moreView, &MoreView::incognitoChanged, this, &MainWindow::onIncognitoChanged);
    connect(m_moreView, &MoreView::downloadedOnlyChanged, this, &MainWindow::onDownloadedOnlyChanged);
    connect(m_moreView, &MoreView::backRequested, this, &MainWindow::onBackRequested);

    m_extensionsView = new ExtensionsView(this);
    connect(m_extensionsView, &ExtensionsView::backRequested, this, &MainWindow::onBackRequested);
    
    connect(m_settingsView, &SettingsView::backRequested, this, &MainWindow::onBackRequested);
    connect(m_settingsView, &SettingsView::incognitoChanged, this, &MainWindow::onIncognitoChanged);
    connect(m_settingsView, &SettingsView::localMangaPathChanged, this, &MainWindow::onLocalMangaPathChanged);
    connect(m_settingsView, &SettingsView::readingModeChanged, this, [this](int value) {
        // 0: Webtoon, 1: L2R, 2: R2L, 3: Double Page (direction resolved by
        // the reader). applyReadingMode also keeps the open reader in sync
        // without stamping this default onto the manga's saved mode.
        m_readerWidget->applyReadingMode(value);
    });

    connect(m_statisticsView, &StatisticsView::backRequested, this, &MainWindow::onBackRequested);
    connect(m_extensionManagerView, &ExtensionManagerView::backRequested, this, &MainWindow::onBackRequested);
    connect(m_downloadView, &DownloadView::backRequested, this, &MainWindow::onBackRequested);

    // --- Setup Sidebar Navigation ---
    m_sidebar = new SidebarWidget(this);
    connect(m_sidebar, &SidebarWidget::navigationRequested, this, &MainWindow::onNavigationRequested);

    // --- Setup Layout Structure ---

    // Content Stack (Right side)
    // Indexes:
    // 0: Library
    // 1: Updates
    // 2: History
    // 3: Browse
    // 4: More
    // 5: Settings
    // 6: Details (Manga Details)

    m_contentStack->addWidget(m_libraryView);       // 0
    m_contentStack->addWidget(m_updatesView);       // 1
    m_contentStack->addWidget(m_historyView);       // 2
    m_contentStack->addWidget(m_browseStack);       // 3 (Browse acts as container for Source List/Manga List)
    m_contentStack->addWidget(m_moreView);          // 4
    m_contentStack->addWidget(m_settingsView);      // 5
    m_contentStack->addWidget(m_mangaDetailsView);  // 6
    m_contentStack->addWidget(m_extensionsView);    // 7
    m_contentStack->addWidget(m_extensionManagerView); // 8
    m_contentStack->addWidget(m_downloadView);      // 9
    m_contentStack->addWidget(m_statisticsView);    // 10

    // Dashboard Layout (Sidebar + Content)
    QHBoxLayout *dashboardLayout = new QHBoxLayout(m_dashboardWidget);
    dashboardLayout->setContentsMargins(0, 0, 0, 0);
    dashboardLayout->setSpacing(0);
    dashboardLayout->addWidget(m_sidebar);

    // Add a separator line if desired (optional)
    QFrame *line = new QFrame();
    line->setFrameShape(QFrame::VLine);
    line->setFrameShadow(QFrame::Sunken);
    // dashboardLayout->addWidget(line);

    dashboardLayout->addWidget(m_contentStack, 1); // Content takes available space

    // Root Stack (Dashboard + Reader)
    m_rootStack->addWidget(m_dashboardWidget); // Index 0
    m_rootStack->addWidget(m_readerWidget);    // Index 1

    setCentralWidget(m_rootStack);

    setupUi();

    if (menuBar()) {
        menuBar()->hide();
    }

    // Initial refresh
    m_libraryView->refreshLibrary();
    // Sources already populated via constructor now

    // Initial navigation
    onNavigationRequested(0);

    // First-run onboarding or update changelog check
    QTimer::singleShot(50, this, &MainWindow::checkFirstRunOrUpdate);

    // Daily update check at startup, quiet unless a newer release exists. The
    // check on request lives in More.
    QTimer::singleShot(5000, this, [this]() {
        const qint64 lastCheck = PreferenceManager::instance()
                                     .value("updater/last_check_ms", 0).toLongLong();
        if (QDateTime::currentMSecsSinceEpoch() - lastCheck < 24 * 60 * 60 * 1000)
            return;
        UpdateDialog::checkForUpdates(this, /*silent=*/true);
    });
}

MainWindow::~MainWindow()
{
    // m_sourceManager is a child of this, so it will be deleted automatically.
    // m_stackedWidget, m_sourceListView, m_mangaListView, m_readerWidget are also children of this
    // or m_stackedWidget, so they will be deleted automatically.
    // Database connection is managed by DatabaseManager singleton.
}

void MainWindow::setupUi()
{
    // Set the window title
    setWindowTitle(tr("MihonQT"));
    resize(1280, 720);

    // Create menu bar (Keep existing menus)
    QMenu *fileMenu = menuBar()->addMenu(tr("&File"));
    QAction *exitAction = fileMenu->addAction(tr("E&xit"));
    connect(exitAction, &QAction::triggered, this, &QMainWindow::close);

    // View Menu (Reading Modes)
    QMenu *viewMenu = menuBar()->addMenu(tr("&View"));
    QAction *webtoonAction = viewMenu->addAction(tr("Webtoon Mode"));
    QAction *l2rAction = viewMenu->addAction(tr("Left to Right"));
    QAction *r2lAction = viewMenu->addAction(tr("Right to Left"));

    connect(webtoonAction, &QAction::triggered, this, [this]() {
        m_readerWidget->setReadingMode(ReaderWidget::Webtoon);
    });
    connect(l2rAction, &QAction::triggered, this, [this]() {
        m_readerWidget->setReadingMode(ReaderWidget::LeftToRight);
    });
    connect(r2lAction, &QAction::triggered, this, [this]() {
        m_readerWidget->setReadingMode(ReaderWidget::RightToLeft);
    });

    // Theme Menu — the names are of themes, not of words on the screen.
    QMenu *themeMenu = menuBar()->addMenu(tr("&Theme"));
    QAction *mihonDefaultAction = themeMenu->addAction(tr("Mihon Default"));
    QAction *nordDarkAction = themeMenu->addAction(tr("Nord Dark"));
    QAction *nordLightAction = themeMenu->addAction(tr("Nord Light"));
    QAction *catppuccinAction = themeMenu->addAction(tr("Catppuccin Mocha"));
    QAction *tokyoNightAction = themeMenu->addAction(tr("Tokyo Night"));
    QAction *draculaAction = themeMenu->addAction(tr("Dracula"));

    // Choosing a Material theme here means the user wants the Material look,
    // so leave any native widget style first (it would ignore the theme).
    auto applyMaterialTheme = [](ThemeManager::Theme theme) {
        ThemeManager::instance().setNativeStyle(QString());
        ThemeManager::instance().applyTheme(theme);
    };
    connect(mihonDefaultAction, &QAction::triggered, this, [applyMaterialTheme]() {
        applyMaterialTheme(ThemeManager::MihonDefault);
    });
    connect(nordDarkAction, &QAction::triggered, this, [applyMaterialTheme]() {
        applyMaterialTheme(ThemeManager::NordDark);
    });
    connect(nordLightAction, &QAction::triggered, this, [applyMaterialTheme]() {
        applyMaterialTheme(ThemeManager::NordLight);
    });
    connect(catppuccinAction, &QAction::triggered, this, [applyMaterialTheme]() {
        applyMaterialTheme(ThemeManager::CatppuccinMocha);
    });
    connect(tokyoNightAction, &QAction::triggered, this, [applyMaterialTheme]() {
        applyMaterialTheme(ThemeManager::TokyoNight);
    });
    connect(draculaAction, &QAction::triggered, this, [applyMaterialTheme]() {
        applyMaterialTheme(ThemeManager::Dracula);
    });

    // Re-style every UiUtils-styled list when the theme changes (views
    // capture token colors at construction time otherwise). Registered
    // BEFORE the initial applyTheme below: under a native widget style that
    // call derives tokens from the desktop palette and emits themeChanged —
    // missing this emission left lists with the seeded dark tokens (light
    // text) over a light native background.
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this](ThemeManager::Theme) {
        const QList<QListWidget*> lists = findChildren<QListWidget*>();
        for (QListWidget *lw : lists)
            UiUtils::applyListWidgetStyle(lw);
    });

    // Restore the persisted widget-style choice (Material by default), then
    // apply the default theme (Mihon Default, matching the Android app). In a
    // native widget style the theme palette is not used, see ThemeManager.h.
    ThemeManager::instance().loadSavedStyle();
    ThemeManager::instance().applyTheme(ThemeManager::MihonDefault);

    // Global keyboard: Esc navigates back (see eventFilter)
    qApp->installEventFilter(this);

    // Rail → content (Right arrow) and Ctrl+Q quit
    connect(m_sidebar, &SidebarWidget::focusContentRequested, this, [this]() {
        focusFirstWidget(m_contentStack->currentWidget());
    });
    connect(m_sidebar, &SidebarWidget::backRequested, this, &MainWindow::onBackRequested);

    auto *quitShortcut = new QShortcut(QKeySequence("Ctrl+Q"), this);
    connect(quitShortcut, &QShortcut::activated, this, &QWidget::close);
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::KeyPress) {
        QKeyEvent *keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Escape) {
            // Don't hijack Esc from the reader (it manages its own overlays),
            // from line edits (clears focus/cancel), or while a modal is open.
            QWidget *focus = QApplication::focusWidget();
            bool inReader = m_rootStack->currentWidget() == m_readerWidget;
            bool inLineEdit = qobject_cast<QLineEdit*>(focus) != nullptr
                || qobject_cast<QLineEdit*>(focus ? focus->parentWidget() : nullptr) != nullptr;
            bool modalOpen = QApplication::activeModalWidget() != nullptr
                || QApplication::activePopupWidget() != nullptr;

            if (!inReader && !inLineEdit && !modalOpen) {
                onBackRequested();
                return true;
            }
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

QWidget *MainWindow::focusFirstWidget(QWidget *page)
{
    for (QWidget *w : page->findChildren<QWidget*>()) {
        if (w->isVisibleTo(page) && (w->focusPolicy() & Qt::StrongFocus) && !w->focusProxy()) {
            w->setFocus();
            return w;
        }
    }
    page->setFocus();
    return page;
}

void MainWindow::onSourceSelected(long sourceId)
{
    qDebug() << "Source selected:" << sourceId;
    showMangaList(sourceId);
}

void MainWindow::onMangaSelected(const Manga& manga)
{
    qDebug() << "Manga selected:" << manga.title();

    MangaRepository& mangaRepo = DatabaseManager::instance().mangaRepository();
    ChapterRepository& chapterRepo = DatabaseManager::instance().chapterRepository();
    SourceBase* source = m_sourceManager->getSourceById(manga.source());

    if (!source) {
        qWarning() << "Could not find source for manga" << manga.title();
        return;
    }

    // Check if manga is in DB by URL and source ID
    Manga dbManga = mangaRepo.getMangaByUrl(manga.url(), manga.source());

    long mangaIdToOpen = dbManga.id();

    if (mangaIdToOpen == -1) { // Manga not in DB, so add it
        qDebug() << "Manga not in library. Adding it...";
        // Fetch details before inserting
        Manga newManga = source->getMangaDetails(manga);
        newManga.setDateAdded(QDateTime::currentSecsSinceEpoch());

        if (mangaRepo.insertManga(newManga)) {
            // Re-get the manga to get its actual ID from the DB
            dbManga = mangaRepo.getMangaByUrl(newManga.url(), newManga.source());
            mangaIdToOpen = dbManga.id();
            qDebug() << "Inserted new manga with ID:" << mangaIdToOpen;

            // Now fetch and insert chapters for this new manga
            QList<SChapter> sChapters = source->getChapterList(dbManga);
            chapterRepo.syncChapters(mangaIdToOpen, sChapters);
            qDebug() << "Synced" << sChapters.size() << "chapters for manga ID:" << mangaIdToOpen;
        } else {
            qWarning() << "Failed to insert new manga into database.";
            return;
        }
    } else {
        qDebug() << "Manga already in DB with ID:" << mangaIdToOpen;

        // Sync chapters to pick up new releases/local files and refresh source_order
        QList<SChapter> sChapters = source->getChapterList(dbManga);
        chapterRepo.syncChapters(mangaIdToOpen, sChapters);
    }

    if (mangaIdToOpen != -1) {
        // Re-fetch fresh manga object from DB to ensure we have ID and latest state
        Manga finalManga = mangaRepo.getMangaById(mangaIdToOpen);
        showMangaDetails(finalManga);

        // Refresh library in case it was added (even if not favorited yet,
        // though LibraryView filters by favorites, it's good practice)
        m_libraryView->refreshLibrary();
    }
}

void MainWindow::onChapterSelected(const Manga& manga, const Chapter& chapter)
{
    showReader(manga.id(), chapter.id());
}

// Details-view "Refresh" (Mihon parity): re-fetch the chapter list from the
// source off the UI thread, then merge it via syncChapters (which preserves
// read state, inserts new chapters and updates metadata).
void MainWindow::refreshChaptersFromSource(const Manga& manga)
{
    if (m_refreshWatcher.isRunning()) return; // single-flight, like the spinner guard

    SourceBase* source = m_sourceManager->getSourceById(manga.source());
    if (!source) {
        qWarning() << "Refresh: could not find source" << manga.source();
        m_mangaDetailsView->endChaptersRefresh(-1);
        return;
    }

    m_refreshManga = manga;
    m_mangaDetailsView->beginChaptersRefresh();
    m_refreshWatcher.setFuture(QtConcurrent::run([source, manga]() {
        return source->getChapterList(manga);
    }));
}

void MainWindow::onChaptersRefreshFinished()
{
    const QList<SChapter> chapters = m_refreshWatcher.result();
    const long mangaId = m_refreshManga.id();
    if (mangaId <= 0) {
        m_mangaDetailsView->endChaptersRefresh(-1);
        return;
    }

    ChapterRepository& chapterRepo = DatabaseManager::instance().chapterRepository();
    const int before = chapterRepo.getChaptersByMangaId(mangaId).size();
    chapterRepo.syncChapters(mangaId, chapters);
    const int after = chapterRepo.getChaptersByMangaId(mangaId).size();

    // Feedback lands on the details view only if it still shows this manga
    // (the user may have navigated away while the fetch was running).
    const bool sameManga = m_mangaDetailsView->currentMangaId() == mangaId;
    if (sameManga) m_mangaDetailsView->refreshChapters();

    if (chapters.isEmpty()) {
        // syncChapters keeps existing chapters on empty source results; only
        // report "No chapters found" (Mihon's no_chapters_error) for a truly
        // empty list.
        if (sameManga && before == 0) m_mangaDetailsView->endChaptersRefresh(-1);
        else if (sameManga) m_mangaDetailsView->endChaptersRefresh(0);
    } else if (sameManga) {
        m_mangaDetailsView->endChaptersRefresh(qMax(0, after - before));
    }
}

void MainWindow::onNavigationRequested(int index)
{
    // Indexes:
    // 0: Library
    // 1: Updates
    // 2: History
    // 3: Browse
    // 4: More

    int stackIndex = -1;
    switch (index) {
        case 0: stackIndex = 0; break; // Library
        case 1: stackIndex = 1; break; // Updates
        case 2: stackIndex = 2; break; // History
        case 3: stackIndex = 3; break; // Browse
        case 4: stackIndex = 4; break; // More
    }

    if (stackIndex != -1) {
        // Views mirroring live database state refresh on entry, like the
        // library: reading writes history/update rows that must show at once.
        if (stackIndex == 0) {
            m_libraryView->refreshLibrary();
        } else if (stackIndex == 1) {
            m_updatesView->refreshUpdates();
        } else if (stackIndex == 2) {
            m_historyView->refreshHistory();
        }

        // Don't track Details (6), Settings (5), Extensions (7/8), Downloads (9), or Stats (10) as a "base" navigation point
        int currentIdx = m_contentStack->currentIndex();
        if (currentIdx < 5) {
            m_lastContentIndex = currentIdx;
        }

        m_contentStack->setCurrentIndex(stackIndex);

        // Keyboard focus starts on the nav rail (Up/Down + Enter), matching
        // the app's hub-and-spoke navigation; Tab reaches view content.
        m_sidebar->focusCurrent();
    }
}

void MainWindow::onExtensionsRequested()
{
    if (m_contentStack->currentIndex() < 5) {
        m_lastContentIndex = m_contentStack->currentIndex();
    }
    m_contentStack->setCurrentWidget(m_extensionManagerView);
}

void MainWindow::onDownloadQueueRequested()
{
    if (m_contentStack->currentIndex() < 5) {
        m_lastContentIndex = m_contentStack->currentIndex();
    }
    m_downloadView->refreshQueue();
    m_contentStack->setCurrentWidget(m_downloadView);
}

void MainWindow::onCategoriesRequested()
{
    CategoryEditDialog dialog(this);
    if (dialog.exec() == QDialog::Accepted) {
        m_libraryView->refreshLibrary();
    }
}

void MainWindow::onStatisticsRequested()
{
    if (m_contentStack->currentIndex() < 5) {
        m_lastContentIndex = m_contentStack->currentIndex();
    }
    m_statisticsView->refreshStats();
    m_contentStack->setCurrentWidget(m_statisticsView);
}

void MainWindow::onDataStorageRequested()
{
    if (m_contentStack->currentIndex() < 5) {
        m_lastContentIndex = m_contentStack->currentIndex();
    }
    m_settingsView->selectCategory(SettingsView::Category::DataStorage);
    m_contentStack->setCurrentWidget(m_settingsView);
}

void MainWindow::onAboutRequested()
{
    if (m_contentStack->currentIndex() < 5) {
        m_lastContentIndex = m_contentStack->currentIndex();
    }
    m_settingsView->selectCategory(SettingsView::Category::About);
    m_contentStack->setCurrentWidget(m_settingsView);
}

void MainWindow::onHelpRequested()
{
    QDesktopServices::openUrl(QUrl("https://fam007e.github.io/mihonQT/FAQ.html"));
}
void MainWindow::onIncognitoChanged(bool enabled)
{
    PreferenceManager::instance().setValue("security/incognito", enabled);
    qDebug() << "Incognito Mode:" << enabled;
    m_moreView->updatePreferences();
    m_settingsView->updatePreferences();
}

void MainWindow::onDownloadedOnlyChanged(bool enabled)
{
    PreferenceManager::instance().setValue("downloadedOnly", enabled);
    qDebug() << "Downloaded Only Mode:" << enabled;
    m_moreView->updatePreferences();
    
    m_libraryView->refreshLibrary();
    if (m_contentStack->currentIndex() == 3 && m_browseStack->currentWidget() == m_sourceBrowseView) {
        // Refresh browser view if it's open
    }
}

void MainWindow::onBackRequested()
{
    if (m_rootStack->currentWidget() == m_readerWidget) {
        // Back from Reader -> Dashboard (shows last content)
        m_rootStack->setCurrentWidget(m_dashboardWidget);
        // Reading updates chapter read state and progress in the database;
        // refresh the view we land on so it reflects it at once.
        if (m_contentStack->currentWidget() == m_mangaDetailsView) {
            m_mangaDetailsView->refreshChapters();
        } else if (m_contentStack->currentWidget() == m_historyView) {
            m_historyView->refreshHistory();
        } else if (m_contentStack->currentWidget() == m_updatesView) {
            m_updatesView->refreshUpdates();
        }
    } else {
        // We are in Dashboard. Check Content Stack.
        int currentIdx = m_contentStack->currentIndex();

        if (currentIdx >= 5) {
            // Back from sub-views (Details, Settings, Extensions, Downloads, Stats)
            m_contentStack->setCurrentIndex(m_lastContentIndex);
        } else if (currentIdx == 3) {
            // Inside Browse: Handle Browse Stack back navigation
            if (m_browseStack->currentWidget() == m_sourceBrowseView) {
                showSourceList();
            }
        }
    }
}

void MainWindow::showMangaDetails(const Manga& manga)
{
    if (m_contentStack->currentIndex() < 5) {
        m_lastContentIndex = m_contentStack->currentIndex();
    }
    m_mangaDetailsView->setManga(manga);
    m_contentStack->setCurrentWidget(m_mangaDetailsView);
}

void MainWindow::showSourceList()
{
    m_sourceListView->refreshSources();
    m_browseStack->setCurrentWidget(m_sourceListView);
}

void MainWindow::showMangaList(long sourceId)
{
    m_currentSourceId = sourceId; // Store current source
    SourceBase* source = m_sourceManager->getSourceById(sourceId);
    if (source) {
        m_sourceBrowseView->setSource(source);
        m_browseStack->setCurrentWidget(m_sourceBrowseView);
    } else {
        qWarning() << "Source with ID" << sourceId << "not found.";
        showSourceList(); // Fallback to source list
    }
}

void MainWindow::showReader(long mangaId, long chapterId, bool startAtEnd)
{
    m_rootStack->setCurrentWidget(m_readerWidget);
    m_readerWidget->setFocus();
    m_readerWidget->loadChapter(mangaId, chapterId, startAtEnd);
}
void MainWindow::onLocalMangaPathChanged(const QString& newPath)
{
    qDebug() << "Local manga path changed to:" << newPath;
    SourceBase* source = m_sourceManager->getSourceById(LocalSource::ID);
    if (source) {
        LocalSource* localSource = static_cast<LocalSource*>(source);
        localSource->setBaseDirectory(newPath);
        m_libraryView->refreshLibrary();

        // Use m_currentSourceId to check if we should refresh the browse view
        if (m_currentSourceId == LocalSource::ID) {
             showMangaList(LocalSource::ID);
        }
    }
}

void MainWindow::onRequestNextChapter(long currentChapterId)
{
    ChapterRepository& chapterRepo = DatabaseManager::instance().chapterRepository();
    Chapter currentChapter = chapterRepo.getChapterById(currentChapterId);

    if (currentChapter.id() == -1) return;

    Manga manga = DatabaseManager::instance().mangaRepository().getMangaById(currentChapter.mangaId());
    QList<Chapter> allChapters = chapterRepo.getChaptersByMangaId(currentChapter.mangaId());

    // Sort chapters in ascending reading order (matching Android Mihon ReaderViewModel)
    auto comparator = getChapterComparator(manga, /*sortDescending=*/false);
    std::sort(allChapters.begin(), allChapters.end(), comparator);

    Chapter nextChapter;
    for (int i = 0; i < allChapters.size(); ++i) {
        if (allChapters[i].id() == currentChapter.id() && i + 1 < allChapters.size()) {
            nextChapter = allChapters[i + 1];
            break;
        }
    }

    if (nextChapter.id() != -1) {
        qDebug() << "Auto-loading next chapter:" << nextChapter.name();
        showReader(nextChapter.mangaId(), nextChapter.id());
    } else {
        qDebug() << "No next chapter found.";
    }
}

void MainWindow::onRequestPreviousChapter(long currentChapterId)
{
    ChapterRepository& chapterRepo = DatabaseManager::instance().chapterRepository();
    Chapter currentChapter = chapterRepo.getChapterById(currentChapterId);

    if (currentChapter.id() == -1) return;

    Manga manga = DatabaseManager::instance().mangaRepository().getMangaById(currentChapter.mangaId());
    QList<Chapter> allChapters = chapterRepo.getChaptersByMangaId(currentChapter.mangaId());

    // Sort chapters in ascending reading order (matching Android Mihon ReaderViewModel)
    auto comparator = getChapterComparator(manga, /*sortDescending=*/false);
    std::sort(allChapters.begin(), allChapters.end(), comparator);

    Chapter previousChapter;
    for (int i = 0; i < allChapters.size(); ++i) {
        if (allChapters[i].id() == currentChapter.id() && i > 0) {
            previousChapter = allChapters[i - 1];
            break;
        }
    }

    if (previousChapter.id() != -1) {
        qDebug() << "Auto-loading previous chapter (starting at end):" << previousChapter.name();
        showReader(previousChapter.mangaId(), previousChapter.id(), true); // startAtEnd = true
    } else {
        qDebug() << "No previous chapter found.";
    }
}

void MainWindow::checkFirstRunOrUpdate()
{
    QString lastVersion = PreferenceManager::instance().value("app/last_version", "").toString();
    const QString currentVersion = QString::fromLatin1(AppVersion::VERSION);

    if (lastVersion.isEmpty()) {
        showOnboarding();
        PreferenceManager::instance().setValue("app/last_version", currentVersion);
    } else if (lastVersion != currentVersion) {
        showWhatsNew();
        PreferenceManager::instance().setValue("app/last_version", currentVersion);
    }
}

void MainWindow::showOnboarding()
{
    OnboardingDialog dlg(this);
    connect(&dlg, &OnboardingDialog::onboardingFinished, this, [this]() {
        QSettings settings("MihonQT", "MihonQT");
        QString path = settings.value("localMangaPath", "").toString();
        if (!path.isEmpty()) {
            onLocalMangaPathChanged(path);
        }
        m_libraryView->refreshLibrary();
    });
    dlg.exec();
}

void MainWindow::showWhatsNew()
{
    WhatsNewDialog dlg(this);
    dlg.exec();
}
