/***************************************************************************
    File                 : ole_test_suites_230.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 230: application start-up, scripts and packaging.
                           One lettered block per fixed defect (230a, 230b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"

#include <QDesktopServices>
#include <QSettings>
#include <QTextBrowser>

namespace {
int g230Failures = 0;

void check230(bool ok, const char *what)
{
    if (ok)
        return;
    ++g230Failures;
    std::cerr << "Suite 230 FAIL: " << what << std::endl;
}

//! 230a: ToriGraph.exe -m / --manual had no code behind it: an error box ("must be used without
//! other arguments!") came up instead of the manual. main.cpp now calls showStandAloneManual()
//! as it calls about() for --about. A QTextBrowser stands in for the web browser.
void runManualOption230a()
{
    QTextBrowser browser;
    for (const char *scheme : { "file", "https" })
        QDesktopServices::setUrlHandler(QString::fromLatin1(scheme), &browser, "setSource");
    const QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    QSettings &settings = ApplicationWindow::getSettings();
    const QString key = QStringLiteral("/General/Language");
    const QVariant prevLanguage = settings.value(key);

    qApp->setProperty("torigraph_noninteractive", true);
    check230(!ApplicationWindow::showStandAloneManual() && browser.source().isEmpty(),
             "a: an automation session must not open a browser");

    qApp->setProperty("torigraph_noninteractive", false);
    const char *const guides[][2] = { { "en", "manual/index.en.html" },
                                      { "ja", "manual/index.html" } };
    for (const auto &c : guides) {
        settings.setValue(key, QString::fromLatin1(c[0]));
        browser.setSource(QUrl());
        check230(ApplicationWindow::showStandAloneManual(), "a: the manual was not opened");
        check230(browser.source().isLocalFile()
                         && browser.source().toLocalFile().endsWith(QLatin1String(c[1])),
                 "a: --manual must open the bundled guide of the stored UI language");
    }

    if (prevLanguage.isValid())
        settings.setValue(key, prevLanguage);
    else
        settings.remove(key);
    qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
    for (const char *scheme : { "file", "https" })
        QDesktopServices::unsetUrlHandler(QString::fromLatin1(scheme));
}
} // namespace

int runSuite230ReviewAppStartup(ApplicationWindow *mw)
{
    g230Failures = 0;
    if (!mw)
        return 1;

    runManualOption230a();

    if (g230Failures == 0)
        std::cout << "[PASS] Suite 230 passed.\n";
    return g230Failures == 0 ? 0 : 1;
}
