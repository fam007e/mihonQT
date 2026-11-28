// Regression test for the startup SEGV (core dump 2026-11-28, PID 2620896):
// PopupOpacityProxyStyle::polish set a stylesheet on QMenu INSIDE polish —
// setStyleSheet re-polishes the widget, so the polish->setStyleSheet cycle
// recursed until the stack overflowed during the startup polish wave.
// The per-widget property guard must make re-entrant polish calls no-ops,
// for menus and for combobox popup containers alike.
#include <QTest>
#include <QObject>
#include <QApplication>
#include <QMenu>
#include <QComboBox>
#include <QListView>
#include <QStyle>
#include <QStyleFactory>
#include <QStringList>
#include <cstring>
#include "../src/ui/ThemeManager.h"

class TestNativePopupStyle : public QObject
{
    Q_OBJECT

private slots:
    void menuPolishDoesNotRecurse();
    void comboContainerGetsPopupStylesheet();
    void styleSwitchReAppliesPopupTreatment();
    void kvantumHandoffAppliedDirectly();
    void repeatedPolishCyclesAreSafe();

private:
    static QWidget *comboPopupContainer(QComboBox &combo)
    {
        combo.view()->window()->show(); // force the private container into existence
        QWidget *container = combo.view()->window();
        if (!container || !QTest::qWaitForWindowExposed(container))
            return nullptr;
        return container;
    }
};

void TestNativePopupStyle::menuPolishDoesNotRecurse()
{
    // Installing a native style polishes every widget created afterwards —
    // exactly the startup wave that crashed. If polish recursed, this line
    // would stack-overflow before reaching the QVERIFY.
    ThemeManager::instance().setNativeStyle(QStringLiteral("Fusion"));

    QMenu menu;
    menu.addAction(QStringLiteral("Entry"));
    menu.show();
    QVERIFY(QTest::qWaitForWindowExposed(&menu));

    // The stylesheet must have been applied exactly once (marker records the
    // style key), the menu must be alive, and a second polish cycle must
    // stay safe.
    QCOMPARE(menu.property("mihonqtNativePopupStyled").toString(),
             QStringLiteral("Fusion"));
    menu.hide();
    menu.show();
    QCOMPARE(menu.property("mihonqtNativePopupStyled").toString(),
             QStringLiteral("Fusion"));
}

void TestNativePopupStyle::comboContainerGetsPopupStylesheet()
{
    ThemeManager::instance().setNativeStyle(QStringLiteral("Fusion"));

    QComboBox combo;
    combo.addItem(QStringLiteral("Kvantum"));
    combo.addItem(QStringLiteral("Kvantum Dark"));

    QWidget *container = comboPopupContainer(combo);
    QVERIFY(container);
    // The container was polished through the proxy: the popup stylesheet
    // (opaque background, so no translucent garbage or hover trails) applied.
    QCOMPARE(container->property("mihonqtNativePopupStyled").toString(),
             QStringLiteral("Fusion"));
    QVERIFY(!container->styleSheet().isEmpty());
}

