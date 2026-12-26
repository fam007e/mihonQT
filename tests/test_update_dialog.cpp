// Unit tests for UpdateDialog: what the user is told and what the buttons do,
// while a release server on 127.0.0.1 plays GitHub.
#include <QApplication>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>
#include <QNetworkProxy>
#include <QNetworkProxyFactory>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include "AppVersion.h"
#include "ReleaseServer.h"
#include "config/PreferenceManager.h"
#include "ui/UpdateDialog.h"
#include "util/UpdateService.h"

using InstallMethod = UpdateInstall::InstallMethod;
using namespace ReleaseFixtures;

namespace {

constexpr const char *kLastCheckPref = "updater/last_check_ms";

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

template <typename T>
T *shown()
{
    for (QWidget *widget : QApplication::topLevelWidgets()) {
        auto *wanted = qobject_cast<T *>(widget);
        if (wanted && widget->isVisible())
            return wanted;
    }
    return nullptr;
}

// Closes whatever an earlier test left open.
void dismissAll()
{
    for (QWidget *widget : QApplication::topLevelWidgets()) {
        if (qobject_cast<UpdateDialog *>(widget) || qobject_cast<QMessageBox *>(widget))
            widget->close();
    }
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

QString labelText(QWidget *dialog, const char *objectName)
{
    QLabel *label = dialog->findChild<QLabel *>(QLatin1StringView(objectName));
    return label ? label->text() : QString();
}

QPushButton *button(QWidget *dialog, const QString &text)
{
    for (QPushButton *candidate : dialog->findChildren<QPushButton *>()) {
        if (candidate->text() == text && candidate->isVisible())
            return candidate;
    }
    return nullptr;
}

// An environment variable put back when the object goes away: to its old
// value, or removed when it had none.
class ScopedVariable
{
public:
    ScopedVariable(const char *name, const QByteArray &value)
        : m_name(name), m_wasSet(qEnvironmentVariableIsSet(name)), m_before(qgetenv(name))
    {
        qputenv(name, value);
    }

    explicit ScopedVariable(const char *name)
        : m_name(name), m_wasSet(qEnvironmentVariableIsSet(name)), m_before(qgetenv(name))
    {
        qunsetenv(name);
    }

    ~ScopedVariable()
    {
        if (m_wasSet)
            qputenv(m_name, m_before);
        else
            qunsetenv(m_name);
    }

    ScopedVariable(const ScopedVariable &) = delete;
    ScopedVariable &operator=(const ScopedVariable &) = delete;

private:
    const char *m_name;
    bool m_wasSet;
    QByteArray m_before;
};

// Closes every message box a moment after it appears, and remembers what the
// last one said. A message box waits inside a nested event loop, so a test
// cannot answer it from its own code: it has to be answered from a timer.
class MessageAnswerer : public QTimer
{
public:
    QString lastText;

    MessageAnswerer()
    {
        QObject::connect(this, &QTimer::timeout, this, [this]() {
            if (QMessageBox *box = shown<QMessageBox>()) {
                lastText = box->text();
                box->close();
            }
        });
        start(100);
    }
};

} // namespace

// Catches "Release notes" and "Open releases page" in place of a browser.
class UrlCatcher : public QObject
{
    Q_OBJECT

public:
    QUrl opened;

public slots:
    void open(const QUrl &url) { opened = url; }
};

class TestUpdateDialog : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QNetworkProxyFactory::setUseSystemConfiguration(false);
        QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
    }

    void init()
    {
        PreferenceManager::instance().setValue(kLastCheckPref, 0);
        dismissAll();
    }

#ifndef Q_OS_WIN
    // What an AppImage install is offered; the Windows install method is
    // read from the registry, which only a real installer writes.
    void offersTheDownloadOfANewerRelease();
    void downloadsOnRequestAndInstallsOnRequest();
    void reportsADownloadThatDidNotVerify();

    // Only with MIHONQT_SNAPSHOT_DIR set: leaves pictures of the dialog there,
    // to look at by eye.
    void leavesPicturesWhenAsked();
#endif

    void staysQuietAtStartupWhenThereIsNothingNew();
    void saysSoWhenAskedAndThereIsNothingNew();
    void reportsAFailedCheckOnlyWhenAsked();
    void sendsACopyUpdatedByHandToTheReleasesPage();
};

