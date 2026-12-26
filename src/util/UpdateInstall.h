#ifndef UPDATEINSTALL_H
#define UPDATEINSTALL_H

#include <QString>
#include <QStringList>

class QProcessEnvironment;

// How a copy of the app is replaced by a new one. Nothing here touches the
// network or a widget: given a verified file and the folder the app runs
// from, it knows what to do on each platform.
//
// The updater is split in four, by the question each part answers:
//   UpdateChecker   is the new release newer than this one?
//   UpdateService   fetch it and prove the download is intact
//   UpdateInstall   put it where the running app is
//   UpdateDialog    tell the user what is going on
namespace UpdateInstall {

// The format this copy of the app was installed in. It decides both which
// asset an update needs and how that asset is applied.
enum class InstallMethod {
    Installer,   // Windows: the per-user installer (packaging/windows/mihonqt.iss) owns this copy
    AppBundle,   // macOS: running inside MihonQT.app
    AppImage,    // Linux: running from an AppImage file
    Manual       // a package-manager or portable install: the releases page
};

InstallMethod installMethod();

// The decisions installMethod() makes, as plain functions, so a test can ask
// them without installing the app in four ways.
bool installerOwnsDir(const QString &installLocation, const QString &applicationDir);
bool isBundleExecutablePath(const QString &applicationDir);

// The AppImage file this process runs from, or empty when it is not one.
QString appImageFile();

// The one asset a release must offer to update `method`; empty when there is
// no such file (a Manual install has nothing to fetch).
QString assetNameFor(InstallMethod method, const QString &tag);

// What the installer is told when it is started by the updater.
QStringList installerArguments();

// What to tell the user whose copy of the app has no file to install: a
// package manager owns it, or it is a portable folder.
QString manualUpdateMessage();

// Applies `file`, the verified download for `method`, to this installation and
// arranges for the new version to be started. Nothing this process runs from
// is modified or removed while it runs: the new files are put in place first,
// and what must wait for the app's exit — removing the old files, starting the
// new version — is handed to a detached helper that waits for process `pid`.
// The caller quits the application as soon as this returns true, because the
// helper is already waiting. On false nothing has changed and `error` says why.
bool install(InstallMethod method, const QString &file, qint64 pid, QString *error);

// install() for an installation whose file, or app bundle, is at `target`.
// install() finds that path from the running process; a test passes it itself.
bool installAt(InstallMethod method, const QString &target, const QString &file, qint64 pid,
               QString *error);

} // namespace UpdateInstall

#endif // UPDATEINSTALL_H
