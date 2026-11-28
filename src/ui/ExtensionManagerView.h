#ifndef EXTENSIONMANAGERVIEW_H
#define EXTENSIONMANAGERVIEW_H

#include <QWidget>
#include <QList>
#include <QListWidget>
#include <QVBoxLayout>
#include <QPushButton>
#include <QLineEdit>
#include <functional>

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
    void refreshAvailableExtensions();
    void onCustomContextMenuRequested(const QPoint& pos);
    void onInstallAllClicked();
    void onUpdateAllClicked();

private:
    // One row's install payload (snapshotted before a batch starts, because
    // finishing an install re-renders the list).
    struct BatchItem { QString pkg; QString url; long long code = 0; };

    void setupUi();
    void installPkg(const QString& pkg, const QString& url, long long code,
                    bool quiet, const std::function<void(bool)>& onDone = {});
    void startBatch(const QList<BatchItem>& items);
    void processNextBatchItem();
    void finishBatch();

    QListWidget *m_availableList;
    QLineEdit *m_repoUrlEdit;
    QPushButton *m_installAllBtn = nullptr;
    QPushButton *m_updateAllBtn = nullptr;
    bool m_batchRunning = false;
    QList<BatchItem> m_batchQueue;
    int m_batchOk = 0;
    int m_batchFailed = 0;
};

#endif // EXTENSIONMANAGERVIEW_H
