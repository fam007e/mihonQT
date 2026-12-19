#include "UpdateInstall.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

#ifdef Q_OS_WIN
#include <QSettings>
#endif

namespace UpdateInstall {
namespace {

// True for the same folder however each path is spelled: either separator,
// with or without a trailing slash, and — as on Windows — case-insensitively.
bool sameDirectory(QString a, QString b)
{
    // The registry spells paths with backslashes and the app with forward
    // slashes. QDir::cleanPath folds them together only on Windows, so do it
    // here: a backslash is never part of a Windows folder name.
    a.replace('\\', '/');
    b.replace('\\', '/');
    return !a.isEmpty() && !b.isEmpty()
           && QDir::cleanPath(a).compare(QDir::cleanPath(b), Qt::CaseInsensitive) == 0;
}

} // namespace

bool installerOwnsDir(const QString &installLocation, const QString &applicationDir)
{
    return sameDirectory(installLocation, applicationDir);
}

bool isBundleExecutablePath(const QString &applicationDir)
{
    return QDir::cleanPath(applicationDir).endsWith(".app/Contents/MacOS");
}

QString appImageFile()
{
    // The AppImage runtime exports the path of the file it is running from.
    const QString path = QString::fromLocal8Bit(qgetenv("APPIMAGE"));
    return path.isEmpty() ? QString() : QFileInfo(path).absoluteFilePath();
}

InstallMethod installMethod()
{
#ifdef Q_OS_WIN
    // The installer records where it installed the app in its uninstall
    // entry, under the fixed AppId from packaging/windows/mihonqt.iss. When
    // that is the folder we run from, the installer owns this copy — so the
    // installer is what should replace it. Anything else (a portable zip
    // unpacked somewhere) is updated by hand.
    QSettings uninstallEntry(
        R"(HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Uninstall\{0B2CC20A-E182-44EA-85DA-F9C243033A73}_is1)",
        QSettings::NativeFormat);
    if (installerOwnsDir(uninstallEntry.value("InstallLocation").toString(),
                         QCoreApplication::applicationDirPath()))
        return InstallMethod::Installer;
    return InstallMethod::Manual;
#else
    // On a Mac the executable sits at MihonQT.app/Contents/MacOS; the AppImage
    // runtime leaves APPIMAGE in the environment. Neither is true of a copy a
    // package manager installed, which is exactly why those stay Manual.
    if (isBundleExecutablePath(QCoreApplication::applicationDirPath()))
        return InstallMethod::AppBundle;
    if (!appImageFile().isEmpty())
        return InstallMethod::AppImage;
    return InstallMethod::Manual;
#endif
}

QString assetNameFor(InstallMethod method, const QString &tag)
{
    switch (method) {
    case InstallMethod::Installer:
        return "MihonQT-Setup-" + tag + ".exe";
    case InstallMethod::AppBundle:
        return "MihonQT-macos-" + tag + ".zip";
    case InstallMethod::AppImage:
        // The AppImage keeps its name across releases; each release is its own
        // download page, so the name only has to be unique within one.
        return QStringLiteral("MihonQT-linux-x86_64.AppImage");
    case InstallMethod::Manual:
        return QString();
    }
    return QString();
}

QStringList installerArguments()
{
    return {QStringLiteral("/SILENT"),            // no wizard, only a progress window
            QStringLiteral("/SUPPRESSMSGBOXES"),  // never stop to ask anything
            QStringLiteral("/NORESTART"),         // a reboot is never part of an app update
            QStringLiteral("/CLOSEAPPLICATIONS"), // close — this — app, which holds the old files
            QStringLiteral("/SP-"),                // skip "This will install…": it is already installed
            QStringLiteral("/RELAUNCH=1")};       // lets the [Run] entry start the new version
}

} // namespace UpdateInstall
