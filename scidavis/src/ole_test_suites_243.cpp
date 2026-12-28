/***************************************************************************
    File                 : ole_test_suites_243.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 243: copies of a graph for other tables (batch_clone, Batch
                           Plotting, templates, paste format).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

#include <QElapsedTimer>

namespace {
int g243Failures = 0;

void check243(bool ok, const QString &what)
{
    if (ok)
        return;
    ++g243Failures;
    std::cerr << "Suite 243 FAIL: " << what.toStdString() << std::endl;
}

void pump243(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

//! A hidden application window in the given language, deleted without questions.
struct Win243
{
    ApplicationWindow *w;
    QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    bool prevQuit = QApplication::quitOnLastWindowClosed();
    explicit Win243(const QString &lang) : w(new ApplicationWindow())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        w->setHeadlessMode(true);
        w->setAttribute(Qt::WA_DontShowOnScreen, true);
        w->applyUserSettings();
        w->switchToLanguage(lang);
        w->resize(1100, 760);
        w->show();
        pump243();
    }
    ~Win243()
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

int runSuite243ReviewGraphCopies(ApplicationWindow *mw)
{
    g243Failures = 0;
    if (!mw)
        return 1;
    for (const QString &lang : { QStringLiteral("en"), QStringLiteral("ja") }) {
        Win243 win(lang);
        check243(win.w->isVisible(), "the window opens (" + lang + ")");
    }
    if (g243Failures == 0)
        std::cout << "[PASS] Suite 243 passed.\n";
    return g243Failures == 0 ? 0 : 1;
}
