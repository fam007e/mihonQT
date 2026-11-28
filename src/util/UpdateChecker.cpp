#include "UpdateChecker.h"
#include "AppVersion.h"
#include "../config/PreferenceManager.h"
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QDesktopServices>
#include <QDateTime>
#include <QUrl>

namespace {
constexpr const char* kReleasesApi =
    "https://api.github.com/repos/fam007e/mihonQT/releases/latest";
constexpr const char* kReleasesPage =
    "https://github.com/fam007e/mihonQT/releases/latest";
constexpr const char* kLastCheckPref = "updater/last_check_ms";
constexpr qint64 kAutoCheckIntervalMs = 24 * 60 * 60 * 1000; // daily

// "0.4.0-alpha" -> [0, 4, 0]; ignores prerelease suffixes so a rebuilt alpha
// of the same numbers never looks newer.
QList<int> versionNumbers(const QString& version)
{
    QList<int> out = {0, 0, 0};
    QString v = version;
    if (v.startsWith('v')) v.remove(0, 1);
    const QStringList parts = v.split('.');
    for (int i = 0; i < 3 && i < parts.size(); ++i) {
        QString part = parts[i];
        const int dash = part.indexOf('-');
        if (dash >= 0) part.truncate(dash);
        out[i] = part.toInt();
    }
    return out;
}
} // namespace

UpdateChecker::UpdateChecker(QObject *parent)
    : QObject(parent)
{
}

bool UpdateChecker::isNewerVersion(const QString& current, const QString& release)
{
    const QList<int> cur = versionNumbers(current);
    const QList<int> rel = versionNumbers(release);
    for (int i = 0; i < 3; ++i) {
        if (rel[i] != cur[i]) return rel[i] > cur[i];
    }
    return false;
}

void UpdateChecker::checkForUpdates(QWidget *parent, bool silent)
{
    auto *manager = new QNetworkAccessManager(parent);
    QNetworkRequest request(QUrl(QString::fromLatin1(kReleasesApi)));
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("User-Agent", "mihonQT-update-checker");
    QNetworkReply *reply = manager->get(request);

    QObject::connect(reply, &QNetworkReply::finished, reply, [reply, parent, silent]() {
        const bool ok = reply->error() == QNetworkReply::NoError;
        const QString errorText = reply->errorString();
        QString tag;
        if (ok) {
            const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
            tag = obj["tag_name"].toString();
            if (!tag.isEmpty())
                PreferenceManager::instance().setValue(
                    kLastCheckPref, QDateTime::currentMSecsSinceEpoch());
        }
        reply->deleteLater();

        if (!ok) {
            if (!silent)
                QMessageBox::warning(parent, "Check for Updates",
                                     QStringLiteral("Could not check for updates: %1")
                                         .arg(errorText));
            return;
        }

        if (isNewerVersion(QString::fromLatin1(AppVersion::VERSION), tag)) {
            QMessageBox box(parent);
            box.setWindowTitle("Update Available");
            box.setTextFormat(Qt::RichText);
            box.setText(QStringLiteral("mihonQT <b>%1</b> is available (you have %2).")
                            .arg(tag.toHtmlEscaped(),
                                 QString::fromLatin1(AppVersion::VERSION)));
            box.setInformativeText(QStringLiteral("Open the <a href=\"%1\">releases page</a> to download it?")
                                       .arg(QString::fromLatin1(kReleasesPage)));
            box.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
            box.setDefaultButton(QMessageBox::Yes);
            if (box.exec() == QMessageBox::Yes)
                QDesktopServices::openUrl(QUrl(QString::fromLatin1(kReleasesPage)));
        } else if (!silent) {
            QMessageBox::information(parent, "Check for Updates",
                                     QStringLiteral("You are running the latest version (%1).")
                                         .arg(QString::fromLatin1(AppVersion::VERSION)));
        }
    });
}
