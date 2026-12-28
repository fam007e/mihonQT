#include "ExtensionManagerView.h"
#include "../source/ExtensionRepoManager.h"
#include "ThemeManager.h"
#include "UiUtils.h"
#include "../util/Localization.h"
#include <QAction>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPushButton>
#include <QScrollBar>
#include <QShortcut>
#include <QSizePolicy>
#include <QStandardPaths>
#include "../source/ExtensionManager.h"

namespace {

// What each row carries for the install paths
constexpr int PkgRole = Qt::UserRole;
constexpr int UrlRole = Qt::UserRole + 1;
constexpr int CodeRole = Qt::UserRole + 2;
constexpr int NameRole = Qt::UserRole + 3;

} // namespace

ExtensionManagerView::ExtensionManagerView(QWidget *parent)
    : QWidget(parent)
{
    setupUi();
    reloadIndex();

    // Rows and the header read tokens at build time; rebuild them on theme
    // changes (including the palette-derived tokens of a native style). The
    // index itself is not fetched again for that.
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged,
            this, &ExtensionManagerView::renderList);

    // Re-render the list when anything installs/updates so the entry flips
    // to "installed" (and clears a stale "update available") immediately.
    // Suppressed while a batch runs — the batch refreshes once at the end.
    connect(&ExtensionManager::instance(), &ExtensionManager::extensionInstalled,
            this, [this]() {
                if (!m_batchRunning) renderList();
            });
}

void ExtensionManagerView::setupUi()
{
    QVBoxLayout *layout = new QVBoxLayout(this);

    QLabel *titleLabel = new QLabel(tr("Extensions"), this);
    titleLabel->setStyleSheet(QStringLiteral("font-size: 20px; font-weight: bold; color: %1; padding: 10px;")
        .arg(ThemeManager::instance().colors().onBackground.name()));
    layout->addWidget(titleLabel);

    // Repo management
    QHBoxLayout *repoLayout = new QHBoxLayout();
    m_repoUrlEdit = new QLineEdit(this);
    m_repoUrlEdit->setPlaceholderText(tr("Enter repository URL..."));
    m_repoUrlEdit->setStyleSheet(QStringLiteral(
        "padding: 8px; background-color: %1; color: %2; border-radius: 4px;")
        .arg(ThemeManager::instance().colors().surfaceContainerHigh.name(),
             ThemeManager::instance().colors().onSurface.name()));

    QPushButton *addRepoBtn = new QPushButton(tr("Add Repo"), this);
    addRepoBtn->setStyleSheet(QStringLiteral(
        "padding: 8px 15px; background-color: %1; color: %2; font-weight: bold; border-radius: 4px;")
        .arg(ThemeManager::instance().colors().primary.name(),
             ThemeManager::instance().colors().onPrimary.name()));
    connect(addRepoBtn, &QPushButton::clicked, this, &ExtensionManagerView::onAddRepoClicked);

    repoLayout->addWidget(m_repoUrlEdit);
    repoLayout->addWidget(addRepoBtn);
    layout->addLayout(repoLayout);

    // Available list — styled like every other list (token-based, so a native
    // widget style that repaints the app still gets correct colors; the old
    // sheet hardcoded Nord-dark background/text).
    QHBoxLayout *listHeader = new QHBoxLayout();
    m_headerLabel = new QLabel(this);
    m_headerLabel->setObjectName("availableHeader");
    // May outgrow a narrow window once a repository is reported unreachable:
    // clip rather than widen the layout
    m_headerLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    listHeader->addWidget(m_headerLabel);
    listHeader->addStretch();

    m_refreshBtn = new QPushButton(tr("Refresh"), this);
    m_refreshBtn->setObjectName("refreshButton");
    m_refreshBtn->setToolTip(tr("Fetch the repositories' extension lists again"));
    connect(m_refreshBtn, &QPushButton::clicked, this, &ExtensionManagerView::reloadIndex);
    listHeader->addWidget(m_refreshBtn);

    m_installAllBtn = new QPushButton(tr("Install All"), this);
    m_installAllBtn->setToolTip(tr("Install every extension that is not installed yet"));
    connect(m_installAllBtn, &QPushButton::clicked, this, &ExtensionManagerView::onInstallAllClicked);
    listHeader->addWidget(m_installAllBtn);

    m_updateAllBtn = new QPushButton(tr("Update All"), this);
    m_updateAllBtn->setToolTip(tr("Update every extension with a newer index version"));
    connect(m_updateAllBtn, &QPushButton::clicked, this, &ExtensionManagerView::onUpdateAllClicked);
    listHeader->addWidget(m_updateAllBtn);

    layout->addLayout(listHeader);
    m_availableList = new QListWidget(this);
    m_availableList->setObjectName("availableList");
    m_availableList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_availableList, &QListWidget::customContextMenuRequested, this, &ExtensionManagerView::onCustomContextMenuRequested);
    UiUtils::applyListWidgetStyle(m_availableList);
    m_availableList->setSpacing(4);
    layout->addWidget(m_availableList, 1);

    connect(m_availableList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        QString pkgName = item->data(PkgRole).toString();
        QString downloadUrl = item->data(UrlRole).toString();
        long long indexCode = item->data(CodeRole).toLongLong();
        QString name = item->data(NameRole).toString();

        if (QMessageBox::question(this, tr("Install Extension"),
                                  tr("Do you want to install %1?").arg(name)) ==
            QMessageBox::Yes) {
            installPkg(pkgName, downloadUrl, indexCode, /*quiet=*/false);
        }
    });

    // The keyboard way to refresh, while the focus is inside this screen
    QShortcut *refreshShortcut = new QShortcut(QKeySequence::Refresh, this);
    refreshShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(refreshShortcut, &QShortcut::activated, this, &ExtensionManagerView::reloadIndex);
}

