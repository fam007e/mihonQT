#ifndef UPDATECHECKER_H
#define UPDATECHECKER_H

#include <QObject>
#include <QString>

class QWidget;

// Checks GitHub Releases for a newer mihonQT version. The lightweight half of
// an auto-updater: it reports and links to the release page instead of
// downloading and replacing binaries.
class UpdateChecker : public QObject
{
    Q_OBJECT
public:
    // silent=true: report only when a newer release exists (startup check);
    // silent=false: also confirm "up to date" and surface network errors.
    static void checkForUpdates(QWidget *parent, bool silent);

    // True when `release` (a tag like "v0.5.0-beta") is newer than `current`
    // (AppVersion::VERSION): by major.minor.patch first and then by semver
    // prerelease order, where a release outranks any prerelease of the same
    // numbers. A release build is never moved onto a prerelease.
    static bool isNewerVersion(const QString& current, const QString& release);

private:
    explicit UpdateChecker(QObject *parent = nullptr);
};

#endif // UPDATECHECKER_H
