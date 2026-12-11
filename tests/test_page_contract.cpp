// Contract tests for reader pages (url + per-page request headers, lazy
// resolution), the raw-bytes fetch, the capped sleep, and the optional
// empty-listing hint.
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJSEngine>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSet>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtConcurrent/QtConcurrent>
#include <QTest>
#include "../src/config/PreferenceManager.h"
#include "../src/network/NetworkAccessManager.h"
#include "../src/source/ExtensionManager.h"
#include "../src/source/HtmlParser.h"
#include "../src/source/JavascriptSource.h"
#include "../src/source/model/SChapter.h"
#include "../src/util/ImageTransform.h"
#include "model/Chapter.h"

namespace {

// What a probe script reports through when run in the real engine
// (realExtensionScript): its `console` too.
class ProbeHarness : public QObject
{
    Q_OBJECT
public:
    explicit ProbeHarness(QObject* parent = nullptr) : QObject(parent) {}

    int passed = 0;
    int failed = 0;
    void setEngine(QJSEngine* engine) { m_engine = engine; }

    Q_INVOKABLE void check(bool ok, const QString& label)
    {
        if (ok) ++passed; else ++failed;
        qInfo().noquote() << (ok ? "  ok  " : "  FAIL") << label;
    }
    Q_INVOKABLE void log(const QString& text) { qInfo().noquote() << text; }
    // A saved page to replay a parser against without the network
    Q_INVOKABLE QString readFile(const QString& path)
    {
        QFile f(path);
        return f.open(QIODevice::ReadOnly | QIODevice::Text) ? QString::fromUtf8(f.readAll()) : QString();
    }
    // Evaluates another built source next to the one under test and hands
    // back its `source`; function scope keeps the file's own globals.
    Q_INVOKABLE QJSValue load(const QString& path)
    {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return QJSValue();
        return m_engine->evaluate("(function () {\n" + QString::fromUtf8(f.readAll()) + "\nreturn source;\n})()", path);
    }

private:
    QJSEngine* m_engine = nullptr;
};

bool writeScript(const QString& path, const QString& body)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    f.write(body.toUtf8());
    return true;
}

// Answers every request with the same body; records what the client sent.
class RawServer
{
public:
    explicit RawServer(const QByteArray& body) : m_body(body)
    {
        m_server.listen(QHostAddress::LocalHost, 0);
        QObject::connect(&m_server, &QTcpServer::newConnection, &m_server, [this]() {
            QTcpSocket* socket = m_server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket]() {
                m_requests += socket->readAll();
                if (!m_requests.contains("\r\n\r\n")) return;
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: "
                              + QByteArray::number(m_body.size()) + "\r\nConnection: close\r\n\r\n" + m_body);
                socket->disconnectFromHost();
            });
            QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        });
    }

    QString url(const QString& path) const
    {
        return QStringLiteral("http://127.0.0.1:%1%2").arg(m_server.serverPort()).arg(path);
    }

    QByteArray requests() const { return m_requests; }

private:
    QTcpServer m_server;
    QByteArray m_body;
    QByteArray m_requests;
};

QString quote(const QString& s)
{
    return QLatin1Char('"') + s + QLatin1Char('"');
}

// Blocks until the reply finishes and hands back the body.
QByteArray download(const QString& url, const QMap<QByteArray, QByteArray>& headers, const QString& referer)
{
    QNetworkAccessManager nam;
    QNetworkRequest request{QUrl(url)};
    NetworkAccessManager::applyImageHeaders(request, referer);
    for (auto it = headers.constBegin(); it != headers.constEnd(); ++it) {
        request.setRawHeader(it.key(), it.value());
    }
    QNetworkReply* reply = nam.get(request);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();
    const QByteArray body = reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray();
    reply->deleteLater();
    return body;
}

} // namespace

