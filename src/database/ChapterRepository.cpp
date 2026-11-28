#include "ChapterRepository.h"
#include "../model/Chapter.h"
#include "../source/model/SChapter.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QDebug>
#include <QVariant>
#include <QDateTime>
#include <QHash>
#include <QSet>
#include <QtNumeric>

ChapterRepository::ChapterRepository()
{
}

bool ChapterRepository::insertChapter(const Chapter& chapter)
{
    QSqlQuery query;
    query.prepare("INSERT INTO chapters (manga_id, url, name, scanlator, read, bookmark, last_page_read, chapter_number, source_order, date_fetch, date_upload, last_modified_at) " // flawfinder: ignore
                  "VALUES (:manga_id, :url, :name, :scanlator, :read, :bookmark, :last_page_read, :chapter_number, :source_order, :date_fetch, :date_upload, :last_modified_at)"); // flawfinder: ignore
    query.bindValue(":manga_id", static_cast<qlonglong>(chapter.mangaId()));
    query.bindValue(":url", chapter.url());
    query.bindValue(":name", chapter.name());
    query.bindValue(":scanlator", chapter.scanlator());
    query.bindValue(":read", chapter.isRead());
    query.bindValue(":bookmark", chapter.bookmark());
    query.bindValue(":last_page_read", static_cast<qlonglong>(chapter.lastPageRead()));
    query.bindValue(":chapter_number", chapter.chapterNumber());
    query.bindValue(":source_order", static_cast<qlonglong>(chapter.sourceOrder()));
    query.bindValue(":date_fetch", static_cast<qlonglong>(chapter.dateFetch()));
    query.bindValue(":date_upload", static_cast<qlonglong>(chapter.dateUpload()));
    query.bindValue(":last_modified_at", static_cast<qlonglong>(chapter.lastModifiedAt()));

    if (!query.exec()) {
        qDebug() << "Error inserting chapter:" << query.lastError().text();
        return false;
    }
    return true;
}

bool ChapterRepository::updateChapter(const Chapter& chapter)
{
    QSqlQuery query;
    query.prepare("UPDATE chapters SET read = :read, bookmark = :bookmark, last_page_read = :last_page_read, last_modified_at = :last_modified_at " // flawfinder: ignore
                  "WHERE _id = :id"); // flawfinder: ignore
    query.bindValue(":read", chapter.isRead());
    query.bindValue(":bookmark", chapter.bookmark());
    query.bindValue(":last_page_read", static_cast<qlonglong>(chapter.lastPageRead()));
    query.bindValue(":last_modified_at", static_cast<qlonglong>(chapter.lastModifiedAt()));
    query.bindValue(":id", static_cast<qlonglong>(chapter.id()));

    if (!query.exec()) {
        qDebug() << "Error updating chapter:" << query.lastError().text();
        return false;
    }
    return true;
}

bool ChapterRepository::syncChapters(long mangaId, const QList<SChapter>& sChapters)
{
    if (mangaId <= 0 || sChapters.isEmpty()) {
        return true; // Preserve existing chapters when fetch returns empty
    }

    QList<SChapter> ordered;
    ordered.reserve(sChapters.size());
    QSet<QString> seenUrls;
    for (const SChapter& sChap : sChapters) {
        if (sChap.url().isEmpty() || seenUrls.contains(sChap.url())) continue;
        seenUrls.insert(sChap.url());
        ordered.append(sChap);
    }
    if (ordered.isEmpty()) return true;

    const QList<Chapter> existingChapters = getChaptersByMangaId(mangaId);
    QHash<QString, Chapter> existingByUrl;
    existingByUrl.reserve(existingChapters.size());
    for (const Chapter& ch : existingChapters) {
        existingByUrl.insert(ch.url(), ch);
    }

    const qint64 now = QDateTime::currentSecsSinceEpoch();
    QSqlDatabase db = QSqlDatabase::database();
    const bool startedTx = db.transaction();

    QSqlQuery updateMetaQuery(db);
    updateMetaQuery.prepare(
        "UPDATE chapters SET name = :name, scanlator = :scanlator, "
        "chapter_number = :chapter_number, source_order = :source_order, "
        "date_upload = :date_upload, last_modified_at = :last_modified_at "
        "WHERE _id = :id");

    for (int i = 0; i < ordered.size(); ++i) {
        const SChapter& sChap = ordered[i];
        const long targetOrder = static_cast<long>(i);
        const double incomingNum = qIsNaN(sChap.chapterNumber())
            ? -1.0
            : static_cast<double>(sChap.chapterNumber());

        auto it = existingByUrl.find(sChap.url());
        if (it != existingByUrl.end()) {
            const Chapter& existing = it.value();
            const bool changed = existing.sourceOrder() != targetOrder
                || existing.name() != sChap.name()
                || existing.scanlator() != sChap.scanlator()
                || existing.chapterNumber() != incomingNum
                || existing.dateUpload() != sChap.dateUpload();
            if (changed) {
                updateMetaQuery.bindValue(":name", sChap.name());
                updateMetaQuery.bindValue(":scanlator", sChap.scanlator());
                updateMetaQuery.bindValue(":chapter_number", incomingNum);
                updateMetaQuery.bindValue(":source_order", static_cast<qlonglong>(targetOrder));
                updateMetaQuery.bindValue(":date_upload", static_cast<qlonglong>(sChap.dateUpload()));
                updateMetaQuery.bindValue(":last_modified_at", static_cast<qlonglong>(now));
                updateMetaQuery.bindValue(":id", static_cast<qlonglong>(existing.id()));
                if (!updateMetaQuery.exec()) {
                    qDebug() << "Error syncing chapter metadata:" << updateMetaQuery.lastError().text();
                    if (startedTx) db.rollback();
                    return false;
                }
            }
            existingByUrl.erase(it);
        } else {
            Chapter chapter(
                -1,
                mangaId,
                sChap.url(),
                sChap.name(),
                sChap.scanlator(),
                false, false, 0,
                incomingNum,
                targetOrder,
                now,
                sChap.dateUpload(),
                now
            );
            if (!insertChapter(chapter)) {
                if (startedTx) db.rollback();
                return false;
            }
        }
    }

    // Shift any DB-only chapters after the active source list so their source_order
    // never collides with 0..ordered.size()-1.
    if (!existingByUrl.isEmpty()) {
        long tailOrder = static_cast<long>(ordered.size());
        for (const Chapter& ch : existingChapters) {
            if (!existingByUrl.contains(ch.url())) continue;
            if (ch.sourceOrder() != tailOrder) {
                updateMetaQuery.bindValue(":name", ch.name());
                updateMetaQuery.bindValue(":scanlator", ch.scanlator());
                updateMetaQuery.bindValue(":chapter_number", ch.chapterNumber());
                updateMetaQuery.bindValue(":source_order", static_cast<qlonglong>(tailOrder));
                updateMetaQuery.bindValue(":date_upload", static_cast<qlonglong>(ch.dateUpload()));
                updateMetaQuery.bindValue(":last_modified_at", static_cast<qlonglong>(now));
                updateMetaQuery.bindValue(":id", static_cast<qlonglong>(ch.id()));
                if (!updateMetaQuery.exec()) {
                    qDebug() << "Error shifting tail chapter order:" << updateMetaQuery.lastError().text();
                    if (startedTx) db.rollback();
                    return false;
                }
            }
            ++tailOrder;
        }
    }

    if (startedTx) {
        return db.commit();
    }
    return true;
}

