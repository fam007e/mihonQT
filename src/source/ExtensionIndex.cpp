#include "ExtensionIndex.h"
#include <QCollator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <algorithm>

QList<ExtensionIndexEntry> parseExtensionIndex(const QByteArray& json, const QString& repoBaseUrl)
{
    const QString base = repoBaseUrl.endsWith('/') ? repoBaseUrl.chopped(1) : repoBaseUrl;
    QList<ExtensionIndexEntry> entries;

    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isArray()) return entries;

    const QJsonArray array = doc.array();
    for (const QJsonValue& value : array) {
        const QJsonObject object = value.toObject();
        ExtensionIndexEntry entry;
        entry.name = object["name"].toString();
        entry.pkg = object["pkg"].toString();
        if (entry.pkg.isEmpty()) continue;
        entry.lang = object["lang"].toString();
        entry.version = object["version"].toString();
        entry.code = object["code"].toVariant().toLongLong();
        const QString apk = object["apk"].toString();
        entry.downloadUrl = apk.isEmpty() ? base + "/scripts/" + entry.pkg + ".js"
                                          : base + "/apk/" + apk;
        entries.append(entry);
    }
    return entries;
}

QList<ExtensionIndexEntry> sortExtensionsByName(QList<ExtensionIndexEntry> entries)
{
    // The C locale, not the system's: the same index lists the same way everywhere
    QCollator collator(QLocale::c());
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(entries.begin(), entries.end(), [&collator](const ExtensionIndexEntry& a, const ExtensionIndexEntry& b) {
        const int byName = collator.compare(a.name, b.name);
        if (byName != 0) return byName < 0;
        const int byLang = QString::compare(a.lang, b.lang, Qt::CaseInsensitive);
        if (byLang != 0) return byLang < 0;
        return QString::compare(a.pkg, b.pkg, Qt::CaseInsensitive) < 0;
    });
    return entries;
}
