// Unit tests for UpdateChecker::isNewerVersion (no network involved).
#include <QTest>
#include <QObject>
#include "UpdateChecker.h"

class TestUpdateChecker : public QObject
{
    Q_OBJECT

private slots:
    void comparesSemanticVersions();
    void ignoresPrereleaseSuffixes();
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

void TestUpdateChecker::ignoresPrereleaseSuffixes()
{
    // Same numbers, different suffix -> never "newer" (avoids nagging on
    // rebuilt alphas); higher numbers with a suffix -> newer.
    QVERIFY(!UpdateChecker::isNewerVersion("0.4.0-alpha", "0.4.0-beta"));
    QVERIFY(!UpdateChecker::isNewerVersion("0.4.0", "0.4.0-alpha"));
    QVERIFY(UpdateChecker::isNewerVersion("0.4.0-alpha", "0.5.0-alpha"));
}

void TestUpdateChecker::handlesVPrefix()
{
    QVERIFY(UpdateChecker::isNewerVersion("0.4.0", "v0.5.0-beta"));
    QVERIFY(!UpdateChecker::isNewerVersion("0.4.0", "v0.4.0"));
}

QTEST_MAIN(TestUpdateChecker)
#include "test_update_checker.moc"
