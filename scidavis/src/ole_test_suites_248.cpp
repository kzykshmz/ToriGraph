/***************************************************************************
    File                 : ole_test_suites_248.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 248: tables, windows, files and settings (review round 11).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

#include <QElapsedTimer>

namespace {
int g248Failures = 0;

void check248(bool ok, const QString &what)
{
    if (ok)
        return;
    ++g248Failures;
    std::cerr << "Suite 248 FAIL: " << what.toStdString() << std::endl;
}

void pump248(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

//! A hidden application window in the given language, deleted without questions.
struct Win248
{
    ApplicationWindow *w;
    QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    bool prevQuit = QApplication::quitOnLastWindowClosed();
    explicit Win248(const QString &lang) : w(new ApplicationWindow())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        w->setHeadlessMode(true);
        w->setAttribute(Qt::WA_DontShowOnScreen, true);
        w->applyUserSettings();
        w->switchToLanguage(lang);
        w->resize(1100, 760);
        w->show();
        pump248();
    }
    ~Win248()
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

int runSuite248ReviewSession(ApplicationWindow *mw)
{
    g248Failures = 0;
    if (!mw)
        return 1;
    for (const QString &lang : { QStringLiteral("en"), QStringLiteral("ja") }) {
        Win248 win(lang);
        check248(win.w->isVisible(), "the window opens (" + lang + ")");
    }
    if (g248Failures == 0)
        std::cout << "[PASS] Suite 248 passed.\n";
    return g248Failures == 0 ? 0 : 1;
}
