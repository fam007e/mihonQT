// Unit tests for UpdateInstall: how the updater decides which kind of
// installation it runs in, which file that installation is updated with, and
// how that file takes the place of the running one.
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

#include "util/UpdateInstall.h"

#ifdef Q_OS_UNIX
#include <unistd.h> // geteuid: what a test may do depends on who runs it
#endif

using UpdateInstall::InstallMethod;

namespace {

bool writeFile(const QString &path, const QByteArray &text)
{
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(text) == text.size();
}

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// Everything in `folder`, hidden entries included.
QStringList entries(const QString &folder)
{
    return QDir(folder).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDir::Name);
}

#ifdef Q_OS_UNIX
// Permissions put back when the test that narrowed them ends, so the
// temporary folder can still be removed whatever the test's outcome.
class ScopedPermissions
{
public:
    ScopedPermissions(const QString &path, QFile::Permissions whileRunning)
        : m_path(path), m_before(QFile::permissions(path))
    {
        QFile::setPermissions(path, whileRunning);
    }
    ~ScopedPermissions() { QFile::setPermissions(m_path, m_before); }

private:
    QString m_path;
    QFile::Permissions m_before;
};

// A process that stands in for the running app: it runs until the test ends it.
class StandInApp
{
public:
    StandInApp()
    {
        m_process.start("sleep", {"60"});
        m_process.waitForStarted();
    }
    ~StandInApp() { exit(); }

    qint64 pid() const { return m_process.processId(); }

    void exit()
    {
        m_process.terminate();
        m_process.waitForFinished();
    }

private:
    QProcess m_process;
};
#endif

#ifdef Q_OS_LINUX
// An environment variable put back when the test that changed it ends.
class ScopedVariable
{
public:
    ScopedVariable(const char *name, const QByteArray &value)
        : m_name(name), m_wasSet(qEnvironmentVariableIsSet(name)), m_before(qgetenv(name))
    {
        qputenv(name, value);
    }
    ~ScopedVariable()
    {
        if (m_wasSet)
            qputenv(m_name, m_before);
        else
            qunsetenv(m_name);
    }

private:
    const char *m_name;
    bool m_wasSet;
    QByteArray m_before;
};
#endif

#ifdef Q_OS_MAC
// Runs ditto with `arguments` and reports whether it succeeded.
bool ditto(const QStringList &arguments)
{
    QProcess process;
    process.start("ditto", arguments);
    process.waitForFinished(60000);
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}
#endif

} // namespace

class TestUpdateInstall : public QObject
{
    Q_OBJECT

private slots:
    void theInstallerOwnsTheFolderItInstalledTo();
    void anAppBundleIsRecognisedByItsExecutablePath();
    void eachInstallMethodUpdatesFromItsOwnAsset();
    void theInstallerIsAskedForASilentRelaunch();

    void aManualCopyIsLeftToTheReleasesPage();
    void nothingIsInstalledFromAFileThatIsNotThere();

#ifdef Q_OS_LINUX
    void replacesTheRunningAppImageOnceItHasExited();
    void nothingChangesWhenTheNewVersionCannotBePutNextToTheRunningOne();
#endif

#ifdef Q_OS_MAC
    void replacesTheRunningBundleOnceItHasExited();
    void acceptsAReleaseZipWithTheBundleInsideAFolder();
    void nothingChangesWhenTheNewBundleCannotBeUnpackedBesideTheRunningOne();
#endif
};

void TestUpdateInstall::theInstallerOwnsTheFolderItInstalledTo()
{
    // Inno writes the install folder with a trailing backslash; the app
    // reports its own folder with forward slashes and none.
    QVERIFY(UpdateInstall::installerOwnsDir(
        "C:\\Users\\me\\AppData\\Local\\Programs\\MihonQT\\",
        "C:/Users/me/AppData/Local/Programs/MihonQT"));
    // Case never matters for a Windows folder name.
    QVERIFY(UpdateInstall::installerOwnsDir("C:/Programs/mihonqt", "C:/Programs/MihonQT"));

    // No uninstall entry (value missing) or some other copy: not the installer's.
    QVERIFY(!UpdateInstall::installerOwnsDir("", "C:/Programs/MihonQT"));
    QVERIFY(!UpdateInstall::installerOwnsDir("C:/Programs/MihonQT", "D:/Portable/MihonQT"));
}

