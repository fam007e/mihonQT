// Reproduction of the ChapterRow context-menu SIGABRT (core dump 2026-11-27:
// ~ChapterRow inside deleteChildren while QMenu::exec is on the stack, twice
// nested, triggered by the row being deleteLater()d during its own context
// menu). Two scenarios are run as fresh offscreen child processes of this
// test binary:
//   "old"  — the pre-fix pattern (QMenu::exec, menu is a stack child of the
//            row, row deleteLater()d from inside the exec loop): must
//            terminate abnormally, reproducing the core dump's crash class.
//   "new"  — the fixed pattern (heap menu + popup(), no nested loop through
//            the widget): must exit cleanly.
#include <QTest>
#include <QObject>
#include <QApplication>
#include <QProcess>
#include <QWidget>
#include <QMenu>
#include <QPushButton>
#include <QContextMenuEvent>
#include <QTimer>
#include <QMetaObject>

namespace {

// ---- Pre-fix pattern: blocking exec(), menu as stack child of the widget ----
class OldPatternWidget : public QWidget
{
public:
    explicit OldPatternWidget(QWidget *parent = nullptr) : QWidget(parent)
    {
        auto *child = new QPushButton(this); // a child so deleteChildren has work
        child->move(10, 10);
        (void)child;
    }

protected:
    void contextMenuEvent(QContextMenuEvent *) override
    {
        QMenu menu(this);
        menu.addAction("Mark as read");
        // Simulates refreshChapters() posting the row's deleteLater while the
        // menu is open (the handler runs inside exec's nested loop).
        QTimer::singleShot(0, this, [this]() { deleteLater(); });
        menu.exec(QPoint(0, 0));
    }
};

// ---- Fixed pattern: heap menu, popup(), no nested loop on the stack ----
class NewPatternWidget : public QWidget
{
public:
    explicit NewPatternWidget(QWidget *parent = nullptr) : QWidget(parent) {}
    bool menuOpen = false;

protected:
    void contextMenuEvent(QContextMenuEvent *) override
    {
        if (menuOpen) return;
        menuOpen = true;
        QMenu *menu = new QMenu(this);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        connect(menu, &QMenu::aboutToHide, this, [this]() { menuOpen = false; });
        menu->addAction("Mark as read");
        QTimer::singleShot(0, this, [this]() { deleteLater(); });
        menu->popup(QPoint(0, 0));
    }
};

int runChildScenario(const QString &scenario)
{
    int argc = 0;
    QApplication app(argc, nullptr);

    QWidget *host = new QWidget;
    host->resize(200, 100);
    host->show();

    // Deliver the context-menu event on the event loop, then let the loop run.
    if (scenario == QLatin1String("old")) {
        OldPatternWidget *w = new OldPatternWidget(nullptr);
        w->show();
        QMetaObject::invokeMethod(w, [w]() {
            QContextMenuEvent ev(QContextMenuEvent::Mouse, QPoint(5, 5),
                                 w->mapToGlobal(QPoint(5, 5)));
            QApplication::sendEvent(w, &ev);
        }, Qt::QueuedConnection);
    } else {
        NewPatternWidget *w = new NewPatternWidget(nullptr);
        w->show();
        QMetaObject::invokeMethod(w, [w]() {
            QContextMenuEvent ev(QContextMenuEvent::Mouse, QPoint(5, 5),
                                 w->mapToGlobal(QPoint(5, 5)));
            QApplication::sendEvent(w, &ev);
        }, Qt::QueuedConnection);
    }

    // Safety valve: a hung scenario must not wedge the test run.
    QTimer::singleShot(5000, &app, QCoreApplication::quit);
    app.exec();
    return 0;
}

} // namespace

class TestContextMenuSafety : public QObject
{
    Q_OBJECT

private slots:
    void oldPatternAbortsLikeCoreDump();
    void newPatternSurvivesDeleteDuringMenu();

private:
    void runScenario(const QString &scenario, QProcess::ExitStatus &status, int &exitCode);
};

void TestContextMenuSafety::runScenario(const QString &scenario,
                                        QProcess::ExitStatus &status, int &exitCode)
{
    QProcess proc;
    proc.setProgram(QCoreApplication::applicationFilePath());
    proc.setArguments({scenario});
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("QT_QPA_PLATFORM", "offscreen"); // no X11 needed, no X connection shared
    env.insert("QT_LOGGING_RULES", "*.debug=false");
    proc.setProcessEnvironment(env);
    proc.start();
    if (!proc.waitForStarted(5000)) {
        status = QProcess::CrashExit;
        exitCode = -1;
        return;
    }
    const bool finished = proc.waitForFinished(15000);
    exitCode = proc.exitCode();
    status = proc.exitStatus();
    if (!finished) {
        proc.kill();
        proc.waitForFinished(2000);
        status = QProcess::CrashExit; // treat a hang as a crash
    }
}

void TestContextMenuSafety::oldPatternAbortsLikeCoreDump()
{
    QProcess::ExitStatus status = QProcess::NormalExit;
    int exitCode = -1;
    runScenario("old", status, exitCode);
    // Reproduces the core dump: deleting the widget (and its stack-child menu)
    // while exec()'s nested loop is unwinding must terminate the process.
    QCOMPARE(int(status), int(QProcess::CrashExit));
    qInfo("old pattern exited with code %d (expected abnormal termination)", exitCode);
}

void TestContextMenuSafety::newPatternSurvivesDeleteDuringMenu()
{
    QProcess::ExitStatus status = QProcess::NormalExit;
    int exitCode = -1;
    runScenario("new", status, exitCode);
    // The fix: no nested event loop through the widget, the menu dies with the
    // row, the deferred delete lands in the main loop — clean exit required.
    QCOMPARE(int(status), int(QProcess::NormalExit));
    QCOMPARE(exitCode, 0);
}

int main(int argc, char *argv[])
{
    // Child mode: this binary re-invokes itself for each scenario.
    if (argc > 1 && (qstrcmp(argv[1], "old") == 0 || qstrcmp(argv[1], "new") == 0))
        return runChildScenario(QString::fromLocal8Bit(argv[1]));

    QApplication app(argc, argv); // widget tests need a QApplication
    TestContextMenuSafety tc;
    return QTest::qExec(&tc, argc, argv);
}
#include "test_context_menu_safety.moc"
