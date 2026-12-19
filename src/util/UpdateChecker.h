#ifndef UPDATECHECKER_H
#define UPDATECHECKER_H

#include <QString>

// Orders version tags the way semver does: by major.minor.patch, then by
// prerelease, with a release outranking every prerelease of the same numbers.
class UpdateChecker
{
public:
    // True when `release` (a tag like "v0.5.0-beta") is newer than `current`
    // (AppVersion::VERSION). A release build is never moved onto a prerelease.
    static bool isNewerVersion(const QString& current, const QString& release);

    UpdateChecker() = delete;
};

#endif // UPDATECHECKER_H