class TestPageContract : public QObject
{
    Q_OBJECT

private slots:
    void pagesAsStringsAndObjects();
    void pageHeadersArePassedThrough();
    void lazyPages();
    void lazyPagesResolveOffTheUiThread();
    void parsedHtmlDoesNotOutliveItsCall();
    void emptyListingHint();
    void getBytesReturnsRawBody();
    void getBytesFailures();
    void sleepIsCapped();
    void randomUUIDIsVersion4();
    void engineHandedOverArrays();
    void packageNameFallsBackToTheWholeFileName();
    // Local debugging aid: drive a REAL extension end-to-end through the
    // engine (network included) the way the reader does:
    //   MIHONQT_PROBE_EXT=/path/to/<pkg>.js  MIHONQT_PROBE_QUERY=<query or link>
    //   MIHONQT_PROBE_TRUSTED=1 (cross-host sources)  MIHONQT_PROBE_IMAGE=1 (fetch page 1)
    //   MIHONQT_PROBE_PICK=<title text> (which search result to open; default first)
    //   MIHONQT_PROBE_SAVE=<file.png> (write the decoded first page to look at it)
    //   MIHONQT_PROBE_PKG=<pkg> (defaults to the file name without ".js")
    // MIHONQT_PROBE_TRUSTED=1 borrows the user's trust list for the run and
    // restores it on exit. Skips everywhere else. Run it with a scratch
    // XDG_CONFIG_HOME.
    void realExtensionProbe();
    // Local debugging aid: run a test script inside the real engine — the
    // real Html parser and CSS engine included, which no Node shim has —
    // against a REAL extension, live:
    //   MIHONQT_PROBE_EXT=/path/to/<pkg>.js  MIHONQT_PROBE_SCRIPT=/path/to/test.js
    //   MIHONQT_PROBE_TRUSTED=1 (cross-host sources)
    // The script defines probe(h): h.check(ok, label) and h.log(text) report,
    // h.load(file) evaluates another built source and returns its `source`,
    // h.readFile(file) reads a saved page to replay against. Run it with
    // `timeout -k`: an abort inside the test hangs QtTest's crash handler.
    // Skips everywhere else. Run it with a scratch XDG_CONFIG_HOME.
    void realExtensionScript();

private:
    QTemporaryDir m_dir;
};

void TestPageContract::pagesAsStringsAndObjects()
{
    const QString path = m_dir.filePath("pages.js");
    QVERIFY(writeScript(path, QStringLiteral(
        "var source = { name: \"PagesTest\", id: 1234567, lang: \"en\", baseUrl: \"https://pages.example\",\n"
        "  getPageList: function (id, url) {\n"
        "    return [\"/p/1.jpg\", { url: \"/p/2.jpg#xor=ab\" }, { url: \"\", headers: {} }, 42, null];\n"
        "  } };")));
    JavascriptSource source(path);

    Chapter chapter;
    chapter.setUrl(QStringLiteral("/read/x/1/1"));
    const QList<SPage> pages = source.getPageList(chapter);
    QCOMPARE(pages.size(), 2);
    QCOMPARE(pages[0].url, QStringLiteral("/p/1.jpg"));
    QVERIFY(pages[0].headers.isEmpty());
    // The fragment stays part of the URL: the reader decodes by it
    QCOMPARE(pages[1].url, QStringLiteral("/p/2.jpg#xor=ab"));
    QVERIFY(pages[1].headers.isEmpty());
}

void TestPageContract::pageHeadersArePassedThrough()
{
    const QString path = m_dir.filePath("headers.js");
    QVERIFY(writeScript(path, QStringLiteral(
        "var source = { name: \"HeadersTest\", id: 1234568, lang: \"en\", baseUrl: \"https://pages.example\",\n"
        "  getPageList: function (id, url) {\n"
        "    return [{ url: \"/p/1.jpg#xor=ab\", headers: { \"Plus-Vw-Token\": \"tok-123\", \"X-Number\": 7 } }];\n"
        "  } };")));
    JavascriptSource source(path);

    Chapter chapter;
    chapter.setUrl(QStringLiteral("/c/1"));
    const QList<SPage> pages = source.getPageList(chapter);
    QCOMPARE(pages.size(), 1);
    QCOMPARE(pages[0].headers.size(), 2);
    QCOMPARE(pages[0].headers.value("Plus-Vw-Token"), QByteArray("tok-123"));
    QCOMPARE(pages[0].headers.value("X-Number"), QByteArray("7"));
}

