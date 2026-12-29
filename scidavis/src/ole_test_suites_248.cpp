/***************************************************************************
    File                 : ole_test_suites_248.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 248: tables, windows, files and settings (review round 11).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "CurveMathTools.h"
#include "GraphInspectorDock.h"
#include "ImportASCIIDialog.h"
#include "Legend.h"
#include "MultiPeakFit.h"
#include "PlotWizard.h"
#include "QwtErrorPlotCurve.h"
#include "RecalcEngine.h"
#include "ScaleDraw.h"
#include "Workbook.h"

#include <QElapsedTimer>
#include <QSpinBox>
#include <QStatusBar>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QToolButton>

#include <algorithm>

namespace {
int g248Failures = 0;

void check248(bool ok, const QString &what)
{
    if (ok)
        return;
    ++g248Failures;
    std::cerr << "Suite 248 FAIL: " << what.toStdString() << std::endl;
}

void pump248(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

//! A hidden application window in the given language, deleted without questions.
struct Win248
{
    ApplicationWindow *w;
    QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    bool prevQuit = QApplication::quitOnLastWindowClosed();
    explicit Win248(const QString &lang) : w(new ApplicationWindow())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        w->setHeadlessMode(true);
        w->setAttribute(Qt::WA_DontShowOnScreen, true);
        w->applyUserSettings();
        w->switchToLanguage(lang);
        w->resize(1100, 760);
        w->show();
        pump248();
    }
    ~Win248()
    {
        w->savedProject();
        w->setOleEmbeddedMode(true);
        delete w;
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuit);
    }
};

//! Table with X = 1..n and the given Y columns.
Table *table248(ApplicationWindow *w, const QString &name, const QVector<QVector<double>> &ys)
{
    const int n = ys.first().size();
    Table *t = w->newTable(name, n, 1 + ys.size());
    for (int r = 0; r < n; ++r) {
        t->setCell(r, 0, r + 1);
        for (int c = 0; c < ys.size(); ++c)
            t->setCell(r, 1 + c, ys.at(c).at(r));
    }
    return t;
}

QString range248(Graph *g, int axis)
{
    const QwtScaleDiv *div = g->plotWidget()->axisScaleDiv(axis);
    return QStringLiteral("%1..%2").arg(div->lowerBound()).arg(div->upperBound());
}

QStringList tickTexts248(Graph *g, int axis)
{
    const auto *sd = dynamic_cast<const ScaleDraw *>(g->plotWidget()->axisScaleDraw(axis));
    QwtValueList ticks = sd->scaleDiv().ticks(QwtScaleDiv::MajorTick);
    std::sort(ticks.begin(), ticks.end());
    QStringList texts;
    for (double v : ticks) {
        if (sd->scaleDiv().contains(v))
            texts << sd->tickText(v).text();
    }
    return texts;
}

// 248a: a limit typed at the end of the ticks opposite the numbers goes to both axes
void mirrorLimit248(ApplicationWindow *w)
{
    Table *t = table248(w, QStringLiteral("Mirror248"), { { 1, 4, 9, 16 } });
    for (int axis : { int(QwtPlot::yRight), int(QwtPlot::xTop) }) {
        const int primary = axis == QwtPlot::yRight ? QwtPlot::yLeft : QwtPlot::xBottom;
        MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
        Graph *g = ml->activeGraph();
        Plot *p = g->plotWidget();
        g->enableAxis(axis, true);
        g->setScale(primary, 0, 20);
        g->setTickLabelTransform(primary, 10.0, QString(), QString()); // the numbers read 0..2
        g->replot();
        pump248();
        check248(p->isMirrorOppositeAxis(primary, axis) && range248(g, axis) == range248(g, primary),
                 QStringLiteral("a: the opposite axis shows %1").arg(range248(g, axis)));
        QwtScaleWidget *scale = p->axisWidget(axis);
        const QRect rc = g->scalePicker->scaleRect(scale);
        const QPoint at = axis == QwtPlot::yRight ? QPoint(rc.center().x(), rc.top() + 14)
                                                  : QPoint(rc.right() - 14, rc.center().y());
        QMouseEvent dbl(QEvent::MouseButtonDblClick, at, scale->mapToGlobal(at), Qt::LeftButton,
                        Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(scale, &dbl);
        pump248();
        QLineEdit *edit = scale->findChild<QLineEdit *>();
        check248(edit && edit->isVisible(), "a: no field opens at the end of the axis");
        if (edit) {
            check248(edit->text() == QLatin1String("2"), "a: the field shows " + edit->text());
            edit->setText(QStringLiteral("5"));
            QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QCoreApplication::sendEvent(edit, &enter);
            pump248();
        }
        check248(range248(g, primary) == QLatin1String("0..50")
                         && range248(g, axis) == range248(g, primary),
                 QStringLiteral("a: the numbers show %1, the ticks opposite %2")
                         .arg(range248(g, primary), range248(g, axis)));
    }

    // an axis with a scale of its own keeps its own limit
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
    Graph *g = ml->activeGraph();
    g->enableAxis(QwtPlot::yRight, true);
    g->setScale(QwtPlot::yLeft, 0, 20);
    g->setScale(QwtPlot::yRight, 100, 200);
    g->keepSecondaryScale(QwtPlot::yRight);
    g->replot();
    pump248();
    const QString left = range248(g, QwtPlot::yLeft);
    QwtScaleWidget *scale = g->plotWidget()->axisWidget(QwtPlot::yRight);
    const QRect rc = g->scalePicker->scaleRect(scale);
    const QPoint at(rc.center().x(), rc.top() + 14);
    QMouseEvent dbl(QEvent::MouseButtonDblClick, at, scale->mapToGlobal(at), Qt::LeftButton,
                    Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(scale, &dbl);
    pump248();
    if (QLineEdit *edit = scale->findChild<QLineEdit *>()) {
        edit->setText(QStringLiteral("300"));
        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QCoreApplication::sendEvent(edit, &enter);
        pump248();
    }
    check248(range248(g, QwtPlot::yRight) == QLatin1String("100..300")
                     && range248(g, QwtPlot::yLeft) == left,
             QStringLiteral("a: own scale: left %1, right %2")
                     .arg(range248(g, QwtPlot::yLeft), range248(g, QwtPlot::yRight)));
}

// 248b: the Plot Wizard takes the columns of one curve from one worksheet
void wizardWorksheets248(ApplicationWindow *w)
{
    Table *first = table248(w, QStringLiteral("First248"), { { 1, 2, 3 } });
    Table *second = table248(w, QStringLiteral("Second248"), { { 99, 98, 97 } });
    QStringList tables { first->name(), second->name() };
    QStringList columns;
    for (Table *t : { first, second })
        columns << t->colName(0) << t->colName(1);

    PlotWizard wizard;
    wizard.setAttribute(Qt::WA_DontShowOnScreen, true);
    wizard.insertTablesList(tables);
    wizard.setColumnsList(columns);
    wizard.changeColumnsList(tables.first());
    QComboBox *box = wizard.findChild<QComboBox *>();
    const QList<QListWidget *> lists = wizard.findChildren<QListWidget *>();
    QStringList plotted;
    QObject::connect(&wizard, &PlotWizard::plot, &wizard,
                     [&plotted](const QStringList &l) { plotted = l; });
    QStringList messages;
    QTimer reader;
    QObject::connect(&reader, &QTimer::timeout, &reader, [&messages]() {
        if (auto *msg = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            messages << msg->text();
            msg->reject();
        }
    });
    reader.start(20);

    QListWidget *names = nullptr;
    QListWidget *curves = nullptr;
    for (QListWidget *l : lists)
        (l->count() > 0 ? names : curves) = l;
    check248(box && names && curves && names->count() == 2, "b: the lists of the wizard");
    if (!box || !names || !curves)
        return;
    const auto choose = [&](const QString &table, int column) {
        box->setCurrentText(table);
        wizard.changeColumnsList(table);
        names->setCurrentRow(column);
    };
    choose(tables[0], 0);
    wizard.addCurve();
    wizard.addXCol();
    const QString before = curves->item(0)->text();
    choose(tables[1], 1);
    wizard.addYCol();
    check248(messages.size() == 1 && messages.first().contains(tables[0])
                     && curves->item(0)->text() == before,
             QStringLiteral("b: '%1' after a column of %2; messages: %3")
                     .arg(curves->item(0)->text(), tables[1], messages.join(QLatin1Char('|'))));
    if (curves->item(0)->text() != before)
        return;
    for (auto add : { &PlotWizard::addZCol, &PlotWizard::addXErrCol, &PlotWizard::addYErrCol })
        (wizard.*add)();
    check248(messages.size() == 4 && curves->item(0)->text() == before,
             QStringLiteral("b: %1 messages for Z and the errors").arg(messages.size()));
    choose(tables[0], 1);
    wizard.addYCol();
    choose(tables[1], 0);
    wizard.addCurve();
    wizard.addXCol();
    names->setCurrentRow(1);
    wizard.addYCol();
    check248(messages.size() == 4, "b: a message for a right choice: " + messages.last());
    wizard.accept();
    pump248();
    plotted.sort();
    check248(plotted.size() == 2 && plotted.value(1).startsWith(tables[1] + QLatin1Char(':')),
             "b: curves: " + plotted.join(QLatin1Char('|')));
    MultiLayer *ml = w->multilayerPlot(plotted);
    Graph *g = ml->activeGraph();
    check248(g->curves() == 2 && g->curve(0)->y(0) == 1 && g->curve(1)->y(0) == 99,
             "b: the curves of the two worksheets");
}

// 248c: "Auto" decimals of the inspector follow the range, a number of digits stays
void autoDecimals248(ApplicationWindow *w)
{
    const int x = QwtPlot::xBottom;
    Table *t = table248(w, QStringLiteral("Digits248"), { { 1, 2, 3, 4 } });
    GraphInspectorDock *dock = w->graphInspectorDock();
    dock->show();
    dock->setCollapsedRail(false);
    for (bool given : { false, true }) {
        MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
        Graph *g = ml->activeGraph();
        g->setScale(x, 0, 4);
        g->replot();
        w->activateSubWindow(ml);
        dock->setTargetMultiLayer(ml, true);
        dock->switchToInspectorPage(GraphInspectorDock::PageTabAxis);
        pump248(60);
        for (QToolButton *b : dock->findChildren<QToolButton *>(QStringLiteral("InspectorAxisPillBtn"))) {
            if (b->text() == GraphInspectorDock::tr("Bottom X"))
                b->click();
        }
        pump248(60);
        auto *format = dock->findChild<QComboBox *>(QStringLiteral("InspectorTickFormatCombo"));
        auto *digits = dock->findChild<QSpinBox *>(QStringLiteral("InspectorTickPrecisionSpin"));
        check248(format && digits, "c: the fields of the inspector");
        if (!format || !digits)
            return;
        format->setCurrentIndex(format->findData(int(Plot::Decimal)));
        pump248(60);
        if (given)
            digits->setValue(1);
        pump248(60);
        check248(tickTexts248(g, x).value(1).startsWith(given ? "0.5" : "0.50")
                         || tickTexts248(g, x).value(1).startsWith(given ? "1.0" : "1.00"),
                 "c: numbers " + tickTexts248(g, x).join(QLatin1Char(' ')));
        if (!given) { // the dialog writes back the number of digits that it has shown
            AxesDialog dlg;
            dlg.setGraph(g);
            dlg.setCurrentQwtAxis(x);
            bool written = false;
            for (QComboBox *b : dlg.findChildren<QComboBox *>()) {
                if (b->count() == 4 && b->itemText(1) == AxesDialog::tr("Decimal: 100.0")) {
                    emit b->activated(b->currentIndex());
                    written = b->currentIndex() == Plot::Decimal;
                }
            }
            check248(written, "c: format in the dialog");
            QMetaObject::invokeMethod(&dlg, "updatePlot", Qt::DirectConnection);
        }
        g->setScale(x, 0, 0.004);
        g->replot();
        QStringList texts = tickTexts248(g, x);
        const int count = texts.size();
        check248(count > 2, "c: ticks");
        texts.removeDuplicates();
        check248(given ? texts == QStringList(QStringLiteral("0.0")) : texts.size() == count,
                 QStringLiteral("c: %1 digits: %2")
                         .arg(given ? QStringLiteral("own") : QStringLiteral("automatic"),
                              tickTexts248(g, x).join(QLatin1Char(' '))));

        // the same in a graph that takes the format over
        w->copyGraphFormatFrom(ml);
        MultiLayer *other = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
        w->pasteGraphFormatTo(other, ApplicationWindow::FormatAll);
        Graph *g2 = other->activeGraph();
        g2->setScale(x, 0, 2e-5);
        g2->replot();
        texts = tickTexts248(g2, x);
        check248(g2->plotWidget()->axisLabelFormat(x) == Plot::Decimal
                         && (texts.toSet().size() == texts.size()) == !given,
                 "c: after pasting the format: " + texts.join(QLatin1Char(' ')));
    }
}

// 248d: every plot of a block of rows names the rows between that are not selected
void unselectedRows248(ApplicationWindow *w)
{
    Table *t = table248(w, QStringLiteral("Rows248"),
                        { { 1, 2, 3, 4, 5, 6 }, { 2, 2, 3, 3, 4, 4 } });
    const QVector<QPair<const char *, std::function<void()>>> commands = {
        { "two panels", [w]() { w->multilayerPlot(1, 2, Graph::Line); } },
        { "stacked bars", [w]() { w->plotStackedBars(); } },
        { "stacked area", [w]() { w->plotStackedArea(); } },
        { "bubble", [w]() { w->plotBubble(); } },
        { "scatter matrix", [w]() { w->plotScatterMatrix(); } },
    };
    for (const auto &command : commands) {
        w->activateSubWindow(t);
        t->deselectAll();
        for (int r : { 0, 1, 4, 5 }) {
            for (int c = 0; c < 3; ++c)
                t->setCellSelected(r, c, true);
        }
        check248(t->unselectedRowsBetween() == QLatin1String("3-4"), "d: rows " + t->unselectedRowsBetween());
        w->statusBar()->clearMessage();
        command.second();
        check248(w->statusBar()->currentMessage().contains(QLatin1String("3-4")),
                 QStringLiteral("d: %1: the status bar says '%2'")
                         .arg(QLatin1String(command.first), w->statusBar()->currentMessage()));
        // nothing is said about a single block
        w->activateSubWindow(t);
        t->deselectAll();
        t->setCellsSelected(1, 0, 4, 2, true);
        w->statusBar()->clearMessage();
        command.second();
        check248(!w->statusBar()->currentMessage().contains(t->name()),
                 QStringLiteral("d: %1: one block: '%2'")
                         .arg(QLatin1String(command.first), w->statusBar()->currentMessage()));
    }
}

//! Runs open(); answers the first modal dialog with act() and every message box with OK.
void withDialog248(const std::function<void()> &open, const std::function<void(QDialog *)> &act)
{
    const QVariant before = qApp->property("torigraph_noninteractive");
    qApp->setProperty("torigraph_noninteractive", false);
    QPointer<QWidget> done;
    QTimer driver;
    QObject::connect(&driver, &QTimer::timeout, &driver, [&]() {
        QWidget *modal = QApplication::activeModalWidget();
        if (!modal || modal == done.data())
            return;
        done = modal;
        if (auto *box = qobject_cast<QMessageBox *>(modal))
            box->accept();
        else if (auto *dlg = qobject_cast<QDialog *>(modal))
            act(dlg);
    });
    driver.start(20);
    open();
    driver.stop();
    qApp->setProperty("torigraph_noninteractive", before);
}

// 248e: the sheets just imported into one workbook are what the next command works on
void importedBook248(ApplicationWindow *w)
{
    Table *old = table248(w, QStringLiteral("Old248"), { { 1, 2, 3 } });
    MultiLayer *graph = w->multilayerPlot(old, { old->colName(1) }, Graph::Line);
    w->activateSubWindow(graph);
    pump248();
    const auto activeName = [w]() { return w->activeWindow() ? w->activeWindow()->name() : QString(); };
    check248(w->activeWindow() == graph, "e: before the import: " + activeName());

    QTemporaryDir dir;
    QStringList files;
    for (const char *name : { "one248", "two248" }) {
        files << dir.filePath(QLatin1String(name) + QStringLiteral(".csv"));
        QFile f(files.last());
        check248(f.open(QIODevice::WriteOnly), "e: file");
        f.write("x,y\n1,5\n2,6\n3,7\n");
    }
    w->setProperty("_tg_import_single_workbook", true);
    w->importASCII(files, ImportASCIIDialog::NewTables, QStringLiteral(","), 0, true, false, false,
                   true, QLocale::c());
    pump248();
    WorkbookManager *wm = WorkbookManager::instance(w);
    Table *shown = qobject_cast<Table *>(w->activeWindow());
    check248(shown && !w->hidden(shown) && wm->sheets(wm->bookOf(shown)).size() == 2
                     && shown->name().startsWith(QLatin1String("one248")),
             "e: after the import of two files: " + activeName());

    // a sheet that is not active when it goes into the book leaves the active window alone
    Table *a = table248(w, QStringLiteral("SheetA248"), { { 1, 2 } });
    Table *b = table248(w, QStringLiteral("SheetB248"), { { 3, 4 } });
    w->activateSubWindow(graph);
    pump248();
    wm->createBookFromTables(QStringLiteral("Quiet248"), { a, b }, a);
    pump248();
    check248(w->activeWindow() == graph && w->hidden(b) && !w->hidden(a),
             "e: a graph was active: " + activeName());
}

// 248f: an analysis run from a modal dialog leaves its graph active
void activeAfterDialog248(ApplicationWindow *w)
{
    QVector<double> stress;
    for (int i = 0; i < 200; ++i) {
        const double strain = i * 0.0005;
        stress << qMin(70000.0 * strain, 300.0 + 800.0 * strain);
    }
    Table *t = table248(w, QStringLiteral("Tension248"), { stress });
    for (int r = 0; r < 200; ++r)
        t->setCell(r, 0, r * 0.0005);
    t->column(0)->setLongName(QStringLiteral("Strain"));
    t->column(1)->setLongName(QStringLiteral("Stress"));
    t->column(1)->setUnits(QStringLiteral("MPa"));
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
    w->activateSubWindow(ml);
    pump248();
    const int curves = ml->activeGraph()->curves();
    bool deactivated = false;
    w->setHeadlessMode(false);
    withDialog248([&]() { CurveMathTools::showTensileYieldDialog(w); },
                  [&](QDialog *dlg) {
                      // as when the dialog is on the screen; the main window becomes the active
                      // one again only after exec() has returned
                      QEvent out(QEvent::WindowDeactivate);
                      QCoreApplication::sendEvent(&w->d_workspace, &out);
                      w->d_workspace.setActiveSubWindow(nullptr);
                      deactivated = w->d_workspace.currentSubWindow() == ml;
                      dlg->accept();
                  });
    w->setHeadlessMode(true);
    QMdiSubWindow *current = w->d_workspace.currentSubWindow();
    QEvent in(QEvent::WindowActivate);
    QCoreApplication::sendEvent(&w->d_workspace, &in);
    pump248(60);
    check248(deactivated && ml->activeGraph()->curves() == curves + 1,
             "f: the offset line");
    check248(w->d_workspace.activeSubWindow() == ml && w->activeWindow() == ml,
             QStringLiteral("f: active after the dialog (current %1): %2")
                     .arg(current ? current->objectName() : QString(),
                          w->activeWindow() ? w->activeWindow()->name() : QString()));
}

// 248g: the result of a fit of several peaks on the graph is short and readable
void peakBox248(ApplicationWindow *w, bool ja)
{
    const auto intensity = [](double x) {
        double y = 20.0;
        const double c[] = { 38.5, 44.7, 65.1, 78.2 };
        const double h[] = { 1000, 450, 310, 360 };
        for (int k = 0; k < 4; ++k)
            y += h[k] * std::exp(-0.5 * std::pow((x - c[k]) / 0.3, 2));
        return y;
    };
    QVector<double> ys;
    for (int i = 0; i < 1201; ++i)
        ys << intensity(30 + i * 0.05);
    Table *t = table248(w, QStringLiteral("Xrd248"), { ys });
    for (int r = 0; r < ys.size(); ++r)
        t->setCell(r, 0, 30 + r * 0.05);
    const bool paste = w->pasteFitResultsToPlot;
    w->pasteFitResultsToPlot = true;
    for (int run = 0; run < 4; ++run) {
        const bool dialog = run % 2;
        const bool legend = run < 2; // it leaves little or no room for the box
        if (legend == (dialog == ja)) // two of the four cases in each language
            continue;
        const QString how = (dialog ? QStringLiteral("dialog") : QStringLiteral("menu"))
                + (legend ? QStringLiteral(", legend") : QString());
        MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
        Graph *g = ml->activeGraph();
        w->activateSubWindow(ml);
        pump248();
        g->setLegendVisible(legend);
        const QVector<int> before = g->textMarkerKeys();
        const QString range = range248(g, QwtPlot::yLeft);
        if (!dialog) {
            w->fitAutoPeakGauss();
        } else {
            const QVariant prev = qApp->property("torigraph_noninteractive");
            qApp->setProperty("torigraph_noninteractive", false);
            w->setHeadlessMode(false);
            w->showPeakAnalyzerDialog(0);
            pump248(60);
            QTableWidget *peaks = nullptr;
            for (QTableWidget *p : w->findChildren<QTableWidget *>())
                if (p->columnCount() == 6 && p->window()->isVisible())
                    peaks = p;
            check248(peaks && peaks->rowCount() == 4, "g: the peaks in the dialog");
            if (peaks) {
                // 248h: headers and values are not cut off
                if (QTabWidget *tabs = peaks->window()->findChild<QTabWidget *>())
                    tabs->setCurrentIndex(1);
                pump248(60);
                for (int c = 0; c < 6; ++c) {
                    const int need = qMax(peaks->horizontalHeader()->sectionSizeHint(c),
                                          c < 5 ? peaks->fontMetrics().horizontalAdvance(
                                                          peaks->item(0, c)->text())
                                                : 0);
                    check248(peaks->columnWidth(c) >= need,
                             QStringLiteral("h: column %1 is %2 px wide, needs %3")
                                     .arg(c).arg(peaks->columnWidth(c)).arg(need));
                }
                check248(peaks->horizontalHeader()->length() <= peaks->viewport()->width(),
                         "h: the columns are wider than the table");
                for (QPushButton *b : peaks->window()->findChildren<QPushButton *>())
                    if (b->isDefault())
                        b->click();
            }
            w->setHeadlessMode(true);
            qApp->setProperty("torigraph_noninteractive", prev);
        }
        pump248(60);
        Legend *box = nullptr;
        for (int key : g->textMarkerKeys())
            if (!before.contains(key))
                box = g->textMarker(key);
        check248(range248(g, QwtPlot::yLeft) == range,
                 "g: the Y axis is " + range248(g, QwtPlot::yLeft) + " (" + how + ")");
        const QString message = w->statusBar()->currentMessage();
        check248(box || (legend && (message.contains(QLatin1String("no free place"))
                                    || message.contains(QStringLiteral("空きがない")))),
                 "g: no result on the graph (" + how + ")");
        if (!box)
            continue;
        check248(box->text().count(QLatin1Char('\n')) <= 3 && box->text().contains(QLatin1Char('4'))
                         && box->text().contains(QStringLiteral("R\u00B2 = ")),
                 "g: the text (" + how + "): " + box->text());
        check248(box->frameStyle() == Legend::Line && box->backgroundColor().alpha() == 255,
                 "g: no frame (" + how + ")");
        const QRect canvas = g->plotWidget()->canvas()->rect();
        check248(canvas.contains(box->rect()) && g->countRectCurveOverlapSamples(box->rect(), 0) == 0
                         && !(g->legend() && g->legend()->isVisible()
                              && g->legend()->rect().intersects(box->rect())),
                 QStringLiteral("g: the box covers something or is cut off (%1)").arg(how));
        if (!dialog) {
            // the box follows the data and stays short
            const QString text = box->text();
            RecalcManager *rm = RecalcManager::instance(w);
            {
                RecalcManager::ScopedDeferAutoRecalc defer(rm);
                for (int r = 700; r < 760; ++r)
                    t->setCell(r, 1, ys.at(r) + (r % 2 ? 60 : -60));
            }
            rm->recalculateAll(g);
            pump248(60);
            check248(box->text() != text && box->text().count(QLatin1Char('\n')) <= 3,
                     "g: after a change of the data: " + box->text());
            for (int r = 700; r < 760; ++r)
                t->setCell(r, 1, ys.at(r));
        }
    }
    w->pasteFitResultsToPlot = paste;
}

// 248j: the box of a single peak stays inside the frame and off the legend when a cell changes
// the range of the axis (R13-regr12graph-1)
void onePeakBox248(ApplicationWindow *w)
{
    QVector<double> ys;
    for (int i = 0; i < 601; ++i)
        ys << 20 + 500 * std::exp(-std::pow(i * 0.1 - 30, 2) / 8) + 6 * std::sin(i * 2.3);
    Table *t = table248(w, QStringLiteral("OnePeak248"), { ys });
    for (int r = 0; r < ys.size(); ++r)
        t->setCell(r, 0, 30 + r * 0.1);
    const bool paste = w->pasteFitResultsToPlot;
    w->pasteFitResultsToPlot = true;
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
    Graph *g = ml->activeGraph();
    w->activateSubWindow(ml);
    pump248();
    const QVector<int> before = g->textMarkerKeys();
    w->fitAutoPeakGauss();
    pump248(60);
    for (int step = 0; step < 2; ++step) {
        Legend *box = nullptr;
        for (int key : g->textMarkerKeys())
            if (!before.contains(key))
                box = g->textMarker(key);
        const QRect canvas = g->plotWidget()->canvas()->rect();
        check248(box && canvas.contains(box->rect())
                         && !(g->legend() && g->legend()->rect().intersects(box->rect())),
                 QStringLiteral("j: the box of one peak %1").arg(step ? "after an edit" : "at first"));
        if (step == 0) {
            RecalcManager *rm = RecalcManager::instance(w);
            t->setCell(20, 1, ys.at(20) + 2);
            rm->recalculateAll(g);
            pump248(60);
        }
    }
    w->pasteFitResultsToPlot = paste;
}

// 248i: names, values and their errors are read as X, Y and Y error
void namesValuesErrors248(ApplicationWindow *w)
{
    using Role = SciDAVis::PlotDesignation;
    const Role none = SciDAVis::noDesignation, X = SciDAVis::X, Y = SciDAVis::Y, yErr = SciDAVis::yErr;
    struct Case
    {
        const char *csv;
        QVector<Role> roles;
    };
    const QVector<Case> cases = {
        { "Condition,HV,SD\nAs-quenched,85.2,2.1\nT6,150.3,3.4\nT7,132.8,2.9\n", { X, Y, yErr } },
        { "条件,硬さ,標準偏差\n時効前,85.2,2.1\nT6,150.3,3.4\nT7,132.8,2.9\n", { X, Y, yErr } },
        { "条件,硬さ (HV),誤差 (HV)\n時効前,85.2,2.1\nT6,150.3,3.4\nT7,132.8,2.9\n", { X, Y, yErr } },
        // the other layouts keep what they had
        { "Specimen,Strain,Stress\nA,0.1,10\nA,0.2,20\nA,0.3,30\n", { none, X, Y } },
        { "Specimen,Strain,Stress,SD\nA,0.1,10,1\nA,0.2,20,1\nA,0.3,30,1\n",
          { none, X, Y, yErr } },
        { "Time,HV,SD\n1,85.2,2.1\n2,150.3,3.4\n3,132.8,2.9\n", { X, Y, yErr } },
        { "Condition,HV\nT6,150.3\nT7,132.8\n", { X, Y } },
    };
    QTemporaryDir dir;
    for (int i = 0; i < cases.size(); ++i) {
        const QString path = dir.filePath(QStringLiteral("names%1.csv").arg(i));
        QFile f(path);
        check248(f.open(QIODevice::WriteOnly), "i: file");
        f.write(cases[i].csv);
        f.close();
        w->importASCII({ path }, ImportASCIIDialog::NewTables, QStringLiteral(","), 0, true, false,
                       false, true, QLocale::c());
        pump248();
        Table *t = qobject_cast<Table *>(w->activeWindow());
        QVector<Role> roles;
        QStringList found;
        for (int c = 0; t && c < t->numCols(); ++c) {
            roles << t->colPlotDesignation(c);
            found << QString::number(int(roles.last()));
        }
        check248(roles == cases[i].roles, QStringLiteral("i: case %1: roles %2").arg(i)
                                                  .arg(found.join(QLatin1Char(' '))));
        if (i == 0 && roles == cases[i].roles) {
            MultiLayer *ml = w->multilayerPlot(t, { t->colName(1), t->colName(2) },
                                               Graph::VerticalBars);
            Graph *g = ml->activeGraph();
            pump248();
            check248(g->curve(0) && std::abs(g->curve(0)->y(1) - 150.3) < 1e-9
                             && tickTexts248(g, QwtPlot::xBottom).contains(QStringLiteral("T6")),
                     "i: axis of the bars: "
                             + tickTexts248(g, QwtPlot::xBottom).join(QLatin1Char('|')));
            for (Graph::CurveType type : { Graph::VerticalBars, Graph::HorizontalBars }) {
                MultiLayer *bars = w->multilayerPlot(t, { t->colName(1), t->colName(2) }, type);
                auto *er = dynamic_cast<QwtErrorPlotCurve *>(
                        static_cast<QwtPlotItem *>(bars->activeGraph()->curve(1)));
                check248(er && er->xErrors() == (type == Graph::HorizontalBars),
                         QStringLiteral("i: direction of the error bars, type %1").arg(int(type)));
            }
        }
    }
}
} // namespace

int runSuite248ReviewSession(ApplicationWindow *mw)
{
    g248Failures = 0;
    if (!mw)
        return 1;
    for (const QString &lang : { QStringLiteral("en"), QStringLiteral("ja") }) {
        Win248 win(lang);
        check248(win.w->isVisible(), "the window opens (" + lang + ")");
        mirrorLimit248(win.w);
        wizardWorksheets248(win.w);
        autoDecimals248(win.w);
        unselectedRows248(win.w);
        importedBook248(win.w);
        activeAfterDialog248(win.w);
        peakBox248(win.w, lang == QLatin1String("ja"));
        onePeakBox248(win.w);
        namesValuesErrors248(win.w);
    }
    if (g248Failures == 0)
        std::cout << "[PASS] Suite 248 passed.\n";
    return g248Failures == 0 ? 0 : 1;
}
