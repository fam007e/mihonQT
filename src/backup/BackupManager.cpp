#include "BackupManager.h"
#include "AndroidBackup.h"
#include "../database/MangaRepository.h"
#include "../database/ChapterRepository.h"
#include "../database/CategoryRepository.h"
#include "../database/HistoryRepository.h"
#include "../model/Manga.h"
#include "../model/Chapter.h"
#include "../model/Category.h"
#include <QFile>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QDateTime>
#include <QDir>
#include <QDebug>

BackupManager& BackupManager::instance()
{
    static BackupManager instance;
    return instance;
}

BackupManager::BackupManager(QObject *parent)
    : QObject(parent)
{
}

QString BackupManager::getDefaultBackupPath()
{
    QString path = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    path += "/MihonQT_Backups";
    QDir().mkpath(path);
    return path;
}

bool BackupManager::exportBackup(const QString& filePath)
{
    QJsonObject data = createBackupData();

    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) { // flawfinder: ignore
        emit exportFailed(tr("Could not open file for writing: %1").arg(file.errorString()));
        return false;
    }

    QJsonDocument doc(data);
    file.write(doc.toJson(QJsonDocument::Indented));
    file.close();

    emit exportComplete(filePath);
    return true;
}

QJsonObject BackupManager::createBackupData()
{
    QJsonObject backup;

    // Metadata
    QJsonObject meta;
    meta["version"] = 1;
    meta["app"] = "MihonQT";
    meta["timestamp"] = QDateTime::currentSecsSinceEpoch();
    backup["metadata"] = meta;

    emit progress(1, 4, tr("Exporting manga..."));
    backup["manga"] = exportManga();

    emit progress(2, 4, tr("Exporting categories..."));
    backup["categories"] = exportCategories();

    emit progress(3, 4, tr("Exporting chapters..."));
    backup["chapters"] = exportChapters();

    emit progress(4, 4, tr("Exporting history..."));
    backup["history"] = exportHistory();

    return backup;
}

QJsonArray BackupManager::exportManga()
{
    QJsonArray arr;
    MangaRepository repo;
    QList<Manga> list = repo.getFavorites();

    for (const Manga& m : list) {
        QJsonObject obj;
        obj["id"] = static_cast<qint64>(m.id());
        obj["source"] = static_cast<qint64>(m.source());
        obj["url"] = m.url();
        obj["title"] = m.title();
        obj["artist"] = m.artist();
        obj["author"] = m.author();
        obj["description"] = m.description();
        obj["genre"] = m.genre();
        obj["status"] = static_cast<int>(m.status());
        obj["thumbnailUrl"] = m.thumbnailUrl();
        obj["favorite"] = m.favorite();
        obj["dateAdded"] = static_cast<qint64>(m.dateAdded());
        arr.append(obj);
    }

    return arr;
}

QJsonArray BackupManager::exportCategories()
{
    QJsonArray arr;
    CategoryRepository repo;
    QList<Category> list = repo.getAllCategories();

    for (const Category& c : list) {
        QJsonObject obj;
        obj["id"] = static_cast<qint64>(c.id());
        obj["name"] = c.name();
        obj["order"] = c.order();
        arr.append(obj);
    }

    return arr;
}

QJsonArray BackupManager::exportChapters()
{
    QJsonArray arr;
    ChapterRepository repo;
    MangaRepository mangaRepo;

    // Export chapters for all favorite manga
    QList<Manga> favorites = mangaRepo.getFavorites();
    for (const Manga& m : favorites) {
        QList<Chapter> chapters = repo.getChaptersByMangaId(m.id());
        for (const Chapter& c : chapters) {
            QJsonObject obj;
            obj["id"] = static_cast<qint64>(c.id());
            obj["mangaId"] = static_cast<qint64>(c.mangaId());
            obj["url"] = c.url();
            obj["name"] = c.name();
            obj["read"] = c.isRead();
            obj["bookmark"] = c.bookmark();
            obj["lastPageRead"] = static_cast<qint64>(c.lastPageRead());
            obj["chapterNumber"] = c.chapterNumber();
            obj["dateFetch"] = static_cast<qint64>(c.dateFetch());
            arr.append(obj);
        }
    }

    return arr;
}

