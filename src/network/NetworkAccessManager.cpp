#include "NetworkAccessManager.h"
#include <QNetworkRequest>
#include <QEventLoop>
#include <QDebug>
#include <QThread>
#include <QUuid>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QUrl>
#include <QRegularExpression>
#include <QHash>
#include <QDateTime>
#include "config/PreferenceManager.h"
#include <QVariant>
#include <QApplication>
#include <QJSValueIterator>
#include "../ui/WebViewDialog.h"

SharedCookieJar* NetworkAccessManager::sharedCookieJar()
{
    static SharedCookieJar* s_jar = new SharedCookieJar(qApp);
    return s_jar;
}

// User-Agent override set from the WebEngine profile (see WebViewDialog);
// empty until a challenge dialog has opened.
static QString s_userAgentOverride;

QString NetworkAccessManager::browserUserAgent()
{
    if (!s_userAgentOverride.isEmpty()) return s_userAgentOverride;
    static const QString defaultUa = QStringLiteral(
        "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36");
    return defaultUa;
}

void NetworkAccessManager::setUserAgentOverride(const QString& ua)
{
    if (!ua.isEmpty()) s_userAgentOverride = ua;
}

NetworkAccessManager::NetworkAccessManager(QJSEngine* engine, QObject *parent) 
    : QObject(parent)
    , m_engine(engine) 
{
    m_networkManager.setCookieJar(sharedCookieJar());
    // Prevent QNAM from taking ownership of the shared jar.
    // setCookieJar() reparents the jar to the QNAM, so when this QNAM
    // destructs it would delete the shared singleton. Reset parent to qApp.
    sharedCookieJar()->setParent(qApp);
}

NetworkAccessManager::~NetworkAccessManager()
{
    m_networkManager.setCookieJar(nullptr);
}

bool NetworkAccessManager::setCookie(const QString& name, const QString& value)
{
    if (m_allowedBaseUrl.isEmpty() || name.isEmpty()) return false;
    QUrl base(m_allowedBaseUrl);
    if (!base.isValid() || base.host().isEmpty()) return false;

    QNetworkCookie cookie(name.toUtf8(), value.toUtf8());
    cookie.setDomain("." + base.host());
    cookie.setPath("/");
    return sharedCookieJar()->setCookiesFromUrl(QList<QNetworkCookie>{cookie}, base);
}

void NetworkAccessManager::setHeader(const QString& name, const QString& value)
{
    m_customHeaders.insert(name, value);
}

void NetworkAccessManager::applyCustomHeaders(QNetworkRequest& request, const QJSValue& headers) const
{
    for (auto it = m_customHeaders.constBegin(); it != m_customHeaders.constEnd(); ++it) {
        request.setRawHeader(it.key().toUtf8(), it.value().toUtf8());
    }
    if (headers.isObject()) {
        QJSValueIterator it(headers);
        while (it.hasNext()) {
            it.next();
            // The iterator also yields the object itself, unnamed.
            if (it.name().isEmpty()) continue;
            request.setRawHeader(it.name().toUtf8(), it.value().toString().toUtf8());
        }
    }
}

void NetworkAccessManager::applyBrowserHeaders(QNetworkRequest& request) const
{
    // Top-level Chrome navigation headers; sites behind CDNs/WAFs 403
    // requests that lack the client hints and fetch metadata a browser sends.
    // The client hints are derived from browserUserAgent() so they never
    // contradict the UA (inconsistency is exactly what makes Cloudflare
    // loop "Verifying you are human").
    request.setRawHeader("Accept", "text/html,application/xhtml+xml,application/xml;q=0.9,image/avif,image/webp,*/*;q=0.8");
    request.setRawHeader("Accept-Language", "en-US,en;q=0.9");
    request.setRawHeader("Upgrade-Insecure-Requests", "1");

    static const QRegularExpression chromeVerRe("Chrome/(\\d+)");
    const QString ua = browserUserAgent();
    int major = 120;
    QRegularExpressionMatch m = chromeVerRe.match(ua);
    if (m.hasMatch()) major = m.captured(1).toInt();
    request.setRawHeader("sec-ch-ua",
        QStringLiteral("\"Not_A Brand\";v=\"8\", \"Chromium\";v=\"%1\", \"Google Chrome\";v=\"%1\"").arg(major).toUtf8());
    request.setRawHeader("sec-ch-ua-mobile", "?0");
    const char* platform = ua.contains("Windows NT") ? "Windows"
        : (ua.contains("Mac OS X") || ua.contains("Macintosh")) ? "macOS"
        : (ua.contains("Linux") || ua.contains("X11")) ? "Linux" : "Unknown";
    request.setRawHeader("sec-ch-ua-platform", QStringLiteral("\"%1\"").arg(platform).toUtf8());

    request.setRawHeader("Sec-Fetch-Dest", "document");
    request.setRawHeader("Sec-Fetch-Mode", "navigate");
    request.setRawHeader("Sec-Fetch-Site", "none");
    request.setRawHeader("Sec-Fetch-User", "?1");
}