void TestPageContract::lazyPages()
{
    // A lazy page carries the source's own handle; resolvePageUrl turns it
    // into an image address right before the download (VIZ signs its page
    // URLs for seconds, so they cannot be resolved with the page list)
    const QString path = m_dir.filePath("lazy.js");
    QVERIFY(writeScript(path, QStringLiteral(
        "var source = { name: \"LazyTest\", id: 1234571, lang: \"en\", baseUrl: \"https://lazy.example\",\n"
        "  getPageList: function (id, url) {\n"
        "    return [{ url: \"100/0\", lazy: true },\n"
        "            { url: \"100/1\", lazy: true, headers: { \"X-Stale\": \"from the handle\" } },\n"
        "            \"/plain.jpg\"];\n"
        "  },\n"
        "  resolvePageUrl: function (pageUrl, chapterUrl) {\n"
        "    if (pageUrl === \"100/0\") return \"https://cdn.example/0.jpg#unscramble=viz\";\n"
        "    return { url: \"https://cdn.example/1.jpg\", headers: { \"X-Page\": pageUrl, \"X-Chapter\": chapterUrl } };\n"
        "  } };")));
    JavascriptSource source(path);

    Chapter chapter;
    chapter.setUrl(QStringLiteral("/c/1"));
    const QList<SPage> pages = source.getPageList(chapter);
    QCOMPARE(pages.size(), 3);
    QVERIFY(pages[0].lazy);
    QVERIFY(pages[1].lazy);
    QVERIFY(!pages[2].lazy);

    // A string result: the address may carry a fragment directive
    const SPage first = source.resolvePageUrl(pages[0], chapter);
    QVERIFY(!first.lazy);
    QCOMPARE(first.url, QStringLiteral("https://cdn.example/0.jpg#unscramble=viz"));
    QVERIFY(first.headers.isEmpty());

    // An object result, with the handle and the chapter both handed over
    const SPage second = source.resolvePageUrl(pages[1], chapter);
    QVERIFY(!second.lazy);
    QCOMPARE(second.url, QStringLiteral("https://cdn.example/1.jpg"));
    QCOMPARE(second.headers.size(), 2);
    QCOMPARE(second.headers.value("X-Page"), QByteArray("100/1"));
    QCOMPARE(second.headers.value("X-Chapter"), QByteArray("/c/1"));

    QCOMPARE(source.resolvePageUrl(pages[2], chapter).url, QStringLiteral("/plain.jpg"));

    // A script without resolvePageUrl gets its lazy page back as given
    const QString bare = m_dir.filePath("noresolve.js");
    QVERIFY(writeScript(bare, QStringLiteral(
        "var source = { name: \"NoResolveTest\", id: 1234572, lang: \"en\", baseUrl: \"https://lazy.example\",\n"
        "  getPageList: function () { return [{ url: \"handle\", lazy: true }]; } };")));
    JavascriptSource bareSource(bare);
    const QList<SPage> barePages = bareSource.getPageList(chapter);
    QCOMPARE(barePages.size(), 1);
    QVERIFY(barePages[0].lazy);
    const SPage unresolved = bareSource.resolvePageUrl(barePages[0], chapter);
    QCOMPARE(unresolved.url, QStringLiteral("handle"));
    QVERIFY(!unresolved.lazy);

    // A resolvePageUrl that throws leaves nothing to download
    const QString failing = m_dir.filePath("failing.js");
    QVERIFY(writeScript(failing, QStringLiteral(
        "var source = { name: \"FailingTest\", id: 1234575, lang: \"en\", baseUrl: \"https://lazy.example\",\n"
        "  getPageList: function () { return [{ url: \"handle\", lazy: true }]; },\n"
        "  resolvePageUrl: function () { throw new Error('no address for this page'); } };")));
    JavascriptSource failingSource(failing);
    const QList<SPage> failingPages = failingSource.getPageList(chapter);
    // The failure is logged once, as every script failure is
    QTest::ignoreMessage(QtCriticalMsg, "JavaScript function ' \"resolvePageUrl\" ' failed: "
                                        "\"Error: no address for this page\" at line 3");
    const SPage failed = failingSource.resolvePageUrl(failingPages[0], chapter);
    QVERIFY(failed.url.isEmpty());
    QVERIFY(failed.headers.isEmpty());
}

