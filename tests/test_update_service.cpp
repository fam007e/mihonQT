// Unit tests for UpdateService: how the updater reads a release and proves a
// download intact. A miniature release server on 127.0.0.1 plays GitHub, so
// nothing here needs the network.
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QNetworkProxy>
#include <QNetworkProxyFactory>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "AppVersion.h"
#include "ReleaseServer.h"
#include "util/UpdateService.h"

using Stage = UpdateService::Stage;
using InstallMethod = UpdateInstall::InstallMethod;
using namespace ReleaseFixtures;

namespace {

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

class TestUpdateService : public QObject
{
    Q_OBJECT

    // Makes `service` act as an AppImage install that keeps downloads in `cache`.
    static void asAppImage(UpdateService &service, const QString &cache)
    {
        service.setInstallMethod(InstallMethod::AppImage);
        service.setCacheDirectory(cache);
    }

private slots:
    void initTestCase()
    {
        // A proxy configured on the desktop must not come between the test and
        // its own server.
        QNetworkProxyFactory::setUseSystemConfiguration(false);
        QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
    }

    void readsTheReleaseJson()
    {
        const ReleaseInfo release = UpdateService::parseRelease(releaseJson("v0.7.0-alpha", "a.zip", 42));
        QCOMPARE(release.tag, QString("v0.7.0-alpha"));
        QCOMPARE(release.pageUrl, QString("https://example.test/releases/v0.7.0-alpha"));
        QCOMPARE(release.assets.size(), 1);
        QCOMPARE(release.assets.first().name, QString("a.zip"));
        QCOMPARE(release.sizeOf("a.zip"), qint64(42));
        QCOMPARE(release.sizeOf("not-there.zip"), qint64(-1));

        // Not JSON, or JSON without a tag: there is no release to act on.
        QVERIFY(UpdateService::parseRelease("not json").tag.isEmpty());
        QVERIFY(UpdateService::parseRelease("{\"assets\": []}").tag.isEmpty());
    }

    void readsAChecksumFileByName()
    {
        const QHash<QString, QByteArray> hashes = UpdateService::parseChecksums(
            "094c8532836ce699b070f195ac97cb1526f653b99b0f6778fe1812354587c912  MihonQT-Setup-v0.6.0-alpha.exe\n"
            "70472DE93F77CB386327996FF0272531A24549091E1165D021360B391FE9FA06  MihonQT-linux-v0.6.0-alpha.tar.gz\n"
            "\n"
            "not a checksum line\n");
        QCOMPARE(hashes.size(), 2);
        QCOMPARE(hashes.value("MihonQT-Setup-v0.6.0-alpha.exe"),
                 QByteArray("094c8532836ce699b070f195ac97cb1526f653b99b0f6778fe1812354587c912"));
        QCOMPARE(hashes.value("MihonQT-linux-v0.6.0-alpha.tar.gz"),
                 QByteArray("70472de93f77cb386327996ff0272531a24549091e1165d021360b391fe9fa06"));
        QVERIFY(hashes.value("not-there.exe").isEmpty());
    }

    void buildsTheDownloadUrlFromTheTag()
    {
        UpdateService::setEndpoints("https://example.test/api/releases/latest",
                                    "https://example.test/download");
        QCOMPARE(UpdateService::downloadUrl("v0.7.0-alpha", "SHA256SUMS"),
                 QUrl("https://example.test/download/v0.7.0-alpha/SHA256SUMS"));
    }

    void findsANewerRelease()
    {
        ReleaseServer server;
        serveRelease(server, "v99.0.0", InstallMethod::AppImage, payload(32));

        UpdateService service;
        service.setInstallMethod(InstallMethod::AppImage);
        QSignalSpy finished(&service, &UpdateService::checkFinished);
        service.check();
        QCOMPARE(service.stage(), Stage::Checking);

        QTRY_COMPARE(service.stage(), Stage::Available);
        QCOMPARE(service.release().tag, QString("v99.0.0"));
        QCOMPARE(service.errorText(), QString());
        QCOMPARE(finished.size(), 1);
        QCOMPARE(finished.first().first().toBool(), true);
    }

    void hasNothingForTheRunningVersion()
    {
        ReleaseServer server;
        serveRelease(server, QString("v") + QString::fromLatin1(AppVersion::VERSION),
                     InstallMethod::AppImage, payload(32));

        UpdateService service;
        QSignalSpy finished(&service, &UpdateService::checkFinished);
        service.check();

        QTRY_COMPARE(service.stage(), Stage::UpToDate);
        QCOMPARE(finished.size(), 1);
        QCOMPARE(finished.first().first().toBool(), false);
    }

