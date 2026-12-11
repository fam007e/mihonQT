// The Extensions screen (More > Extensions): rows come out alphabetical by
// name whatever order the repository index uses, Refresh fetches the index
// again, and a repository that cannot be reached keeps its rows. The screen
// runs against a local index server, so nothing here touches the network.
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QHostAddress>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QScrollBar>
#include <QScopedPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QVariant>
#include "../src/config/PreferenceManager.h"
#include "../src/source/ExtensionIndex.h"
#include "../src/source/ExtensionManager.h"
#include "../src/ui/ExtensionManagerView.h"

namespace {

// Answers every GET with `body` (or a 503 when `status` says so) and counts
// the requests
class IndexServer
{
public:
    QByteArray body;
    int status = 200;

    IndexServer()
    {
        m_server.listen(QHostAddress::LocalHost, 0);
        QObject::connect(&m_server, &QTcpServer::newConnection, &m_server, [this]() {
            QTcpSocket* socket = m_server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket]() {
                // The request head may arrive in pieces
                const QByteArray request = socket->property("request").toByteArray() + socket->readAll();
                socket->setProperty("request", request);
                if (!request.contains("\r\n\r\n")) return;
                ++m_requests;
                const QByteArray head = status == 200
                    ? "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                    : "HTTP/1.1 503 Service Unavailable\r\nContent-Type: text/plain\r\n";
                socket->write(head + "Content-Length: " + QByteArray::number(body.size())
                              + "\r\nConnection: close\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
            QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        });
    }

    QString baseUrl() const
    {
        return QStringLiteral("http://127.0.0.1:%1").arg(m_server.serverPort());
    }

    int requests() const { return m_requests; }

private:
    QTcpServer m_server;
    int m_requests = 0;
};

QByteArray indexJson(const QList<ExtensionIndexEntry>& entries)
{
    QJsonArray array;
    for (const ExtensionIndexEntry& entry : entries) {
        QJsonObject object;
        object["name"] = entry.name;
        object["pkg"] = entry.pkg;
        object["apk"] = entry.pkg + ".js";
        object["lang"] = entry.lang;
        object["version"] = entry.version;
        object["code"] = static_cast<qint64>(entry.code);
        object["nsfw"] = 0;
        array.append(object);
    }
    return QJsonDocument(array).toJson(QJsonDocument::Compact);
}

// What ExtensionRepoManager keeps as its repository list
QByteArray repoListJson(const QString& baseUrl)
{
    QJsonObject repo;
    repo["baseUrl"] = baseUrl;
    repo["name"] = baseUrl;
    return QJsonDocument(QJsonArray{repo}).toJson(QJsonDocument::Compact);
}

// The bare name of every row, top to bottom
QStringList rowNames(QListWidget* list)
{
    QStringList names;
    for (int i = 0; i < list->count(); ++i)
        names << list->item(i)->data(Qt::UserRole + 3).toString();
    return names;
}

// The one button of a row: its Trust toggle
QPushButton* trustButtonOf(QListWidget* list, int row)
{
    return list->itemWidget(list->item(row))->findChild<QPushButton*>();
}

QString headerText(QWidget* view)
{
    const QList<QLabel*> labels = view->findChildren<QLabel*>();
    for (QLabel* label : labels) {
        if (label->text().startsWith("Available Extensions")) return label->text();
    }
    return QString();
}

} // namespace

class TestExtensionList : public QObject
{
    Q_OBJECT

private slots:
    void sortsByNameAndKeepsLanguagesTogether();
    void parsesIndexAndBuildsDownloadUrls();
    void listsAlphabeticallyRefreshesAndKeepsRows();
};

void TestExtensionList::sortsByNameAndKeepsLanguagesTogether()
{
    // In index order: the nine language variants of one source would be
    // scattered down the list
    QList<ExtensionIndexEntry> entries = {
        {"weebcentral", "en.weebcentral", "en", "1.6.28", {}, 28},
        {"MANGA Plus by SHUEISHA", "ru.mangaplus", "ru", "1.6.69", {}, 69},
        {"Asura Scans", "en.asurascans", "en", "1.6.5", {}, 5},
        {"MANGA Plus by SHUEISHA", "de.mangaplus", "de", "1.6.69", {}, 69},
        {"mangadex", "all.mangadex", "all", "1.7.0", {}, 70},
        {"MANGA Plus by SHUEISHA", "en.mangaplus", "en", "1.6.69", {}, 69},
    };
    QStringList pkgs;
    for (const ExtensionIndexEntry& entry : sortExtensionsByName(entries))
        pkgs << entry.pkg;
    // "MANGA Plus" sorts on its space before "mangadex"; the three languages
    // of one source then follow each other
    QCOMPARE(pkgs, QStringList({"en.asurascans", "de.mangaplus", "en.mangaplus", "ru.mangaplus",
                                "all.mangadex", "en.weebcentral"}));
}

void TestExtensionList::parsesIndexAndBuildsDownloadUrls()
{
    const char* json = R"([
        {"name": "Alpha", "pkg": "en.alpha", "apk": "en.alpha.js", "lang": "en", "code": 3, "version": "1.0.3", "nsfw": 0},
        {"name": "No package"},
        {"name": "Beta", "pkg": "en.beta", "lang": "en", "code": "7"}
    ])";
    const QList<ExtensionIndexEntry> entries = parseExtensionIndex(json, "https://example.test/repo/");
    QCOMPARE(entries.size(), 2);
    QCOMPARE(entries[0].name, QString("Alpha"));
    QCOMPARE(entries[0].code, 3);
    QCOMPARE(entries[0].downloadUrl, QString("https://example.test/repo/apk/en.alpha.js"));
    QCOMPARE(entries[1].code, 7);
    QCOMPARE(entries[1].downloadUrl, QString("https://example.test/repo/scripts/en.beta.js"));
    // A base URL without the trailing slash joins the same way
    QCOMPARE(parseExtensionIndex(json, "https://example.test/repo")[1].downloadUrl,
             entries[1].downloadUrl);
    // Not an index at all: nothing to list, and no crash
    QVERIFY(parseExtensionIndex("{\"error\": \"nope\"}", "https://example.test").isEmpty());
    QVERIFY(parseExtensionIndex("not json", "https://example.test").isEmpty());
}