void TestPageContract::lazyPagesResolveOffTheUiThread()
{
    // The reader resolves lazy pages on a worker thread (it is a network
    // round trip for most sources), the way the browse listings call theirs
    RawServer server(R"({"token":"abc123"})");

    const QString path = m_dir.filePath("worker.js");
    QVERIFY(writeScript(path, QStringLiteral(
        "var source = { name: \"WorkerTest\", id: 1234576, lang: \"en\", baseUrl: \"%1\",\n"
        "  getPageList: function () { return [{ url: \"9#2\", lazy: true }]; },\n"
        "  resolvePageUrl: function (pageUrl, chapterUrl) {\n"
        "    var parts = pageUrl.split('#');\n"
        "    var answer = Network.get(\"%1/token\");\n"
        "    return { url: 'https://cdn.example/' + parts[0] + '/' + parts[1] + '.jpg?token=' + answer.token,\n"
        "             headers: { 'X-Chapter': chapterUrl } };\n"
        "  } };").arg(server.url(""))));
    JavascriptSource source(path);

    Chapter chapter;
    chapter.setUrl(QStringLiteral("/c/1"));
    const QList<SPage> pages = source.getPageList(chapter);
    QCOMPARE(pages.size(), 1);
    QVERIFY(pages[0].lazy);

    QFuture<SPage> future = QtConcurrent::run([&source, page = pages.first(), chapter]() {
        return source.resolvePageUrl(page, chapter);
    });
    // Not waitForFinished(): the test server lives on this thread and has to
    // keep answering while the worker waits on it — as the reader's does
    QFutureWatcher<SPage> watcher;
    QSignalSpy finished(&watcher, &QFutureWatcherBase::finished);
    watcher.setFuture(future);
    QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 15000);
    const SPage resolved = future.result();
    QCOMPARE(resolved.url, QStringLiteral("https://cdn.example/9/2.jpg?token=abc123"));
    QCOMPARE(resolved.headers.value("X-Chapter"), QByteArray("/c/1"));
    QVERIFY(!resolved.lazy);
    QVERIFY(server.requests().contains("GET /token "));
}

void TestPageContract::parsedHtmlDoesNotOutliveItsCall()
{
    // Every call builds an engine and an Html parser to go with it. What
    // Html.parse() read in the call goes with them (the document element
    // belongs to the parser) instead of staying behind for the process.
    QString rows;
    for (int i = 0; i < 2000; ++i) {
        rows += QStringLiteral("<a class=\"row\" href=\"/r/%1\"><div class=\"t\">Row %1</div></a>").arg(i);
    }
    const QString path = m_dir.filePath("html.js");
    QVERIFY(writeScript(path, QStringLiteral(
        "var source = { name: \"HtmlTest\", id: 1234573, lang: \"en\", baseUrl: \"https://html.example\",\n"
        "  getPopularManga: function (page) {\n"
        "    var links = Html.parse('<html><body><section id=\"list\">%1</section></body></html>').select(\"section#list a.row\");\n"
        "    var out = [];\n"
        "    for (var i = 0; i < links.length; i++) {\n"
        "      var t = links[i].select(\"div.t\")[0];\n"
        "      out.push({ url: links[i].attr(\"href\"), title: t ? t.text.trim() : \"\" });\n"
        "    }\n"
        "    return out;\n"
        "  } };").arg(rows)));
    JavascriptSource source(path);

    for (int round = 0; round < 3; ++round) {
        const QList<Manga> list = source.getPopularManga(1);
        QCOMPARE(list.size(), 2000);
        QCOMPARE(list.last().url(), QStringLiteral("/r/1999"));
        QCOMPARE(list.last().title(), QStringLiteral("Row 1999"));
    }
}

