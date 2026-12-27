#include "UpdateDialog.h"
#include "ThemeManager.h"
#include "../AppVersion.h"
#include "../config/PreferenceManager.h"
#include "../util/UpdateInstall.h"
#include "../util/UpdateService.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

namespace {
constexpr const char* kLastCheckPref = "updater/last_check_ms";

QString megabytes(qint64 bytes)
{
    // %L1 is the number in the system locale's digits; the unit stays as it is.
    return QCoreApplication::translate("UpdateDialog", "%L1 MB")
        .arg(bytes / (1024.0 * 1024.0), 0, 'f', 1);
}

QString thisVersion()
{
    return QStringLiteral("v") + QString::fromLatin1(AppVersion::VERSION);
}
} // namespace

void UpdateDialog::checkForUpdates(QWidget* parent, bool silent)
{
    // Both outlive this call: the answer arrives later, on the event loop.
    auto* service = new UpdateService(parent);
    auto* dialog = new UpdateDialog(service, parent);
    service->setParent(dialog); // the dialog's lifetime is the check's

    QObject::connect(service, &UpdateService::checkFinished, dialog,
                     [parent, silent, dialog](bool available) {
        // A check GitHub answered counts as done for today; one that failed
        // is tried again at the next start.
        PreferenceManager::instance().setValue(kLastCheckPref, QDateTime::currentMSecsSinceEpoch());

        if (available) {
            dialog->show();
            return;
        }
        dialog->deleteLater();
        if (!silent) {
            QMessageBox::information(
                parent, tr("Check for Updates"),
                tr("You are running the latest version (%1).").arg(QString::fromLatin1(AppVersion::VERSION)));
        }
    });

    QObject::connect(service, &UpdateService::failed, dialog, [parent, silent, dialog](const QString& message) {
        // Until the dialog is on screen, a failure is the check's own: GitHub
        // could not be reached, or answered strangely. After that, the dialog
        // reports the download itself.
        if (dialog->isVisible())
            return;
        dialog->deleteLater();
        if (!silent) {
            QMessageBox::warning(parent, tr("Check for Updates"),
                                 tr("Could not check for updates: %1").arg(message));
        }
    });

    service->check();
}

UpdateDialog::UpdateDialog(UpdateService* service, QWidget* parent)
    : QDialog(parent)
    , m_service(service)
{
    setWindowTitle(tr("Check for Updates"));
    setAttribute(Qt::WA_DeleteOnClose, true);
    setMinimumWidth(460);

    setupUi();
    restyle();
    showStage();

    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this](ThemeManager::Theme) {
        restyle();
        showStage(); // the status line's colour depends on the theme as well
    });
    connect(m_service, &UpdateService::stageChanged, this, &UpdateDialog::showStage);
    connect(m_service, &UpdateService::downloadProgress, this, [this](qint64 received, qint64 total) {
        m_progress->setRange(0, int(qMin<qint64>(total, INT_MAX)));
        m_progress->setValue(int(qMin<qint64>(received, total)));
        m_statusLabel->setText(total > 0 ? tr("%1 of %2").arg(megabytes(received), megabytes(total))
                                         : megabytes(received));
        m_statusLabel->show();
    });
    connect(m_service, &UpdateService::quitRequested, this, [this]() {
        close();
        // Nothing may hold the app back now: what is left of the update
        // waits for its exit.
        QCoreApplication::quit();
    });
}

void UpdateDialog::setupUi()
{
    QVBoxLayout* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(24, 24, 24, 24);
    mainLayout->setSpacing(12);

    m_titleLabel = new QLabel(this);
    m_titleLabel->setObjectName("updateTitle");

    m_detailLabel = new QLabel(this);
    m_detailLabel->setObjectName("updateDetail");
    m_detailLabel->setWordWrap(true);

    m_progress = new QProgressBar(this);
    m_progress->setTextVisible(false);
    m_progress->setFixedHeight(6);
    m_progress->hide();

    m_statusLabel = new QLabel(this);
    m_statusLabel->setObjectName("updateStatus");
    m_statusLabel->setWordWrap(true);

    QHBoxLayout* buttons = new QHBoxLayout();
    buttons->setSpacing(10);
    buttons->addStretch();

    m_closeButton = new QPushButton(this);
    m_closeButton->setObjectName("updateCloseBtn");
    m_notesButton = new QPushButton(this);
    m_notesButton->setObjectName("updateSecondaryBtn");
    m_notesButton->setText(tr("Release notes"));
    m_primaryButton = new QPushButton(this);
    m_primaryButton->setObjectName("updatePrimaryBtn");
    m_primaryButton->setDefault(true);

    for (QPushButton* button : {m_closeButton, m_notesButton, m_primaryButton}) {
        button->setCursor(Qt::PointingHandCursor);
        button->setMinimumSize(120, 40);
        buttons->addWidget(button);
    }
    connect(m_closeButton, &QPushButton::clicked, this, &QDialog::close);
    connect(m_notesButton, &QPushButton::clicked, this, [this]() {
        QDesktopServices::openUrl(QUrl(m_service->release().pageUrl));
    });
    connect(m_primaryButton, &QPushButton::clicked, this, &UpdateDialog::runPrimary);

    mainLayout->addWidget(m_titleLabel);
    mainLayout->addWidget(m_detailLabel);
    mainLayout->addWidget(m_progress);
    mainLayout->addWidget(m_statusLabel);
    mainLayout->addSpacing(8);
    mainLayout->addLayout(buttons);
}