    void reportsAnUnreachableGitHub()
    {
        // Nothing listens on port 1.
        UpdateService::setEndpoints("http://127.0.0.1:1/releases/latest",
                                    "http://127.0.0.1:1/download");

        UpdateService service;
        QSignalSpy failed(&service, &UpdateService::failed);
        service.check();

        // Refusing a connection can take a few seconds on some platforms.
        QTRY_COMPARE_WITH_TIMEOUT(service.stage(), Stage::Failed, 30000);
        QCOMPARE(failed.size(), 1);
        QVERIFY(!service.errorText().isEmpty());
    }

    void hashesTheDownloadWhileItArrives()
    {
        ReleaseServer server;
        const QString assetPath = serveRelease(server, "v99.0.0", InstallMethod::AppImage, payload(400000));
        const QByteArray content = server.files.value(assetPath.toLatin1());

        QTemporaryDir cache;
        UpdateService service;
        asAppImage(service, cache.path());
        QSignalSpy progress(&service, &UpdateService::downloadProgress);
        QSignalSpy finished(&service, &UpdateService::downloadFinished);
        service.check();
        QTRY_COMPARE(service.stage(), Stage::Available);

        service.download();
        QCOMPARE(service.stage(), Stage::Downloading);

        QTRY_COMPARE(service.stage(), Stage::Ready);
        QCOMPARE(service.errorText(), QString());
        QCOMPARE(finished.size(), 1);
        QCOMPARE(service.downloadedFilePath(),
                 cache.path() + "/v99.0.0/MihonQT-linux-x86_64.AppImage");
        QCOMPARE(readFile(service.downloadedFilePath()), content);

        // The progress ended at the full size, and never claimed more.
        QVERIFY(progress.size() >= 2);
        for (const QList<QVariant> &report : progress) {
            const qint64 received = report.at(0).toLongLong();
            const qint64 total = report.at(1).toLongLong();
            QVERIFY(received <= total);
            QVERIFY(total == 0 || total == content.size());
        }
        QCOMPARE(progress.last().at(0).toLongLong(), qint64(content.size()));
        QCOMPARE(progress.last().at(1).toLongLong(), qint64(content.size()));
    }

    void discardsADownloadThatDoesNotMatchItsChecksum()
    {
        ReleaseServer server;
        serveRelease(server, "v99.0.0", InstallMethod::AppImage, payload(64));
        // The checksum file describes some other file than the one served.
        server.files.insert("/download/v99.0.0/SHA256SUMS",
                            checksumLine("MihonQT-linux-x86_64.AppImage", payload(65)));

        QTemporaryDir cache;
        UpdateService service;
        asAppImage(service, cache.path());
        QSignalSpy failed(&service, &UpdateService::failed);
        service.check();
        QTRY_COMPARE(service.stage(), Stage::Available);

        service.download();
        QTRY_COMPARE(service.stage(), Stage::Failed);
        QCOMPARE(failed.size(), 1);
        QVERIFY(service.errorText().contains("checksum"));
        // Nothing is left where install() would find it.
        QVERIFY(!QFile::exists(service.downloadedFilePath()));
    }

    void downloadsNothingWithoutAChecksumFile()
    {
        ReleaseServer server;
        const QString assetPath = serveRelease(server, "v99.0.0", InstallMethod::AppImage, payload(64));
        server.files.remove("/download/v99.0.0/SHA256SUMS");

        QTemporaryDir cache;
        UpdateService service;
        asAppImage(service, cache.path());
        service.check();
        QTRY_COMPARE(service.stage(), Stage::Available);

        service.download();
        QTRY_COMPARE(service.stage(), Stage::Failed);
        QVERIFY(!service.errorText().isEmpty());
        QVERIFY(!server.requested.contains(assetPath.toLatin1()));
    }

    void downloadsNothingWithoutAChecksumForTheAsset()
    {
        ReleaseServer server;
        const QString assetPath = serveRelease(server, "v99.0.0", InstallMethod::AppImage, payload(64));
        server.files.insert("/download/v99.0.0/SHA256SUMS", checksumLine("another-file.zip", payload(8)));

        QTemporaryDir cache;
        UpdateService service;
        asAppImage(service, cache.path());
        service.check();
        QTRY_COMPARE(service.stage(), Stage::Available);

        service.download();
        QTRY_COMPARE(service.stage(), Stage::Failed);
        QVERIFY(!service.errorText().isEmpty());
        QVERIFY(!server.requested.contains(assetPath.toLatin1()));
    }

    void discardsAnInterruptedDownload()
    {
        ReleaseServer server;
        const QString assetPath = serveRelease(server, "v99.0.0", InstallMethod::AppImage, payload(400000));
        server.truncated.insert(assetPath.toLatin1());

        QTemporaryDir cache;
        UpdateService service;
        asAppImage(service, cache.path());
        service.check();
        QTRY_COMPARE(service.stage(), Stage::Available);

        service.download();
        QTRY_COMPARE(service.stage(), Stage::Failed);
        QVERIFY(!service.errorText().isEmpty());
        QVERIFY(!QFile::exists(service.downloadedFilePath()));
    }

