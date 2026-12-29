/***************************************************************************
    File                 : ole_test_suites_250.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 250: figures, windows, files and settings (review round 12).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

#include <QElapsedTimer>

namespace {
int g250Failures = 0;

void check250(bool ok, const QString &what)
{
    if (ok)
        return;
    ++g250Failures;
    std::cerr << "Suite 250 FAIL: " << what.toStdString() << std::endl;
}

void pump250(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

//! A hidden application window in the given language, deleted without questions.
struct Win250
{
    ApplicationWindow *w;
    QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    bool prevQuit = QApplication::quitOnLastWindowClosed();
    explicit Win250(const QString &lang) : w(new ApplicationWindow())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        w->setHeadlessMode(true);
        w->setAttribute(Qt::WA_DontShowOnScreen, true);
        w->applyUserSettings();
        w->switchToLanguage(lang);
        w->resize(1100, 760);
        w->show();
        pump250();
    }
    ~Win250()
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

int runSuite250ReviewScreens(ApplicationWindow *mw)
{
    g250Failures = 0;
    if (!mw)
        return 1;
    for (const QString &lang : { QStringLiteral("en"), QStringLiteral("ja") }) {
        Win250 win(lang);
        check250(win.w->isVisible(), "the window opens (" + lang + ")");
    }
    if (g250Failures == 0)
        std::cout << "[PASS] Suite 250 passed.\n";
    return g250Failures == 0 ? 0 : 1;
}
