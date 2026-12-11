#ifndef SPAGE_H
#define SPAGE_H

#include <QByteArray>
#include <QMap>
#include <QString>

// One reader page as a source hands it over. `headers` ride along on the
// image request: hosts that tie pages to a session token (MANGA Plus answers
// 400 without its per-chapter view token) need them per page, not per source.
// `lazy` marks `url` as the source's own handle rather than an image address:
// the reader asks the source to resolve it (SourceBase::resolvePageUrl) right
// before the download, because what that returns can be short-lived — VIZ
// signs its page URLs for about ten seconds.
struct SPage
{
    QString url;
    QMap<QByteArray, QByteArray> headers;
    bool lazy = false;

    SPage() = default;
    explicit SPage(const QString& url_) : url(url_) {}
};

#endif // SPAGE_H