void TestPageContract::emptyListingHint()
{
    const QString withHint = m_dir.filePath("hint.js");
    QVERIFY(writeScript(withHint, QStringLiteral(
        "var source = { name: \"HintTest\", id: 1234569, lang: \"en\", baseUrl: \"https://hint.example\",\n"
        "  supportsLatest: false, emptyListingHint: \"Paste a link in the search box\" };")));
    QCOMPARE(JavascriptSource(withHint).emptyListingHint(), QStringLiteral("Paste a link in the search box"));

    const QString withoutHint = m_dir.filePath("nohint.js");
    QVERIFY(writeScript(withoutHint, QStringLiteral(
        "var source = { name: \"NoHintTest\", id: 1234570, lang: \"en\", baseUrl: \"https://nohint.example\" };")));
    QVERIFY(JavascriptSource(withoutHint).emptyListingHint().isEmpty());
}

void TestPageContract::getBytesReturnsRawBody()
{
    // Every byte value, twice: NULs and sequences that are not UTF-8
    QByteArray body;
    for (int i = 0; i < 600; ++i) body.append(char(i & 0xFF));
    RawServer server(body);

    QJSEngine engine;
    // Owned by the engine, as in JavascriptSource::callJsMethod: it has to
    // outlive the JS wrapper that points at it
    auto* net = new NetworkAccessManager(&engine, &engine);
    engine.globalObject().setProperty("Network", engine.newQObject(net));

    const QJSValue bytes = engine.evaluate(QStringLiteral(
        "(function () {"
        "  var b = Network.getBytes(%1), out = [];"
        "  if (typeof b !== 'string') return 'not-a-string:' + JSON.stringify(b);"
        "  for (var i = 0; i < b.length; i++) out.push(('0' + b.charCodeAt(i).toString(16)).slice(-2));"
        "  return b.length + ':' + out.join('');"
        "})()").arg(quote(server.url("/raw"))));
    QCOMPARE(bytes.toString(), QStringLiteral("%1:%2").arg(body.size()).arg(QString::fromLatin1(body.toHex())));

    // get() keeps its old contract: a body that is not JSON comes back as text
    QVERIFY(engine.evaluate(QStringLiteral("typeof Network.get(%1)").arg(quote(server.url("/raw")))).isString());

    // The request went out with the browser headers every extension call gets
    QVERIFY(server.requests().contains("User-Agent: "));
}

void TestPageContract::getBytesFailures()
{
    QTcpServer probe;
    probe.listen(QHostAddress::LocalHost, 0);
    const int closedPort = probe.serverPort();
    probe.close();

    QJSEngine engine;
    // Owned by the engine, as in JavascriptSource::callJsMethod: it has to
    // outlive the JS wrapper that points at it
    auto* net = new NetworkAccessManager(&engine, &engine);
    engine.globalObject().setProperty("Network", engine.newQObject(net));

    // Unreachable host: the {error} object every failed fetch returns
    const QJSValue failed = engine.evaluate(QStringLiteral(
        "Network.getBytes('http://127.0.0.1:%1/x')").arg(closedPort));
    QVERIFY(failed.isObject());
    QVERIFY(failed.property("error").isString());

    // Untrusted sources stay sandboxed to their base URL
    net->setTrusted(false);
    net->setAllowedBaseUrl(QStringLiteral("https://allowed.example"));
    QVERIFY(engine.evaluate(QStringLiteral("Network.getBytes('https://other.example/x')")).isError());
    QVERIFY(engine.evaluate(QStringLiteral("Network.get('https://other.example/x')")).isError());
}

void TestPageContract::sleepIsCapped()
{
    QJSEngine engine;
    // Owned by the engine, as in JavascriptSource::callJsMethod: it has to
    // outlive the JS wrapper that points at it
    auto* net = new NetworkAccessManager(&engine, &engine);
    engine.globalObject().setProperty("Network", engine.newQObject(net));

    QElapsedTimer timer;
    timer.start();
    engine.evaluate(QStringLiteral("Network.sleep(30)"));
    QVERIFY(timer.elapsed() >= 25);

    timer.restart();
    engine.evaluate(QStringLiteral("Network.sleep(3600000)"));
    QVERIFY(timer.elapsed() < 5500); // capped at 5 s, not an hour
}

