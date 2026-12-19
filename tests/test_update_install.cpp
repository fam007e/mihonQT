// Unit tests for UpdateInstall: how the updater decides which kind of
// installation it runs in, and which file that installation is updated with.
// Nothing here installs anything; see the apply tests further down.
#include <QTest>
#include <QObject>
#include <QCoreApplication>

#include "util/UpdateInstall.h"

using UpdateInstall::InstallMethod;

class TestUpdateInstall : public QObject
{
    Q_OBJECT

private slots:
    void theInstallerOwnsTheFolderItInstalledTo();
    void anAppBundleIsRecognisedByItsExecutablePath();
    void eachInstallMethodUpdatesFromItsOwnAsset();
    void theInstallerIsAskedForASilentRelaunch();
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

QTEST_MAIN(TestUpdateInstall)
#include "test_update_install.moc"
