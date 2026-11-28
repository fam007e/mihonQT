#ifndef ANDROIDBACKUP_H
#define ANDROIDBACKUP_H

#include <QString>
#include <QStringList>
#include <QList>

// Parsed subset of the Mihon Android backup format: a single protobuf
// "Backup" message, normally gzip-compressed, saved as *.tachibk. Field
// numbers mirror the @ProtoNumber annotations on the Kotlin models in
// mihon app/src/main/java/eu/kanade/tachiyomi/data/backup/models/.
struct AndroidBackupChapter {
    QString url;
    QString name;
    QString scanlator;
    bool read = false;
    bool bookmark = false;
    long long lastPageRead = 0;      // 0-based page index
    long long dateFetch = 0;         // epoch millis
    long long dateUpload = 0;        // epoch millis
    float chapterNumber = -1.0f;
    long long sourceOrder = 0;
};

struct AndroidBackupHistory {
    QString url;                     // chapter URL (entries are keyed by chapter)
    long long lastRead = 0;          // epoch millis, 0 = never
    long long readDuration = 0;      // accumulated reading time, millis
};

struct AndroidBackupManga {
    long long source = 0;
    QString url;                     // manga URL — the restore key (with source id)
    QString title;
    QString artist;
    QString author;
    QString description;
    QStringList genre;
    int status = 0;
    QString thumbnailUrl;
    long long dateAdded = 0;         // epoch millis (0 -> use favoriteModifiedAt)
    QList<long long> categories;     // BackupCategory order values, not ids
    QList<AndroidBackupChapter> chapters;
    QList<AndroidBackupHistory> history;
    bool favorite = true;            // proto default true — absent field means true
    long long favoriteModifiedAt = 0; // epoch seconds (fallback for dateAdded)
};

struct AndroidBackupCategory {
    QString name;
    long long order = 0;             // what BackupManga.categories references
};

struct AndroidBackupData {
    QList<AndroidBackupManga> mangas;
    QList<AndroidBackupCategory> categories;
};

// Parses a Mihon Android backup file (.tachibk). Accepts gzip-compressed
// protobuf (what Mihon writes), raw protobuf, and rejects JSON backups from
// other forks with a clear error. Returns false with `error` set on failure.
bool parseAndroidBackup(const QString& filePath, AndroidBackupData& out, QString& error);

#endif // ANDROIDBACKUP_H
