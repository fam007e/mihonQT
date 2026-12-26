#ifndef RELEASESERVER_H
#define RELEASESERVER_H

// A miniature release server on 127.0.0.1 that plays GitHub, so the updater's
// tests need neither the network nor a real release.

#include <QCryptographicHash>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QSet>
#include <QTcpServer>
#include <QTcpSocket>

#include "util/UpdateService.h"

namespace ReleaseFixtures {

// Serves files by path over HTTP, answers 404 for anything else, and remembers
// every path it was asked for.
class ReleaseServer
{
public:
    QHash<QByteArray, QByteArray> files;
    QList<QByteArray> requested;
    // Paths whose reply is cut short, to play a connection that drops.
    QSet<QByteArray> truncated;
    // Paths that are never answered, to play a server that hangs.
    QSet<QByteArray> stalled;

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
                if (stalled.contains(path))
                    return; // the socket stays open and silent until the server goes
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

// Bytes that never repeat, so a hash cannot match by accident.
inline QByteArray payload(int size)
{
    QByteArray bytes(size, '\0');
    for (int i = 0; i < size; ++i)
        bytes[i] = char((i * 131 + 17) & 0xff);
    return bytes;
}

// A SHA256SUMS line, the way scripts/sign_release.sh writes one.
inline QByteArray checksumLine(const QString &name, const QByteArray &content)
{
    return QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex()
           + "  " + name.toLatin1() + "\n";
}

// The GitHub API's description of a release with one asset.
inline QByteArray releaseJson(const QString &tag, const QString &assetName, int assetSize)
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

// Serves one release with one asset and its checksum file, the way a signed
// release looks, and points the updater at it. Returns the path the asset is
// served under.
inline QString serveRelease(ReleaseServer &server, const QString &tag, UpdateInstall::InstallMethod method,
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

} // namespace ReleaseFixtures

#endif // RELEASESERVER_H
