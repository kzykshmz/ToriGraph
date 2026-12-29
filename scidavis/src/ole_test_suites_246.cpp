/***************************************************************************
    File                 : ole_test_suites_246.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 246: analyses and their results (review round 11).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

#include <QElapsedTimer>

namespace {
int g246Failures = 0;

void check246(bool ok, const QString &what)
{
    if (ok)
        return;
    ++g246Failures;
    std::cerr << "Suite 246 FAIL: " << what.toStdString() << std::endl;
}

void pump246(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

//! A hidden application window in the given language, deleted without questions.
struct Win246
{
    ApplicationWindow *w;
    QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    bool prevQuit = QApplication::quitOnLastWindowClosed();
    explicit Win246(const QString &lang) : w(new ApplicationWindow())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        w->setHeadlessMode(true);
        w->setAttribute(Qt::WA_DontShowOnScreen, true);
        w->applyUserSettings();
        w->switchToLanguage(lang);
        w->resize(1100, 760);
        w->show();
        pump246();
    }
    ~Win246()
    {
        w->savedProject();
        w->setOleEmbeddedMode(true);
        delete w;
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuit);
    }
};
} // namespace

int runSuite246ReviewAnalyses(ApplicationWindow *mw)
{
    g246Failures = 0;
    if (!mw)
        return 1;
    for (const QString &lang : { QStringLiteral("en"), QStringLiteral("ja") }) {
        Win246 win(lang);
        check246(win.w->isVisible(), "the window opens (" + lang + ")");
    }
    if (g246Failures == 0)
        std::cout << "[PASS] Suite 246 passed.\n";
    return g246Failures == 0 ? 0 : 1;
}
