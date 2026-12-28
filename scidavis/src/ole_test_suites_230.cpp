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

#include <clocale>

#ifdef ORIGIN_IMPORT
#include "importOPJ.h"
#endif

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

//! 230b: liborigin opens an .opj by its narrow name. A name outside the Windows code page was
//! copied to %TEMP% for it, but the import failed when %TEMP% was outside the code page as well
//! (a Japanese user name on an English Windows).
void runOpjOutsideCodePage230b(ApplicationWindow *mw)
{
#ifdef ORIGIN_IMPORT
    const QString source = QFileInfo(QString::fromLocal8Bit(__FILE__))
                                   .dir()
                                   .filePath(QStringLiteral("../../test/USstates.opj"));
    QTemporaryDir dir;
    // no Windows code page has all of these letters
    const QString foreign = dir.path()
            + QString::fromUtf8("/Zo\xC3\xAB \xED\x95\x9C\xEA\xB8\x80 \xE6\x97\xA5");
    const QString copy = foreign + QStringLiteral("/US.opj");
    check230(QDir().mkpath(foreign) && QFile::copy(source, copy), "b: test file");
    const QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    qApp->setProperty("torigraph_noninteractive", true);
    const QByteArray prevCType = setlocale(LC_CTYPE, nullptr);
    const std::wstring prevTemp = QDir::toNativeSeparators(QDir::tempPath()).toStdWString();
    for (const bool foreignTemp : { false, true }) {
        if (foreignTemp)
            SetEnvironmentVariableW(L"TMP", QDir::toNativeSeparators(foreign).toStdWString().c_str());
        for (const QString &path : { source, copy }) {
            const int windows = mw->windowsList().size();
            check230(ImportOPJ(mw, path, QString()).error() == 0
                             && mw->windowsList().size() > windows,
                     foreignTemp ? "b: .opj not imported with %TEMP% outside the code page"
                                 : "b: .opj not imported");
        }
        if (foreignTemp)
            SetEnvironmentVariableW(L"TMP", prevTemp.c_str());
    }
    qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
    check230(prevCType == setlocale(LC_CTYPE, nullptr), "b: the import changed the locale");
#endif
}
} // namespace

int runSuite230ReviewAppStartup(ApplicationWindow *mw)
{
    g230Failures = 0;
    if (!mw)
        return 1;

    runManualOption230a();
    runOpjOutsideCodePage230b(mw);

    if (g230Failures == 0)
        std::cout << "[PASS] Suite 230 passed.\n";
    return g230Failures == 0 ? 0 : 1;
}