void TestNativePopupStyle::styleSwitchReAppliesPopupTreatment()
{
    // Regression for the "white dropdown with border behind" artifact: the
    // marker used to be a plain boolean, so a combo container polished under
    // one widget style kept it forever — switching to Kvantum then re-polished
    // the container into the early return, the Fusion handoff never ran, and
    // Kvantum drew its engine layer over the previous style's baked QSS sheet.
    // The marker is keyed on the style; a switch must re-run the treatment.
    ThemeManager::instance().setNativeStyle(QStringLiteral("Fusion"));
    QComboBox combo;
    combo.addItem(QStringLiteral("Kvantum"));
    combo.addItem(QStringLiteral("Kvantum Dark"));

    QWidget *container = comboPopupContainer(combo);
    QVERIFY(container);
    QCOMPARE(container->property("mihonqtNativePopupStyled").toString(),
             QStringLiteral("Fusion"));
    QVERIFY(!container->styleSheet().isEmpty());

    // Locate the switch targets: a Kvantum key (Fusion handoff branch) and a
    // plain engine key (QSS branch).
    QString kvantumKey, plainKey;
    const QStringList keys = QStyleFactory::keys();
    for (const QString &k : keys) {
        if (k.contains("kvantum", Qt::CaseInsensitive)) {
            if (kvantumKey.isEmpty())
                kvantumKey = k;
        } else if (!k.contains("fusion", Qt::CaseInsensitive)
                   && plainKey.isEmpty()) {
            plainKey = k;
        }
    }

    if (!kvantumKey.isEmpty()) {
        // Phase 2: Kvantum. The old boolean marker early-returned here and
        // Kvantum drew its engine layer over the phase-1 QSS sheet; now the
        // keyed marker forces the handoff to re-run.
        ThemeManager::instance().setNativeStyle(kvantumKey);
        QCOMPARE(container->property("mihonqtNativePopupStyled").toString(),
                 kvantumKey);
        QVERIFY(container->style() && container->style() != qApp->style());
        QVERIFY(strstr(container->style()->metaObject()->className(), "Fusion"));
        QVERIFY(container->styleSheet().isEmpty());

        if (!plainKey.isEmpty()) {
            // Phase 3: plain engine again. The stale per-widget Fusion from
            // the Kvantum phase must be gone from the internal view. The view
            // may legitimately carry a QStyleSheetStyle wrap (Qt installs one
            // on descendants of a stylesheet-bearing container) or the plain
            // app style — what it must never carry is the leftover Fusion.
            ThemeManager::instance().setNativeStyle(plainKey);
            QCOMPARE(container->property("mihonqtNativePopupStyled").toString(),
                     plainKey);
            QVERIFY(!container->styleSheet().isEmpty());
            QListView *view = container->findChild<QListView *>();
            QVERIFY(view);
            const char *viewCls = view->style()->metaObject()->className();
            QVERIFY(view->style() == qApp->style()
                    || strstr(viewCls, "QStyleSheetStyle"));
            QVERIFY(!strstr(viewCls, "QFusionStyle"));
        }
    } else if (!plainKey.isEmpty()) {
        // No Kvantum installed (CI): a plain switch must still re-run the
        // QSS branch under the new key.
        ThemeManager::instance().setNativeStyle(plainKey);
        QCOMPARE(container->property("mihonqtNativePopupStyled").toString(),
                 plainKey);
        QVERIFY(!container->styleSheet().isEmpty());
    } else {
        QSKIP("no second widget style installed for the switch test");
    }
}

void TestNativePopupStyle::kvantumHandoffAppliedDirectly()
{
    // Startup path: app boots straight into a Kvantum style — the combo
    // container must be handed to Fusion on its first polish, with no
    // stylesheet left behind (Kvantum draws its popup layer over any styled
    // surface; only an unstylized Fusion popup stays clean).
    QString kvantumKey;
    for (const QString &k : QStyleFactory::keys()) {
        if (k.contains("kvantum", Qt::CaseInsensitive)) {
            kvantumKey = k;
            break;
        }
    }
    if (kvantumKey.isEmpty())
        QSKIP("Kvantum is not installed on this machine");

    ThemeManager::instance().setNativeStyle(kvantumKey);
    QComboBox combo;
    combo.addItem(QStringLiteral("Kvantum"));
    combo.addItem(QStringLiteral("Kvantum Dark"));

    QWidget *container = comboPopupContainer(combo);
    QVERIFY(container);
    QVERIFY(container->style() && container->style() != qApp->style());
    QVERIFY(strstr(container->style()->metaObject()->className(), "Fusion"));
    QVERIFY(container->styleSheet().isEmpty());
    QListView *view = container->findChild<QListView *>();
    QVERIFY(view);
    QVERIFY(strstr(view->style()->metaObject()->className(), "Fusion"));
}

void TestNativePopupStyle::repeatedPolishCyclesAreSafe()
{
    ThemeManager::instance().setNativeStyle(QStringLiteral("Fusion"));

    // Style switching re-polishes everything repeatedly; each cycle must
    // terminate (the unpolished marker clears, the guarded re-apply runs once).
    for (int i = 0; i < 3; ++i) {
        QMenu menu;
        menu.addAction(QStringLiteral("Entry"));
        menu.show();
        QVERIFY(QTest::qWaitForWindowExposed(&menu));
        menu.hide();
    }
    QVERIFY(true); // reaching here at all means no recursion happened
}

QTEST_MAIN(TestNativePopupStyle)
#include "test_native_popup_style.moc"