#ifndef Q_OS_WIN
void TestUpdateDialog::offersTheDownloadOfANewerRelease()
{
    ReleaseServer server;
    ScopedVariable appImage("APPIMAGE", "/nowhere/MihonQT.AppImage"); // an AppImage install, wherever this runs
    serveRelease(server, "v99.0.0", InstallMethod::AppImage, payload(32));

    UpdateDialog::checkForUpdates(nullptr, /*silent=*/false);

    QTRY_VERIFY(shown<UpdateDialog>() != nullptr);
    UpdateDialog *dialog = shown<UpdateDialog>();
    QCOMPARE(labelText(dialog, "updateTitle"), QStringLiteral("Update available"));
    QVERIFY(labelText(dialog, "updateDetail").contains("v99.0.0"));
    QVERIFY(button(dialog, "Download update") != nullptr);
    QVERIFY(button(dialog, "Release notes") != nullptr);
    QVERIFY(button(dialog, "Later") != nullptr);
    QVERIFY(button(dialog, "Open releases page") == nullptr);
}

void TestUpdateDialog::downloadsOnRequestAndInstallsOnRequest()
{
    QTemporaryDir home;
    const QString running = home.filePath("MihonQT.AppImage");
    const QByteArray oldVersion = "#!/bin/sh\necho old\nexit 0\n";
    const QByteArray newVersion = "#!/bin/sh\necho new\nexit 0\n";
    QVERIFY(writeFile(running, oldVersion));
    ScopedVariable appImage("APPIMAGE", QFile::encodeName(running));

    ReleaseServer server;
    serveRelease(server, "v99.0.0", InstallMethod::AppImage, newVersion);

    UpdateDialog::checkForUpdates(nullptr, /*silent=*/false);
    QTRY_VERIFY(shown<UpdateDialog>() != nullptr);
    UpdateDialog *dialog = shown<UpdateDialog>();
    button(dialog, "Download update")->click();

    QTRY_VERIFY(button(dialog, "Install and restart") != nullptr);
    QCOMPARE(labelText(dialog, "updateTitle"), QStringLiteral("Ready to install"));
    // Downloading changes nothing of the running version.
    QCOMPARE(readFile(running), oldVersion);

    button(dialog, "Install and restart")->click();

    // The new version is in place, and the app was asked to quit, which
    // closed the dialog. In this test the app has no event loop to quit, so
    // only the dialog's own closing can be seen.
    QCOMPARE(readFile(running), newVersion);
    QVERIFY(!dialog->isVisible());
}

void TestUpdateDialog::reportsADownloadThatDidNotVerify()
{
    ReleaseServer server;
    ScopedVariable appImage("APPIMAGE", "/nowhere/MihonQT.AppImage");
    serveRelease(server, "v99.0.0", InstallMethod::AppImage, payload(64));
    server.files.insert("/download/v99.0.0/SHA256SUMS",
                        checksumLine("MihonQT-linux-x86_64.AppImage", payload(65)));

    UpdateDialog::checkForUpdates(nullptr, /*silent=*/false);
    QTRY_VERIFY(shown<UpdateDialog>() != nullptr);
    UpdateDialog *dialog = shown<UpdateDialog>();
    button(dialog, "Download update")->click();

    QTRY_COMPARE(labelText(dialog, "updateTitle"), QStringLiteral("Update failed"));
    QVERIFY(labelText(dialog, "updateStatus").contains("checksum"));
    QVERIFY(button(dialog, "Try again") != nullptr);

    // Trying again goes through the same download.
    button(dialog, "Try again")->click();
    QCOMPARE(labelText(dialog, "updateTitle"), QStringLiteral("Downloading update"));
    QTRY_COMPARE(labelText(dialog, "updateTitle"), QStringLiteral("Update failed"));
}

