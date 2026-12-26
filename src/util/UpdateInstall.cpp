#include "UpdateInstall.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryFile>

#include <cstdio> // rename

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

// Wraps `text` in the quotes /bin/sh reads back as exactly `text`, whatever it
// contains: paths with spaces, brackets or quotes of their own.
QString shellQuote(const QString &text)
{
    QString quoted;
    quoted.reserve(text.size() + 2);
    quoted += '\'';
    for (const QChar character : text) {
        if (character == '\'')
            quoted += "'\\''"; // close the quote, an escaped quote, open again
        else
            quoted += character;
    }
    quoted += '\'';
    return quoted;
}

// Writes `lines` to a script and starts it with /bin/sh, detached from this
// process: it outlives the app. The script waits for process `pid` to exit,
// runs the lines, and takes itself away first.
bool startAfterExit(qint64 pid, const QStringList &lines, QString *error)
{
    QTemporaryFile script;
    script.setAutoRemove(false); // the script removes itself when it has run
    if (!script.open()) {
        *error = QCoreApplication::translate("UpdateInstall",
                    "The update could not be handed over: no temporary file could be written.");
        return false;
    }
    QString text = "#!/bin/sh\n"
                   "# Wait for the app to exit: nothing it runs from may be touched before that.\n"
                   "while kill -0 " + QString::number(pid) + " 2>/dev/null; do sleep 0.2; done\n"
                   "rm -f \"$0\"\n";
    for (const QString &line : lines)
        text += line + '\n';
    script.write(text.toUtf8());
    script.close();

    QProcess helper;
    helper.setProgram(QStringLiteral("/bin/sh"));
    helper.setArguments({script.fileName()});
    helper.setStandardInputFile(QProcess::nullDevice());
    helper.setStandardOutputFile(QProcess::nullDevice());
    helper.setStandardErrorFile(QProcess::nullDevice());
    if (!helper.startDetached()) {
        *error = QCoreApplication::translate("UpdateInstall",
                    "The new version is in place, but could not be started on its own: %1")
                     .arg(helper.errorString());
        QFile::remove(script.fileName());
        return false;
    }
    return true;
}

// The first app bundle in `folder`, or up to `depth` folders deeper. A release
// zip keeps MihonQT.app at its root; the ones made before v0.7.0 kept it in
// a "build" folder.
QString findBundle(const QString &folder, int depth)
{
    const QDir dir(folder);
    for (const QFileInfo &entry : dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden)) {
        if (entry.fileName().endsWith(".app"))
            return entry.absoluteFilePath();
        if (depth > 0) {
            const QString deeper = findBundle(entry.absoluteFilePath(), depth - 1);
            if (!deeper.isEmpty())
                return deeper;
        }
    }
    return QString();
}

// Copies `file` next to `target`, under a name nothing else uses. What is put
// in place later is then a rename on the same volume, and a copy that fails —
// out of room, no permission — fails before anything of the old installation
// moves.
QString stageFile(const QString &file, const QString &target, QString *error)
{
    const QString staged = target + ".new";
    QFile::remove(staged); // left behind by an earlier attempt
    if (!QFile::copy(file, staged)) {
        *error = QCoreApplication::translate("UpdateInstall",
                    "The new version could not be copied next to the running one.");
        return QString();
    }
    if (!QFile::setPermissions(staged, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner
                                           | QFile::ReadGroup | QFile::ExeGroup
                                           | QFile::ReadOther | QFile::ExeOther)) {
        QFile::remove(staged);
        *error = QCoreApplication::translate("UpdateInstall",
                    "The new version could not be made runnable.");
        return QString();
    }
    return staged;
}

// Unpacks the release zip `file` into a folder beside `bundle`, and returns
// the app bundle inside it, under the name the running bundle has.
QString stageBundle(const QString &file, const QString &bundle, qint64 pid, QString *error)
{
    const QFileInfo running(bundle);
    const QString folder = running.dir().filePath(".mihonqt-update-" + QString::number(pid));
    QDir(folder).removeRecursively(); // left behind by an earlier attempt
    if (!QDir().mkpath(folder)) {
        *error = QCoreApplication::translate("UpdateInstall",
                    "The new version could not be unpacked next to the running one.");
        return QString();
    }

    QProcess ditto;
    ditto.start(QStringLiteral("ditto"), {QStringLiteral("-x"), QStringLiteral("-k"), file, folder});
    if (!ditto.waitForFinished(10 * 60 * 1000) || ditto.exitStatus() != QProcess::NormalExit
        || ditto.exitCode() != 0) {
        ditto.kill();
        ditto.waitForFinished();
        *error = QCoreApplication::translate("UpdateInstall",
                    "The downloaded archive could not be unpacked.");
        QDir(folder).removeRecursively();
        return QString();
    }

    const QString found = findBundle(folder, 1);
    if (found.isEmpty()) {
        *error = QCoreApplication::translate("UpdateInstall",
                    "The downloaded archive holds no app bundle.");
        QDir(folder).removeRecursively();
        return QString();
    }
    // The new bundle moves to the top of the staging folder under the running
    // one's name — wherever the zip kept it, whatever it calls it — so what is
    // put in place is one known path, and shortcuts and file associations keep
    // pointing at it.
    const QString staged = QDir(folder).filePath(running.fileName());
    if (QDir::cleanPath(found) != QDir::cleanPath(staged) && !QDir().rename(found, staged)) {
        *error = QCoreApplication::translate("UpdateInstall",
                    "The downloaded app bundle could not be moved into place.");
        QDir(folder).removeRecursively();
        return QString();
    }
    return staged;
}

