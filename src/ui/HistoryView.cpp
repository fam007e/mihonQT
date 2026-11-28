#include "HistoryView.h"
#include "UiUtils.h"
#include "../database/DatabaseManager.h"
#include "../database/MangaRepository.h"
#include "../model/Manga.h"
#include "../util/CoverCache.h"
#include <QDateTime>
#include <QMessageBox>
#include <QMenu>
#include <QCursor>
#include <QUrl>

namespace {
constexpr int kCoverSize = 48;
// Icon area + spacing around it that counts as a "cover" click.
constexpr int kCoverHitWidth = kCoverSize + 20;
} // namespace

HistoryView::HistoryView(QWidget *parent)
    : QWidget(parent)
{
    setupUi();
    refreshHistory();
}

void HistoryView::setupUi()
{
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(10);

    // Header
    QHBoxLayout *headerLayout = new QHBoxLayout();
    QLabel *titleLabel = new QLabel("History", this);
    titleLabel->setStyleSheet("font-size: 18px; font-weight: bold;");

    m_selectBtn = new QPushButton("Select", this);
    m_selectBtn->setMinimumWidth(m_selectBtn->sizeHint().width() + 12);
    connect(m_selectBtn, &QPushButton::clicked, this, &HistoryView::onSelectModeToggled);

    m_removeSelectedBtn = new QPushButton("Remove Selected", this);
    m_removeSelectedBtn->setMinimumWidth(m_removeSelectedBtn->sizeHint().width() + 12);
    m_removeSelectedBtn->setEnabled(false);
    m_removeSelectedBtn->hide();
    connect(m_removeSelectedBtn, &QPushButton::clicked, this, [this]() {
        const int count = checkedCount();
        if (count == 0) return;
        const QMessageBox::StandardButton reply = QMessageBox::question(
            this, "Remove History",
            QStringLiteral("Remove reading history for %1 selected manga?").arg(count),
            QMessageBox::Yes | QMessageBox::No);
        if (reply != QMessageBox::Yes) return;
        HistoryRepository& repo = DatabaseManager::instance().historyRepository();
        for (int i = 0; i < m_listWidget->count(); ++i) {
            QListWidgetItem *item = m_listWidget->item(i);
            if (item->checkState() != Qt::Checked) continue;
            const int idx = item->data(Qt::UserRole).toInt();
            if (idx >= 0 && idx < m_entries.size())
                repo.deleteHistoryForManga(m_entries[idx].mangaId);
        }
        setSelectionMode(false);
        refreshHistory();
    });

    m_clearAllBtn = new QPushButton("Clear All", this);
    // size to hint: a fixed width truncated the label with padding
    m_clearAllBtn->setMinimumWidth(m_clearAllBtn->sizeHint().width() + 12);
    connect(m_clearAllBtn, &QPushButton::clicked, this, &HistoryView::onClearAllClicked);

    headerLayout->addWidget(titleLabel);
    headerLayout->addStretch();
    headerLayout->addWidget(m_selectBtn);
    headerLayout->addWidget(m_removeSelectedBtn);
    headerLayout->addWidget(m_clearAllBtn);
    layout->addLayout(headerLayout);

    // List
    m_listWidget = new QListWidget(this);
    UiUtils::applyListWidgetStyle(m_listWidget);
    m_listWidget->setIconSize(QSize(kCoverSize, kCoverSize));
    m_listWidget->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_listWidget, &QListWidget::itemClicked, this, &HistoryView::onItemClicked);
    connect(m_listWidget, &QListWidget::itemActivated, this, &HistoryView::onItemActivated);
    connect(m_listWidget, &QListWidget::customContextMenuRequested,
            this, &HistoryView::onContextMenuRequested);
    layout->addWidget(m_listWidget);

    // Covers that were not cached yet arrive async from CoverCache.
    connect(&CoverCache::instance(), &CoverCache::loaded,
            this, &HistoryView::onCoverLoaded, Qt::UniqueConnection);
}

void HistoryView::refreshHistory()
{
    const bool wasSelection = m_selectionMode;
    m_listWidget->clear();
    m_entries = DatabaseManager::instance().historyRepository().getRecentHistory(100);

    if (m_entries.isEmpty()) {
        UiUtils::setPlaceholderText(m_listWidget, "No reading history yet");
        return;
    }

    MangaRepository& mangaRepo = DatabaseManager::instance().mangaRepository();
    const QSize iconSize = m_listWidget->iconSize();

    for (int i = 0; i < m_entries.size(); ++i) {
        const HistoryEntry& entry = m_entries[i];

        QDateTime dt = QDateTime::fromSecsSinceEpoch(entry.lastRead);
        QString timeStr = dt.toString("MMM d, hh:mm AP");

        QString text = QString("%1\n%2 • %3")
            .arg(entry.mangaTitle)
            .arg(entry.chapterName)
            .arg(timeStr);

        QListWidgetItem *item = new QListWidgetItem(text, m_listWidget);
        item->setData(Qt::UserRole, i); // entry index
        item->setData(Qt::UserRole + 1, static_cast<qlonglong>(entry.mangaId));
        item->setData(Qt::UserRole + 2, entry.thumbnailUrl); // cover lookup for async loads
        item->setSizeHint(QSize(0, qMax(iconSize.height() + 16, item->sizeHint().height())));

        if (wasSelection) {
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(Qt::Unchecked);
        }

        // Cover: hotlink-protected CDNs need the manga page origin as referer,
        // so fetch the manga record (cheap local query) like the details view.
        if (!entry.thumbnailUrl.isEmpty()) {
            QString referer;
            if (entry.thumbnailUrl.startsWith("http")) {
                const Manga manga = mangaRepo.getMangaById(entry.mangaId);
                const QUrl mangaUrl(manga.url());
                if (mangaUrl.isValid()
                    && (mangaUrl.scheme() == "http" || mangaUrl.scheme() == "https"))
                    referer = mangaUrl.scheme() + "://" + mangaUrl.host() + "/";
                const QPixmap pm = CoverCache::instance().load(entry.thumbnailUrl, referer);
                if (!pm.isNull())
                    applyCover(i, pm);
                // otherwise the loaded() signal fills it in
            } else {
                const QPixmap pm(entry.thumbnailUrl); // local source path
                if (!pm.isNull()) applyCover(i, pm);
            }
        }
    }
}

