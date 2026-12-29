/***************************************************************************
    File                 : ole_test_suites_230.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 230: application start-up, scripts and packaging.
                           One lettered block per fixed defect (230a, 230b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "AutoUpdater.h"
#include "ConfigDialog.h"
#include "CurveMathTools.h"
#include "Fit.h"
#include "Legend.h"
#include "PolynomialFit.h"
#include "PythonAutomationServer.h"
#include "RecalcEngine.h"
#include "SettingsTransfer.h"
#include "ShortcutManager.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTcpServer>
#include <QListWidget>
#include <QMessageBox>
#include <QPointer>
#include <QSettings>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QTimer>

#include <clocale>
#include <functional>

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

//! 230c: Duplicate (Batch Plotting) kept the box with the results of a fit of the original data,
//! which the program updates through the link of the fit, whatever its text is.
void runBatchCloneFitBox230c(ApplicationWindow *mw)
{
    Table *a = table230(mw, QStringLiteral("Fit230"), { QStringLiteral("x"), QStringLiteral("y") }, 2);
    Table *b = table230(mw, QStringLiteral("Fit230b"), { QStringLiteral("x"), QStringLiteral("y") }, -1);
    Graph *g = plot230(mw, a);
    LinearFit fit(mw, g, a->colName(1));
    fit.fit();
    Legend *box = fit.insertFitSummaryBoxOnGraph();
    check230(g->curves() == 2 && box, "c: setup");
    if (g->curves() != 2 || !box)
        return;
    box->setText(QStringLiteral("My fit: slope 2"));
    RecalcManager *rm = RecalcManager::instance(mw);
    rm->setLinkSummaryMarker(rm->registerLink(mw, g, a, a->colName(1), g->curve(1)->title().text(),
                                              RecalcManager::OpLinearFit),
                             box);
    const int texts = g->textMarkerKeys().size();
    for (Table *target : { b, a }) {
        MultiLayer *ml = mw->batchCloneGraphToTable(g->multiLayerParent(), target);
        Graph *copy = ml ? ml->activeGraph() : nullptr;
        if (ml)
            ml->askOnCloseEvent(false);
        const int same = target == a ? 1 : 0;
        check230(copy && copy->curves() == 1 + same
                         && copy->textMarkerKeys().size() == texts - 1 + same,
                 same ? "c: a copy for the same table keeps the fit"
                      : "c: the fit of the original data is on the graph of another table");
    }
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

//! 230e: the dialog "Duplicate (Batch Plotting)" says which curves a worksheet has no column for.
void runBatchPlotReport230e()
{
    QTemporaryDir dir;
    const QByteArray prevIni = qgetenv("TORIGRAPH_SETTINGS_INI");
    const QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    qputenv("TORIGRAPH_SETTINGS_INI", dir.filePath("user.ini").toLocal8Bit());
    qApp->setProperty("torigraph_noninteractive", QVariant());
    auto *w = new ApplicationWindow();
    w->applyUserSettings();
    if (!ApplicationWindow::isNonInteractiveContext(w)) {
        Table *t = table230(w, QStringLiteral("Src230"),
                            { QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("z") }, 2);
        table230(w, QStringLiteral("NoZ230"), { QStringLiteral("x"), QStringLiteral("y") }, 1);
        table230(w, QStringLiteral("OnlyX230"), { QStringLiteral("x") }, 1);
        MultiLayer *ml = w->multilayerPlot(t, { t->colName(1), t->colName(2) }, Graph::Line);
        ml->askOnCloseEvent(false);
        w->activateSubWindow(ml);

        QStringList messages;
        QList<QPointer<QWidget>> seen;
        QTimer timer;
        timer.setInterval(20);
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            auto *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dlg || seen.contains(dlg))
                return;
            seen << dlg;
            if (auto *box = qobject_cast<QMessageBox *>(dlg)) {
                messages << box->text();
                box->reject();
                return;
            }
            auto *list = dlg->findChild<QTabWidget *>()->widget(0)->findChild<QListWidget *>();
            for (int i = 0; i < list->count(); ++i)
                list->item(i)->setCheckState(Qt::Checked);
            dlg->accept();
        });
        timer.start();
        w->showBatchPlotDialog();
        timer.stop();

        const QStringList lines = messages.join(QLatin1Char('\n')).split(QLatin1Char('\n'));
        const QString noZ = QStringLiteral("NoZ230: ")
                + ApplicationWindow::tr("Left out, because the worksheet has no such column: %1")
                          .arg(QStringLiteral("Src230_z"));
        const QString none = QStringLiteral("OnlyX230: ")
                + ApplicationWindow::tr(
                          "No graph was made: the worksheet has no columns for the curves.");
        check230(messages.size() == 1 && lines.size() == 2 && lines.contains(noZ)
                         && lines.contains(none),
                 "e: report of the curves without a column");
        int graphs = 0;
        for (MyWidget *win : w->windowsList())
            graphs += qobject_cast<MultiLayer *>(win) ? 1 : 0;
        check230(graphs == 3, "e: graphs of Src230 and NoZ230 only");
    } else {
        std::cout << "[INFO] Suite 230e: window is non-interactive, check skipped\n";
    }
    w->savedProject();
    w->setOleEmbeddedMode(true);
    delete w;
    qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
    if (prevIni.isNull())
        qunsetenv("TORIGRAPH_SETTINGS_INI");
    else
        qputenv("TORIGRAPH_SETTINGS_INI", prevIni);
}

//! Runs \a action in an interactive main window with settings of its own.
void withOwnSettings230(const std::function<void(ApplicationWindow *)> &action)
{
    QTemporaryDir dir;
    const QByteArray prevIni = qgetenv("TORIGRAPH_SETTINGS_INI");
    const QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    const bool prevNoNative = QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
    qputenv("TORIGRAPH_SETTINGS_INI", dir.filePath("user.ini").toLocal8Bit());
    qApp->setProperty("torigraph_noninteractive", QVariant());
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
    auto *w = new ApplicationWindow();
    w->applyUserSettings();
    action(w);
    w->savedProject();
    w->setOleEmbeddedMode(true);
    delete w;
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, prevNoNative);
    qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
    if (prevIni.isNull())
        qunsetenv("TORIGRAPH_SETTINGS_INI");
    else
        qputenv("TORIGRAPH_SETTINGS_INI", prevIni);
}

//! 230f: after Import Settings the program stored no settings for the rest of the session, so later
//! changes in Preferences were lost. The imported shortcuts did not work before a restart, and the
//! free windows of GUI 1.0.0 became tabs.
void runImportSettings230f(ApplicationWindow *mw)
{
    const QString shortcutAction = QStringLiteral("actionShowFitPolynomDialog");
    for (const char *style : { "origin", "torigraph" }) {
        withOwnSettings230([&](ApplicationWindow *w) {
            w->setUiStyleByName(QString::fromLatin1(style));
            const bool origin = w->isOriginProUiStyle();
            Table *t = table230(w, QStringLiteral("Imp230"),
                                { QStringLiteral("x"), QStringLiteral("y") }, 2);
            Graph *g = plot230(w, t);
            g->setAxisTitleFont(QwtPlot::xBottom, QFont(QStringLiteral("Arial"), 31));
            w->activateSubWindow(g->multiLayerParent());
            w->saveSettings();

            QTemporaryDir dir;
            const QString path = dir.filePath(QStringLiteral("lab.ini"));
            const QStringList font { QStringLiteral("Arial"), QStringLiteral("26"),
                                     QStringLiteral("50"), QStringLiteral("0") };
            {
                QSettings in(path, QSettings::IniFormat);
                in.setValue(QStringLiteral("General/DecimalDigits"), 4);
                in.setValue(QStringLiteral("General/TabbedWorkspaceView"), true);
                in.setValue(QStringLiteral("General/WorkspaceLayoutMode"),
                            QStringLiteral("split"));
                in.setValue(QStringLiteral("Shortcuts/") + shortcutAction,
                            QStringLiteral("Ctrl+Alt+9"));
                in.setValue(QStringLiteral("2DPlots/General/Fonts"), font + font + font + font);
                in.setValue(QStringLiteral("2DPlots/Curves/LineWidth"), 6);
            }

            QList<QPointer<QWidget>> seen;
            QTimer timer;
            timer.setInterval(20);
            QObject::connect(&timer, &QTimer::timeout, [&]() {
                auto *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!dlg || seen.contains(dlg))
                    return;
                seen << dlg;
                if (auto *box = qobject_cast<QMessageBox *>(dlg)) {
                    if (QAbstractButton *yes = box->button(QMessageBox::Yes))
                        yes->click();
                    else
                        box->accept();
                    return;
                }
                if (auto *name = dlg->findChild<QLineEdit *>(QStringLiteral("fileNameEdit")))
                    name->setText(QDir::toNativeSeparators(path));
                dlg->accept();
            });
            timer.start();
            SettingsTransfer::importInteractive(w);
            timer.stop();

            check230(seen.size() == 3 && w->defaultCurveLineWidth == 6, "f: import");
            QAction *a = w->findChild<QAction *>(shortcutAction);
            check230(a && a->shortcut() == QKeySequence(QStringLiteral("Ctrl+Alt+9")),
                     "f: the imported shortcut does not work before a restart");
            if (origin)
                check230(!w->isTabbedWorkspaceView(), "f: free windows became tabs");

            w->defaultSymbolSize = 21; // as Preferences does
            w->saveSettings();
            check230(!SettingsTransfer::saveSuppressed(), "f: settings are not stored any more");
            QSettings &st = ApplicationWindow::getSettings();
            check230(st.value(QStringLiteral("2DPlots/Curves/SymbolSize")).toInt() == 21,
                     "f: a change after the import was lost");
            check230(st.value(QStringLiteral("2DPlots/Curves/LineWidth")).toInt() == 6
                             && st.value(QStringLiteral("General/DecimalDigits")).toInt() == 4
                             && st.value(QStringLiteral("2DPlots/General/Fonts")).toStringList()
                                     == font + font + font + font,
                     "f: an imported value was replaced");
            check230(st.value(QStringLiteral("General/WorkspaceLayoutMode")).toString()
                             == QStringLiteral("split"),
                     "f: the imported window layout was replaced");
            SettingsTransfer::setSaveSuppressed(false);
        });
        // the import reached the main window of the test as well
        mw->readSettings(false);
        mw->setProperty("_tg_imported_graph_defaults", QVariant());
        ToriShortcuts::applySavedOverrides(mw);
    }
}

//! 230g: the preset for new graphs replaces the line widths, ticks and fonts of Preferences.
//! Nothing on these tabs said so.
void runPresetNotes230g(ApplicationWindow *mw)
{
    ConfigDialog dlg(mw);
    auto *preset = dlg.findChild<QComboBox *>(QStringLiteral("ConfigNewGraphStylePreset"));
    const QList<QLabel *> notes =
            dlg.findChildren<QLabel *>(QStringLiteral("ConfigNewGraphPresetNote"));
    check230(preset && notes.size() == 4, "g: notes about the preset");
    if (!preset)
        return;
    for (const QString &id : { QStringLiteral("isij_85mm"), QString() }) {
        preset->setCurrentIndex(preset->findData(id));
        for (QLabel *note : notes)
            check230(note->isHidden() == id.isEmpty() && !note->text().isEmpty(),
                     "g: the notes must be there only with a preset");
    }
}

//! 230h: an update from 1.0.0 leaves the translations that ToriGraph no longer has. Preferences
//! offered these half translated languages.
void runOldTranslations230h(ApplicationWindow *mw)
{
    const QString old = QDir(mw->qmPath).filePath(QStringLiteral("scidavis_de.qm"));
    QFile f(old);
    check230(!f.exists() && f.open(QIODevice::WriteOnly) && f.write("x") == 1, "h: test file");
    f.close();
    withOwnSettings230([](ApplicationWindow *w) {
        check230(w->locales == QStringList({ QStringLiteral("en"), QStringLiteral("ja") }),
                 "h: only English and Japanese are offered");
    });
    QFile::remove(old);
}

//! 230i: "Check for Updates Now" stored the check boxes of Preferences although the dialog was
//! cancelled afterwards.
void runUpdateCheckCancelled230i()
{
    withOwnSettings230([](ApplicationWindow *w) {
        // allows the feed on this computer; deleting the window ends the request
        qApp->setProperty("torigraph_noninteractive", true);
        QTcpServer silent; // accepts the request and never answers
        check230(silent.listen(QHostAddress::LocalHost) && w->autoUpdater(), "i: test server");
        if (!w->autoUpdater())
            return;
        w->autoUpdater()->setFeedUrl(
                QUrl(QStringLiteral("http://127.0.0.1:%1/latest").arg(silent.serverPort())));
        QSettings &st = ApplicationWindow::getSettings();
        const QString pre = QStringLiteral("AutoUpdate/IncludePreReleases");
        const QString atStart = QStringLiteral("General/AutoSearchUpdates");
        const QVariant oldPre = st.value(pre), oldAtStart = st.value(atStart);
        const bool oldAuto = w->autoSearchUpdates;
        const int checks = w->autoUpdater()->networkCheckCount();
        ConfigDialog dlg(w);
        dlg.findChild<QCheckBox *>(QStringLiteral("ConfigAutoCheckUpdatesCheck"))->toggle();
        dlg.findChild<QCheckBox *>(QStringLiteral("ConfigUpdatePreReleaseCheck"))->toggle();
        dlg.findChild<QPushButton *>(QStringLiteral("ConfigCheckUpdatesNowBtn"))->click();
        dlg.reject();
        check230(w->autoUpdater()->networkCheckCount() == checks + 1, "i: no check was started");
        check230(st.value(pre) == oldPre && st.value(atStart) == oldAtStart
                         && w->autoSearchUpdates == oldAuto,
                 "i: the check boxes of a cancelled dialog were stored");
    });
}

QString hklLabels230(Graph *g)
{
    QStringList texts;
    for (int id : g->textMarkerKeys()) {
        Legend *l = g->textMarker(id);
        if (l && l != g->legend() && l->text().startsWith(QLatin1Char('(')))
            texts << l->text();
    }
    texts.sort();
    return texts.join(QString());
}

//! 230j: every run of the XRD analysis on a graph added a handler that placed the hkl labels. The
//! handlers called one another: the sixth run took a minute. The labels of the earlier runs, with
//! perhaps the wrong indices, stayed on the peaks.
void runRepeatedXrd230j(ApplicationWindow *mw)
{
    Table *t = mw->newTable(QStringLiteral("Xrd230"), 601, 4);
    for (int r = 0; r < 601; ++r) {
        const double x = 30.0 + 0.1 * r;
        double y = 10.0;
        for (double c : { 38.47, 44.72, 65.10, 78.23 })
            y += 500.0 * std::exp(-0.5 * std::pow((x - c) / 0.2, 2));
        t->setCell(r, 0, x);
        for (int c = 1; c < 4; ++c)
            t->setCell(r, c, y + 700.0 * (c - 1));
    }
    MultiLayer *ml = mw->multilayerPlot(
            t, QStringList({ t->colName(1), t->colName(2), t->colName(3) }), Graph::Line);
    ml->askOnCloseEvent(false);
    Graph *g = ml->activeGraph();
    const auto analyze = [&](int column, const char *system) {
        return CurveMathTools::analyzeXRD(mw, g, t->colName(column), 1.540598, 0.05, 0.9,
                                          QString::fromLatin1(system), false, false, false)
                .valid;
    };
    const QString fcc = QStringLiteral("(111)(200)(220)(311)");
    // how often one change of the graph is announced while the labels are placed anew
    const auto announcements = [&]() {
        int n = 0;
        const auto counter = QObject::connect(g, &Graph::modifiedGraph, [&n]() { ++n; });
        emit g->modifiedGraph();
        QObject::disconnect(counter);
        return n;
    };
    check230(analyze(1, "bcc") && hklLabels230(g) != fcc, "j: setup");
    const int once = announcements();
    bool ok = true;
    for (int run = 0; run < 3; ++run)
        ok = ok && analyze(1, "fcc");
    check230(ok && hklLabels230(g) == fcc, "j: hkl labels of an earlier run stayed on the peaks");
    check230(announcements() == once, "j: the handlers of earlier runs are still at work");
    check230(analyze(1, "none") && hklLabels230(g) == fcc,
             "j: a run without indexing took the labels away");
    for (int run = 0; run < 3; ++run)
        ok = ok && analyze(2, "fcc") && analyze(3, "fcc");
    const QString three = QStringLiteral("(111)(111)(111)(200)(200)(200)(220)(220)(220)"
                                         "(311)(311)(311)");
    check230(ok && hklLabels230(g) == three, "j: each pattern keeps its own hkl labels");
    check230(announcements() <= 3 * once, "j: the handlers of the patterns call one another");

    // One label dragged by the user, one with a text of the user's.
    Legend *dragged = nullptr, *renamed = nullptr;
    for (int id : g->textMarkerKeys()) {
        Legend *l = g->textMarker(id);
        if (l->text() == QLatin1String("(111)") && l->yValue() < 700.0)
            dragged = l;
        else if (l->text() == QLatin1String("(200)") && l->yValue() < 700.0)
            renamed = l;
    }
    check230(dragged && renamed, "j: labels of the first pattern");
    if (dragged && renamed) {
        dragged->setOriginCoord(50.0, 300.0);
        renamed->setText(QStringLiteral("(200) Al"));
        check230(analyze(1, "fcc")
                         && hklLabels230(g)
                                 == QStringLiteral("(111)(111)(111)(200)(200)(200)(200) Al"
                                                   "(220)(220)(220)(311)(311)(311)"),
                 "j: a moved label is replaced, a text of the user's is not");
    }

    // A copy (as after an undo or in a reopened project) knows the labels by their place only.
    MultiLayer *copy = qobject_cast<MultiLayer *>(mw->clone(ml));
    if (copy)
        copy->askOnCloseEvent(false);
    g = copy ? copy->activeGraph() : nullptr;
    const QString before = g ? hklLabels230(g) : QString();
    check230(g && before.size() > fcc.size() && analyze(2, "fcc") && hklLabels230(g) == before,
             "j: hkl labels of a copied graph were doubled");
}

//! 230k: Windows lets two servers wait on one pipe name. The second ToriGraph with the same
//! --rpc-pipe reported success, but every client reached the first one.
void runPipeNameInUse230k(ApplicationWindow *mw)
{
    const QString name = QStringLiteral("tg_suite230_%1").arg(QCoreApplication::applicationPid());
    PythonAutomationServer first(mw), second(mw);
    check230(first.startLocalPipe(name) && !second.startLocalPipe(name)
                     && !second.isLocalPipeListening() && second.endpointString().isEmpty(),
             "k: a second server took a pipe name in use");
    check230(first.startLocalPipe(name), "k: the server itself may start twice");
    first.stop();
    check230(second.startLocalPipe(name), "k: the name is free after the first server stopped");
    second.stop();

    // Without a name, each window of the program gets a pipe of its own.
    check230(first.startLocalPipe() && second.startLocalPipe()
                     && first.endpointString() != second.endpointString(),
             "k: two windows share one pipe");
}

//! 230l: the symbols near the frame are drawn after the axes, and so covered the curves and the
//! legend in front of them: a fit curve seemed to end before the data did.
void runFrontOfEdgeSymbols230l(ApplicationWindow *mw)
{
    Table *t = mw->newTable(QStringLiteral("Edge230"), 21, 3);
    for (int r = 0; r < 21; ++r) {
        t->column(0)->setValueAt(r, r);
        t->column(1)->setValueAt(r, 0.0);
        t->column(2)->setValueAt(r, 0.12);
    }
    MultiLayer *ml = mw->multilayerPlot(t, { t->colName(1), t->colName(2) }, Graph::Line);
    ml->askOnCloseEvent(false);
    Graph *g = ml->activeGraph();
    g->setScale(QwtPlot::xBottom, 0.0, 20.0, 5.0, 5, 1);
    g->setScale(QwtPlot::yLeft, 0.0, 10.0, 2.0, 5, 1);
    g->curve(0)->setStyle(QwtPlotCurve::NoCurve);
    g->curve(0)->setSymbol(QwtSymbol(QwtSymbol::Rect, QBrush(Qt::black), QPen(Qt::black, 1.0),
                                     QSize(60, 60)));
    g->curve(1)->setPen(QPen(Qt::red, 2.0));
    for (int key : g->textMarkerKeys())
        g->textMarker(key)->setVisible(false);
    const auto screen = [&]() {
        g->replot();
        QApplication::processEvents();
        QWidget *canvas = g->plotWidget()->canvas();
        return g->parentWidget()
                ->grab(QRect(canvas->mapTo(g->parentWidget(), QPoint(0, 0)), canvas->size()))
                .toImage()
                .convertToFormat(QImage::Format_ARGB32);
    };
    // how much of the way from its first to its last pixel the red line can be seen
    const auto seen = [](const QImage &image) {
        const QImage img = image.convertToFormat(QImage::Format_ARGB32);
        int columns = 0, first = -1, last = 0;
        for (int x = 0; x < img.width(); ++x) {
            for (int y = 0; y < img.height(); ++y) {
                const QRgb c = img.pixel(x, y);
                if (qAlpha(c) > 200 && qRed(c) > 180 && qGreen(c) < 90 && qBlue(c) < 90) {
                    ++columns;
                    first = first < 0 ? x : first;
                    last = x;
                    break;
                }
            }
        }
        return first < 0 ? 0.0 : double(columns) / (last - first + 1);
    };
    const auto emf = [&]() {
        const OleRenderedGraph rg = SciDAVisEmf::renderMultiLayer(ml, nullptr, true);
        return QImage::fromData(SciDAVisOle::renderEmfToPng(rg.emfBytes, rg.extentHm));
    };
    check230(seen(screen()) > 0.98, "l: screen: symbols on the frame cover the curve in front");
    check230(seen(emf()) > 0.98, "l: EMF: symbols on the frame cover the curve in front");
    g->curve(0)->setZ(g->curve(1)->z() + 1.0);
    check230(seen(screen()) < 0.8 && seen(emf()) < 0.8, "l: symbols in front must cover the curve");
    g->curve(0)->setZ(g->curve(1)->z() - 1.0);

    Legend *box = g->newLegend(QStringLiteral("box"));
    box->setBackgroundColor(Qt::white);
    box->setFrameStyle(Legend::Line);
    g->curve(1)->setVisible(false);
    const QRect canvas = g->plotWidget()->canvas()->contentsRect();
    box->setOrigin(canvas.center());
    screen();
    box->setOrigin(QPoint(canvas.center().x(), canvas.bottom() - box->rect().height() - 6));
    const QImage with = screen();
    const QRect inside = box->rect().adjusted(2, 2, -2, -2);
    g->curve(0)->setVisible(false);
    const QImage without = screen();
    check230(canvas.contains(inside) && inside.bottom() > canvas.bottom() - 12
                     && with != without,
             "l: setup: the box does not reach the symbols");
    check230(with.copy(inside) == without.copy(inside),
             "l: symbols on the frame are drawn over a framed text");
}
} // namespace

int runSuite230ReviewAppStartup(ApplicationWindow *mw)
{
    g230Failures = 0;
    if (!mw)
        return 1;

    runManualOption230a();
    runOpjOutsideCodePage230b(mw);
    runBatchCloneFitBox230c(mw);
    runPresetTitles230d(mw);
    runBatchPlotReport230e();
    runImportSettings230f(mw);
    runPresetNotes230g(mw);
    runOldTranslations230h(mw);
    runUpdateCheckCancelled230i();
    runRepeatedXrd230j(mw);
    runPipeNameInUse230k(mw);
    runFrontOfEdgeSymbols230l(mw);

    if (g230Failures == 0)
        std::cout << "[PASS] Suite 230 passed.\n";
    return g230Failures == 0 ? 0 : 1;
}