void NetworkAccessManager::applyImageHeaders(QNetworkRequest& request, const QString& referer)
{
    const QString ua = browserUserAgent();
    request.setHeader(QNetworkRequest::UserAgentHeader, ua);
    request.setRawHeader("Accept", "image/avif,image/webp,image/apng,image/svg+xml,image/*,*/*;q=0.8");
    request.setRawHeader("Accept-Language", "en-US,en;q=0.9");

    static const QRegularExpression chromeVerRe("Chrome/(\\d+)");
    int major = 120;
    QRegularExpressionMatch m = chromeVerRe.match(ua);
    if (m.hasMatch()) major = m.captured(1).toInt();
    request.setRawHeader("sec-ch-ua",
        QStringLiteral("\"Not_A Brand\";v=\"8\", \"Chromium\";v=\"%1\", \"Google Chrome\";v=\"%1\"").arg(major).toUtf8());
    request.setRawHeader("sec-ch-ua-mobile", "?0");
    const char* platform = ua.contains("Windows NT") ? "Windows"
        : (ua.contains("Mac OS X") || ua.contains("Macintosh")) ? "macOS"
        : (ua.contains("Linux") || ua.contains("X11")) ? "Linux" : "Unknown";
    request.setRawHeader("sec-ch-ua-platform", QStringLiteral("\"%1\"").arg(platform).toUtf8());

    request.setRawHeader("Sec-Fetch-Dest", "image");
    request.setRawHeader("Sec-Fetch-Mode", "no-cors");
    request.setRawHeader("Sec-Fetch-Site", "cross-site");
    if (!referer.isEmpty()) {
        request.setRawHeader("Referer", referer.toUtf8());
        request.setRawHeader("Sec-Fetch-Site", "same-site");
    }
}

static bool bodyLooksLikeChallenge(const QByteArray& body)
{
    // For HTTP 200 responses: only actual interstitials. Broad markers like
    // "challenge-platform" are injected by Cloudflare Bot Fight Mode into
    // perfectly valid pages, so using them here would false-positive every
    // request to protected sites.
    return body.contains("Just a moment") || body.contains("Attention Required");
}

bool NetworkAccessManager::looksLikeChallenge(QNetworkReply* reply) const
{
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (statusCode != 403 && statusCode != 503) return false;

    if (reply->rawHeader("Server").toLower().contains("cloudflare")) return true;
    // cf-mitigated: challenge is the canonical Cloudflare signal
    if (reply->rawHeader("cf-mitigated").toLower().contains("challenge")) return true;

    // Body sniff for challenges that don't advertise themselves in headers;
    // broad markers are safe here because a 403/503 is already a refusal
    const QString body = QString::fromUtf8(reply->peek(65536));
    return body.contains("Just a moment") ||
           body.contains("Attention Required") ||
           body.contains("cf-chl") ||
           body.contains("challenge-platform") ||
           body.contains("Verify you are human");
}