void HistoryView::applyCover(int index, const QPixmap& pixmap)
{
    if (index < 0 || index >= m_listWidget->count()) return;
    QPixmap scaled = pixmap.scaled(m_listWidget->iconSize(),
                                   Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    m_listWidget->item(index)->setIcon(QIcon(scaled));
}

void HistoryView::onCoverLoaded(const QString& url, const QPixmap& pixmap)
{
    for (int i = 0; i < m_listWidget->count(); ++i) {
        QListWidgetItem *item = m_listWidget->item(i);
        if (item->data(Qt::UserRole + 2).toString() == url)
            applyCover(i, pixmap);
    }
}

void HistoryView::onItemClicked(QListWidgetItem *item)
{
    if (m_selectionMode) {
        item->setCheckState(item->checkState() == Qt::Checked ? Qt::Unchecked : Qt::Checked);
        m_removeSelectedBtn->setEnabled(checkedCount() > 0);
        return;
    }

    const int index = item->data(Qt::UserRole).toInt();
    if (index < 0 || index >= m_entries.size()) return;
    const HistoryEntry& entry = m_entries[index];

    // Click on the cover/thumbnail zone opens the manga; anywhere else resumes
    // the latest chapter (Mihon Android behaviour).
    const QRect row = m_listWidget->visualItemRect(item);
    const QPoint pos = m_listWidget->viewport()->mapFromGlobal(QCursor::pos());
    if (row.isValid() && pos.x() >= row.left() && pos.x() - row.left() < kCoverHitWidth)
        emit mangaSelected(entry.mangaId);
    else
        emit resumeReading(entry.mangaId, entry.chapterId);
}

void HistoryView::onItemActivated(QListWidgetItem *item) // Enter key: always resume
{
    if (m_selectionMode) return;
    const int index = item->data(Qt::UserRole).toInt();
    if (index >= 0 && index < m_entries.size())
        emit resumeReading(m_entries[index].mangaId, m_entries[index].chapterId);
}

void HistoryView::onContextMenuRequested(const QPoint& pos)
{
    QListWidgetItem *item = m_listWidget->itemAt(pos);
    if (!item || m_selectionMode) return;
    const int index = item->data(Qt::UserRole).toInt();
    if (index < 0 || index >= m_entries.size()) return;
    const HistoryEntry& entry = m_entries[index];

    QMenu menu(this);
    QAction *openAction = menu.addAction("Open manga details");
    QAction *removeAction = menu.addAction("Remove from history");
    menu.addSeparator();
    menu.addAction("Clear all history…");
    QAction *chosen = menu.exec(m_listWidget->viewport()->mapToGlobal(pos));
    if (chosen == openAction) {
        emit mangaSelected(entry.mangaId);
    } else if (chosen == removeAction) {
        removeEntry(index);
    } else if (chosen) {
        onClearAllClicked();
    }
}

void HistoryView::removeEntry(int index)
{
    const QMessageBox::StandardButton reply = QMessageBox::question(
        this, "Remove History",
        QStringLiteral("Remove reading history for \"%1\"?")
            .arg(m_entries[index].mangaTitle),
        QMessageBox::Yes | QMessageBox::No);
    if (reply != QMessageBox::Yes) return;
    DatabaseManager::instance().historyRepository().deleteHistoryForManga(m_entries[index].mangaId);
    refreshHistory();
}

void HistoryView::onSelectModeToggled()
{
    setSelectionMode(!m_selectionMode);
}

void HistoryView::setSelectionMode(bool active)
{
    if (m_selectionMode == active) return;
    m_selectionMode = active;
    m_selectBtn->setText(active ? "Cancel" : "Select");
    m_removeSelectedBtn->setVisible(active);
    m_removeSelectedBtn->setEnabled(false);
    m_clearAllBtn->setVisible(!active);

    for (int i = 0; i < m_listWidget->count(); ++i) {
        QListWidgetItem *item = m_listWidget->item(i);
        if (active) {
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(Qt::Unchecked);
        } else {
            item->setFlags(item->flags() & ~Qt::ItemIsUserCheckable);
        }
    }
}

int HistoryView::checkedCount() const
{
    int count = 0;
    for (int i = 0; i < m_listWidget->count(); ++i)
        if (m_listWidget->item(i)->checkState() == Qt::Checked) ++count;
    return count;
}

void HistoryView::onClearAllClicked()
{
    QMessageBox::StandardButton reply = QMessageBox::question(
        this, "Clear History",
        "Are you sure you want to clear all reading history?",
        QMessageBox::Yes | QMessageBox::No
    );

    if (reply == QMessageBox::Yes) {
        DatabaseManager::instance().historyRepository().deleteAllHistory();
        refreshHistory();
    }
}
