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

Table *table230(ApplicationWindow *mw, const QString &name, const QStringList &columns, double slope)
{
    Table *t = mw->newTable(name, 10, columns.size());
    for (int c = 0; c < columns.size(); ++c) {
        t->setColName(c, columns[c]);
        for (int r = 0; r < 10; ++r)
            t->column(c)->setValueAt(r, c == 0 ? r + 1.0 : slope * r + (r % 2) * 0.1);
    }
    return t;
}

Graph *plot230(ApplicationWindow *mw, Table *t)
{
    MultiLayer *ml = mw->multilayerPlot(t, { t->colName(1) }, Graph::LineSymbols);
    ml->askOnCloseEvent(false);
    return ml->activeGraph();
}

//! 230d: a style preset writes the column name "Strain (%)" as "Strain / %". Any later refresh of
//! the automatic titles put the column name back, on a copy and a new layer as well.
void runPresetTitles230d(ApplicationWindow *mw)
{
    Table *t = table230(mw, QStringLiteral("Preset230"),
                        { QStringLiteral("Strain (%)"), QStringLiteral("Stress (MPa)") }, 1);
    Graph *g = plot230(mw, t);
    g->setAxisTitleAuto(QwtPlot::xBottom, true);
    g->multiLayerParent()->applyStylePresetById(QStringLiteral("isij_85mm"));
    auto titles = [](Graph *graph) {
        return graph ? graph->axisTitle(QwtPlot::xBottom) + QLatin1Char('|')
                        + graph->axisTitle(QwtPlot::yLeft)
                     : QString();
    };
    const QString slashed = QStringLiteral("Strain / %|Stress / MPa");
    check230(titles(g) == slashed, "d: titles of the preset");
    g->refreshAutoAxisTitlesFromColumns();
    check230(titles(g) == slashed, "d: a refresh put the column names back");

    MultiLayer *copy = qobject_cast<MultiLayer *>(mw->clone(g->multiLayerParent()));
    if (copy)
        copy->askOnCloseEvent(false);
    Graph *copied = copy ? copy->activeGraph() : nullptr;
    if (copied)
        copied->refreshAutoAxisTitlesFromColumns();
    check230(titles(copied) == slashed, "d: titles of a copy of the graph");

    Graph *layer = g->multiLayerParent()->addLayer();
    layer->insertCurve(t, t->colName(1), Graph::Line);
    layer->refreshAutoAxisTitlesFromColumns();
    check230(titles(layer) == slashed, "d: titles of a new layer");

    // The other formats show the column name, the ISIJ format the slash again.
    g->setAxisUnitFormat(Column::UnitFormat::Paren);
    check230(titles(g) == QStringLiteral("Strain (%)|Stress (MPa)"), "d: format Name (Unit)");
    g->setAxisUnitFormat(Column::UnitFormat::ISIJSlash);
    check230(titles(g) == slashed, "d: format Name / Unit");
}
} // namespace

int runSuite230ReviewAppStartup(ApplicationWindow *mw)
{
    g230Failures = 0;
    if (!mw)
        return 1;

    runManualOption230a();
    runOpjOutsideCodePage230b(mw);
    runPresetTitles230d(mw);

    if (g230Failures == 0)
        std::cout << "[PASS] Suite 230 passed.\n";
    return g230Failures == 0 ? 0 : 1;
}
