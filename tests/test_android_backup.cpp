// Unit tests for the Mihon Android backup (.tachibk) parser. The test
// hand-encodes protobuf wire bytes (mirroring the @ProtoNumber schema of the
// Kotlin backup models) and checks gzip/raw parsing and rejection of JSON.
#include <QTest>
#include <QObject>
#include <QTemporaryDir>
#include <QFile>
#include <quazip/quagzipfile.h>
#include "AndroidBackup.h"

namespace {

void writeVarint(QByteArray& out, quint64 v)
{
    while (true) {
        const quint8 b = static_cast<quint8>(v & 0x7F);
        v >>= 7;
        if (v) {
            out.append(static_cast<char>(b | 0x80));
        } else {
            out.append(static_cast<char>(b));
            return;
        }
    }
}

void writeTag(QByteArray& out, quint32 field, quint32 wire)
{
    writeVarint(out, (static_cast<quint64>(field) << 3) | wire);
}

void writeStr(QByteArray& out, quint32 field, const QString& s)
{
    const QByteArray u = s.toUtf8();
    writeTag(out, field, 2);
    writeVarint(out, static_cast<quint64>(u.size()));
    out.append(u);
}

void writeInt(QByteArray& out, quint32 field, quint64 v)
{
    writeTag(out, field, 0);
    writeVarint(out, v);
}

void writeFloat(QByteArray& out, quint32 field, float f)
{
    quint32 v;
    std::memcpy(&v, &f, 4);
    writeTag(out, field, 5);
    for (int i = 0; i < 4; ++i)
        out.append(static_cast<char>((v >> (8 * i)) & 0xFF));
}

void writeMsg(QByteArray& out, quint32 field, const QByteArray& msg)
{
    writeTag(out, field, 2);
    writeVarint(out, static_cast<quint64>(msg.size()));
    out.append(msg);
}

QByteArray makeChapter(const QString& url, const QString& name, const QString& scanlator,
                       bool read, long long lastPageRead, long long dateFetch,
                       long long dateUpload, float number, long long order)
{
    QByteArray b;
    writeStr(b, 1, url);
    writeStr(b, 2, name);
    if (!scanlator.isEmpty()) writeStr(b, 3, scanlator);
    if (read) writeInt(b, 4, 1);
    if (lastPageRead > 0) writeInt(b, 6, static_cast<quint64>(lastPageRead));
    if (dateFetch > 0) writeInt(b, 7, static_cast<quint64>(dateFetch));
    if (dateUpload > 0) writeInt(b, 8, static_cast<quint64>(dateUpload));
    writeFloat(b, 9, number);
    writeInt(b, 10, static_cast<quint64>(order));
    return b;
}

QByteArray makeHistory(const QString& url, long long lastRead, long long readDuration)
{
    QByteArray b;
    writeStr(b, 1, url);
    writeInt(b, 2, static_cast<quint64>(lastRead));
    writeInt(b, 3, static_cast<quint64>(readDuration));
    return b;
}

QByteArray makeManga(bool favorite)
{
    QByteArray m;
    writeInt(m, 1, 2499283573021220255ULL); // MangaDex source id
    writeStr(m, 2, "https://mangadex.org/title/abc");
    writeStr(m, 3, "One Punch");
    writeMsg(m, 16, makeChapter("https://mangadex.org/chapter/1", "Chapter 1", "Team X",
                                true, 3, 1699999999000LL, 1699999000000LL, 1.0f, 0));
    writeMsg(m, 16, makeChapter("https://mangadex.org/chapter/2", "Chapter 2", QString(),
                                false, 0, 0, 0, 2.5f, 1));
    writeMsg(m, 104, makeHistory("https://mangadex.org/chapter/1", 1699999100000LL, 65000));
    if (!favorite) writeInt(m, 100, 0);
    return m;
}

QByteArray makeBackup()
{
    QByteArray b;
    writeMsg(b, 1, makeManga(true));           // favorite default (field absent)
    writeMsg(b, 2, [] {                        // category
        QByteArray c;
        writeStr(c, 1, "Reading");
        writeInt(c, 2, 1);
        return c;
    }());
    return b;
}

bool writeGzip(const QString& path, const QByteArray& data)
{
    QuaGzipFile gz(path);
    if (!gz.open(QIODevice::WriteOnly)) return false;
    gz.write(data);
    gz.close();
    return true;
}

} // namespace