QJsonArray BackupManager::exportHistory()
{
    QJsonArray arr;
    HistoryRepository repo;
    QList<HistoryEntry> list = repo.getRecentHistory(1000);

    for (const HistoryEntry& h : list) {
        QJsonObject obj;
        obj["chapterId"] = static_cast<qint64>(h.chapterId);
        obj["lastRead"] = static_cast<qint64>(h.lastRead);
        obj["timeRead"] = static_cast<qint64>(h.timeRead);
        arr.append(obj);
    }

    return arr;
}

bool BackupManager::importBackup(const QString& filePath)
{
    // Route Android backups (.tachibk = gzip protobuf) to the dedicated
    // restore path; everything else stays JSON.
    QFile probe(filePath);
    const bool isGzip = probe.open(QIODevice::ReadOnly)
        && probe.peek(2) == QByteArray("\x1f\x8b", 2);
    if (isGzip || filePath.endsWith(".tachibk", Qt::CaseInsensitive))
        return restoreFromAndroidBackup(filePath);

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) { // flawfinder: ignore
        emit importFailed(tr("Could not open file: %1").arg(file.errorString()));
        return false;
    }

    QByteArray data = file.readAll();
    file.close();

    QJsonParseError error;
    QJsonDocument doc = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError) {
        emit importFailed(tr("Invalid JSON: %1").arg(error.errorString()));
        return false;
    }

    return restoreFromBackup(doc.object());
}

