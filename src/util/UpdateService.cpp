#include "UpdateService.h"

#include "UpdateChecker.h"
#include "../AppVersion.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>

#include <chrono>

namespace {
// Not a limit on the whole download: a request is abandoned when no bytes
// arrive for this long.
constexpr auto kStallTimeout = std::chrono::seconds(30);

// A function-local static, so tests can replace the endpoints before the
// first service is built.
struct Endpoints
{
    QString releasesApi = QStringLiteral("https://api.github.com/repos/fam007e/mihonQT/releases/latest");
    QString downloadBase = QStringLiteral("https://github.com/fam007e/mihonQT/releases/download");
};

Endpoints &endpoints()
{
    static Endpoints endpoints;
    return endpoints;
}
} // namespace

qint64 ReleaseInfo::sizeOf(const QString &assetName) const
{
    for (const ReleaseAsset &asset : assets)
        if (asset.name == assetName)
            return asset.size;
    return -1;
}

UpdateService::UpdateService(QObject *parent)
    : QObject(parent)
    , m_manager(new QNetworkAccessManager(this))
    , m_cacheDirectory(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/updates")
{
}

UpdateService::~UpdateService()
{
    // Closing the dialog that drives a download ends it, and what had arrived
    // is not the new version.
    if (m_stage == Stage::Downloading)
        m_file.remove();
}

void UpdateService::setEndpoints(const QString &releasesApi, const QString &downloadBase)
{
    endpoints().releasesApi = releasesApi;
    endpoints().downloadBase = downloadBase;
}

QUrl UpdateService::downloadUrl(const QString &tag, const QString &assetName)
{
    return QUrl(endpoints().downloadBase + "/" + tag + "/" + assetName);
}

ReleaseInfo UpdateService::parseRelease(const QByteArray &json)
{
    ReleaseInfo release;
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    release.tag = root.value("tag_name").toString();
    release.pageUrl = root.value("html_url").toString();
    for (const QJsonValue &value : root.value("assets").toArray()) {
        const QJsonObject asset = value.toObject();
        release.assets.append({asset.value("name").toString(), asset.value("size").toInteger()});
    }
    return release;
}

QHash<QString, QByteArray> UpdateService::parseChecksums(const QByteArray &checksums)
{
    QHash<QString, QByteArray> hashes;
    for (const QByteArray &line : checksums.split('\n')) {
        // "hash  name": a SHA-256 digest is 64 hexadecimal characters, and
        // the names in these releases are plain ASCII.
        const int gap = line.indexOf(' ');
        if (gap != 64)
            continue;
        hashes.insert(QString::fromLatin1(line.mid(gap).trimmed()), line.left(gap).toLower());
    }
    return hashes;
}

void UpdateService::setInstallMethod(UpdateInstall::InstallMethod method)
{
    m_method = method;
}

void UpdateService::setCacheDirectory(const QString &path)
{
    m_cacheDirectory = path;
}

void UpdateService::check()
{
    setStage(Stage::Checking);
    fetch(QUrl(endpoints().releasesApi), [this](bool ok, const QByteArray &body) {
        if (!ok)
            return fail(tr("GitHub could not be reached."));
        m_release = parseRelease(body);
        if (m_release.tag.isEmpty())
            return fail(tr("GitHub's answer did not describe a release."));
        const bool newer = UpdateChecker::isNewerVersion(QString::fromLatin1(AppVersion::VERSION),
                                                         m_release.tag);
        setStage(newer ? Stage::Available : Stage::UpToDate);
        emit checkFinished(newer);
    });
}

void UpdateService::download()
{
    if (m_stage == Stage::Checking || m_stage == Stage::Downloading)
        return;
    const QString assetName = UpdateInstall::assetNameFor(m_method, m_release.tag);
    if (m_release.tag.isEmpty() || assetName.isEmpty())
        return fail(UpdateInstall::manualUpdateMessage());

    setStage(Stage::Downloading);
    emit downloadProgress(0, 0);

    // The checksum file comes first. It is a few hundred bytes, and nothing
    // large is fetched until the release is known to carry a hash for the
    // asset this install needs.
    fetch(downloadUrl(m_release.tag, "SHA256SUMS"), [this, assetName](bool ok, const QByteArray &checksums) {
        if (!ok)
            return fail(tr("The new release has no checksum file yet."));
        m_expectedHash = parseChecksums(checksums).value(assetName);
        if (m_expectedHash.isEmpty())
            return fail(tr("The new release's checksum file does not list %1.").arg(assetName));

        m_file.setFileName(m_cacheDirectory + "/" + m_release.tag + "/" + assetName);
        // A download that already finished on an earlier run — the dialog was
        // closed at "Ready" — is verified instead of fetched again. A file
        // that does not verify was interrupted or is stale, and starts over.
        if (m_file.exists()) {
            if (verifyExistingDownload()) {
                setStage(Stage::Ready);
                emit downloadFinished();
                return;
            }
            m_file.remove();
        }
        startAssetDownload();
    });
}

void UpdateService::install()
{
    if (m_stage != Stage::Ready)
        return;
    // Once this succeeds the app has to exit: the helper that removes the old
    // version and starts the new one is waiting for it.
    QString error;
    if (!UpdateInstall::install(m_method, m_file.fileName(), QCoreApplication::applicationPid(), &error))
        return fail(error);
    setStage(Stage::Installing);
    emit quitRequested();
}

void UpdateService::startAssetDownload()
{
    if (!QDir().mkpath(QFileInfo(m_file.fileName()).absolutePath())
        || !m_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return fail(tr("The download could not be written to %1.")
                        .arg(QDir::toNativeSeparators(m_file.fileName())));
    }

    // Hash while the bytes arrive, so a 150 MB file is read from the network
    // once instead of being written, closed and read back.
    m_hash.reset();
    QNetworkReply *reply = m_manager->get(request(downloadUrl(m_release.tag, QFileInfo(m_file).fileName())));
    connect(reply, &QNetworkReply::readyRead, this, [this, reply]() {
        const QByteArray chunk = reply->readAll();
        m_file.write(chunk);
        m_hash.addData(chunk);
    });
    connect(reply, &QNetworkReply::downloadProgress, this, &UpdateService::downloadProgress);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        finishDownload(reply, m_release.sizeOf(QFileInfo(m_file).fileName()));
    });
}