class TestAndroidBackup : public QObject
{
    Q_OBJECT

private slots:
    void parsesGzipBackup();
    void parsesRawBackup();
    void rejectsJson();
    void reportsCorrupt();

private:
    QTemporaryDir m_dir;
};

void TestAndroidBackup::parsesGzipBackup()
{
    const QString path = m_dir.filePath("mihon.tachibk");
    QVERIFY(writeGzip(path, makeBackup()));

    AndroidBackupData data;
    QString err;
    QVERIFY2(parseAndroidBackup(path, data, err), qPrintable(err));

    QCOMPARE(data.mangas.size(), 1);
    const AndroidBackupManga& m = data.mangas.first();
    QCOMPARE(m.source, 2499283573021220255LL);
    QCOMPARE(m.url, QStringLiteral("https://mangadex.org/title/abc"));
    QCOMPARE(m.title, QStringLiteral("One Punch"));
    QCOMPARE(m.favorite, true); // absent proto field -> default true

    QCOMPARE(m.chapters.size(), 2);
    QCOMPARE(m.chapters[0].url, QStringLiteral("https://mangadex.org/chapter/1"));
    QCOMPARE(m.chapters[0].scanlator, QStringLiteral("Team X"));
    QCOMPARE(m.chapters[0].read, true);
    QCOMPARE(m.chapters[0].bookmark, false);
    QCOMPARE(m.chapters[0].lastPageRead, 3LL);
    QCOMPARE(m.chapters[0].dateUpload, 1699999000000LL);
    QVERIFY(qFuzzyCompare(m.chapters[0].chapterNumber, 1.0f));
    QCOMPARE(m.chapters[1].read, false);
    QCOMPARE(m.chapters[1].lastPageRead, 0LL);
    QVERIFY(qFuzzyCompare(m.chapters[1].chapterNumber, 2.5f));

    QCOMPARE(m.history.size(), 1);
    QCOMPARE(m.history[0].url, QStringLiteral("https://mangadex.org/chapter/1"));
    QCOMPARE(m.history[0].lastRead, 1699999100000LL);
    QCOMPARE(m.history[0].readDuration, 65000LL);

    QCOMPARE(data.categories.size(), 1);
    QCOMPARE(data.categories[0].name, QStringLiteral("Reading"));
    QCOMPARE(data.categories[0].order, 1LL);
}

void TestAndroidBackup::parsesRawBackup()
{
    const QString path = m_dir.filePath("raw.tachibk");
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(makeBackup());
    f.close();

    AndroidBackupData data;
    QString err;
    QVERIFY2(parseAndroidBackup(path, data, err), qPrintable(err));
    QCOMPARE(data.mangas.size(), 1);
}

void TestAndroidBackup::rejectsJson()
{
    const QString path = m_dir.filePath("json.tachibk");
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("{\"some\": \"json backup\"}");
    f.close();

    AndroidBackupData data;
    QString err;
    QVERIFY(!parseAndroidBackup(path, data, err));
    QVERIFY(err.contains("tachibk"));
}

void TestAndroidBackup::reportsCorrupt()
{
    // Truncated varint inside the manga message -> malformed protobuf.
    QByteArray b = makeBackup();
    b.truncate(b.size() - 10);

    const QString path = m_dir.filePath("corrupt.tachibk");
    QVERIFY(writeGzip(path, b));

    AndroidBackupData data;
    QString err;
    QVERIFY(!parseAndroidBackup(path, data, err));
    QVERIFY(err.contains("corrupt"));
}

QTEST_MAIN(TestAndroidBackup)
#include "test_android_backup.moc"
