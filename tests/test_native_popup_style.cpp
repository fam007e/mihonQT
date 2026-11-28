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
#include "../src/ui/ThemeManager.h"

class TestNativePopupStyle : public QObject
{
    Q_OBJECT

private slots:
    void menuPolishDoesNotRecurse();
    void comboContainerGetsPopupStylesheet();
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

    // The stylesheet must have been applied exactly once (marker set), the
    // menu must be alive, and a second polish cycle must stay safe.
    QVERIFY(menu.property("mihonqtNativePopupStyled").toBool());
    menu.hide();
    menu.show();
    QVERIFY(menu.property("mihonqtNativePopupStyled").toBool());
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
    QVERIFY(container->property("mihonqtNativePopupStyled").toBool());
    QVERIFY(!container->styleSheet().isEmpty());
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