bool NetworkAccessManager::solveChallenge(QNetworkReply* reply, const QString& url)
{
    if (!looksLikeChallenge(reply)) return false;

    // Only one challenge dialog at a time — parallel source calls failing on
    // the same site should not stack modal dialogs on top of each other.
    static bool solving = false;
    if (solving) return false;

    // Per-URL backoff: if a recent attempt for this URL produced no
    // clearance cookie, fail the request instead of re-opening the dialog
    // over and over while the user keeps browsing.
    static QHash<QString, qint64> s_lastAttemptMs;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 last = s_lastAttemptMs.value(url, 0);
    if (now - last < 30000) return false;
    s_lastAttemptMs.insert(url, now);

    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    qWarning() << "Bot challenge detected (" << statusCode << ") on" << url << "- opening WebView interceptor...";

    bool success = false;
    auto showDialog = [url, &success]() {
        WebViewDialog dialog(url);
        int res = dialog.exec();

        QList<QNetworkCookie> cookies = dialog.getHarvestedCookies();
        bool hasClearance = false;
        for (const auto& c : cookies) {
            if (c.name() == "cf_clearance") {
                hasClearance = true;
                break;
            }
        }
        if (!cookies.isEmpty()) {
            for (const QNetworkCookie &cookie : cookies) {
                QUrl cookieUrl;
                QString domain = cookie.domain();
                if (domain.startsWith('.')) domain = domain.mid(1);
                if (!domain.isEmpty()) {
                    cookieUrl.setScheme("https");
                    cookieUrl.setHost(domain);
                    cookieUrl.setPath(cookie.path().isEmpty() ? "/" : cookie.path());
                    sharedCookieJar()->setCookiesFromUrl({cookie}, cookieUrl);
                } else {
                    sharedCookieJar()->setCookiesFromUrl({cookie}, QUrl(url));
                }
            }
        }
        if (res == QDialog::Accepted || hasClearance) {
            success = true;
        }
    };

    solving = true;
    if (QThread::currentThread() == qApp->thread()) {
        showDialog();
    } else {
        QMetaObject::invokeMethod(qApp, showDialog, Qt::BlockingQueuedConnection);
    }
    solving = false;
    if (!success) {
        qDebug() << "Challenge dialog closed without a clearance cookie (site"
                 << QUrl(url).host() << "- the challenge may not have completed)";
    } else {
        s_lastAttemptMs.remove(url);
    }
    return success;
}

QJSValue NetworkAccessManager::get(const QString& url, const QJSValue& headers)
{
    QByteArray data;
    QJSValue failure;
    if (!fetchGet(url, headers, data, failure)) return failure;

    // Try to parse as JSON, otherwise return as string
    QJSValue result;
    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error == QJsonParseError::NoError) {
        if (doc.isObject() && m_engine) {
            result = m_engine->toScriptValue(doc.object().toVariantMap());
        } else if (doc.isArray() && m_engine) {
            result = m_engine->toScriptValue(doc.array().toVariantList());
        } else if (m_engine) {
            result = m_engine->toScriptValue(QString::fromUtf8(data));
        }
    } else if (m_engine) {
        result = m_engine->toScriptValue(QString::fromUtf8(data));
    }
    return result;
}

QJSValue NetworkAccessManager::getBytes(const QString& url, const QJSValue& headers)
{
    QByteArray data;
    QJSValue failure;
    if (!fetchGet(url, headers, data, failure)) return failure;
    return m_engine ? m_engine->toScriptValue(QString::fromLatin1(data)) : QJSValue();
}

void NetworkAccessManager::sleep(int ms)
{
    QThread::msleep(qBound(0, ms, 5000));
}

QString NetworkAccessManager::randomUUID() const
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

bool NetworkAccessManager::fetchGet(const QString& url, const QJSValue& headers, QByteArray& data, QJSValue& failure)
{
    static const int maxAttempts = 3;
    for (int attempt = 0; attempt < maxAttempts; ++attempt) {
        if (!isUrlAllowed(url)) {
            if (m_engine) {
                failure = m_engine->newErrorObject(QJSValue::GenericError, "Requested URL is not allowed: " + url);
            }
            return false;
        }

        QNetworkRequest request = QNetworkRequest(QUrl(url));
        request.setHeader(QNetworkRequest::UserAgentHeader, browserUserAgent());
        applyBrowserHeaders(request);
        applyCustomHeaders(request, headers);
        QNetworkReply *reply = m_networkManager.get(request);

        QEventLoop loop;
        connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        loop.exec(); // Blocks until the reply finishes

        const bool ok = (reply->error() == QNetworkReply::NoError);
        bool retry = false;
        if (ok) {
            data = reply->readAll();

            // Cloudflare managed challenges can come back as HTTP 200 with an
            // HTML interstitial (observed on api.mangadex.org) — treat those as
            // challenges too, or JS sources just see 2 KB of doctype-html.
            if (bodyLooksLikeChallenge(data)) {
                qWarning() << "200 response carries a challenge page for" << url << "- opening WebView interceptor...";
                retry = solveChallenge(reply, url);
            }
        } else {
            // Retry once the WebView dialog has produced clearance cookies
            retry = solveChallenge(reply, url);
            if (!retry) {
                qWarning() << "Network GET request failed:" << reply->errorString();
                if (m_engine) {
                    QJsonObject errorObject;
                    errorObject["error"] = reply->errorString();
                    failure = m_engine->toScriptValue(errorObject.toVariantMap());
                }
            }
        }
        reply->deleteLater();
        // true = the body in `data` is the response, for better or worse
        if (!retry) return ok;
    }

    if (m_engine) {
        QJsonObject errorObject;
        errorObject["error"] = "Bot challenge could not be solved for " + url;
        failure = m_engine->toScriptValue(errorObject.toVariantMap());
    }
    return false;
}

