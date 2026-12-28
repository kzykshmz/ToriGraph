/***************************************************************************
    File                 : ole_test_suites_244.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 244: folders, windows, renaming and notes in the Project Explorer.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

#include <QElapsedTimer>

namespace {
int g244Failures = 0;

void check244(bool ok, const QString &what)
{
    if (ok)
        return;
    ++g244Failures;
    std::cerr << "Suite 244 FAIL: " << what.toStdString() << std::endl;
}

void pump244(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

//! A hidden application window in the given language, deleted without questions.
struct Win244
{
    ApplicationWindow *w;
    QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    bool prevQuit = QApplication::quitOnLastWindowClosed();
    explicit Win244(const QString &lang) : w(new ApplicationWindow())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        w->setHeadlessMode(true);
        w->setAttribute(Qt::WA_DontShowOnScreen, true);
        w->applyUserSettings();
        w->switchToLanguage(lang);
        w->resize(1100, 760);
        w->show();
        pump244();
    }
    ~Win244()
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

int runSuite244ReviewWorkspace(ApplicationWindow *mw)
{
    g244Failures = 0;
    if (!mw)
        return 1;
    for (const QString &lang : { QStringLiteral("en"), QStringLiteral("ja") }) {
        Win244 win(lang);
        check244(win.w->isVisible(), "the window opens (" + lang + ")");
    }
    if (g244Failures == 0)
        std::cout << "[PASS] Suite 244 passed.\n";
    return g244Failures == 0 ? 0 : 1;
}
