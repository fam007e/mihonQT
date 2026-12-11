#ifndef EXTENSIONMANAGERVIEW_H
#define EXTENSIONMANAGERVIEW_H

#include <QWidget>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QListWidget>
#include <QVBoxLayout>
#include <QPushButton>
#include <QLineEdit>
#include <functional>
#include "../source/ExtensionIndex.h"

class QLabel;

class ExtensionManagerView : public QWidget
{
    Q_OBJECT
public:
    explicit ExtensionManagerView(QWidget *parent = nullptr);

signals:
    void backRequested();

protected:
    void mousePressEvent(QMouseEvent *event) override;

private slots:
    void onAddRepoClicked();
    // Fetches every repository's index again; rows wait for all of them so
    // the list can be sorted across repositories
    void reloadIndex();
    void onCustomContextMenuRequested(const QPoint& pos);
    void onInstallAllClicked();
    void onUpdateAllClicked();

private:
    // One row's install payload (snapshotted before a batch starts, because
    // finishing an install re-renders the list).
    struct BatchItem { QString pkg; QString url; long long code = 0; };

    void setupUi();
    void finishReload();
    // Rebuilds the rows from the entries of the last fetch — no network
    void renderList();
    // renderList() on the next event-loop turn, for callers that run inside a
    // row: rebuilding right there would delete the row's own button mid-signal
    void queueRender();
    void updateHeader();
    void installPkg(const QString& pkg, const QString& url, long long code,
                    bool quiet, const std::function<void(bool)>& onDone = {});
    void startBatch(const QList<BatchItem>& items);
    void processNextBatchItem();
    void finishBatch();

    QListWidget *m_availableList;
    QLineEdit *m_repoUrlEdit;
    QPushButton *m_refreshBtn = nullptr;
    QPushButton *m_installAllBtn = nullptr;
    QPushButton *m_updateAllBtn = nullptr;
    QLabel *m_headerLabel = nullptr;

    // Entries of the last successful fetch, per repository base URL: a
    // repository that cannot be reached keeps its previous rows
    QHash<QString, QList<ExtensionIndexEntry>> m_byRepo;
    // Everything listed just now, sorted by name
    QList<ExtensionIndexEntry> m_entries;
    int m_pendingRepos = 0;
    int m_failedRepos = 0;
    // Replies of a reload that was superseded are dropped
    quint64 m_reloadGeneration = 0;
    QDateTime m_updatedAt;
    bool m_batchRunning = false;
    QList<BatchItem> m_batchQueue;
    int m_batchOk = 0;
    int m_batchFailed = 0;
};

#endif // EXTENSIONMANAGERVIEW_H
