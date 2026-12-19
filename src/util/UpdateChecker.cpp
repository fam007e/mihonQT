#include "UpdateChecker.h"

#include <QStringList>

namespace {
// "v0.6.0-alpha" -> {0, 6, 0} + "alpha". Everything after the first dash is
// the prerelease. A part that is not a number reads as 0, so a malformed tag
// never looks newer than a real one.
struct Version
{
    int numbers[3] = {0, 0, 0};
    QString prerelease;   // empty for a release
};

Version parseVersion(const QString& version)
{
    Version out;
    QString v = version.trimmed();
    if (v.startsWith('v', Qt::CaseInsensitive)) v.remove(0, 1);
    const QStringList parts = v.section('-', 0, 0).split('.');
    for (int i = 0; i < 3 && i < parts.size(); ++i) {
        bool ok = false;
        const int number = parts[i].toInt(&ok);
        out.numbers[i] = ok ? number : 0;
    }
    out.prerelease = v.contains('-') ? v.section('-', 1) : QString();
    return out;
}

// Semver precedence for two prerelease strings, compared identifier by
// identifier after splitting on '.': "alpha.2" beats "alpha.1", and a
// numeric identifier sorts below a text one, so "1" < "alpha".
int comparePrereleases(const QString& a, const QString& b)
{
    const QStringList as = a.split('.');
    const QStringList bs = b.split('.');
    for (int i = 0; i < as.size() && i < bs.size(); ++i) {
        if (as[i] == bs[i]) continue;
        bool aIsNumber = false;
        bool bIsNumber = false;
        const int aInt = as[i].toInt(&aIsNumber);
        const int bInt = bs[i].toInt(&bIsNumber);
        if (aIsNumber && bIsNumber) return aInt < bInt ? -1 : 1;
        if (aIsNumber != bIsNumber) return aIsNumber ? -1 : 1;
        return as[i] < bs[i] ? -1 : 1;
    }
    // Every shared identifier is equal: the longer list is the newer one
    // ("alpha.1" is a step past "alpha").
    if (as.size() != bs.size()) return as.size() < bs.size() ? -1 : 1;
    return 0;
}

// -1, 0 or 1: whether a is older than, the same as, or newer than b.
int compareVersions(const Version& a, const Version& b)
{
    for (int i = 0; i < 3; ++i)
        if (a.numbers[i] != b.numbers[i]) return a.numbers[i] < b.numbers[i] ? -1 : 1;
    // Same numbers: a release outranks every prerelease of those numbers.
    if (a.prerelease.isEmpty() || b.prerelease.isEmpty())
        return a.prerelease == b.prerelease ? 0 : (a.prerelease.isEmpty() ? 1 : -1);
    return comparePrereleases(a.prerelease, b.prerelease);
}
} // namespace

bool UpdateChecker::isNewerVersion(const QString& current, const QString& release)
{
    const Version currentVersion = parseVersion(current);
    const Version releaseVersion = parseVersion(release);
    if (compareVersions(releaseVersion, currentVersion) <= 0)
        return false;
    // A prerelease is offered only to another prerelease. A release build
    // (0.6.0) stays where it is when 0.6.1-alpha appears and waits for 0.6.1;
    // an alpha moves on to anything newer, including the release with its
    // own numbers.
    return !currentVersion.prerelease.isEmpty() || releaseVersion.prerelease.isEmpty();
}