QJSValue NetworkAccessManager::post(const QString& url, const QByteArray& data, const QJSValue& headers)
{
    if (!isUrlAllowed(url)) {
        if (m_engine) {
            return m_engine->newErrorObject(QJSValue::GenericError, "Requested URL is not allowed: " + url);
        }
        return QJSValue();
    }

    QNetworkRequest request = QNetworkRequest(QUrl(url));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setHeader(QNetworkRequest::UserAgentHeader, browserUserAgent());
    applyBrowserHeaders(request);
    applyCustomHeaders(request, headers);
    QNetworkReply *reply = m_networkManager.post(request, data);

    QEventLoop loop;
    connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();

    QJSValue result;
    if (reply->error() == QNetworkReply::NoError) {
        QByteArray responseData = reply->readAll();
        QJsonParseError parseError;
        QJsonDocument doc = QJsonDocument::fromJson(responseData, &parseError);
        if (parseError.error == QJsonParseError::NoError) {
            if (doc.isObject() && m_engine) {
                result = m_engine->toScriptValue(doc.object().toVariantMap());
            } else if (doc.isArray() && m_engine) {
                result = m_engine->toScriptValue(doc.array().toVariantList());
            } else if (m_engine) {
                result = m_engine->toScriptValue(QString::fromUtf8(responseData));
            }
        } else if (m_engine) {
            result = m_engine->toScriptValue(QString::fromUtf8(responseData));
        }
    } else {
        if (solveChallenge(reply, url)) {
            reply->deleteLater();
            return this->post(url, data);
        }

        qWarning() << "Network POST request failed:" << reply->errorString();
        if (m_engine) {
            QJsonObject errorObject;
            errorObject["error"] = reply->errorString();
            result = m_engine->toScriptValue(errorObject.toVariantMap());
        }
    }

    reply->deleteLater();
    return result;
}

void NetworkAccessManager::onReplyFinished(QNetworkReply* reply)
{
    // This slot is connected to m_networkManager.finished,
    // but our QJSValue returning methods use QEventLoop for synchronous processing.
    // So this might not be directly used for returning values to JS in this synchronous model.
    // It could be used for logging or general error handling.
    if (reply->error() != QNetworkReply::NoError) {
        qWarning() << "Asynchronous reply error (not caught by QJSValue methods):" << reply->errorString();
    }
    // reply->deleteLater(); // Handled by the QJSValue methods
}

void NetworkAccessManager::handleCloudflareIntercept(const QString& url)
{
    // Implementation for Cloudflare handling
    qDebug() << "Cloudflare intercept for:" << url;
}

bool NetworkAccessManager::isUrlAllowed(const QString& urlString) const
{
    QUrl url(urlString);
    
    // Check HTTPS enforcement
    bool enforceHttps = PreferenceManager::instance().value(PreferenceManager::ENFORCE_HTTPS, false).toBool();
    if (enforceHttps && url.scheme().toLower() == "http") {
        qWarning() << "Blocking insecure request due to HTTPS enforcement:" << urlString;
        return false;
    }

    // Check base URL restriction for untrusted extensions
    if (!m_isTrusted && !m_allowedBaseUrl.isEmpty()) {
        QUrl baseUrl(m_allowedBaseUrl);
        QString reqHost = url.host().toLower();
        QString baseHost = baseUrl.host().toLower();
        QString rootDomain = baseHost.startsWith("www.") ? baseHost.mid(4) : baseHost;

        bool sameDomain = (reqHost == baseHost) || 
                          (reqHost == rootDomain) || 
                          reqHost.endsWith("." + rootDomain);
        if (!sameDomain) {
            qWarning() << "Blocking cross-domain request from untrusted extension:" << urlString 
                       << "(Allowed domain:" << baseUrl.host() << ")";
            return false;
        }
    }

    return true;
}
