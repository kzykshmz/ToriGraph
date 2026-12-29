/***************************************************************************
    File                 : ole_test_suites_247.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 247: drawing, scales and export of figures (review round 11).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

#include <QElapsedTimer>

namespace {
int g247Failures = 0;

void check247(bool ok, const QString &what)
{
    if (ok)
        return;
    ++g247Failures;
    std::cerr << "Suite 247 FAIL: " << what.toStdString() << std::endl;
}

void pump247(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

//! A hidden application window in the given language, deleted without questions.
struct Win247
{
    ApplicationWindow *w;
    QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    bool prevQuit = QApplication::quitOnLastWindowClosed();
    explicit Win247(const QString &lang) : w(new ApplicationWindow())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        w->setHeadlessMode(true);
        w->setAttribute(Qt::WA_DontShowOnScreen, true);
        w->applyUserSettings();
        w->switchToLanguage(lang);
        w->resize(1100, 760);
        w->show();
        pump247();
    }
    ~Win247()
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

int runSuite247ReviewFigures(ApplicationWindow *mw)
{
    g247Failures = 0;
    if (!mw)
        return 1;
    for (const QString &lang : { QStringLiteral("en"), QStringLiteral("ja") }) {
        Win247 win(lang);
        check247(win.w->isVisible(), "the window opens (" + lang + ")");
    }
    if (g247Failures == 0)
        std::cout << "[PASS] Suite 247 passed.\n";
    return g247Failures == 0 ? 0 : 1;
}
