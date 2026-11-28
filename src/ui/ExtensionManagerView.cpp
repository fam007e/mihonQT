#include "ExtensionManagerView.h"
#include "../source/ExtensionRepoManager.h"
#include "ThemeManager.h"
#include "UiUtils.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QDir>
#include <QStandardPaths>
#include <QFile>
#include <QMessageBox>
#include <QMouseEvent>
#include <QMenu>
#include <QAction>
#include "../source/ExtensionManager.h"

ExtensionManagerView::ExtensionManagerView(QWidget *parent)
    : QWidget(parent)
{
    setupUi();
    refreshAvailableExtensions();

    // Rows, title and inputs read tokens at build time; rebuild on theme
    // changes (including the palette-derived tokens of a native style).
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged,
            this, &ExtensionManagerView::refreshAvailableExtensions);

    // Re-render the list when anything installs/updates so the entry flips
    // to "installed" (and clears a stale "update available") immediately.
    // Suppressed while a batch runs — the batch refreshes once at the end.
    connect(&ExtensionManager::instance(), &ExtensionManager::extensionInstalled,
            this, [this]() {
                if (!m_batchRunning) refreshAvailableExtensions();
            });
}

void ExtensionManagerView::setupUi()
{
    QVBoxLayout *layout = new QVBoxLayout(this);
    
    QLabel *titleLabel = new QLabel("Extensions", this);
    titleLabel->setStyleSheet(QStringLiteral("font-size: 20px; font-weight: bold; color: %1; padding: 10px;")
        .arg(ThemeManager::instance().colors().onBackground.name()));
    layout->addWidget(titleLabel);

    // Repo management
    QHBoxLayout *repoLayout = new QHBoxLayout();
    m_repoUrlEdit = new QLineEdit(this);
    m_repoUrlEdit->setPlaceholderText("Enter repository URL...");
    m_repoUrlEdit->setStyleSheet(QStringLiteral(
        "padding: 8px; background-color: %1; color: %2; border-radius: 4px;")
        .arg(ThemeManager::instance().colors().surfaceContainerHigh.name(),
             ThemeManager::instance().colors().onSurface.name()));
    
    QPushButton *addRepoBtn = new QPushButton("Add Repo", this);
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
    listHeader->addWidget(new QLabel("Available Extensions:", this));
    listHeader->addStretch();

    m_installAllBtn = new QPushButton("Install All", this);
    m_installAllBtn->setToolTip("Install every extension that is not installed yet");
    connect(m_installAllBtn, &QPushButton::clicked, this, &ExtensionManagerView::onInstallAllClicked);
    listHeader->addWidget(m_installAllBtn);

    m_updateAllBtn = new QPushButton("Update All", this);
    m_updateAllBtn->setToolTip("Update every extension with a newer index version");
    connect(m_updateAllBtn, &QPushButton::clicked, this, &ExtensionManagerView::onUpdateAllClicked);
    listHeader->addWidget(m_updateAllBtn);

    layout->addLayout(listHeader);
    m_availableList = new QListWidget(this);
    m_availableList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_availableList, &QListWidget::customContextMenuRequested, this, &ExtensionManagerView::onCustomContextMenuRequested);
    UiUtils::applyListWidgetStyle(m_availableList);
    m_availableList->setSpacing(4);
    layout->addWidget(m_availableList, 1);

    connect(m_availableList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        QString pkgName = item->data(Qt::UserRole).toString();
        QString downloadUrl = item->data(Qt::UserRole + 1).toString();
        long long indexCode = item->data(Qt::UserRole + 2).toLongLong();

        if (QMessageBox::question(this, "Install Extension", "Do you want to install " + item->text() + "?") == QMessageBox::Yes) {
            installPkg(pkgName, downloadUrl, indexCode, /*quiet=*/false);
        }
    });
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
            QMessageBox::information(this, "Success", "Extension installed. It is available immediately in Browse > Sources.");
        else if (!ok && !quiet)
            QMessageBox::warning(this, "Install Failed",
                                 QStringLiteral("Could not install %1: %2")
                                     .arg(pkg, reply->errorString()));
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
        const QString pkg = item->data(Qt::UserRole).toString();
        if (ExtensionManager::instance().installedCode(pkg) > 0) continue; // already installed
        items.append({pkg, item->data(Qt::UserRole + 1).toString(),
                      item->data(Qt::UserRole + 2).toLongLong()});
    }
    if (items.isEmpty()) {
        QMessageBox::information(this, "Install All", "Everything is already installed.");
        return;
    }
    if (QMessageBox::question(this, "Install All",
                              QStringLiteral("Install %1 extension(s)?").arg(items.size()),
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
        const QString pkg = item->data(Qt::UserRole).toString();
        const long long indexCode = item->data(Qt::UserRole + 2).toLongLong();
        if (indexCode <= ExtensionManager::instance().installedCode(pkg)) continue;
        items.append({pkg, item->data(Qt::UserRole + 1).toString(), indexCode});
    }
    if (items.isEmpty()) {
        QMessageBox::information(this, "Update All", "No updates available.");
        return;
    }
    if (QMessageBox::question(this, "Update All",
                              QStringLiteral("Update %1 extension(s)?").arg(items.size()),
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
    refreshAvailableExtensions();

    QString summary = QStringLiteral("Installed %1 extension(s)").arg(m_batchOk);
    if (m_batchFailed > 0)
        summary += QStringLiteral(", %1 failed").arg(m_batchFailed);
    summary += QStringLiteral(". They are available immediately in Browse > Sources.");
    QMessageBox::information(this, m_batchFailed > 0 ? "Batch Finished (with errors)" : "Batch Finished", summary);
}

void ExtensionManagerView::onAddRepoClicked()
{
    QString url = m_repoUrlEdit->text().trimmed();
    if (!url.isEmpty()) {
        ExtensionRepoManager::instance().addRepo(url);
        m_repoUrlEdit->clear();
        refreshAvailableExtensions();
    }
}

void ExtensionManagerView::refreshAvailableExtensions()
{
    m_availableList->clear();
    auto repos = ExtensionRepoManager::instance().getRepos();
    
    for (const auto& repo : repos) {
        QNetworkAccessManager *manager = new QNetworkAccessManager(this);
        QNetworkRequest request(QUrl(repo.baseUrl + "/index.min.json"));
        QNetworkReply *reply = manager->get(request);
        
        connect(reply, &QNetworkReply::finished, this, [this, reply, repo]() {
            if (reply->error() == QNetworkReply::NoError) {
                QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
                QJsonArray arr = doc.array();
                for (const QJsonValue& val : arr) {
                    QJsonObject obj = val.toObject();
                    QString name = obj["name"].toString();
                    QString pkg = obj["pkg"].toString();
                    QString apk = obj["apk"].toString();
                    QString version = obj["version"].toString();
                    long long indexCode = obj["code"].toVariant().toLongLong();
                    // The index's `apk` field is the filename under the repo's
                    // apk/ directory (mirrors ExtensionManager::getJsUrl());
                    // fall back to the old scripts/ layout for repos without it.
                    QString downloadUrl;
                    if (!apk.isEmpty()) {
                        downloadUrl = repo.baseUrl + "/apk/" + apk;
                    } else {
                        downloadUrl = repo.baseUrl + "/scripts/" + pkg + ".js";
                    }

                    bool isTrusted = ExtensionManager::instance().isTrusted(pkg);
                    long installedCode = ExtensionManager::instance().installedCode(pkg);
                    QString displayName = name;
                    if (!version.isEmpty()) {
                        displayName += " (v" + version + ")";
                    }
                    if (installedCode > 0) {
                        displayName += " · installed";
                        if (indexCode > installedCode) {
                            displayName += " — update available";
                        }
                    }

                    // Row widget: name + inline trust toggle (double-click
                    // elsewhere in the row still installs)
                    QListWidgetItem *item = new QListWidgetItem(m_availableList);
                    item->setData(Qt::UserRole, pkg);
                    item->setData(Qt::UserRole + 1, downloadUrl);
                    item->setData(Qt::UserRole + 2, static_cast<qlonglong>(indexCode));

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
                    QPushButton *trustBtn = new QPushButton(isTrusted ? "Untrust" : "Trust", row);
                    trustBtn->setCursor(Qt::PointingHandCursor);
                    trustBtn->setToolTip("Trusted extensions may fetch from hosts other than their site");
                    trustBtn->setMinimumSize(112, 36); // keep the row stable and easy to click across Trust/Untrust text
                    QFont btnFont = trustBtn->font();
                    btnFont.setPointSize(10);
                    btnFont.setWeight(QFont::Medium);
                    trustBtn->setFont(btnFont);
                    const QString rowPkg = pkg;
                    connect(trustBtn, &QPushButton::clicked, this, [this, rowPkg]() {
                        bool trusted = ExtensionManager::instance().isTrusted(rowPkg);
                        ExtensionManager::instance().setTrusted(rowPkg, !trusted);
                        refreshAvailableExtensions();
                    });
                    rowLayout->addWidget(nameLabel, 1);
                    rowLayout->addWidget(trustBtn);
                    // Keep rows at a comfortable, readable minimum height regardless of widget style.
                    item->setSizeHint(QSize(0, qMax(row->sizeHint().height(), 56)));
                    m_availableList->setItemWidget(item, row);
                }
            }
            reply->deleteLater();
        });
    }
}

void ExtensionManagerView::onCustomContextMenuRequested(const QPoint& pos)
{
    QListWidgetItem *item = m_availableList->itemAt(pos);
    if (!item) return;

    QString pkg = item->data(Qt::UserRole).toString();
    bool isTrusted = ExtensionManager::instance().isTrusted(pkg);

    // popup() instead of exec(): no nested event loop on the view's stack, so
    // a pending network reply that rebuilds the row list mid-menu is safe (the
    // menu is parented to the view, not to the list items).
    QMenu *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    QAction *trustAction = menu->addAction(isTrusted ? "Untrust Extension" : "Trust Extension");
    connect(menu, &QMenu::triggered, menu, [this, pkg, isTrusted, trustAction](QAction *a) {
        if (a == trustAction) {
            ExtensionManager::instance().setTrusted(pkg, !isTrusted);
            refreshAvailableExtensions(); // UI update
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
