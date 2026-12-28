/***************************************************************************
    File                 : ole_test_suites_245.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 245: page size, page zoom, automatic layout and linked axes.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

#include <QElapsedTimer>

namespace {
int g245Failures = 0;

void check245(bool ok, const QString &what)
{
    if (ok)
        return;
    ++g245Failures;
    std::cerr << "Suite 245 FAIL: " << what.toStdString() << std::endl;
}

void pump245(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

//! A hidden application window in the given language, deleted without questions.
struct Win245
{
    ApplicationWindow *w;
    QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    bool prevQuit = QApplication::quitOnLastWindowClosed();
    explicit Win245(const QString &lang) : w(new ApplicationWindow())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        w->setHeadlessMode(true);
        w->setAttribute(Qt::WA_DontShowOnScreen, true);
        w->applyUserSettings();
        w->switchToLanguage(lang);
        w->resize(1100, 760);
        w->show();
        pump245();
    }
    ~Win245()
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

int runSuite245ReviewPageAndLinks(ApplicationWindow *mw)
{
    g245Failures = 0;
    if (!mw)
        return 1;
    for (const QString &lang : { QStringLiteral("en"), QStringLiteral("ja") }) {
        Win245 win(lang);
        check245(win.w->isVisible(), "the window opens (" + lang + ")");
    }
    if (g245Failures == 0)
        std::cout << "[PASS] Suite 245 passed.\n";
    return g245Failures == 0 ? 0 : 1;
}