void TestPageContract::randomUUIDIsVersion4()
{
    QJSEngine engine;
    // Owned by the engine, as in JavascriptSource::callJsMethod: it has to
    // outlive the JS wrapper that points at it
    auto* net = new NetworkAccessManager(&engine, &engine);
    engine.globalObject().setProperty("Network", engine.newQObject(net));

    // RFC 4122: the version nibble is 4, the variant nibble 8 to b
    const QRegularExpression shape(
        QStringLiteral("^([0-9a-f]{8})-([0-9a-f]{4})-4([0-9a-f]{3})-[89ab][0-9a-f]{3}-([0-9a-f]{12})$"));
    QSet<QString> seen;
    for (int i = 0; i < 50; ++i) {
        const QString uuid = engine.evaluate(QStringLiteral("Network.randomUUID()")).toString();
        QVERIFY2(shape.match(uuid).hasMatch(), qPrintable(uuid));
        QVERIFY(!seen.contains(uuid));
        seen.insert(uuid);
    }
}

void TestPageContract::engineHandedOverArrays()
{
    // How JSON arrays reach a script: sources rely on `length` + indexing,
    // never on Array.isArray() (see the HiperDex chapter fix)
    RawServer server(R"(["a", {"src": "b"}])");
    QJSEngine engine;
    // Owned by the engine, as in JavascriptSource::callJsMethod: it has to
    // outlive the JS wrapper that points at it
    auto* net = new NetworkAccessManager(&engine, &engine);
    engine.globalObject().setProperty("Network", engine.newQObject(net));

    const QJSValue shape = engine.evaluate(QStringLiteral(
        "(function () {"
        "  var v = Network.get(%1);"
        "  return [typeof v, v.length, typeof v[0], v[1].src, Array.isArray(v)].join('|');"
        "})()").arg(quote(server.url("/list"))));
    qInfo() << "JSON array as the engine hands it over:" << shape.toString();
    QCOMPARE(shape.toString(), QStringLiteral("object|2|string|b|false"));

    // The Array methods applied generically do work on it — Cubari reads a
    // page list that way
    const QJSValue iterated = engine.evaluate(QStringLiteral(
        "(function () {"
        "  var v = Network.get(%1);"
        "  var out = [];"
        "  Array.prototype.forEach.call(v, function (page) { out.push(page); });"
        "  return [out.length, out[0], out[1].src, typeof v.forEach].join('|');"
        "})()").arg(quote(server.url("/list"))));
    qInfo() << "Array methods on an engine-handed array:" << iterated.toString();
    QVERIFY(iterated.toString().startsWith(QStringLiteral("2|a|b|")));
}

void TestPageContract::packageNameFallsBackToTheWholeFileName()
{
    // Without a pkg field the trust list knows a source by its file name
    // without ".js" — the whole of it. The field used to be read as the
    // literal "undefined" when it was missing, so that one name stood for
    // every such source, and "en" would be every English one.
    RawServer server("[]");
    const QString script = QStringLiteral(
        "var source = { name: \"PkgTest\", id: 1234577, lang: \"en\", baseUrl: \"https://base.example\",\n"
        "  getPopularManga: function () { return Network.get(%1); } };");
    const QString dotted = m_dir.filePath("en.sample.js");
    QVERIFY(writeScript(dotted, script.arg(quote(server.url("/list")))));
    JavascriptSource source(dotted);
    const QString plain = m_dir.filePath("plain.js");
    QVERIFY(writeScript(plain, script.arg(quote(server.url("/plain")))));
    JavascriptSource plainSource(plain);

    const QVariant trustBefore = PreferenceManager::instance().value(PreferenceManager::TRUSTED_EXTENSIONS);
    struct RestoreTrust {
        QVariant value;
        ~RestoreTrust() { PreferenceManager::instance().setValue(PreferenceManager::TRUSTED_EXTENSIONS, value); }
    } restoreTrust{trustBefore};
    ExtensionManager& extensions = ExtensionManager::instance();

    // What a missing pkg field used to leave behind: no name to trust by
    extensions.setTrusted(QStringLiteral("undefined"), true);
    source.getPopularManga(1);
    QVERIFY(server.requests().isEmpty());

    // Nor the part before the first dot: that is every English source
    extensions.setTrusted(QStringLiteral("undefined"), false);
    extensions.setTrusted(QStringLiteral("en"), true);
    source.getPopularManga(1);
    QVERIFY(server.requests().isEmpty());

    // Trusted by its whole file name: the request leaves
    extensions.setTrusted(QStringLiteral("en"), false);
    extensions.setTrusted(QStringLiteral("en.sample"), true);
    source.getPopularManga(1);
    QVERIFY(server.requests().contains("GET /list "));

    // A file name without a dot is its package name, as before
    extensions.setTrusted(QStringLiteral("plain"), true);
    plainSource.getPopularManga(1);
    QVERIFY(server.requests().contains("GET /plain "));
}

