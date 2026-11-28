#ifndef HISTORYVIEW_H
#define HISTORYVIEW_H

#include <QWidget>
#include <QVBoxLayout>
#include <QListWidget>
#include <QPushButton>
#include <QLabel>
#include <QPixmap>
#include "../database/HistoryRepository.h"

// Mihon-style History screen: one entry per manga (cover + title + latest
// chapter and read time). Clicking the cover/title opens the manga details,
// clicking elsewhere resumes the latest chapter. Selective clearing: select
// mode (checkboxes) or per-entry context menu.
class HistoryView : public QWidget
{
    Q_OBJECT

public:
    explicit HistoryView(QWidget *parent = nullptr);
    void refreshHistory();

signals:
    void resumeReading(long mangaId, long chapterId);
    void mangaSelected(long mangaId); // cover/title click opens details

private slots:
    void onItemClicked(QListWidgetItem *item);
    void onItemActivated(QListWidgetItem *item); // Enter key: always resume
    void onClearAllClicked();
    void onCoverLoaded(const QString& url, const QPixmap& pixmap);
    void onContextMenuRequested(const QPoint& pos);
    void onSelectModeToggled();

private:
    void setupUi();
    void setSelectionMode(bool active);
    void removeEntry(int index);
    void applyCover(int index, const QPixmap& pixmap);
    int checkedCount() const;

    QListWidget *m_listWidget;
    QPushButton *m_clearAllBtn;
    QPushButton *m_selectBtn;
    QPushButton *m_removeSelectedBtn;

    bool m_selectionMode = false;
    QList<HistoryEntry> m_entries;
};

#endif // HISTORYVIEW_H