Chapter ChapterRepository::getChapterById(long id)
{
    QSqlQuery query;
    query.prepare("SELECT * FROM chapters WHERE _id = :id");
    query.bindValue(":id", static_cast<qlonglong>(id));

    if (query.exec() && query.next()) {
        return chapterFromQuery(query);
    }
    return Chapter();
}

QList<Chapter> ChapterRepository::getChaptersByMangaId(long mangaId)
{
    QList<Chapter> chapters;
    QSqlQuery query;
    query.prepare("SELECT * FROM chapters WHERE manga_id = :manga_id ORDER BY source_order ASC");
    query.bindValue(":manga_id", static_cast<qlonglong>(mangaId));

    if (query.exec()) {
        while (query.next()) {
            chapters.append(chapterFromQuery(query));
        }
    } else {
        qDebug() << "Error getting chapters by Manga ID:" << query.lastError().text();
    }
    return chapters;
}

int ChapterRepository::getUnreadCountByMangaId(long mangaId)
{
    QSqlQuery query;
    query.prepare("SELECT COUNT(*) FROM chapters WHERE manga_id = :manga_id AND read = 0"); // flawfinder: ignore
    query.bindValue(":manga_id", static_cast<qlonglong>(mangaId));
    if (query.exec() && query.next()) {
        return query.value(0).toInt();
    }
    return 0;
}

// Statistics count the LIBRARY only: opening a manga from browse syncs its
// chapters into the table too, so a bare COUNT(*) would inflate the numbers
// with chapters of mangas the user never added.
int ChapterRepository::getTotalChapterCount()
{
    QSqlQuery query(
        "SELECT COUNT(*) FROM chapters c "
        "JOIN mangas m ON c.manga_id = m._id WHERE m.favorite = 1");
    if (query.exec() && query.next()) {
        return query.value(0).toInt();
    }
    return 0;
}

int ChapterRepository::getReadChapterCount()
{
    QSqlQuery query(
        "SELECT COUNT(*) FROM chapters c "
        "JOIN mangas m ON c.manga_id = m._id WHERE m.favorite = 1 AND c.read = 1"); // flawfinder: ignore
    if (query.exec() && query.next()) {
        return query.value(0).toInt();
    }
    return 0;
}

bool ChapterRepository::deleteChapter(long id)
{
    QSqlQuery query;
    query.prepare("DELETE FROM chapters WHERE _id = :id");
    query.bindValue(":id", static_cast<qlonglong>(id));
    if (!query.exec()) {
        qDebug() << "Error deleting chapter:" << query.lastError().text();
        return false;
    }
    return true;
}

Chapter ChapterRepository::chapterFromQuery(QSqlQuery& query)
{
    return Chapter(
        query.value("_id").toLongLong(),
        query.value("manga_id").toLongLong(),
        query.value("url").toString(),
        query.value("name").toString(),
        query.value("scanlator").toString(),
        query.value("read").toBool(),
        query.value("bookmark").toBool(),
        query.value("last_page_read").toLongLong(),
        query.value("chapter_number").toDouble(),
        query.value("source_order").toLongLong(),
        query.value("date_fetch").toLongLong(),
        query.value("date_upload").toLongLong(),
        query.value("last_modified_at").toLongLong(),
        query.value("version").toLongLong(),
        query.value("is_syncing").toBool()
    );
}
