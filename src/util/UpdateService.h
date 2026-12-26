#ifndef UPDATESERVICE_H
#define UPDATESERVICE_H

#include <QCryptographicHash>
#include <QFile>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>

#include <functional>

#include "UpdateInstall.h"

class QNetworkAccessManager;
class QNetworkReply;
class QNetworkRequest;

// One file a release offers, as the GitHub API describes it.
struct ReleaseAsset
{
    QString name;
    qint64 size = 0;
};

struct ReleaseInfo
{
    QString tag;       // "v0.6.0-alpha"
    QString pageUrl;   // where the release is described
    QList<ReleaseAsset> assets;

    // The size GitHub announced for `assetName`, or -1 when it has none.
    qint64 sizeOf(const QString &assetName) const;
};

// Finds a newer release, downloads it and proves the download is intact.
// The service owns no widgets: a dialog (or a test) drives it and listens to
// its signals.
//
//   check()      asks GitHub which release is the latest
//   download()   fetches SHA256SUMS, then the one asset this install needs,
//                hashing it while it arrives; a mismatch discards the file
//   install()    puts the verified file in place and emits quitRequested();
//                the old files go and the new version starts once the app has
//                exited, so the caller quits right away
class UpdateService : public QObject
{
    Q_OBJECT
public:
    enum class Stage {
        Idle,
        Checking,     // asking GitHub
        UpToDate,     // the latest release is not newer than this one
        Available,    // a newer release exists; nothing has been downloaded
        Downloading,  // the asset is on its way
        Ready,        // downloaded and verified
        Installing,   // put in place; only the app's exit is still waited for
        Failed        // the last step failed; errorText() says why
    };
    Q_ENUM(Stage)

    explicit UpdateService(QObject *parent = nullptr);
    // A download that has not finished is removed: half a file is not the
    // new version.
    ~UpdateService() override;

    // Where releases are read from and downloaded from. Tests point both at
    // a local server.
    static void setEndpoints(const QString &releasesApi, const QString &downloadBase);
    // Exactly where an asset of release `tag` is downloaded from. Built here
    // rather than read from the API, so a tampered reply cannot send the
    // updater anywhere else.
    static QUrl downloadUrl(const QString &tag, const QString &assetName);
    static ReleaseInfo parseRelease(const QByteArray &json);
    // The "hash  name" lines of a SHA256SUMS file, keyed by name.
    static QHash<QString, QByteArray> parseChecksums(const QByteArray &checksums);

    // The kind of install to act as; defaults to what installMethod() finds.
    void setInstallMethod(UpdateInstall::InstallMethod method);
    UpdateInstall::InstallMethod installMethod() const { return m_method; }
    // Where downloads are kept until they are installed.
    void setCacheDirectory(const QString &path);

    void check();
    void download();
    // Only from Ready. Hands the verified file to UpdateInstall.
    void install();

    Stage stage() const { return m_stage; }
    QString errorText() const { return m_error; }
    ReleaseInfo release() const { return m_release; }
    // Only meaningful once Ready.
    QString downloadedFilePath() const { return m_file.fileName(); }

signals:
    void stageChanged(UpdateService::Stage stage);
    // True when check() found something newer than the running version.
    void checkFinished(bool available);
    // Bytes received so far, and the size the release announced (0 until known).
    void downloadProgress(qint64 received, qint64 total);
    void downloadFinished();
    // The new version is in place and the application should quit now: the
    // rest of the update is waiting for exactly that.
    void quitRequested();
    void failed(const QString &message);

private:
    // Receives the whole body of a GET, and whether it succeeded.
    using BodyHandler = std::function<void(bool ok, const QByteArray &body)>;

    void setStage(Stage stage);
    void fail(const QString &message);
    QNetworkRequest request(const QUrl &url) const;
    // One GET whose whole body is wanted at once (the API reply, SHA256SUMS).
    void fetch(const QUrl &url, const BodyHandler &done);
    void startAssetDownload();
    // Hashes the file at its path and compares it with the expected checksum.
    bool verifyExistingDownload();
    void finishDownload(QNetworkReply *reply, qint64 announcedSize);

    QNetworkAccessManager *m_manager;
    UpdateInstall::InstallMethod m_method = UpdateInstall::installMethod();
    QString m_cacheDirectory;
    ReleaseInfo m_release;
    Stage m_stage = Stage::Idle;
    QString m_error;
    QFile m_file;
    QByteArray m_expectedHash;
    QCryptographicHash m_hash{QCryptographicHash::Sha256};
};

#endif // UPDATESERVICE_H
