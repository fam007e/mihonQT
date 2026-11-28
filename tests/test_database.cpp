#include <QTest>
#include <QObject>
#include <QSqlDatabase>
#include <QSqlQuery>
#include "../src/database/DatabaseManager.h"
#include "../src/database/MangaRepository.h"
#include "../src/database/ChapterRepository.h"
#include "../src/model/Manga.h"
#include "../src/model/Chapter.h"
#include "../src/model/ChapterSort.h"
#include "../src/source/model/SChapter.h"
#include <algorithm>

class TestDatabase : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void testMangaInsertAndNotesDefault();
    void testChapterInsertAndOrder();
    void testSyncChaptersPreservesSourceOrderAndReadState();
};

void TestDatabase::initTestCase()
{
    // Initialize in-memory database
    bool ok = DatabaseManager::instance().openDatabase(":memory:");
    QVERIFY(ok);
}

void TestDatabase::cleanupTestCase()
{
    DatabaseManager::instance().closeDatabase();
}

void TestDatabase::testMangaInsertAndNotesDefault()
{
    MangaRepository& repo = DatabaseManager::instance().mangaRepository();

    // Create manga with empty notes (which was failing before schema/repo fix)
    Manga manga;
    manga.setTitle("Test Manga");
    manga.setUrl("/manga/test");
    manga.setSource(1234567);
    manga.setNotes(""); // empty notes

    bool inserted = repo.insertManga(manga);
    QVERIFY(inserted);

    Manga fetched = repo.getMangaByUrl("/manga/test", 1234567);
    QVERIFY(fetched.id() > 0);
    QCOMPARE(fetched.title(), QString("Test Manga"));
    QCOMPARE(fetched.notes(), QString(""));
}

void TestDatabase::testChapterInsertAndOrder()
{
    MangaRepository& mangaRepo = DatabaseManager::instance().mangaRepository();
    ChapterRepository& chapterRepo = DatabaseManager::instance().chapterRepository();

    Manga manga = mangaRepo.getMangaByUrl("/manga/test", 1234567);
    QVERIFY(manga.id() > 0);

    // Insert chapters in a transaction
    QSqlDatabase::database().transaction();
    for (int i = 0; i < 5; ++i) {
        Chapter chap(
            -1,
            manga.id(),
            QString("/manga/test/ch%1").arg(i + 1),
            QString("Chapter %1").arg(i + 1),
            "ScanGroup",
            false,
            false,
            0,
            static_cast<float>(i + 1),
            4 - i, // sourceOrder (0 = newest)
            0,
            1000 + i,
            0,
            0,
            0
        );
        QVERIFY(chapterRepo.insertChapter(chap));
    }
    QSqlDatabase::database().commit();

    QList<Chapter> chapters = chapterRepo.getChaptersByMangaId(manga.id());
    QCOMPARE(chapters.size(), 5);
}

void TestDatabase::testSyncChaptersPreservesSourceOrderAndReadState()
{
    MangaRepository& mangaRepo = DatabaseManager::instance().mangaRepository();
    ChapterRepository& chapterRepo = DatabaseManager::instance().chapterRepository();

    Manga manga;
    manga.setTitle("Long Manga");
    manga.setUrl("/manga/long");
    manga.setSource(1234567);
    manga.setChapterFlags(Manga::CHAPTER_SORT_ASC); // User toggled ↑ (Ch 1 first)
    QVERIFY(mangaRepo.insertManga(manga));
    Manga savedManga = mangaRepo.getMangaByUrl("/manga/long", 1234567);
    QVERIFY(savedManga.id() > 0);

    // Initial sync: newest first [Ch 3, Ch 2, Ch 1]
    QList<SChapter> initial;
    initial.append(SChapter("/ch3", "Chapter 3", 300, 3.0f));
    initial.append(SChapter("/ch2", "Chapter 2", 200, 2.0f));
    initial.append(SChapter("/ch1", "Chapter 1", 100, 1.0f));
    QVERIFY(chapterRepo.syncChapters(savedManga.id(), initial));

    QList<Chapter> afterInitial = chapterRepo.getChaptersByMangaId(savedManga.id());
    QCOMPARE(afterInitial.size(), 3);
    // Mark Ch 1 as read with progress
    for (Chapter ch : afterInitial) {
        if (ch.url() == "/ch1") {
            ch.setIsRead(true);
            ch.setBookmark(true);
            ch.setLastPageRead(12);
            QVERIFY(chapterRepo.updateChapter(ch));
        }
    }

    // Later sync: two new chapters released [Ch 5, Ch 4, Ch 3, Ch 2, Ch 1]
    QList<SChapter> updated;
    updated.append(SChapter("/ch5", "Chapter 5", 500, 5.0f));
    updated.append(SChapter("/ch4", "Chapter 4", 400, 4.0f));
    updated.append(SChapter("/ch3", "Chapter 3", 300, 3.0f));
    updated.append(SChapter("/ch2", "Chapter 2", 200, 2.0f));
    updated.append(SChapter("/ch1", "Chapter 1", 100, 1.0f));
    QVERIFY(chapterRepo.syncChapters(savedManga.id(), updated));

    QList<Chapter> synced = chapterRepo.getChaptersByMangaId(savedManga.id());
    QCOMPARE(synced.size(), 5);

    // Ascending UI sort (↑) must yield Ch 1, Ch 2, Ch 3, Ch 4, Ch 5 (not 4, 5, 1, 2, 3)
    std::sort(synced.begin(), synced.end(), getChapterComparator(savedManga, savedManga.sortDescending()));
    QCOMPARE(synced[0].url(), QString("/ch1"));
    QCOMPARE(synced[1].url(), QString("/ch2"));
    QCOMPARE(synced[2].url(), QString("/ch3"));
    QCOMPARE(synced[3].url(), QString("/ch4"));
    QCOMPARE(synced[4].url(), QString("/ch5"));

    // Read / bookmark / page progress on existing chapter must be preserved
    QVERIFY(synced[0].isRead());
    QVERIFY(synced[0].bookmark());
    QCOMPARE(synced[0].lastPageRead(), 12L);
}

QTEST_MAIN(TestDatabase)
#include "test_database.moc"