// Moves `staged`, which sits next to `target`, into `target`'s place. A file
// replaces the old one with a single rename, so the installation is never
// without it. A folder — an app bundle — cannot be renamed over another
// folder: the old one is moved aside first, to `aside`, and moved back if the
// new one cannot go in.
bool putInPlace(const QString &staged, const QString &target, const QString &aside, QString *error)
{
    if (QFileInfo(target).isDir()) {
        if (!QDir().rename(target, aside)) {
            *error = QCoreApplication::translate("UpdateInstall",
                    "The running app could not be moved aside.");
            return false;
        }
        if (!QDir().rename(staged, target)) {
            QDir().rename(aside, target);
            *error = QCoreApplication::translate("UpdateInstall",
                    "The new version could not be moved into place.");
            return false;
        }
        return true;
    }
    // QFile::rename refuses to replace a file that exists. rename(2) replaces
    // it, in one step that leaves no moment without a file in its place.
#ifdef Q_OS_UNIX
    const QByteArray from = QFile::encodeName(staged);
    const QByteArray to = QFile::encodeName(target);
    if (::rename(from.constData(), to.constData()) != 0) {
#else
    QFile::remove(target);
    if (!QFile::rename(staged, target)) {
#endif
        *error = QCoreApplication::translate("UpdateInstall",
                    "The new version could not be moved into place.");
        return false;
    }
    return true;
}

// What is left to do once the app has exited, and the app bundle it ran from
// has been moved to `aside`.
QStringList bundleFollowUp(const QString &aside, const QString &stagingFolder, const QString &bundle)
{
    return {QStringLiteral("rm -rf ") + shellQuote(aside),
            QStringLiteral("rm -rf ") + shellQuote(stagingFolder),
            QStringLiteral("open ") + shellQuote(bundle)};
}

// What is left to do once the app has exited, for an AppImage that has already
// been put in place. The runtime of the AppImage that is still running has put
// its own mount into the environment; the next AppImage has to mount its own,
// so those variables are dropped. LD_LIBRARY_PATH is restored to what the
// runtime saved of it.
QStringList appImageFollowUp(const QString &appImage, const QStringList &arguments)
{
    QStringList lines;
    lines << QStringLiteral("unset APPIMAGE APPDIR OWD ARGV0 LD_PRELOAD PYTHONPATH PERLLIB GEM_PATH "
                            "GEM_HOME QT_PLUGIN_PATH QT_QPA_PLATFORM_PLUGIN_PATH XDG_DATA_DIRS");
    lines << QStringLiteral("if [ -n \"$LD_LIBRARY_PATH_ORIG\" ]; then LD_LIBRARY_PATH=\"$LD_LIBRARY_PATH_ORIG\"; "
                            "else unset LD_LIBRARY_PATH; fi");
    QString start = QStringLiteral("exec ") + shellQuote(appImage);
    for (const QString &argument : arguments)
        start += " " + shellQuote(argument);
    lines << start;
    return lines;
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

QString manualUpdateMessage()
{
    return QCoreApplication::translate("UpdateInstall",
        "This copy of MihonQT is updated from the releases page.");
}

bool installAt(InstallMethod method, const QString &target, const QString &file, qint64 pid, QString *error)
{
    if (method == InstallMethod::Manual) {
        *error = manualUpdateMessage();
        return false;
    }
    if (!QFileInfo::exists(file)) {
        *error = QCoreApplication::translate("UpdateInstall",
                    "The downloaded file is no longer there. Check for updates again.");
        return false;
    }

    if (method == InstallMethod::Installer) {
        // The installer does the waiting itself. Told to close applications, it
        // ends this one when it needs the old files, and — asked with
        // /RELAUNCH=1 — starts the new version when it is done.
        if (QProcess::startDetached(file, installerArguments(), QFileInfo(file).absolutePath()))
            return true;
        *error = QCoreApplication::translate("UpdateInstall",
                    "The installer could not be started.");
        return false;
    }

    if (target.isEmpty()) {
        *error = manualUpdateMessage();
        return false;
    }

    if (method == InstallMethod::AppImage) {
        const QString staged = stageFile(file, target, error);
        if (staged.isEmpty())
            return false;
        if (!putInPlace(staged, target, QString(), error)) {
            QFile::remove(staged);
            return false;
        }
        QFile::remove(file); // the cache copy: its contents are in place now
        // A running AppImage keeps running from the file it started from, even
        // though that file has been replaced; only the start of the new one
        // has to wait.
        return startAfterExit(pid, appImageFollowUp(target, QCoreApplication::arguments().mid(1)), error);
    }

    // AppBundle
    const QString staged = stageBundle(file, target, pid, error);
    if (staged.isEmpty())
        return false;
    // A dot-name, so the old bundle does not show up beside the new one for
    // the moment between the swap and the app's exit.
    const QString aside = QFileInfo(target).dir().filePath(".mihonqt-old-" + QString::number(pid));
    if (!putInPlace(staged, target, aside, error)) {
        QDir(QFileInfo(staged).absolutePath()).removeRecursively();
        return false;
    }
    // The bundle that was moved aside is the one this process still runs from:
    // it is removed, and the new one started, once the process has exited.
    return startAfterExit(pid, bundleFollowUp(aside, QFileInfo(staged).absolutePath(), target), error);
}

bool install(InstallMethod method, const QString &file, qint64 pid, QString *error)
{
    // Where this installation's files are. The installer needs no such path:
    // it knows from its own uninstall entry.
    QString target;
    if (method == InstallMethod::AppBundle)
        target = QDir::cleanPath(QCoreApplication::applicationDirPath() + "/../..");
    else if (method == InstallMethod::AppImage)
        target = appImageFile();
    return installAt(method, target, file, pid, error);
}

} // namespace UpdateInstall
