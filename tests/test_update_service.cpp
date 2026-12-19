// Unit tests for UpdateService: how the updater reads a release and proves a
// download intact. A miniature release server on 127.0.0.1 plays GitHub, so
// nothing here needs the network.
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkProxy>
#include <QNetworkProxyFactory>
#include <QSet>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>

#include "AppVersion.h"
#include "util/UpdateService.h"

using Stage = UpdateService::Stage;
using InstallMethod = UpdateInstall::InstallMethod;

namespace {

// Serves files by path over HTTP on 127.0.0.1, answers 404 for anything else,
// and remembers every path it was asked for.
class ReleaseServer
{
public:
    QHash<QByteArray, QByteArray> files;
    QList<QByteArray> requested;
    // Paths whose reply is cut short, to play a connection that drops.
    QSet<QByteArray> truncated;

    ReleaseServer()
    {
        m_server.listen(QHostAddress::LocalHost, 0);
        QObject::connect(&m_server, &QTcpServer::newConnection, [this]() {
            QTcpSocket *socket = m_server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket]() {
                const QByteArray request = socket->property("request").toByteArray() + socket->readAll();
                if (!request.contains("\r\n\r\n")) {
                    socket->setProperty("request", request); // the headers are not all in yet
                    return;
                }
                // The request line reads "GET /path HTTP/1.1".
                const QByteArray line = request.left(request.indexOf("\r\n"));
                const QByteArray path = line.split(' ').value(1);
                requested.append(path);

                const QByteArray body = files.value(path);
                QByteArray reply = "HTTP/1.1 ";
                reply += files.contains(path) ? "200 OK" : "404 Not Found";
                reply += "\r\nContent-Length: " + QByteArray::number(body.size());
                reply += "\r\nConnection: close\r\n\r\n";
                reply += body;
                if (truncated.contains(path) && body.size() > 16)
                    reply.chop(body.size() - 16); // promises the whole file, delivers 16 bytes
                socket->write(reply);
                socket->disconnectFromHost();
            });
            QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        });
    }

    QString baseUrl() const
    {
        return "http://127.0.0.1:" + QByteArray::number(m_server.serverPort());
    }

private:
    QTcpServer m_server;
};

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// A SHA256SUMS line, the way scripts/sign_release.sh writes one.
QByteArray checksumLine(const QString &name, const QByteArray &content)
{
    return QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex()
           + "  " + name.toLatin1() + "\n";
}

// The GitHub API's description of a release with one asset.
QByteArray releaseJson(const QString &tag, const QString &assetName, int assetSize)
{
    QJsonObject asset;
    asset.insert("name", assetName);
    asset.insert("size", assetSize);
    QJsonObject release;
    release.insert("tag_name", tag);
    release.insert("html_url", "https://example.test/releases/" + tag);
    release.insert("assets", QJsonArray{asset});
    return QJsonDocument(release).toJson();
}

// Bytes that never repeat, so a hash cannot match by accident.
QByteArray payload(int size)
{
    QByteArray bytes(size, '\0');
    for (int i = 0; i < size; ++i)
        bytes[i] = char((i * 131 + 17) & 0xff);
    return bytes;
}

} // namespace

class TestUpdateService : public QObject
{
    Q_OBJECT

    // Serves one release with one asset and its checksum file, the way a
    // signed release looks, and points the updater at it. Returns the path the
    // asset is served under.
    static QString serveRelease(ReleaseServer &server, const QString &tag, InstallMethod method,
                                const QByteArray &content)
    {
        const QString asset = UpdateInstall::assetNameFor(method, tag);
        const QString base = "/download/" + tag + "/";
        server.files.insert((base + asset).toLatin1(), content);
        server.files.insert((base + "SHA256SUMS").toLatin1(), checksumLine(asset, content));
        server.files.insert("/api/releases/latest", releaseJson(tag, asset, content.size()));
        UpdateService::setEndpoints(server.baseUrl() + "/api/releases/latest",
                                    server.baseUrl() + "/download");
        return base + asset;
    }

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