void UpdateDialog::restyle()
{
    const M3Colors& c = ThemeManager::instance().colors();

    setStyleSheet(QStringLiteral(
        "QDialog {"
        "  background-color: %1;"
        "}"
        "#updateTitle {"
        "  font-size: 20px;"
        "  font-weight: bold;"
        "  color: %2;"
        "  background: transparent;"
        "}"
        "#updateDetail, #updateStatus {"
        "  color: %2;"
        "  background: transparent;"
        "  font-size: 13px;"
        "}"
        "#updatePrimaryBtn, #updateSecondaryBtn, #updateCloseBtn {"
        "  background-color: %3;"
        "  color: %4;"
        "  border: none;"
        "  border-radius: 20px;"
        "  font-weight: 600;"
        "  font-size: 13px;"
        "  padding: 8px 24px;"
        "}"
        "#updatePrimaryBtn:hover, #updateSecondaryBtn:hover, #updateCloseBtn:hover {"
        "  background-color: %5;"
        "}"
        "#updatePrimaryBtn:disabled {"
        "  background-color: %6;"
        "  color: %7;"
        "}")
        .arg(c.surface.name(),                         // %1
             c.onSurface.name(),                      // %2
             c.primary.name(),                        // %3
             c.onPrimary.name(),                      // %4
             ThemeManager::rgba(c.primary, 0.85f),    // %5
             ThemeManager::rgba(c.onSurface, 0.12f),  // %6
             ThemeManager::rgba(c.onSurface, 0.38f))); // %7
}

void UpdateDialog::showStage()
{
    using Stage = UpdateService::Stage;

    const QString release = m_service->release().tag;
    const QString versions = tr("MihonQT %1 is available. You have %2.").arg(release, thisVersion());
    // Whether this copy can take the update itself, or is updated by hand.
    m_installable = !UpdateInstall::assetNameFor(m_service->installMethod(), release).isEmpty();
    m_notesButton->setVisible(!m_service->release().pageUrl.isEmpty());
    m_closeButton->setEnabled(true);

    switch (m_service->stage()) {
    case Stage::Available:
        m_titleLabel->setText(tr("Update available"));
        m_detailLabel->setText(m_installable
                                   ? versions
                                   : versions + "\n\n" + UpdateInstall::manualUpdateMessage());
        m_progress->hide();
        m_statusLabel->clear();
        m_primary = m_installable ? Primary::Download : Primary::OpenPage;
        m_primaryButton->setText(m_installable ? tr("Download update") : tr("Open releases page"));
        m_primaryButton->setEnabled(true);
        m_closeButton->setText(tr("Later"));
        break;

    case Stage::Downloading:
        m_titleLabel->setText(tr("Downloading update"));
        m_progress->setRange(0, 0); // a strip in motion until the size is known
        m_progress->show();
        m_primaryButton->setText(tr("Downloading…"));
        m_primaryButton->setEnabled(false);
        m_closeButton->setText(tr("Cancel"));
        break;

    case Stage::Ready:
        m_titleLabel->setText(tr("Ready to install"));
        m_detailLabel->setText(tr("MihonQT %1 was downloaded and its checksum matched. "
                                  "It replaces %2 when MihonQT restarts.")
                                   .arg(release, thisVersion()));
        m_progress->hide();
        m_statusLabel->clear();
        m_primary = Primary::Install;
        m_primaryButton->setText(tr("Install and restart"));
        m_primaryButton->setEnabled(true);
        m_closeButton->setText(tr("Later"));
        break;

    case Stage::Installing:
        m_titleLabel->setText(tr("Installing update"));
        m_statusLabel->setText(tr("MihonQT restarts now to finish the update."));
        m_primaryButton->setText(tr("Installing…"));
        m_primaryButton->setEnabled(false);
        m_closeButton->setEnabled(false);
        break;

    case Stage::Failed:
        m_titleLabel->setText(tr("Update failed"));
        m_progress->hide();
        m_statusLabel->setText(m_service->errorText());
        m_primary = m_installable ? Primary::Download : Primary::OpenPage;
        m_primaryButton->setText(m_installable ? tr("Try again") : tr("Open releases page"));
        m_primaryButton->setEnabled(true);
        m_closeButton->setText(tr("Close"));
        break;

    case Stage::Idle:
    case Stage::Checking:
    case Stage::UpToDate:
        // checkForUpdates() opens this dialog once, from Available on.
        break;
    }

    // An empty status line takes no room.
    m_statusLabel->setVisible(!m_statusLabel->text().isEmpty());

    // The status line is the theme's text colour, except when it explains a
    // failure: then it is the theme's error colour.
    const QColor status = m_service->stage() == Stage::Failed
                              ? ThemeManager::instance().colors().error
                              : ThemeManager::instance().colors().onSurface;
    m_statusLabel->setStyleSheet(QStringLiteral("color: %1;").arg(status.name()));
}

void UpdateDialog::runPrimary()
{
    switch (m_primary) {
    case Primary::Download:
        m_service->download();
        break;
    case Primary::Install:
        m_service->install();
        break;
    case Primary::OpenPage:
        QDesktopServices::openUrl(QUrl(m_service->release().pageUrl));
        break;
    }
}
