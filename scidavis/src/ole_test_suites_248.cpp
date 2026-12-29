/***************************************************************************
    File                 : ole_test_suites_248.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 248: tables, windows, files and settings (review round 11).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "GraphInspectorDock.h"
#include "PlotWizard.h"
#include "ScaleDraw.h"

#include <QElapsedTimer>
#include <QSpinBox>
#include <QStatusBar>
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
    }
    if (g248Failures == 0)
        std::cout << "[PASS] Suite 248 passed.\n";
    return g248Failures == 0 ? 0 : 1;
}