// Restore a Mihon Android backup (.tachibk): manga metadata + favorite state,
// chapters with read/bookmark/lastPageRead, reading history and categories.
// Manga are matched by (source id, url) like Mihon does; chapter read state
// merges (OR flags, max last page) and never regresses an existing entry.
bool BackupManager::restoreFromAndroidBackup(const QString& filePath)
{
    AndroidBackupData data;
    QString err;
    if (!parseAndroidBackup(filePath, data, err)) {
        emit importFailed(err);
        return false;
    }

    MangaRepository mangaRepo;
    ChapterRepository chapterRepo;
    CategoryRepository categoryRepo;
    HistoryRepository historyRepo;

    // Categories: insert missing ones by name, then map each backup category
    // order value to a local category id (BackupManga.categories stores orders).
    QHash<long long, long> localIdByOrder;
    if (!data.categories.isEmpty()) {
        const QList<Category> local = categoryRepo.getAllCategories();
        QHash<QString, long> localIdByName;
        int maxOrder = 0;
        for (const Category& c : local) {
            localIdByName.insert(c.name(), c.id());
            maxOrder = qMax(maxOrder, c.order());
        }
        for (const AndroidBackupCategory& bc : data.categories) {
            if (bc.name.isEmpty()) continue;
            auto it = localIdByName.constFind(bc.name);
            if (it != localIdByName.constEnd()) {
                localIdByOrder.insert(bc.order, it.value());
                continue;
            }
            Category cat;
            cat.setName(bc.name);
            cat.setOrder(++maxOrder); // append below existing categories
            if (categoryRepo.insertCategory(cat)) {
                localIdByName.insert(cat.name(), cat.id());
                localIdByOrder.insert(bc.order, cat.id());
            }
        }
    }

    const long long now = QDateTime::currentSecsSinceEpoch();
    const int total = data.mangas.size();
    int done = 0, mangaCount = 0;

    for (const AndroidBackupManga& am : data.mangas) {
        emit progress(++done, total, am.title);

        // Non-favorite entries (possible in legacy backups) carry no library
        // data worth importing — Mihon only ever backs up favorites.
        if (!am.favorite && am.url.isEmpty()) continue;

        Manga existing = am.url.isEmpty() ? Manga()
            : mangaRepo.getMangaByUrl(am.url, am.source);
        long mangaId = existing.id();
        if (mangaId <= 0) {
            if (!am.favorite) continue; // never add non-favorites to the library
            Manga m;
            m.setSource(am.source);
            m.setUrl(am.url);
            m.setTitle(am.title.isEmpty() ? QStringLiteral("(untitled)") : am.title);
            m.setAuthor(am.author);
            m.setArtist(am.artist);
            m.setDescription(am.description);
            m.setGenre(am.genre.join(','));
            m.setStatus(am.status);
            m.setThumbnailUrl(am.thumbnailUrl);
            m.setFavorite(true);
            const long long dateAddedSecs =
                am.dateAdded > 0 ? am.dateAdded / 1000 : am.favoriteModifiedAt;
            m.setDateAdded(dateAddedSecs > 0 ? dateAddedSecs : now);
            m.setInitialized(true);
            if (!mangaRepo.insertManga(m)) continue;
            mangaId = mangaRepo.getMangaByUrl(am.url, am.source).id();
            if (mangaId <= 0) continue;
        } else {
            // Existing entry wins details (Mihon behavior); only adopt the
            // favorite flag and fill in a missing favorite date.
            if (am.favorite && !existing.favorite()) {
                existing.setFavorite(true);
                mangaRepo.updateManga(existing);
            }
            if (existing.dateAdded() <= 0) {
                const long long dateAddedSecs =
                    am.dateAdded > 0 ? am.dateAdded / 1000 : am.favoriteModifiedAt;
                if (dateAddedSecs > 0) {
                    existing.setDateAdded(dateAddedSecs);
                    mangaRepo.updateManga(existing);
                }
            }
        }
        ++mangaCount;

        // Chapters: merge by URL — OR the read/bookmark flags, keep the higher
        // lastPageRead; insert chapters missing locally so history can map
        // before the first source fetch.
        const QList<Chapter> localChapters = chapterRepo.getChaptersByMangaId(mangaId);
        QHash<QString, long> chapterIdByUrl;
        QHash<QString, Chapter> localByUrl;
        for (const Chapter& c : localChapters) {
            chapterIdByUrl.insert(c.url(), c.id());
            localByUrl.insert(c.url(), c);
        }
        for (const AndroidBackupChapter& ac : am.chapters) {
            if (ac.url.isEmpty()) continue;
            auto it = localByUrl.constFind(ac.url);
            if (it != localByUrl.constEnd()) {
                Chapter merged = it.value();
                bool changed = false;
                if (ac.read && !merged.isRead()) { merged.setIsRead(true); changed = true; }
                if (ac.bookmark && !merged.bookmark()) { merged.setBookmark(true); changed = true; }
                if (ac.lastPageRead > merged.lastPageRead()) {
                    merged.setLastPageRead(ac.lastPageRead);
                    changed = true;
                }
                if (changed) {
                    merged.setLastModifiedAt(now);
                    chapterRepo.updateChapter(merged);
                }
            } else {
                const Chapter chapter(
                    -1, mangaId, ac.url, ac.name, ac.scanlator,
                    ac.read, ac.bookmark, ac.lastPageRead,
                    ac.chapterNumber, ac.sourceOrder,
                    ac.dateFetch / 1000, ac.dateUpload / 1000, now);
                if (chapterRepo.insertChapter(chapter))
                    chapterIdByUrl.insert(chapter.url(), chapter.id());
            }
        }

        // History: keyed by chapter URL; Android stores millis, the local
        // history table stores seconds.
        for (const AndroidBackupHistory& ah : am.history) {
            if (ah.lastRead <= 0 || ah.url.isEmpty()) continue;
            auto it = chapterIdByUrl.constFind(ah.url);
            if (it != chapterIdByUrl.constEnd())
                historyRepo.upsertHistory(it.value(), ah.lastRead / 1000, ah.readDuration / 1000);
        }

        // Categories: orders resolve through the map built above; unmatched
        // orders are dropped (same as Mihon).
        if (!am.categories.isEmpty()) {
            QList<long> ids;
            for (long long order : am.categories) {
                auto it = localIdByOrder.constFind(order);
                if (it != localIdByOrder.constEnd() && !ids.contains(it.value()))
                    ids.append(it.value());
            }
            if (!ids.isEmpty()) categoryRepo.setCategoriesForManga(mangaId, ids);
        }
    }

    emit importComplete(mangaCount, data.categories.size());
    return true;
}