void ExtensionManagerView::installPkg(const QString& pkg, const QString& url, long long code,
                                      bool quiet, const std::function<void(bool)>& onDone)
{
    QNetworkAccessManager *manager = new QNetworkAccessManager(this);
    QNetworkReply *reply = manager->get(QNetworkRequest(QUrl(url)));

    connect(reply, &QNetworkReply::finished, this, [this, reply, pkg, code, quiet, onDone]() {
        bool ok = false;
        if (reply->error() == QNetworkReply::NoError) {
            QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
            QString extensionsPath = dataDir + "/extensions/" + pkg + ".js";
            QDir().mkpath(dataDir + "/extensions");

            QFile file(extensionsPath);
            if (file.open(QIODevice::WriteOnly)) { // flawfinder: ignore
                file.write(reply->readAll());
                file.close();
                // Record the version and notify listeners so the source
                // hot-loads into the browse list without a restart.
                ExtensionManager::instance().recordInstalled(pkg, code);
                ok = true;
            }
        }
        if (ok && !quiet)
            QMessageBox::information(
                this, tr("Success"),
                tr("Extension installed. It is available immediately in Browse > Sources."));
        else if (!ok && !quiet)
            QMessageBox::warning(this, tr("Install Failed"),
                                 tr("Could not install %1: %2").arg(pkg, reply->errorString()));
        reply->deleteLater();
        if (onDone) onDone(ok);
    });
}