void TestUpdateDialog::leavesPicturesWhenAsked()
{
    const QString dir = qEnvironmentVariable("MIHONQT_SNAPSHOT_DIR");
    if (dir.isEmpty())
        QSKIP("set MIHONQT_SNAPSHOT_DIR to get pictures of the dialog");

    ReleaseServer server;
    ScopedVariable appImage("APPIMAGE", "/nowhere/MihonQT.AppImage");
    serveRelease(server, "v99.0.0", InstallMethod::AppImage, payload(64));
    server.files.insert("/download/v99.0.0/SHA256SUMS",
                        checksumLine("MihonQT-linux-x86_64.AppImage", payload(65)));

    UpdateDialog::checkForUpdates(nullptr, /*silent=*/false);
    QTRY_VERIFY(shown<UpdateDialog>() != nullptr);
    UpdateDialog *dialog = shown<UpdateDialog>();
    QVERIFY(dialog->grab().save(dir + "/update-available.png"));

    button(dialog, "Download update")->click();
    QTRY_COMPARE(labelText(dialog, "updateTitle"), QStringLiteral("Update failed"));
    QVERIFY(dialog->grab().save(dir + "/update-failed.png"));
}
#endif

void TestUpdateDialog::staysQuietAtStartupWhenThereIsNothingNew()
{
    ReleaseServer server;
    serveRelease(server, QString("v") + QString::fromLatin1(AppVersion::VERSION),
                 InstallMethod::AppImage, payload(32));

    UpdateDialog::checkForUpdates(nullptr, /*silent=*/true);

    // The check ran to its end — it counts as done for today — and said nothing.
    QTRY_VERIFY(PreferenceManager::instance().value(kLastCheckPref).toLongLong() > 0);
    QTest::qWait(200);
    QVERIFY(shown<UpdateDialog>() == nullptr);
    QVERIFY(shown<QMessageBox>() == nullptr);
}

void TestUpdateDialog::saysSoWhenAskedAndThereIsNothingNew()
{
    ReleaseServer server;
    serveRelease(server, QString("v") + QString::fromLatin1(AppVersion::VERSION),
                 InstallMethod::AppImage, payload(32));
    MessageAnswerer answerer;

    UpdateDialog::checkForUpdates(nullptr, /*silent=*/false);

    QTRY_VERIFY(!answerer.lastText.isEmpty());
    QVERIFY(answerer.lastText.contains("latest version"));
    QVERIFY(shown<UpdateDialog>() == nullptr);
}

void TestUpdateDialog::reportsAFailedCheckOnlyWhenAsked()
{
    // Nothing listens on port 1.
    UpdateService::setEndpoints("http://127.0.0.1:1/releases/latest", "http://127.0.0.1:1/download");
    MessageAnswerer answerer;

    UpdateDialog::checkForUpdates(nullptr, /*silent=*/true);
    // Refusing a connection can take a few seconds on some platforms.
    QTest::qWait(3000);
    QVERIFY(answerer.lastText.isEmpty());

    UpdateDialog::checkForUpdates(nullptr, /*silent=*/false);
    QTRY_VERIFY_WITH_TIMEOUT(!answerer.lastText.isEmpty(), 30000);
    QVERIFY(answerer.lastText.contains("Could not check for updates"));
    QVERIFY(shown<UpdateDialog>() == nullptr);
}

void TestUpdateDialog::sendsACopyUpdatedByHandToTheReleasesPage()
{
    // No AppImage, no bundle, no installer: a copy that is updated by hand.
    ScopedVariable noAppImage("APPIMAGE");
    ReleaseServer server;
    serveRelease(server, "v99.0.0", InstallMethod::Installer, payload(32));
    UrlCatcher catcher;
    QDesktopServices::setUrlHandler(QStringLiteral("https"), &catcher, "open");

    UpdateDialog::checkForUpdates(nullptr, /*silent=*/true);

    QTRY_VERIFY(shown<UpdateDialog>() != nullptr);
    UpdateDialog *dialog = shown<UpdateDialog>();
    QCOMPARE(labelText(dialog, "updateTitle"), QStringLiteral("Update available"));
    QVERIFY(labelText(dialog, "updateDetail").contains("releases page"));
    QVERIFY(button(dialog, "Download update") == nullptr);
    QVERIFY(button(dialog, "Open releases page") != nullptr);

    button(dialog, "Open releases page")->click();
    QTRY_COMPARE(catcher.opened, QUrl("https://example.test/releases/v99.0.0"));

    QDesktopServices::unsetUrlHandler(QStringLiteral("https"));
}

int main(int argc, char *argv[])
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    // Never the developer's real settings or download cache.
    QTemporaryDir settingsDir;
    QTemporaryDir cacheDir;
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, settingsDir.path());
    qputenv("XDG_CACHE_HOME", QFile::encodeName(cacheDir.path()));

    QApplication app(argc, argv);
    TestUpdateDialog test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_update_dialog.moc"
