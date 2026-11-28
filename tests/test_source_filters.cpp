// Contract tests for the optional advanced-filter seam: extensions may expose
// getFilterList() and accept a third `filters` argument on getSearchManga;
// older extensions without them keep working (quiet fallback).
#include <QTest>
#include <QObject>
#include <QTemporaryDir>
#include <QFile>
#include "../src/source/JavascriptSource.h"

namespace {
bool writeScript(const QString& path, const QStringList& lines)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    f.write(lines.join('\n').toUtf8());
    f.close();
    return true;
}

const QStringList kWithFilters = {
    "var source = {",
    "  name: \"FilterTest\", id: 1234567, lang: \"en\",",
    "  baseUrl: \"https://filtertest.example\",",
    "  supportsLatest: true,",
    "  getSearchManga: function (query, page, filters) {",
    "    var count = filters ? filters.length : 0;",
    "    return [{ url: \"https://filtertest.example/m/\" + page,",
    "              title: query + \"|\" + count }];",
    "  },",
    "  getFilterList: function () {",
    "    return [",
    "      { type: \"Select\", name: \"Status\", values: [\"Any\", \"Ongoing\"] },",
    "      { type: \"CheckBox\", name: \"Completed\", value: false }",
    "    ];",
    "  }",
    "};"
};

const QStringList kWithoutFilters = {
    "var source = {",
    "  name: \"PlainTest\", id: 7654321, lang: \"en\",",
    "  baseUrl: \"https://plaintest.example\",",
    "  supportsLatest: false,",
    "  getSearchManga: function (query, page) {",
    "    return [{ url: \"https://plaintest.example/m/\" + page,",
    "              title: query + \"|plain\" }];",
    "  }",
    "};"
};
} // namespace

class TestSourceFilters : public QObject
{
    Q_OBJECT

private slots:
    void exposesFilterList();
    void passesFilterStateToSearch();
    void legacyScriptWithoutFiltersStillWorks();
    // Local debugging aid: set MIHONQT_PROBE_EXT=/path/to/script.js to drive
    // a REAL installed extension end-to-end (network included) and dump the
    // descriptor list, built URLs and result sets. Skips everywhere else.
    void realInstalledExtensionProbe();

private:
    QTemporaryDir m_dir;
};

void TestSourceFilters::exposesFilterList()
{
    const QString path = m_dir.filePath("withfilters.js");
    QVERIFY(writeScript(path, kWithFilters));
    JavascriptSource source(path);

    const QVariantList filters = source.getFilterList();
    QCOMPARE(filters.size(), 2);
    const QVariantMap first = filters.first().toMap();
    QCOMPARE(first.value("type").toString(), QStringLiteral("Select"));
    QCOMPARE(first.value("name").toString(), QStringLiteral("Status"));
}

void TestSourceFilters::passesFilterStateToSearch()
{
    const QString path = m_dir.filePath("withfilters.js");
    QVERIFY(writeScript(path, kWithFilters));
    JavascriptSource source(path);

    // Plain 2-arg search reaches the script with an undefined filters value.
    QList<Manga> plain = source.getSearchManga(QStringLiteral("abc"), 1);
    QCOMPARE(plain.size(), 1);
    QCOMPARE(plain.first().title(), QStringLiteral("abc|0"));

    // The 3-arg overload passes the state array through untouched.
    QVariantList state;
    state.append(QVariantMap{{"index", 0}, {"value", 1}});
    state.append(QVariantMap{{"index", 1}, {"value", true}});
    QList<Manga> filtered = source.getSearchManga(QStringLiteral("abc"), 2, state);
    QCOMPARE(filtered.size(), 1);
    QCOMPARE(filtered.first().title(), QStringLiteral("abc|2"));
    QCOMPARE(filtered.first().url(), QStringLiteral("https://filtertest.example/m/2"));
}

void TestSourceFilters::legacyScriptWithoutFiltersStillWorks()
{
    const QString path = m_dir.filePath("nofilters.js");
    QVERIFY(writeScript(path, kWithoutFilters));
    JavascriptSource source(path);

    // Missing getFilterList() -> empty list, no error (quiet optional path).
    QCOMPARE(source.getFilterList().size(), 0);

    // Filtered overload falls back gracefully: the script ignores the extra
    // JS argument and still returns results.
    QList<Manga> result = source.getSearchManga(QStringLiteral("xyz"), 1,
                                                QVariantList{1, 2, 3});
    QCOMPARE(result.size(), 1);
    QCOMPARE(result.first().title(), QStringLiteral("xyz|plain"));
}

void TestSourceFilters::realInstalledExtensionProbe()
{
    const QString path = qEnvironmentVariable("MIHONQT_PROBE_EXT");
    if (path.isEmpty()) QSKIP("set MIHONQT_PROBE_EXT=/path/to/script.js to probe a real extension");

    JavascriptSource source(path);

    const QVariantList filters = source.getFilterList();
    qDebug() << "== getFilterList:" << filters.size() << "entries";
    for (const QVariant& f : filters) {
        const QVariantMap m = f.toMap();
        qDebug() << "  " << m.value("type").toString() << "/" << m.value("name").toString()
                 << "values:" << m.value("values").toStringList() << "default:" << m.value("default");
    }

    QList<Manga> plain = source.getSearchManga(QStringLiteral("solo"), 1);
    qDebug() << "== plain search 'solo':" << plain.size() << "results";
    for (int i = 0; i < qMin(3, plain.size()); ++i)
        qDebug() << "  " << plain[i].title();

    // State shaped like the app sends it after Apply (Sort=Latest Updates,
    // Order=Ascending, Status=Ongoing, Official=Any).
    QVariantList state;
    state.append(QVariantMap{{"type", "select"}, {"name", "Sort"},   {"value", 5}});
    state.append(QVariantMap{{"type", "select"}, {"name", "Order"},  {"value", 1}});
    state.append(QVariantMap{{"type", "select"}, {"name", "Status"}, {"value", 1}});
    state.append(QVariantMap{{"type", "select"}, {"name", "Official"},{"value", 0}});

    QList<Manga> filtered = source.getSearchManga(QStringLiteral("solo"), 1, state);
    qDebug() << "== filtered search (sort=Latest, status=Ongoing):" << filtered.size() << "results";
    for (int i = 0; i < qMin(3, filtered.size()); ++i)
        qDebug() << "  " << filtered[i].title();

    QList<Manga> page2 = source.getSearchManga(QStringLiteral("solo"), 2, state);
    qDebug() << "== filtered page 2:" << page2.size() << "results"
             << (page2.isEmpty() || filtered.isEmpty() ? QString("n/a")
                : page2.first().url() == filtered.first().url() ? QString("SAME first item as page 1")
                : QString("page 2 differs ✓"));
}

QTEST_MAIN(TestSourceFilters)
#include "test_source_filters.moc"