    void reusesAFinishedDownloadAndRepeatsABrokenOne()
    {
        ReleaseServer server;
        const QString assetPath = serveRelease(server, "v99.0.0", InstallMethod::AppImage, payload(400000));
        const QByteArray content = server.files.value(assetPath.toLatin1());

        QTemporaryDir cache;
        const QString filePath = cache.path() + "/v99.0.0/MihonQT-linux-x86_64.AppImage";
        QVERIFY(QDir().mkpath(QFileInfo(filePath).path()));

        // A file that finished on an earlier run, before the dialog was
        // closed: verified, and not fetched again.
        QFile first(filePath);
        QVERIFY(first.open(QIODevice::WriteOnly));
        QCOMPARE(first.write(content), qint64(content.size()));
        first.close();

        UpdateService reused;
        asAppImage(reused, cache.path());
        reused.check();
        QTRY_COMPARE(reused.stage(), Stage::Available);
        reused.download();
        QTRY_COMPARE(reused.stage(), Stage::Ready);
        QCOMPARE(server.requested.count(assetPath.toLatin1()), 0);

        // A file left behind by an interrupted download: fetched again.
        QFile second(filePath);
        QVERIFY(second.open(QIODevice::WriteOnly));
        QCOMPARE(second.write(content.constData(), content.size() / 2), qint64(content.size() / 2));
        second.close();

        UpdateService repeated;
        asAppImage(repeated, cache.path());
        repeated.check();
        QTRY_COMPARE(repeated.stage(), Stage::Available);
        repeated.download();
        QTRY_COMPARE(repeated.stage(), Stage::Ready);
        QCOMPARE(server.requested.count(assetPath.toLatin1()), 1);
        QCOMPARE(readFile(filePath), content);
    }

    void aFinishedDownloadOutlivesTheServiceThatMadeIt()
    {
        ReleaseServer server;
        serveRelease(server, "v99.0.0", InstallMethod::AppImage, payload(32));

        QTemporaryDir cache;
        QString downloaded;
        {
            UpdateService service;
            asAppImage(service, cache.path());
            service.check();
            QTRY_COMPARE(service.stage(), Stage::Available);
            service.download();
            QTRY_COMPARE(service.stage(), Stage::Ready);
            downloaded = service.downloadedFilePath();
        }
        // The next check verifies it instead of fetching it again.
        QVERIFY(QFile::exists(downloaded));
    }

    void removesADownloadThatIsAbandoned()
    {
        ReleaseServer server;
        const QString assetPath = serveRelease(server, "v99.0.0", InstallMethod::AppImage, payload(32));
        server.stalled.insert(assetPath.toLatin1()); // the asset never starts arriving

        QTemporaryDir cache;
        QString downloading;
        {
            UpdateService service;
            asAppImage(service, cache.path());
            service.check();
            QTRY_COMPARE(service.stage(), Stage::Available);
            service.download();
            QTRY_VERIFY(QFile::exists(service.downloadedFilePath())); // opened for the bytes to come
            downloading = service.downloadedFilePath();
        }

        // Closing the dialog that drove the download ends it, and the empty
        // file it had opened is not left behind as if it were the new version.
        QVERIFY(!QFile::exists(downloading));
    }

    void downloadsNothingForAManualInstall()
    {
        ReleaseServer server;
        serveRelease(server, "v99.0.0", InstallMethod::Installer, payload(32));

        QTemporaryDir cache;
        UpdateService service;
        service.setInstallMethod(InstallMethod::Manual);
        service.setCacheDirectory(cache.path());
        QSignalSpy failed(&service, &UpdateService::failed);
        service.check();
        QTRY_COMPARE(service.stage(), Stage::Available);

        service.download();
        QTRY_COMPARE(service.stage(), Stage::Failed);
        QCOMPARE(failed.size(), 1);
        // Only the release description was asked for.
        QCOMPARE(server.requested.size(), 1);
        QCOMPARE(server.requested.first(), QByteArray("/api/releases/latest"));
    }

    void installsNothingBeforeADownloadIsReady()
    {
        UpdateService service;
        QSignalSpy quit(&service, &UpdateService::quitRequested);
        QSignalSpy failed(&service, &UpdateService::failed);

        service.install();

        QCOMPARE(service.stage(), Stage::Idle);
        QCOMPARE(quit.size(), 0);
        QCOMPARE(failed.size(), 0);
    }
};

QTEST_GUILESS_MAIN(TestUpdateService)

#include "test_update_service.moc"
