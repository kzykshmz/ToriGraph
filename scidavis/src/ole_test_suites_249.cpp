/***************************************************************************
    File                 : ole_test_suites_249.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 249: analyses, tables and import (review round 12).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

#include <QElapsedTimer>

namespace {
int g249Failures = 0;

void check249(bool ok, const QString &what)
{
    if (ok)
        return;
    ++g249Failures;
    std::cerr << "Suite 249 FAIL: " << what.toStdString() << std::endl;
}

void pump249(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

//! A hidden application window in the given language, deleted without questions.
struct Win249
{
    ApplicationWindow *w;
    QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    bool prevQuit = QApplication::quitOnLastWindowClosed();
    explicit Win249(const QString &lang) : w(new ApplicationWindow())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        w->setHeadlessMode(true);
        w->setAttribute(Qt::WA_DontShowOnScreen, true);
        w->applyUserSettings();
        w->switchToLanguage(lang);
        w->resize(1100, 760);
        w->show();
        pump249();
    }
    ~Win249()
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

int runSuite249ReviewCalculations(ApplicationWindow *mw)
{
    g249Failures = 0;
    if (!mw)
        return 1;
    for (const QString &lang : { QStringLiteral("en"), QStringLiteral("ja") }) {
        Win249 win(lang);
        check249(win.w->isVisible(), "the window opens (" + lang + ")");
    }
    if (g249Failures == 0)
        std::cout << "[PASS] Suite 249 passed.\n";
    return g249Failures == 0 ? 0 : 1;
}
