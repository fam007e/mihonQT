#ifndef EXTENSIONINDEX_H
#define EXTENSIONINDEX_H

#include <QByteArray>
#include <QList>
#include <QString>

// One line of a repository's index.min.json, as the Extensions screen lists it
struct ExtensionIndexEntry
{
    QString name;
    QString pkg;
    QString lang;
    QString version;
    QString downloadUrl;
    long long code = 0;
};

// Parses one repository's index; entries without a package name are dropped.
// The index's `apk` field is the file name under the repo's apk/ directory;
// repos without it keep the older scripts/<pkg>.js layout.
QList<ExtensionIndexEntry> parseExtensionIndex(const QByteArray& json, const QString& repoBaseUrl);

// Alphabetical by name regardless of case, then by language and package so
// the language variants of one source stay together.
QList<ExtensionIndexEntry> sortExtensionsByName(QList<ExtensionIndexEntry> entries);

#endif // EXTENSIONINDEX_H