void TestPageContract::realExtensionProbe()
{
    const QString path = qEnvironmentVariable("MIHONQT_PROBE_EXT");
    if (path.isEmpty()) QSKIP("set MIHONQT_PROBE_EXT=/path/to/<pkg>.js to probe a real extension");
    // completeBaseName, not baseName: "en.mangaplus.js" is "en.mangaplus",
    // while baseName() stops at the first dot and would trust a package
    // that does not exist
    const QString pkg = qEnvironmentVariable("MIHONQT_PROBE_PKG", QFileInfo(path).completeBaseName());
    JavascriptSource source(path);

    // Trust lives in the user's settings. Whatever this probe does to it is
    // put back on every exit path, failed assertions included, so
    // MIHONQT_PROBE_TRUSTED=1 never leaves a source trusted.
    const QVariant trustBefore = PreferenceManager::instance().value(PreferenceManager::TRUSTED_EXTENSIONS);
    struct RestoreTrust {
        QVariant value;
        ~RestoreTrust() { PreferenceManager::instance().setValue(PreferenceManager::TRUSTED_EXTENSIONS, value); }
    } restoreTrust{trustBefore};

    if (qEnvironmentVariableIntValue("MIHONQT_PROBE_TRUSTED") == 1) {
        ExtensionManager::instance().setTrusted(pkg, true);
    }

    const QString query = qEnvironmentVariable("MIHONQT_PROBE_QUERY");
    QList<Manga> found = source.getSearchManga(query, 1);
    qInfo() << "== search" << query << "->" << found.size() << "results";
    for (int i = 0; i < qMin(3, found.size()); ++i) {
        qInfo() << "  " << found[i].title() << found[i].url() << found[i].thumbnailUrl();
    }
    if (found.isEmpty()) {
        found = source.getPopularManga(1);
        qInfo() << "== popular ->" << found.size() << "results";
        for (int i = 0; i < qMin(3, found.size()); ++i) qInfo() << "  " << found[i].title() << found[i].url();
    }
    QVERIFY(!found.isEmpty());
    // MIHONQT_PROBE_PICK=<text>: first result whose title contains it (the
    // raw first hit may be a one-shot with no readable chapters).
    int index = 0;
    const QString pick = qEnvironmentVariable("MIHONQT_PROBE_PICK");
    if (!pick.isEmpty()) {
        for (int i = 0; i < found.size(); ++i) {
            if (found[i].title().contains(pick, Qt::CaseInsensitive)) { index = i; break; }
        }
    }

    const Manga manga = source.getMangaDetails(found[index]);
    qInfo() << "== details" << manga.title() << "|" << manga.author() << "| status" << int(manga.status())
            << "|" << manga.genre() << "|" << manga.thumbnailUrl();
    const QList<SChapter> chapters = source.getChapterList(manga);
    qInfo() << "== chapters" << chapters.size();
    QVERIFY(!chapters.isEmpty());
    qInfo() << "  first" << chapters.first().name() << chapters.first().url() << "last" << chapters.last().name();

    Chapter chapter;
    chapter.setUrl(chapters.last().url());
    const QList<SPage> pages = source.getPageList(chapter);
    qInfo() << "== pages of last chapter" << pages.size();
    for (int i = 0; i < qMin(2, pages.size()); ++i) {
        qInfo() << "  " << pages[i].url.left(110) << pages[i].headers.keys();
    }
    QVERIFY(!pages.isEmpty());

    if (qEnvironmentVariableIntValue("MIHONQT_PROBE_IMAGE") != 1) return;
    // Exactly what the reader does for page 1: a lazy page is resolved
    // first, then headers + fragment transform
    const bool lazy = pages.first().lazy;
    QElapsedTimer resolveTimer;
    resolveTimer.start();
    const SPage first = lazy ? source.resolvePageUrl(pages.first(), chapter) : pages.first();
    qInfo() << "== page 1" << (lazy ? "lazy, resolved in" : "") << resolveTimer.elapsed() << "ms"
            << first.url.left(110) << first.headers.keys();
    QString pageUrl = first.url;
    if (pageUrl.startsWith(QLatin1Char('/'))) pageUrl = source.baseUrl() + pageUrl;
    const QByteArray bytes = download(pageUrl, first.headers, source.baseUrl());
    qInfo() << "== page 1 bytes" << bytes.size() << "after" << resolveTimer.elapsed() << "ms";
    QVERIFY(!bytes.isEmpty());
    const QImage image = ImageTransform::loadPage(pageUrl, bytes);
    qInfo() << "== page 1 decoded" << image.size();
    QVERIFY(!image.isNull());
    const QString save = qEnvironmentVariable("MIHONQT_PROBE_SAVE");
    if (!save.isEmpty()) {
        QVERIFY(image.save(save));
        qInfo() << "== page 1 saved" << save;
    }
}

