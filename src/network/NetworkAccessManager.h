#ifndef NETWORKACCESSMANAGER_H
#define NETWORKACCESSMANAGER_H

#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkCookie>
#include <QNetworkCookieJar>
#include <QMutex>
#include <QMutexLocker>
#include <QJSValue>
#include <QJSEngine>

class SharedCookieJar : public QNetworkCookieJar
{
    Q_OBJECT
public:
    explicit SharedCookieJar(QObject *parent = nullptr) : QNetworkCookieJar(parent) {}

    QList<QNetworkCookie> cookiesForUrl(const QUrl &url) const override {
        QMutexLocker locker(&m_mutex);
        return QNetworkCookieJar::cookiesForUrl(url);
    }

    bool setCookiesFromUrl(const QList<QNetworkCookie> &cookieList, const QUrl &url) override {
        QMutexLocker locker(&m_mutex);
        return QNetworkCookieJar::setCookiesFromUrl(cookieList, url);
    }

private:
    mutable QMutex m_mutex;
};

class NetworkAccessManager : public QObject
{
    Q_OBJECT
public:
    explicit NetworkAccessManager(QJSEngine* engine = nullptr, QObject *parent = nullptr);
    ~NetworkAccessManager() override;
    
    Q_INVOKABLE QJSValue get(const QString& url, const QJSValue& headers = QJSValue());
    Q_INVOKABLE QJSValue post(const QString& url, const QByteArray& data, const QJSValue& headers = QJSValue());
    // Raw body as a binary string — one char per byte, so charCodeAt(i) is
    // the byte value — for protocols `get` would mangle: it decodes every
    // body as UTF-8 text, and protobuf (MANGA Plus) is not text.
    Q_INVOKABLE QJSValue getBytes(const QString& url, const QJSValue& headers = QJSValue());
    // Pause the calling script, e.g. to honour a host's rate limit. The wait
    // is capped so a bad argument cannot park a worker thread for long.
    Q_INVOKABLE void sleep(int ms);
    // A version 4 UUID from the system's secure generator, for a session
    // token an API expects (MANGA Plus): the engine's Math.random() is not
    // one, and two clients seeding from the clock would collide.
    Q_INVOKABLE QString randomUUID() const;
    // Set a session cookie for the source's own domain (e.g. Madara sites'
    // "toonily-mature=1" adult-content toggle, which is checked server-side).
    Q_INVOKABLE bool setCookie(const QString& name, const QString& value);
    // Set a persistent custom header for all requests from this extension
    // (e.g. Hiperdex "x-cfg-auth").
    Q_INVOKABLE void setHeader(const QString& name, const QString& value);

    void setTrusted(bool trusted) { m_isTrusted = trusted; }
    void setAllowedBaseUrl(const QString& baseUrl) { m_allowedBaseUrl = baseUrl; }

    static SharedCookieJar* sharedCookieJar();
    // The browser UA used for all extension network requests. The WebView
    // challenge dialog must use the SAME UA: Cloudflare binds cf_clearance
    // to the User-Agent. The override is set from the WebEngine profile's
    // native UA (with its QtWebEngine token stripped) so the browser and the
    // network layer share one internally-consistent identity — spoofing a
    // Chrome version the embedded Chromium isn't makes Cloudflare loop
    // "Verifying you are human" forever.
    static void setUserAgentOverride(const QString& ua);
    static QString browserUserAgent();
    // Browser image-load headers (used by CoverCache and ReaderWidget).
    // Derives client hints from browserUserAgent() so CDNs and Cloudflare
    // receive consistent UA, platform hints, and referer.
    static void applyImageHeaders(QNetworkRequest& request, const QString& referer = QString());

signals:
    void requestFinished(const QJSValue& result);

private slots:
    void onReplyFinished(QNetworkReply* reply);

private:
    // Chrome-navigation header emulation (mirrors keiyoushi BrowserHeaders):
    // many CDNs/WAFs 403 bare non-browser requests before Cloudflare even
    // issues a challenge. Client hints are derived from browserUserAgent()
    // so they never contradict the UA.
    void applyBrowserHeaders(QNetworkRequest& request) const;
    void applyCustomHeaders(QNetworkRequest& request, const QJSValue& headers) const;
    // 403/503 responses that look like a bot challenge (Cloudflare headers
    // or challenge markers in the body) open the WebView dialog.
    bool looksLikeChallenge(QNetworkReply* reply) const;
    bool solveChallenge(QNetworkReply* reply, const QString& url);
    // One GET with challenge solving and retry, shared by get()/getBytes().
    // Returns false with `failure` set to the value the script should get
    // back (an Error for a blocked URL, {error} for a failed request).
    bool fetchGet(const QString& url, const QJSValue& headers, QByteArray& data, QJSValue& failure);

private:
    QNetworkAccessManager m_networkManager;
    QJSEngine* m_engine;
    bool m_isTrusted = true;
    QString m_allowedBaseUrl;
    QMap<QString, QString> m_customHeaders;

    void handleCloudflareIntercept(const QString& url);
    bool isUrlAllowed(const QString& url) const;
};

#endif // NETWORKACCESSMANAGER_H