void TestUpdateInstall::anAppBundleIsRecognisedByItsExecutablePath()
{
    QVERIFY(UpdateInstall::isBundleExecutablePath("/Applications/MihonQT.app/Contents/MacOS"));
    QVERIFY(UpdateInstall::isBundleExecutablePath("/opt/MihonQT.app/Contents/MacOS/"));
    // A bare binary (the zip's other layout, a Homebrew-style install) is not.
    QVERIFY(!UpdateInstall::isBundleExecutablePath("/usr/local/bin"));
}

void TestUpdateInstall::eachInstallMethodUpdatesFromItsOwnAsset()
{
    QCOMPARE(UpdateInstall::assetNameFor(InstallMethod::Installer, "v0.7.0-alpha"),
             QString("MihonQT-Setup-v0.7.0-alpha.exe"));
    QCOMPARE(UpdateInstall::assetNameFor(InstallMethod::AppBundle, "v0.7.0-alpha"),
             QString("MihonQT-macos-v0.7.0-alpha.zip"));
    QCOMPARE(UpdateInstall::assetNameFor(InstallMethod::AppImage, "v0.7.0-alpha"),
             QString("MihonQT-linux-x86_64.AppImage"));
    // A package-manager install has no single file to fetch.
    QVERIFY(UpdateInstall::assetNameFor(InstallMethod::Manual, "v0.7.0-alpha").isEmpty());
}

void TestUpdateInstall::theInstallerIsAskedForASilentRelaunch()
{
    const QStringList arguments = UpdateInstall::installerArguments();
    QVERIFY(arguments.contains("/SILENT"));
    QVERIFY(arguments.contains("/CLOSEAPPLICATIONS"));
    QVERIFY(arguments.contains("/RELAUNCH=1"));
    // The installer must never need the user's answer.
    QVERIFY(arguments.contains("/SUPPRESSMSGBOXES"));
    QVERIFY(!arguments.contains("/VERYSILENT")); // the progress window stays visible
}

void TestUpdateInstall::aManualCopyIsLeftToTheReleasesPage()
{
    QTemporaryDir home;
    const QString download = home.filePath("MihonQT-Setup-v99.0.0.exe");
    QVERIFY(writeFile(download, "not really an installer"));

    QString error;
    QVERIFY(!UpdateInstall::installAt(InstallMethod::Manual, home.filePath("bin"), download, 1, &error));
    QVERIFY(!error.isEmpty());
    // Nothing was started and nothing was moved.
    QCOMPARE(readFile(download), QByteArray("not really an installer"));
    QCOMPARE(entries(home.path()), QStringList{"MihonQT-Setup-v99.0.0.exe"});
}