void TestExtensionList::listsAlphabeticallyRefreshesAndKeepsRows()
{
    // The repository and trust lists live in the user's settings. The test
    // points them at its own server and puts both back on every exit path.
    // The repository list is read once, on the manager's first use, which
    // happens inside this test.
    const QVariant reposBefore = PreferenceManager::instance().value("extension_repos");
    const QVariant trustBefore = PreferenceManager::instance().value(PreferenceManager::TRUSTED_EXTENSIONS);
    struct RestoreSettings {
        QVariant repos;
        QVariant trust;
        ~RestoreSettings()
        {
            PreferenceManager::instance().setValue("extension_repos", repos);
            PreferenceManager::instance().setValue(PreferenceManager::TRUSTED_EXTENSIONS, trust);
        }
    } restoreSettings{reposBefore, trustBefore};

    IndexServer server;
    server.body = indexJson({
        {"Zeta", "en.zeta", "en", "1.0.1", {}, 1},
        {"alpha", "en.alpha", "en", "1.0.1", {}, 1},
        {"Mid", "en.mid", "en", "1.0.1", {}, 1},
    });
    PreferenceManager::instance().setValue("extension_repos", repoListJson(server.baseUrl()));

    // Opening the screen loads the index once
    QScopedPointer<ExtensionManagerView> view(new ExtensionManagerView);
    QListWidget* list = view->findChild<QListWidget*>("availableList");
    QPushButton* refresh = view->findChild<QPushButton*>("refreshButton");
    QVERIFY(list != nullptr);
    QVERIFY(refresh != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(list->count(), 3, 5000);
    QCOMPARE(server.requests(), 1);
    QCOMPARE(rowNames(list), QStringList({"alpha", "Mid", "Zeta"}));
    QVERIFY(headerText(view.data()).startsWith("Available Extensions: 3 extensions \xC2\xB7 updated "));
    QVERIFY(refresh->isEnabled());

    // The repository publishes a new extension and a new version: Refresh
    // fetches the index again and the list follows
    server.body = indexJson({
        {"Zeta", "en.zeta", "en", "1.0.2", {}, 2},
        {"alpha", "en.alpha", "en", "1.0.1", {}, 1},
        {"beta", "en.beta", "en", "1.0.1", {}, 1},
        {"Mid", "en.mid", "en", "1.0.1", {}, 1},
    });
    QTest::mouseClick(refresh, Qt::LeftButton);
    QTRY_COMPARE_WITH_TIMEOUT(list->count(), 4, 5000);
    QCOMPARE(server.requests(), 2);
    QCOMPARE(rowNames(list), QStringList({"alpha", "beta", "Mid", "Zeta"}));
    QVERIFY(headerText(view.data()).startsWith("Available Extensions: 4 extensions \xC2\xB7 updated "));

    // Trusting re-renders the rows; it is not another download, and it does
    // not throw the user back to the top of the list
    view->resize(480, 200);
    view->layout()->activate();
    QScrollBar* scroll = list->verticalScrollBar();
    QVERIFY(scroll->maximum() > 0);
    scroll->setValue(scroll->maximum() / 2);
    const int scrolled = scroll->value();
    QPushButton* trust = trustButtonOf(list, 1);
    QVERIFY(trust != nullptr);
    QCOMPARE(trust->text(), "Trust");
    QTest::mouseClick(trust, Qt::LeftButton);
    QTRY_COMPARE(trustButtonOf(list, 1)->text(), QString("Untrust"));
    QCOMPARE(server.requests(), 2);
    QCOMPARE(rowNames(list), QStringList({"alpha", "beta", "Mid", "Zeta"}));
    QCOMPARE(scroll->value(), scrolled);
    QVERIFY(ExtensionManager::instance().isTrusted("en.beta"));

    // Optional look at the rendered screen: MIHONQT_PROBE_SAVE=<file.png>
    const QString save = qEnvironmentVariable("MIHONQT_PROBE_SAVE");
    if (!save.isEmpty()) {
        view->resize(640, 420);
        view->layout()->activate();
        QVERIFY(view->grab().save(save));
    }

    // A repository that cannot be reached keeps its rows and says so
    server.status = 503;
    QTest::mouseClick(refresh, Qt::LeftButton);
    QTRY_COMPARE_WITH_TIMEOUT(server.requests(), 3, 5000);
    QTRY_VERIFY(headerText(view.data()).contains("1 repository unreachable"));
    QCOMPARE(rowNames(list), QStringList({"alpha", "beta", "Mid", "Zeta"}));
    QVERIFY(refresh->isEnabled());
}

QTEST_MAIN(TestExtensionList)
#include "test_extension_list.moc"