bool UpdateService::verifyExistingDownload()
{
    if (!m_file.open(QIODevice::ReadOnly))
        return false;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    // Reads the whole file into the hash, and says whether it got that far.
    const bool hashed = hash.addData(&m_file);
    m_file.close();
    return hashed && hash.result().toHex() == m_expectedHash;
}

void UpdateService::finishDownload(QNetworkReply *reply, qint64 announcedSize)
{
    const bool ok = reply->error() == QNetworkReply::NoError;
    // Whatever was buffered before `finished` has not been written yet.
    const QByteArray rest = reply->readAll();
    reply->deleteLater();
    m_file.write(rest);
    m_hash.addData(rest);
    const qint64 received = m_file.size();
    m_file.close();

    // On any problem the file is removed again, so nothing unverified is
    // ever left where install() would find it.
    if (!ok) {
        m_file.remove();
        return fail(tr("The download was interrupted."));
    }
    if (announcedSize > 0 && received != announcedSize) {
        m_file.remove();
        return fail(tr("The download is incomplete: %1 of %2 bytes arrived.").arg(received).arg(announcedSize));
    }
    if (m_hash.result().toHex() != m_expectedHash) {
        m_file.remove();
        return fail(tr("The downloaded file does not match the published checksum, so it was discarded."));
    }
    // The last report the dialog gets is the whole file, whatever the network
    // chose to announce on the way.
    emit downloadProgress(received, received);
    setStage(Stage::Ready);
    emit downloadFinished();
}

void UpdateService::setStage(Stage stage)
{
    if (m_stage == stage)
        return;
    m_stage = stage;
    emit stageChanged(stage);
}

void UpdateService::fail(const QString &message)
{
    m_error = message;
    qWarning() << "update:" << message;
    setStage(Stage::Failed);
    emit failed(message);
}

QNetworkRequest UpdateService::request(const QUrl &url) const
{
    QNetworkRequest request(url);
    // GitHub answers a request without a User-Agent with 403.
    request.setHeader(QNetworkRequest::UserAgentHeader, "mihonqt-updater");
    request.setTransferTimeout(kStallTimeout);
    return request;
}

void UpdateService::fetch(const QUrl &url, const BodyHandler &done)
{
    QNetworkReply *reply = m_manager->get(request(url));
    connect(reply, &QNetworkReply::finished, this, [reply, done]() {
        const bool ok = reply->error() == QNetworkReply::NoError;
        const QByteArray body = reply->readAll();
        reply->deleteLater();
        done(ok, body);
    });
}