void TestUpdateInstall::nothingIsInstalledFromAFileThatIsNotThere()
{
    QTemporaryDir home;
    QString error;
    QVERIFY(!UpdateInstall::installAt(InstallMethod::AppImage, home.filePath("MihonQT.AppImage"),
                                      home.filePath("nowhere/AppImage"), 1, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(entries(home.path()).isEmpty());
}

#ifdef Q_OS_LINUX
void TestUpdateInstall::replacesTheRunningAppImageOnceItHasExited()
{
    QTemporaryDir home;
    const QString running = home.filePath("bin/MihonQT.AppImage");
    const QString download = home.filePath("cache/v99.0.0/MihonQT-linux-x86_64.AppImage");
    const QString report = home.filePath("relaunched.txt");

    // The running AppImage stands in as a script that does nothing. The new
    // one writes down, in one go, what it was started with.
    QVERIFY(writeFile(running, "#!/bin/sh\nexit 0\n"));
    const QString script =
        "#!/bin/sh\n"
        "{ echo \"APPIMAGE=[$APPIMAGE]\"; echo \"LD_LIBRARY_PATH=[$LD_LIBRARY_PATH]\"; "
        "echo \"ARG=[$1]\"; echo \"HOME=[$HOME]\"; } > '" + report + ".part'\n"
        "mv '" + report + ".part' '" + report + "'\n";
    QVERIFY(writeFile(download, script.toUtf8()));

    // What the runtime of the running AppImage leaves in the environment.
    ScopedVariable appimage("APPIMAGE", "/tmp/.mount_abc123");
    ScopedVariable appdir("APPDIR", "/tmp/.mount_abc123");
    ScopedVariable libraries("LD_LIBRARY_PATH", "/tmp/.mount_abc123/usr/lib");
    ScopedVariable savedLibraries("LD_LIBRARY_PATH_ORIG", "/usr/local/lib");

    StandInApp app;
    QString error;
    QVERIFY2(UpdateInstall::installAt(InstallMethod::AppImage, running, download, app.pid(), &error),
             qPrintable(error));

    // The file is in place at once, and runnable; the copy in the cache is gone.
    QVERIFY(readFile(running).contains("APPIMAGE="));
    QVERIFY(QFileInfo(running).isExecutable());
    QVERIFY(!QFileInfo::exists(download));
    QVERIFY(!QFileInfo::exists(running + ".new"));
    // The new version does not start while the old one runs.
    QVERIFY(!QFileInfo::exists(report));

    app.exit();

    QTRY_VERIFY(QFileInfo::exists(report));
    const QByteArray lines = readFile(report);
    // Started without the mount of the AppImage that ran before, and with
    // the library path it had before that one changed it.
    QVERIFY(lines.contains("APPIMAGE=[]\n"));
    QVERIFY(lines.contains("LD_LIBRARY_PATH=[/usr/local/lib]\n"));
    QVERIFY(!lines.contains(QByteArray("HOME=[]")));
    // And with the arguments the app had been given.
    const QString firstArgument = QCoreApplication::arguments().value(1);
    QVERIFY(lines.contains("ARG=[" + firstArgument.toUtf8() + "]\n"));
}

void TestUpdateInstall::nothingChangesWhenTheNewVersionCannotBePutNextToTheRunningOne()
{
    if (::geteuid() == 0)
        QSKIP("root can write into any folder");
    QTemporaryDir home;
    const QString folder = home.filePath("bin");
    const QString running = folder + "/MihonQT.AppImage";
    const QString download = home.filePath("cache/MihonQT-linux-x86_64.AppImage");
    const QByteArray oldVersion = "#!/bin/sh\necho old\n";
    QVERIFY(writeFile(running, oldVersion));
    QVERIFY(writeFile(download, "#!/bin/sh\necho new\n"));

    // A folder the app's user may look into but not change.
    ScopedPermissions locked(folder, QFile::ReadOwner | QFile::ExeOwner);
    QString error;
    QVERIFY(!UpdateInstall::installAt(InstallMethod::AppImage, running, download, 1, &error));
    QVERIFY(!error.isEmpty());

    // The running version and the download are both still what they were.
    QCOMPARE(readFile(running), oldVersion);
    QVERIFY(QFile::exists(download));
}
#endif

#ifdef Q_OS_MAC
void TestUpdateInstall::replacesTheRunningBundleOnceItHasExited()
{
    QTemporaryDir home;
    const QString apps = home.filePath("Apps");
    const QString bundle = apps + "/MihonQT.app";
    const QString versionFile = bundle + "/Contents/Info.plist";
    QVERIFY(writeFile(versionFile, "old version\n"));
    QVERIFY(writeFile(bundle + "/Contents/MacOS/MihonQT", "old program\n"));

    // The release: the new bundle, zipped the way the release workflow zips it.
    const QString fresh = home.filePath("fresh/MihonQT.app");
    QVERIFY(writeFile(fresh + "/Contents/Info.plist", "new version\n"));
    const QString zip = home.filePath("MihonQT-macos-v99.0.0.zip");
    QVERIFY(ditto({"-c", "-k", "--keepParent", fresh, zip}));

    StandInApp app;
    QString error;
    QVERIFY2(UpdateInstall::installAt(InstallMethod::AppBundle, bundle, zip, app.pid(), &error),
             qPrintable(error));

    // The new bundle is in place at once, and whole: only the bundle was in
    // the zip, so nothing of the old one is left inside it. The old one waits
    // beside it, under a hidden name, until the app has exited — and so does
    // the folder the new one was unpacked into, empty now.
    QCOMPARE(readFile(versionFile), QByteArray("new version\n"));
    QVERIFY(!QFileInfo::exists(bundle + "/Contents/MacOS/MihonQT"));
    const QString pid = QString::number(app.pid());
    QStringList expected{".mihonqt-old-" + pid, ".mihonqt-update-" + pid, "MihonQT.app"};
    expected.sort();
    QStringList waiting = entries(apps);
    waiting.sort();
    QCOMPARE(waiting, expected);

    app.exit();

    // Only the new bundle is left. Starting it is the last thing the helper
    // does; for this bundle, which is not a real app, that step comes to nothing.
    QTRY_COMPARE(entries(apps), QStringList{"MihonQT.app"});
}

void TestUpdateInstall::acceptsAReleaseZipWithTheBundleInsideAFolder()
{
    QTemporaryDir home;
    const QString apps = home.filePath("Apps");
    const QString bundle = apps + "/MihonQT.app";
    QVERIFY(writeFile(bundle + "/Contents/Info.plist", "old version\n"));

    // Releases made before the zip was packed by hand keep the bundle in a
    // "build" folder.
    const QString fresh = home.filePath("fresh/build/MihonQT.app");
    QVERIFY(writeFile(fresh + "/Contents/Info.plist", "new version\n"));
    const QString zip = home.filePath("MihonQT-macos-v99.0.0.zip");
    QVERIFY(ditto({"-c", "-k", home.filePath("fresh"), zip}));

    StandInApp app;
    QString error;
    QVERIFY2(UpdateInstall::installAt(InstallMethod::AppBundle, bundle, zip, app.pid(), &error),
             qPrintable(error));
    QCOMPARE(readFile(bundle + "/Contents/Info.plist"), QByteArray("new version\n"));
}

void TestUpdateInstall::nothingChangesWhenTheNewBundleCannotBeUnpackedBesideTheRunningOne()
{
    if (::geteuid() == 0)
        QSKIP("root can write into any folder");
    QTemporaryDir home;
    const QString apps = home.filePath("Apps");
    const QString bundle = apps + "/MihonQT.app";
    QVERIFY(writeFile(bundle + "/Contents/Info.plist", "old version\n"));
    const QString fresh = home.filePath("fresh/MihonQT.app");
    QVERIFY(writeFile(fresh + "/Contents/Info.plist", "new version\n"));
    const QString zip = home.filePath("MihonQT-macos-v99.0.0.zip");
    QVERIFY(ditto({"-c", "-k", "--keepParent", fresh, zip}));

    // /Applications for a user who is not an administrator.
    ScopedPermissions locked(apps, QFile::ReadOwner | QFile::ExeOwner);
    StandInApp app;
    QString error;
    QVERIFY(!UpdateInstall::installAt(InstallMethod::AppBundle, bundle, zip, app.pid(), &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(readFile(bundle + "/Contents/Info.plist"), QByteArray("old version\n"));
}
#endif

QTEST_MAIN(TestUpdateInstall)

#include "test_update_install.moc"