void TestPageContract::realExtensionScript()
{
    const QString path = qEnvironmentVariable("MIHONQT_PROBE_EXT");
    const QString scriptPath = qEnvironmentVariable("MIHONQT_PROBE_SCRIPT");
    if (path.isEmpty() || scriptPath.isEmpty()) {
        QSKIP("set MIHONQT_PROBE_EXT and MIHONQT_PROBE_SCRIPT to run a script in the real engine");
    }
    JavascriptSource source(path);
    QFile sourceFile(path);
    QVERIFY(sourceFile.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString sourceScript = QString::fromUtf8(sourceFile.readAll());
    QFile scriptFile(scriptPath);
    QVERIFY(scriptFile.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString script = QString::fromUtf8(scriptFile.readAll());

    // The globals a source call gets, set up the way callJsMethod does:
    // owned by the engine, so they outlive the JS wrappers that point at them.
    // The harness itself is given a parent on purpose — an engine takes
    // JavaScript ownership of a parentless QObject and deletes it with
    // itself, which a stack object does not survive.
    QObject harnessOwner;
    ProbeHarness harness(&harnessOwner);
    QJSEngine engine;
    harness.setEngine(&engine);
    engine.globalObject().setProperty("console", engine.newQObject(&harness));
    HtmlParser* htmlParser = new HtmlParser(&engine);
    engine.globalObject().setProperty("Html", engine.newQObject(htmlParser));
    NetworkAccessManager* net = new NetworkAccessManager(&engine, &engine);
    net->setAllowedBaseUrl(source.baseUrl());
    net->setTrusted(qEnvironmentVariableIntValue("MIHONQT_PROBE_TRUSTED") == 1);
    engine.globalObject().setProperty("Network", engine.newQObject(net));

    QJSValue result = engine.evaluate(sourceScript, path);
    QVERIFY2(!result.isError(), qPrintable(result.toString()));
    result = engine.evaluate(script, scriptPath);
    QVERIFY2(!result.isError(), qPrintable(result.toString()));
    const QJSValue probe = engine.globalObject().property("probe");
    QVERIFY2(probe.isCallable(), "the script must define probe(h)");
    result = probe.call(QJSValueList() << engine.newQObject(&harness));
    QVERIFY2(!result.isError(), qPrintable(result.toString() + " (line "
                                              + QString::number(result.property("lineNumber").toInt()) + ")"));
    qInfo() << "== probe:" << harness.passed << "passed," << harness.failed << "failed";
    QVERIFY(harness.passed > 0);
    QCOMPARE(harness.failed, 0);
}

QTEST_MAIN(TestPageContract)
#include "test_page_contract.moc"
