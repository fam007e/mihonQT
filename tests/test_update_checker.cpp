// Unit tests for UpdateChecker::isNewerVersion (no network involved).
#include <QTest>
#include <QObject>
#include "UpdateChecker.h"

class TestUpdateChecker : public QObject
{
    Q_OBJECT

private slots:
    void comparesSemanticVersions();
    void doesNotReofferTheSameVersion();
    void upgradesFromAlphaToTheReleaseOfTheSameNumber();
    void ordersPrereleasesLikeSemver();
    void neverMovesAReleaseBuildToAPrerelease();
    void handlesVPrefix();
};

void TestUpdateChecker::comparesSemanticVersions()
{
    QVERIFY(UpdateChecker::isNewerVersion("0.4.0", "0.4.1"));
    QVERIFY(UpdateChecker::isNewerVersion("0.4.0", "0.5.0"));
    QVERIFY(UpdateChecker::isNewerVersion("0.4.0", "1.0.0"));
    QVERIFY(!UpdateChecker::isNewerVersion("0.5.0", "0.4.99"));
    QVERIFY(!UpdateChecker::isNewerVersion("0.4.0", "0.4.0"));
}

void TestUpdateChecker::doesNotReofferTheSameVersion()
{
    // Re-tagging the same numbers never nags the user again, and a release
    // build is not pulled back onto a prerelease.
    QVERIFY(!UpdateChecker::isNewerVersion("0.4.0-alpha", "0.4.0-alpha"));
    QVERIFY(!UpdateChecker::isNewerVersion("0.4.0", "0.4.0-alpha"));
    QVERIFY(UpdateChecker::isNewerVersion("0.4.0-alpha", "0.5.0-alpha"));
}

// The suffix used to be dropped, so 0.6.0-alpha compared equal to 0.6.0 and
// an alpha user was never offered the release that replaced it.
void TestUpdateChecker::upgradesFromAlphaToTheReleaseOfTheSameNumber()
{
    QVERIFY(UpdateChecker::isNewerVersion("0.6.0-alpha", "v0.6.0"));
    QVERIFY(!UpdateChecker::isNewerVersion("0.6.0", "0.6.0-alpha"));
    QVERIFY(UpdateChecker::isNewerVersion("0.6.0-alpha", "0.6.0-beta"));
}

void TestUpdateChecker::ordersPrereleasesLikeSemver()
{
    QVERIFY(UpdateChecker::isNewerVersion("0.6.0-beta", "0.6.0-rc.1"));
    QVERIFY(!UpdateChecker::isNewerVersion("0.6.0-rc1", "0.6.0-beta.2"));
    QVERIFY(UpdateChecker::isNewerVersion("0.7.0-alpha.2", "0.7.0-alpha.10")); // numbers, not text
    QVERIFY(!UpdateChecker::isNewerVersion("0.7.0-alpha.10", "0.7.0-alpha.2"));
    QVERIFY(UpdateChecker::isNewerVersion("0.7.0-2", "0.7.0-alpha")); // numeric sorts below text
    QVERIFY(UpdateChecker::isNewerVersion("0.7.0-alpha", "0.7.0-alpha.1")); // more identifiers win
    QVERIFY(UpdateChecker::isNewerVersion("0.6.0-alpha", "0.6.1-alpha"));
}

void TestUpdateChecker::neverMovesAReleaseBuildToAPrerelease()
{
    // 0.6.1-alpha is newer than 0.6.0 by the numbers, but a release build
    // waits for the release of 0.6.1.
    QVERIFY(!UpdateChecker::isNewerVersion("0.6.0", "0.6.1-alpha"));
    QVERIFY(UpdateChecker::isNewerVersion("0.6.0-alpha", "0.6.1-alpha"));
    QVERIFY(UpdateChecker::isNewerVersion("0.6.0", "0.6.1"));
}

void TestUpdateChecker::handlesVPrefix()
{
    // Tags as GitHub spells them ("v0.5.0-beta") and as the app does.
    QVERIFY(UpdateChecker::isNewerVersion("0.4.0-alpha", "v0.5.0-beta"));
    QVERIFY(!UpdateChecker::isNewerVersion("0.4.0", "v0.4.0"));
    QVERIFY(!UpdateChecker::isNewerVersion("v0.4.0", "0.4.0"));
}

QTEST_MAIN(TestUpdateChecker)
#include "test_update_checker.moc"