bool BackupManager::restoreFromBackup(const QJsonObject& data)
{
    // Check version
    if (!data.contains("metadata")) {
        emit importFailed(tr("Invalid backup format: missing metadata"));
        return false;
    }

    int mangaCount = 0;
    int categoryCount = 0;

    emit progress(1, 4, tr("Importing categories..."));
    if (data.contains("categories")) {
        importCategories(data["categories"].toArray());
        categoryCount = data["categories"].toArray().size();
    }

    emit progress(2, 4, tr("Importing manga..."));
    if (data.contains("manga")) {
        importManga(data["manga"].toArray());
        mangaCount = data["manga"].toArray().size();
    }

    emit progress(3, 4, tr("Importing chapters..."));
    if (data.contains("chapters")) {
        importChapters(data["chapters"].toArray());
    }

    emit progress(4, 4, tr("Importing history..."));
    if (data.contains("history")) {
        importHistory(data["history"].toArray());
    }

    emit importComplete(mangaCount, categoryCount);
    return true;
}

bool BackupManager::importManga(const QJsonArray& data)
{
    MangaRepository repo;

    for (const QJsonValue& val : data) {
        QJsonObject obj = val.toObject();

        Manga m(
            obj["id"].toInteger(-1),           // id
            obj["source"].toInteger(0),        // source
            obj["url"].toString(),             // url
            obj["title"].toString(),           // title
            obj["artist"].toString(),          // artist
            obj["author"].toString(),          // author
            obj["description"].toString(),     // description
            obj["genre"].toString(),           // genre
            obj["status"].toInt(),             // status
            obj["thumbnailUrl"].toString(),    // thumbnailUrl
            obj["favorite"].toBool(true),      // favorite
            0,                                 // lastUpdate
            0,                                 // nextUpdate
            0,                                 // fetchInterval
            obj["dateAdded"].toInteger(QDateTime::currentSecsSinceEpoch()), // dateAdded
            0,                                 // viewerFlags
            0,                                 // chapterFlags
            0,                                 // coverLastModified
            UpdateStrategy::ALWAYS_UPDATE,     // updateStrategy
            false,                             // initialized
            0,                                 // lastModifiedAt
            0,                                 // favoriteModifiedAt
            0,                                 // version
            "",                                // notes
            false                              // isSyncing
        );

        // Check if exists, update or insert
        Manga existing = repo.getMangaById(m.id());
        if (existing.id() == -1) {
            repo.insertManga(m);
        } else {
            repo.updateManga(m);
        }
    }

    return true;
}

bool BackupManager::importCategories(const QJsonArray& data)
{
    CategoryRepository repo;

    for (const QJsonValue& val : data) {
        QJsonObject obj = val.toObject();

        Category c(
            obj["id"].toInteger(-1),
            obj["name"].toString(),
            obj["order"].toInt(0),
            0
        );

        // Insert (will handle duplicates)
        repo.insertCategory(c);
    }

    return true;
}

bool BackupManager::importChapters(const QJsonArray& data)
{
    ChapterRepository repo;

    for (const QJsonValue& val : data) {
        QJsonObject obj = val.toObject();

        Chapter c(
            obj["id"].toInteger(-1),
            obj["mangaId"].toInteger(0),
            obj["url"].toString(),
            obj["name"].toString(),
            "",
            obj["read"].toBool(false),
            obj["bookmark"].toBool(false),
            obj["lastPageRead"].toInteger(0),
            obj["chapterNumber"].toDouble(0),
            0,
            obj["dateFetch"].toInteger(0),
            0, 0, 0, false
        );

        // Check if exists
        Chapter existing = repo.getChapterById(c.id());
        if (existing.id() == -1) {
            repo.insertChapter(c);
        } else {
            repo.updateChapter(c);
        }
    }

    return true;
}

bool BackupManager::importHistory(const QJsonArray& data)
{
    HistoryRepository repo;

    for (const QJsonValue& val : data) {
        QJsonObject obj = val.toObject();
        repo.upsertHistory(
            obj["chapterId"].toInteger(),
            obj["lastRead"].toInteger(),
            obj["timeRead"].toInteger(0)
        );
    }

    return true;
}