void ExtensionManagerView::onInstallAllClicked()
{
    if (m_batchRunning) return;
    QList<BatchItem> items;
    for (int i = 0; i < m_availableList->count(); ++i) {
        QListWidgetItem *item = m_availableList->item(i);
        const QString pkg = item->data(PkgRole).toString();
        if (ExtensionManager::instance().installedCode(pkg) > 0) continue; // already installed
        items.append({pkg, item->data(UrlRole).toString(),
                      item->data(CodeRole).toLongLong()});
    }
    if (items.isEmpty()) {
        QMessageBox::information(this, tr("Install All"), tr("Everything is already installed."));
        return;
    }
    if (QMessageBox::question(this, tr("Install All"),
                              tr("Install %1 extension(s)?").arg(items.size()),
                              QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes)
        return;
    startBatch(items);
}

void ExtensionManagerView::onUpdateAllClicked()
{
    if (m_batchRunning) return;
    QList<BatchItem> items;
    for (int i = 0; i < m_availableList->count(); ++i) {
        QListWidgetItem *item = m_availableList->item(i);
        const QString pkg = item->data(PkgRole).toString();
        const long long indexCode = item->data(CodeRole).toLongLong();
        if (indexCode <= ExtensionManager::instance().installedCode(pkg)) continue;
        items.append({pkg, item->data(UrlRole).toString(), indexCode});
    }
    if (items.isEmpty()) {
        QMessageBox::information(this, tr("Update All"), tr("No updates available."));
        return;
    }
    if (QMessageBox::question(this, tr("Update All"),
                              tr("Update %1 extension(s)?").arg(items.size()),
                              QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes)
        return;
    startBatch(items);
}

void ExtensionManagerView::startBatch(const QList<BatchItem>& items)
{
    m_batchQueue = items;
    m_batchOk = 0;
    m_batchFailed = 0;
    m_batchRunning = true;
    m_installAllBtn->setEnabled(false);
    m_updateAllBtn->setEnabled(false);
    processNextBatchItem();
}

void ExtensionManagerView::processNextBatchItem()
{
    if (m_batchQueue.isEmpty()) {
        finishBatch();
        return;
    }
    const BatchItem item = m_batchQueue.takeFirst();
    // Sequential installs: one download at a time keeps the repo happy and
    // makes the summary deterministic.
    installPkg(item.pkg, item.url, item.code, /*quiet=*/true, [this](bool ok) {
        if (ok) ++m_batchOk; else ++m_batchFailed;
        processNextBatchItem();
    });
}

void ExtensionManagerView::finishBatch()
{
    m_batchRunning = false;
    m_installAllBtn->setEnabled(true);
    m_updateAllBtn->setEnabled(true);
    renderList();

    // One sentence per outcome, not a sentence assembled from parts: two
    // counts share it, and a language may want them in another order.
    const QString summary =
        m_batchFailed > 0
            ? tr("Installed %n extension(s), %1 failed. They are available "
                 "immediately in Browse > Sources.", "", m_batchOk).arg(m_batchFailed)
            : tr("Installed %n extension(s). They are available immediately "
                 "in Browse > Sources.", "", m_batchOk);
    QMessageBox::information(
        this, m_batchFailed > 0 ? tr("Batch Finished (with errors)") : tr("Batch Finished"),
        summary);
}

void ExtensionManagerView::onAddRepoClicked()
{
    QString url = m_repoUrlEdit->text().trimmed();
    if (!url.isEmpty()) {
        ExtensionRepoManager::instance().addRepo(url);
        m_repoUrlEdit->clear();
        reloadIndex();
    }
}

void ExtensionManagerView::reloadIndex()
{
    const QList<ExtensionRepo> repos = ExtensionRepoManager::instance().getRepos();
    // Replies of a reload that was superseded are dropped, so two reloads
    // cannot interleave their rows
    const quint64 generation = ++m_reloadGeneration;
    m_pendingRepos = repos.size();
    m_failedRepos = 0;
    m_refreshBtn->setEnabled(false);
    updateHeader();

    for (const ExtensionRepo& repo : repos) {
        QNetworkAccessManager *manager = new QNetworkAccessManager(this);
        QNetworkRequest request(QUrl(repo.baseUrl + "/index.min.json"));
        // A repository that never answers must not leave the list "updating..."
        request.setTransferTimeout(20000);
        QNetworkReply *reply = manager->get(request);

        connect(reply, &QNetworkReply::finished, this, [this, reply, manager, repo, generation]() {
            if (generation == m_reloadGeneration) {
                if (reply->error() == QNetworkReply::NoError) {
                    m_byRepo[repo.baseUrl] = parseExtensionIndex(reply->readAll(), repo.baseUrl);
                } else {
                    // The repository keeps the rows of its last good fetch
                    ++m_failedRepos;
                    qWarning() << "Extensions: could not load" << repo.baseUrl << ":" << reply->errorString();
                }
                // Rows wait for every repository, so the list can be sorted across them
                if (--m_pendingRepos == 0) finishReload();
            }
            reply->deleteLater();
            manager->deleteLater();
        });
    }
    if (repos.isEmpty()) finishReload();
}

void ExtensionManagerView::finishReload()
{
    m_entries.clear();
    for (const ExtensionRepo& repo : ExtensionRepoManager::instance().getRepos())
        m_entries += m_byRepo.value(repo.baseUrl);
    m_entries = sortExtensionsByName(m_entries);
    m_updatedAt = QDateTime::currentDateTime();
    m_refreshBtn->setEnabled(true);
    updateHeader();
    renderList();
}

void ExtensionManagerView::updateHeader()
{
    const int repos = ExtensionRepoManager::instance().getRepos().size();
    // One message per state, so each can be written the way its language wants.
    // %n is the count Qt's plural forms are picked by, and is filled in by
    // translate() itself; %1 and %2 are for arg().
    QString text;
    if (repos == 0) {
        text = tr("Available Extensions: add a repository above");
    } else if (m_pendingRepos > 0) {
        text = tr("Available Extensions: updating…");
    } else {
        text = tr("%n extension(s) available · updated %1", "", m_entries.size())
                   .arg(Localization::formatDateTime(m_updatedAt, QStringLiteral("hh:mm AP")));
        if (m_failedRepos > 0)
            text += " · " + tr("%n repository(ies) unreachable", "", m_failedRepos);
    }
    m_headerLabel->setText(text);
}

void ExtensionManagerView::renderList()
{
    // A re-render (Trust toggle, install, theme change) must not throw the
    // user back to the top of a long list
    const int scrollPosition = m_availableList->verticalScrollBar()->value();
    m_availableList->clear();

    for (const ExtensionIndexEntry& entry : m_entries) {
        const QString& pkg = entry.pkg;
        const bool isTrusted = ExtensionManager::instance().isTrusted(pkg);
        const long long installedCode = ExtensionManager::instance().installedCode(pkg);
        QString displayName = entry.name;
        if (!entry.version.isEmpty()) {
            displayName += " (v" + entry.version + ")";
        }
        if (installedCode > 0) {
            displayName += tr(" · installed");
            if (entry.code > installedCode) {
                displayName += tr(" — update available");
            }
        }

        QListWidgetItem *item = new QListWidgetItem(m_availableList);
        item->setData(PkgRole, pkg);
        item->setData(UrlRole, entry.downloadUrl);
        item->setData(CodeRole, static_cast<qlonglong>(entry.code));
        item->setData(NameRole, entry.name);

        // Row widget: name + inline trust toggle (double-click elsewhere in
        // the row still installs)
        QWidget *row = new QWidget;
        QHBoxLayout *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(12, 8, 12, 8);
        rowLayout->setSpacing(12);
        QLabel *nameLabel = new QLabel(displayName, row);
        QFont nameFont = nameLabel->font();
        nameFont.setPointSize(11);
        nameFont.setWeight(QFont::Medium);
        nameLabel->setFont(nameFont);
        if (isTrusted) {
            nameLabel->setStyleSheet(QStringLiteral("color: %1;") // accent marks a trusted extension
    .arg(ThemeManager::instance().colors().primary.name()));
        }
        QPushButton *trustBtn = new QPushButton(isTrusted ? tr("Untrust") : tr("Trust"), row);
        trustBtn->setCursor(Qt::PointingHandCursor);
        trustBtn->setToolTip(tr("Trusted extensions may fetch from hosts other than their site"));
        trustBtn->setMinimumSize(112, 36); // keep the row stable and easy to click across Trust/Untrust text
        QFont btnFont = trustBtn->font();
        btnFont.setPointSize(10);
        btnFont.setWeight(QFont::Medium);
        trustBtn->setFont(btnFont);
        const QString rowPkg = pkg;
        connect(trustBtn, &QPushButton::clicked, this, [this, rowPkg]() {
            bool trusted = ExtensionManager::instance().isTrusted(rowPkg);
            ExtensionManager::instance().setTrusted(rowPkg, !trusted);
            queueRender();
        });
        rowLayout->addWidget(nameLabel, 1);
        rowLayout->addWidget(trustBtn);
        // Keep rows at a comfortable, readable minimum height regardless of widget style.
        item->setSizeHint(QSize(0, qMax(row->sizeHint().height(), 56)));
        m_availableList->setItemWidget(item, row);
    }

    m_availableList->doItemsLayout();
    m_availableList->verticalScrollBar()->setValue(scrollPosition);
}

void ExtensionManagerView::queueRender()
{
    QMetaObject::invokeMethod(this, [this]() { renderList(); }, Qt::QueuedConnection);
}

void ExtensionManagerView::onCustomContextMenuRequested(const QPoint& pos)
{
    QListWidgetItem *item = m_availableList->itemAt(pos);
    if (!item) return;

    QString pkg = item->data(PkgRole).toString();
    bool isTrusted = ExtensionManager::instance().isTrusted(pkg);

    // popup() instead of exec(): no nested event loop on the view's stack, so
    // a pending network reply that rebuilds the row list mid-menu is safe (the
    // menu is parented to the view, not to the list items).
    QMenu *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    QAction *trustAction = menu->addAction(isTrusted ? tr("Untrust Extension")
                                                     : tr("Trust Extension"));
    connect(menu, &QMenu::triggered, menu, [this, pkg, isTrusted, trustAction](QAction *a) {
        if (a == trustAction) {
            ExtensionManager::instance().setTrusted(pkg, !isTrusted);
            renderList(); // UI update
        }
    });
    menu->popup(m_availableList->mapToGlobal(pos));
}

void ExtensionManagerView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::RightButton) {
        emit backRequested();
    } else {
        QWidget::mousePressEvent(event);
    }
}
