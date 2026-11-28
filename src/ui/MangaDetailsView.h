#ifndef MANGADETAILSVIEW_H
#define MANGADETAILSVIEW_H

#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QPixmap>
#include <QKeyEvent>
#include "model/Manga.h"
#include "model/Chapter.h"

class ChapterRow; // defined in MangaDetailsView.cpp

// Mihon-style manga details screen:
//  - cover + title/author/status header
//  - centered action chips (library toggle, web view, categories)
//  - chapter list with Mihon chapter rows (unread dot, date/scanlator
//    subtitle, download indicator) inside one scrollable column
class MangaDetailsView : public QWidget
{
    Q_OBJECT
public:
    explicit MangaDetailsView(QWidget *parent = nullptr);
    void setManga(const Manga& manga);
    // Re-reads chapters from the database (call after the reader updates
    // read state/progress so the list reflects it immediately).
    void refreshChapters();
    long currentMangaId() const { return m_manga.id(); }
    // Refresh-from-source state shown on the chapter header. The fetch itself
    // runs in MainWindow (it owns SourceManager); beginChaptersRefresh() is
    // called when the fetch starts and endChaptersRefresh() when the sync is
    // done. newChapters < 0 means the source returned nothing.
    void beginChaptersRefresh();
    void endChaptersRefresh(int newChapters);

signals:
    void chapterSelected(const Manga& manga, const Chapter& chapter);
    void libraryStatusChanged(); // Signal when added/removed from library
    void backRequested();
    void chaptersRefreshRequested(const Manga& manga);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void setupUi();
    QList<ChapterRow*> chapterRows() const;
    void updateLibraryButton();
    void updateSortButton();
    void updateHeader();
    void updateDescriptionText();
    void restyle();
    void setSelectionMode(bool active);
    void updateSelectionCount();
    void markSelectedAsRead(bool markAsRead);
    void bookmarkSelected();

    Manga m_manga;
    QList<Chapter> m_chapters;
    enum ChapterFilter { All, UnreadOnly, DownloadedOnly, BookmarkedOnly };
    ChapterFilter m_chapterFilter = All;

    // Selection mode state
    bool m_selectionMode = false;
    int m_lastSelectedRowIndex = -1;
    QWidget *m_selectionBar = nullptr;
    QLabel *m_selectionCountLabel = nullptr;
    QPushButton *m_selectButton = nullptr;
    QPushButton *m_markReadBtn = nullptr;
    QPushButton *m_markUnreadBtn = nullptr;
    QPushButton *m_bookmarkBtn = nullptr;
    QPushButton *m_selectAllBtn = nullptr;
    QPushButton *m_cancelSelectBtn = nullptr;

    // Header widgets
    QLabel *m_coverLabel;
    QLabel *m_titleLabel;
    QLabel *m_authorLabel;
    QLabel *m_statusLabel;
    QLabel *m_chapterCountLabel;
    QLabel *m_descriptionLabel;
    QPushButton *m_moreButton;
    bool m_descriptionExpanded = false;
    QWidget *m_genreContainer;
    QHBoxLayout *m_genreLayout;
    QPushButton *m_libraryButton;
    QPushButton *m_categoriesButton;
    QPushButton *m_trackingButton;
    QPushButton *m_openWebViewButton;

    // Chapter section
    QPushButton *m_refreshButton = nullptr;
    QPushButton *m_sortButton;
    QPushButton *m_filterButton;
    QWidget *m_chapterListContainer;
    QVBoxLayout *m_chapterListLayout;
    QLabel *m_chaptersHeaderLabel;

    QScrollArea *m_scrollArea;
};

#endif // MANGADETAILSVIEW_H
