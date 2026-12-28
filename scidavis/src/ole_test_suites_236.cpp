/***************************************************************************
    File                 : ole_test_suites_236.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 236: graph inspector, axis and 3D option fields.
                           One lettered block per fixed defect (236a, 236b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "ArrowMarker.h"
#include "AxesDialog.h"
#include "FormatPainter.h"
#include "Graph3D.h"
#include "GraphInspectorDock.h"
#include "ImageDialog.h"
#include "ImageMarker.h"
#include "Matrix.h"
#include "Plot3DDialog.h"
#include "PlotDialog.h"
#include "QwtBarCurve.h"
#include "QwtHistogram.h"
#include "QwtPieCurve.h"
#include "Spectrogram.h"

#include <QSettings>
#include <QSpinBox>
#include <QUndoStack>
#include <QToolButton>

#include <functional>

namespace {
int g236Failures = 0;

void check236(bool ok, const QString &what)
{
    if (ok)
        return;
    ++g236Failures;
    std::cerr << "Suite 236 FAIL: " << what.toUtf8().constData() << std::endl;
}

void pump236(int ms = 60)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms)
        QApplication::processEvents(QEventLoop::AllEvents, 20);
}

double lower236(Graph *g, int axis)
{
    const QwtScaleDiv *sd = g->plotWidget()->axisScaleDiv(axis);
    return qMin(sd->lowerBound(), sd->upperBound());
}

double upper236(Graph *g, int axis)
{
    const QwtScaleDiv *sd = g->plotWidget()->axisScaleDiv(axis);
    return qMax(sd->lowerBound(), sd->upperBound());
}

bool inverted236(Graph *g, int axis)
{
    return g->plotWidget()->axisScaleEngine(axis)->testAttribute(QwtScaleEngine::Inverted);
}

QString label236(Graph *g, int axis, double v)
{
    return g->plotWidget()->axisScaleDraw(axis)->label(v).text();
}

QString range236(Graph *g, int axis)
{
    return QStringLiteral("%1..%2").arg(lower236(g, axis), 0, 'g', 17).arg(upper236(g, axis), 0, 'g', 17);
}

//! Table with X = 1..n (or the date-times given) and the Y columns of \a ys.
Table *table236(ApplicationWindow *w, const QVector<QVector<double>> &ys,
                const QVector<QDateTime> &dates = {})
{
    const int n = ys.first().size();
    Table *t = w->newTable(w->generateUniqueName(QStringLiteral("Data236")), n, 1 + ys.size());
    if (!dates.isEmpty())
        t->column(0)->setColumnMode(SciDAVis::ColumnMode::DateTime);
    for (int r = 0; r < n; ++r) {
        if (dates.isEmpty())
            t->setCell(r, 0, r + 1);
        else
            t->column(0)->setDateTimeAt(r, dates.at(r));
        for (int c = 0; c < ys.size(); ++c)
            t->setCell(r, 1 + c, ys.at(c).at(r));
    }
    return t;
}

QVector<QDateTime> dates236(int n, int stepSeconds)
{
    QVector<QDateTime> out;
    for (int i = 0; i < n; ++i)
        out << QDateTime(QDate(2026, 3, 1), QTime(9, 0)).addSecs(qint64(i) * stepSeconds);
    return out;
}

//! The inspector showing \a page of \a ml.
GraphInspectorDock *dock236(ApplicationWindow *w, MultiLayer *ml,
                            GraphInspectorDock::InspectorPageIndex page)
{
    GraphInspectorDock *dock = w->graphInspectorDock();
    dock->show();
    dock->setCollapsedRail(false);
    w->activateSubWindow(ml);
    dock->setTargetMultiLayer(ml, true);
    dock->switchToInspectorPage(page);
    pump236();
    return dock;
}

void selectAxis236(GraphInspectorDock *dock, int axis)
{
    static const char *const names[4] = { "Left Y", "Right Y", "Bottom X", "Top X" };
    for (QToolButton *b : dock->findChildren<QToolButton *>(QStringLiteral("InspectorAxisPillBtn"))) {
        if (b->text() == GraphInspectorDock::tr(names[axis]))
            b->click();
    }
    pump236();
}

void allPanels236(GraphInspectorDock *dock, bool on)
{
    const auto pills = dock->findChildren<QToolButton *>(QStringLiteral("InspectorScopePillBtn"));
    if (pills.size() == 2)
        pills.at(on ? 1 : 0)->click();
}

template <class T> T *field236(QWidget *dock, const char *name)
{
    T *w = dock->findChild<T *>(QLatin1String(name));
    check236(w != nullptr, QStringLiteral("field %1 is missing").arg(QLatin1String(name)));
    return w;
}

//! Type \a text in the field and press Enter.
void enter236(QWidget *dock, const char *name, const QString &text)
{
    if (QLineEdit *ed = field236<QLineEdit>(dock, name)) {
        ed->setText(text);
        ed->setModified(true);
        emit ed->textEdited(text);
        emit ed->editingFinished();
        pump236();
    }
}

void combo236(QWidget *dock, const char *name, int data)
{
    if (QComboBox *cb = field236<QComboBox>(dock, name)) {
        cb->setCurrentIndex(cb->findData(data));
        pump236();
    }
}

void click236(QWidget *dock, const char *name)
{
    if (QAbstractButton *b = field236<QAbstractButton>(dock, name)) {
        b->click();
        pump236();
    }
}

//! Snapshot of the page without the size of its window, which Undo leaves alone.
QString snapshot236(MultiLayer *ml)
{
    return ml->captureUndoSnapshot().remove(
            QRegularExpression(QStringLiteral("<ToriWinSize[^>]*>")));
}

//! First difference between two snapshots of a page, empty when they are the same.
QString difference236(const QString &before, const QString &now)
{
    const QStringList a = before.split(QLatin1Char('\n')), b = now.split(QLatin1Char('\n'));
    for (int i = 0; i < qMax(a.size(), b.size()); ++i) {
        if (a.value(i) != b.value(i))
            return QStringLiteral("'%1' became '%2'").arg(a.value(i).left(160), b.value(i).left(160));
    }
    return QString();
}

int comboData236(QWidget *dock, const char *name)
{
    QComboBox *cb = field236<QComboBox>(dock, name);
    return cb ? cb->currentData().toInt() : -1;
}

enum { Engineering236 = 4 };

// 236a: the factor of the format "Engineering" is written on the axis, and goes with it.
void engineering236(ApplicationWindow *w)
{
    const int y = QwtPlot::yLeft;
    Table *t = table236(w, { { 10, 500, 800, 1500 }, { 1e-3, 2e-3, 3e-3, 4e-3 } });
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
    Graph *g = ml->activeGraph();
    GraphInspectorDock *dock = dock236(w, ml, GraphInspectorDock::PageTabAxis);
    selectAxis236(dock, y);
    const QString plain = label236(g, y, 1500);

    combo236(dock, "InspectorTickFormatCombo", Engineering236);
    check236(label236(g, y, 1500) == QLatin1String("1.5k") && label236(g, y, 500) == QLatin1String("0.5k"),
             QStringLiteral("236a: 1500 reads '%1'").arg(label236(g, y, 1500)));
    check236(comboData236(dock, "InspectorTickFormatCombo") == Engineering236,
             QStringLiteral("236a: the list does not show Engineering"));
    dock->refreshAll(false);
    check236(comboData236(dock, "InspectorTickFormatCombo") == Engineering236,
             QStringLiteral("236a: the list lost Engineering"));

    // The number of digits changes the digits only.
    if (QSpinBox *prec = field236<QSpinBox>(dock, "InspectorTickPrecisionSpin"))
        prec->setValue(3);
    pump236();
    check236(label236(g, y, 1500) == QLatin1String("1.5k")
                     && comboData236(dock, "InspectorTickFormatCombo") == Engineering236,
             QStringLiteral("236a: precision: 1500 reads '%1'").arg(label236(g, y, 1500)));

    combo236(dock, "InspectorTickFormatCombo", Plot::Decimal);
    check236(label236(g, y, 1500).startsWith(QLatin1String("1500")) && g->tickDivideFactor(y) == 1.0
                     && g->tickSuffix(y).isEmpty(),
             QStringLiteral("236a: Decimal after Engineering: 1500 reads '%1'").arg(label236(g, y, 1500)));
    combo236(dock, "InspectorTickFormatCombo", Plot::Automatic);
    check236(label236(g, y, 1500) == plain && label236(g, y, 1250) == QLatin1String("1250"),
             QStringLiteral("236a: Automatic again: 1500 reads '%1', 1250 '%2'")
                     .arg(label236(g, y, 1500), label236(g, y, 1250)));

    // The unit written behind the numbers stays, and another factor takes the prefix away.
    g->setTickLabelTransform(y, 1.0, QStringLiteral("~"), QStringLiteral("Pa"));
    combo236(dock, "InspectorTickFormatCombo", Engineering236);
    check236(label236(g, y, 1500) == QLatin1String("~1.5kPa"),
             QStringLiteral("236a: with a unit: 1500 reads '%1'").arg(label236(g, y, 1500)));
    if (QComboBox *div = field236<QComboBox>(dock, "InspectorTickDivideCombo")) {
        div->setEditText(QStringLiteral("100"));
        emit div->lineEdit()->editingFinished();
        pump236();
        check236(label236(g, y, 1500) == QLatin1String("~15Pa"),
                 QStringLiteral("236a: divided by 100: 1500 reads '%1'").arg(label236(g, y, 1500)));
    }
    // A factor and a suffix of the user are not touched by the format.
    g->setTickLabelTransform(y, 1000.0, QString(), QStringLiteral(" kPa"));
    dock->refreshAll(false);
    combo236(dock, "InspectorTickFormatCombo", Plot::Decimal);
    check236(g->tickDivideFactor(y) == 1000.0 && g->tickSuffix(y) == QLatin1String(" kPa"),
             QStringLiteral("236a: the format removed a factor of the user"));

    // Small numbers, and hidden numbers stay hidden.
    ml = w->multilayerPlot(t, { t->colName(2) }, Graph::Line);
    g = ml->activeGraph();
    dock = dock236(w, ml, GraphInspectorDock::PageTabAxis);
    selectAxis236(dock, y);
    combo236(dock, "InspectorTickFormatCombo", Engineering236);
    check236(label236(g, y, 2e-3) == QLatin1String("2.0m"),
             QStringLiteral("236a: 0.002 reads '%1'").arg(label236(g, y, 2e-3)));
    g->setTickLabelsOnAxis(y, false);
    dock->refreshAll(false);
    combo236(dock, "InspectorTickFormatCombo", Plot::Scientific);
    check236(!g->hasTickLabelsOnAxis(y), QStringLiteral("236a: the format showed hidden numbers"));
}

// 236b: the number format does not turn the dates of an axis into day numbers.
void dateFormat236(ApplicationWindow *w)
{
    const int x = QwtPlot::xBottom;
    Table *t = table236(w, { { 1, 2, 3, 4 } }, dates236(4, 2400));
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
    Graph *g = ml->activeGraph();
    check236(g->axesType().value(x) == Graph::AxisType::DateTime, QStringLiteral("236b: setup"));
    GraphInspectorDock *dock = dock236(w, ml, GraphInspectorDock::PageTabAxis);
    selectAxis236(dock, x);
    const QString before = snapshot236(ml);
    QComboBox *fmt = field236<QComboBox>(dock, "InspectorTickFormatCombo");
    QSpinBox *prec = field236<QSpinBox>(dock, "InspectorTickPrecisionSpin");
    if (!fmt || !prec)
        return;
    check236(!fmt->isEnabled() && !prec->isEnabled(),
             QStringLiteral("236b: number format offered on a date axis"));
    combo236(dock, "InspectorTickFormatCombo", Plot::Decimal);
    check236(g->axesType().value(x) == Graph::AxisType::DateTime
                     && label236(g, x, lower236(g, x)).contains(QLatin1String("2026"))
                     && snapshot236(ml) == before,
             QStringLiteral("236b: the date axis reads '%1'").arg(label236(g, x, lower236(g, x))));
    selectAxis236(dock, QwtPlot::yLeft);
    check236(fmt->isEnabled() && prec->isEnabled(), QStringLiteral("236b: format of a number axis"));

    // With "All Panels" the format goes to the number axes only.
    Table *t2 = table236(w, { { 1, 2, 3, 4 } });
    Graph *g2 = ml->addLayer();
    g2->insertCurve(t2, t2->colName(1), Graph::Line);
    ml->setActiveGraph(g2);
    dock = dock236(w, ml, GraphInspectorDock::PageTabAxis);
    selectAxis236(dock, x);
    allPanels236(dock, true);
    combo236(dock, "InspectorTickFormatCombo", Plot::Decimal);
    allPanels236(dock, false);
    check236(g->axesType().value(x) == Graph::AxisType::DateTime
                     && g2->plotWidget()->axisLabelFormat(x) == Plot::Decimal,
             QStringLiteral("236b: All Panels changed the date axis"));
}

// 236c: what is not edited keeps its exact value, and a date axis is shown and typed as dates.
void exactRange236(ApplicationWindow *w)
{
    const int x = QwtPlot::xBottom;
    Table *t = table236(w, { { 1, 2, 3, 4 } }, dates236(4, 580));
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
    Graph *g = ml->activeGraph();
    GraphInspectorDock *dock = dock236(w, ml, GraphInspectorDock::PageTabAxis);
    selectAxis236(dock, x);
    const QString exact = range236(g, x);
    const double hi = upper236(g, x);
    click236(dock, "InspectorAxisReverseCheck");
    check236(range236(g, x) == exact && inverted236(g, x),
             QStringLiteral("236c: Reverse Axis: %1 became %2").arg(exact, range236(g, x)));
    if (QLineEdit *lo = field236<QLineEdit>(dock, "InspectorAxisMinEdit"))
        check236(lo->text().startsWith(QLatin1String("2026-03-01 0")),
                 QStringLiteral("236c: Min of a date axis reads '%1'").arg(lo->text()));
    enter236(dock, "InspectorAxisMinEdit", QStringLiteral("2026-03-01 08:30:00"));
    check236(upper236(g, x) == hi && label236(g, x, lower236(g, x)).contains(QLatin1String("08:30:00")),
             QStringLiteral("236c: typed date: %1, '%2'").arg(range236(g, x), label236(g, x, lower236(g, x))));
    check236(g->axesType().value(x) == Graph::AxisType::DateTime, QStringLiteral("236c: axis type"));

    Table *u = table236(w, { { 1, 2, 3 } });
    for (int r = 0; r < 3; ++r)
        u->setCell(r, 0, 1772355553.0 + 200 * r);
    ml = w->multilayerPlot(u, { u->colName(1) }, Graph::Line);
    g = ml->activeGraph();
    g->setScale(x, 1772355553.0, 1772355953.0);
    dock = dock236(w, ml, GraphInspectorDock::PageTabAxis);
    selectAxis236(dock, x);
    const QString unix = range236(g, x);
    if (QLineEdit *lo = field236<QLineEdit>(dock, "InspectorAxisMinEdit"))
        check236(lo->text() == QLatin1String("1772355553"),
                 QStringLiteral("236c: Min of 1772355553 reads '%1'").arg(lo->text()));
    combo236(dock, "InspectorMinorTicksCombo", 4);
    check236(range236(g, x) == unix && g->plotWidget()->axisMaxMinor(x) == 4,
             QStringLiteral("236c: Minor Ticks: %1 became %2").arg(unix, range236(g, x)));
    enter236(dock, "InspectorAxisMaxEdit", QStringLiteral("1772356000"));
    check236(lower236(g, x) == 1772355553.0 && upper236(g, x) == 1772356000.0,
             QStringLiteral("236c: Max changed Min: %1").arg(range236(g, x)));

    // The same for the limits of an axis break.
    g->setScale(x, 1772355553.0, 1772355953.0);
    dock->refreshAll(false);
    click236(dock, "InspectorAxisBreakCheck");
    Graph::AxisBreakSpec brk = g->axisBreak(x);
    check236(brk.enabled && std::fabs(brk.breakFrom - 1772355693.0) < 1e-3
                     && std::fabs(brk.breakTo - 1772355813.0) < 1e-3,
             QStringLiteral("236c: break %1..%2").arg(brk.breakFrom, 0, 'g', 17).arg(brk.breakTo, 0, 'g', 17));
    enter236(dock, "InspectorBreakToEdit", QStringLiteral("1772355833"));
    check236(g->axisBreak(x).breakFrom == brk.breakFrom && g->axisBreak(x).breakTo == 1772355833.0,
             QStringLiteral("236c: a break limit was rounded"));
    combo236(dock, "InspectorBreakScaleAfterCombo", 1);
    check236(g->axisBreak(x).breakFrom == brk.breakFrom && g->axisBreak(x).breakTo == 1772355833.0,
             QStringLiteral("236c: the scale of a break rounded its limits"));
}

// 236d: "All Panels" copies the property that was changed, nothing else.
void allPanelsOne236(ApplicationWindow *w)
{
    const int y = QwtPlot::yLeft;
    Table *t = table236(w, { { 0, 500, 800, 1600 }, { 1e-3, 2e-3, 3e-3, 4e-3 } });
    auto fresh = [&](Graph **a, Graph **b) {
        MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
        *a = ml->activeGraph();
        (*a)->setScale(y, 0, 1600, 200);
        *b = ml->addLayer();
        (*b)->insertCurve(t, t->colName(2), Graph::Line);
        (*b)->setScale(y, 0.0005, 0.0045);
        ml->setActiveGraph(*b);
        GraphInspectorDock *dock = dock236(w, ml, GraphInspectorDock::PageTabAxis);
        selectAxis236(dock, y);
        allPanels236(dock, true);
        return ml;
    };
    Graph *a = nullptr, *b = nullptr;
    GraphInspectorDock *dock = w->graphInspectorDock();
    MultiLayer *ml = nullptr;
    auto kept = [&](const char *what) {
        check236(range236(a, y) == QLatin1String("0..1600") && lower236(b, y) == 0.0005
                         && upper236(b, y) == 0.0045,
                 QStringLiteral("236d: %1: %2 and %3").arg(QLatin1String(what), range236(a, y), range236(b, y)));
    };
    ml = fresh(&a, &b);
    const QString before = snapshot236(ml);
    combo236(dock, "InspectorMinorTicksCombo", 4);
    kept("Minor Ticks");
    check236(a->plotWidget()->axisMaxMinor(y) == 4 && b->plotWidget()->axisMaxMinor(y) == 4
                     && a->axisStep(y) == 200 && a->axisStep(y) != b->axisStep(y),
             QStringLiteral("236d: Minor Ticks or the step of the panels"));
    ml->undoStack()->undo();
    pump236();
    a = ml->layer(1);
    b = ml->layer(2);
    kept("Undo");
    check236(snapshot236(ml) == before,
             QStringLiteral("236d: Undo: ") + difference236(before, snapshot236(ml)));

    ml = fresh(&a, &b);
    click236(dock, "InspectorAxisReverseCheck");
    kept("Reverse");
    check236(inverted236(a, y) && inverted236(b, y), QStringLiteral("236d: Reverse"));

    ml = fresh(&a, &b);
    a->setScale(y, 1, 1600, 200);
    combo236(dock, "InspectorAxisScaleCombo", 1);
    check236(lower236(a, y) == 1 && upper236(a, y) == 1600 && lower236(b, y) == 0.0005
                     && upper236(b, y) == 0.0045
                     && Plot::isLog10ScaleEngine(a->plotWidget()->axisScaleEngine(y))
                     && Plot::isLog10ScaleEngine(b->plotWidget()->axisScaleEngine(y)),
             QStringLiteral("236d: Log10: %1 and %2").arg(range236(a, y), range236(b, y)));
    check236(a->plotWidget()->axisScaleDiv(y)->ticks(QwtScaleDiv::MajorTick).size() >= 3,
             QStringLiteral("236d: the linear step was taken as a step in decades"));

    // One limit typed: the other limit stays that of each panel, when it can.
    ml = fresh(&a, &b);
    enter236(dock, "InspectorAxisMinEdit", QStringLiteral("-1"));
    check236(range236(a, y) == QLatin1String("-1..1600") && lower236(b, y) == -1 && upper236(b, y) == 0.0045,
             QStringLiteral("236d: Min: %1 and %2").arg(range236(a, y), range236(b, y)));

    // Grid, tick length and format of the other panel are its own.
    ml = fresh(&a, &b);
    a->grid()->enableYMin(true);
    b->grid()->enableYMin(false);
    b->grid()->enableY(false);
    a->grid()->enableY(false);
    a->changeTicksLength(2, 9);
    dock->refreshAll(false);
    click236(dock, "InspectorMajorGridCheck");
    check236(a->grid()->yEnabled() && b->grid()->yEnabled() && a->grid()->yMinEnabled()
                     && !b->grid()->yMinEnabled(),
             QStringLiteral("236d: the major grid changed the minor grid of a panel"));
    if (QSpinBox *len = field236<QSpinBox>(dock, "InspectorMinorTickLengthSpin"))
        len->setValue(1);
    pump236();
    check236(a->minorTickLength() == 1 && b->minorTickLength() == 1 && a->majorTickLength() == 9,
             QStringLiteral("236d: the minor tick length changed the major one of a panel"));
    a->setLabelsNumericFormat(y, Plot::Scientific, 3, QString());
    if (QSpinBox *prec = field236<QSpinBox>(dock, "InspectorTickPrecisionSpin"))
        prec->setValue(1);
    pump236();
    check236(a->plotWidget()->axisLabelFormat(y) == Plot::Scientific
                     && a->plotWidget()->axisLabelPrecision(y) == 1,
             QStringLiteral("236d: the precision changed the format of a panel"));

    // An axis break is set within the range of each panel.
    ml = fresh(&a, &b);
    click236(dock, "InspectorAxisBreakCheck");
    check236(a->axisBreak(y).enabled && b->axisBreak(y).enabled && a->axisBreak(y).breakFrom > 100
                     && b->axisBreak(y).breakTo < 0.0045,
             QStringLiteral("236d: axis break of the panels"));
    allPanels236(dock, false);
}

// 236e: OK of the 3D options dialog applies what was changed on every axis and page.
void surfaceDialog236(ApplicationWindow *w)
{
    auto start = [](Plot3DDialog *d) {
        const QStringList axis = { QStringLiteral("0"), QStringLiteral("4"), QStringLiteral("5"),
                                   QStringLiteral("5"), QStringLiteral("0") };
        d->setScales(axis + axis + axis);
        d->setAxesLabels({ QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("Z") });
        const QString one = QStringLiteral("1");
        d->setAxesTickLengths({ one, one, one, one, one, one });
    };
    Plot3DDialog d(w);
    start(&d);
    QMap<int, QStringList> scales;
    QMap<int, QString> labels;
    QMap<int, double> lengths;
    QString title;
    int general = 0;
    QObject::connect(&d, &Plot3DDialog::updateScale, [&](int a, const QStringList &l) { scales[a] = l; });
    QObject::connect(&d, &Plot3DDialog::updateLabel,
                     [&](int a, const QString &s, const QFont &) { labels[a] = s; });
    QObject::connect(&d, &Plot3DDialog::updateTickLength, [&](int a, double l, double) { lengths[a] = l; });
    QObject::connect(&d, &Plot3DDialog::updateTitle,
                     [&](const QString &s, const QColor &, const QFont &) { title = s; });
    QObject::connect(&d, &Plot3DDialog::updateMeshLineWidth, [&](int) { ++general; });
    auto *tabs = d.findChild<QTabWidget *>();
    auto edits = [tabs](int page) {
        QList<QLineEdit *> out;
        for (QLineEdit *e : tabs->widget(page)->findChildren<QLineEdit *>())
            if (!qobject_cast<QAbstractSpinBox *>(e->parentWidget()))
                out << e;
        return out;
    };
    auto *scaleList = tabs->widget(0)->findChild<QListWidget *>();
    auto *axisList = tabs->widget(1)->findChild<QListWidget *>();
    tabs->setCurrentIndex(0);
    edits(0)[1]->setText(QStringLiteral("10"));
    scaleList->setCurrentRow(1);
    check236(edits(0)[1]->text() == QLatin1String("4"), QStringLiteral("236e: limits of Y"));
    edits(0)[1]->setText(QStringLiteral("8"));
    scaleList->setCurrentRow(0);
    check236(edits(0)[1]->text() == QLatin1String("10"), QStringLiteral("236e: the entry for X was lost"));
    tabs->setCurrentIndex(1);
    edits(1)[0]->setText(QStringLiteral("Position"));
    edits(1)[1]->setText(QStringLiteral("0.5"));
    axisList->setCurrentRow(2);
    edits(1)[0]->setText(QStringLiteral("Height"));
    tabs->setCurrentIndex(2);
    edits(2)[0]->setText(QStringLiteral("My title"));
    check236(d.updatePlot(), QStringLiteral("236e: Apply failed"));
    check236(scales.value(0).value(1) == QLatin1String("10") && scales.value(1).value(1) == QLatin1String("8"),
             QStringLiteral("236e: X to %1, Y to %2").arg(scales.value(0).value(1), scales.value(1).value(1)));
    check236(!scales.contains(2), QStringLiteral("236e: Z was not edited"));
    check236(labels.value(0) == QLatin1String("Position") && labels.value(2) == QLatin1String("Height")
                     && lengths.value(0) == 0.5,
             QStringLiteral("236e: axis titles or tick lengths were lost"));
    check236(title == QLatin1String("My title"), QStringLiteral("236e: title"));
    check236(general == 0, QStringLiteral("236e: a page that was not changed was applied"));

    // Applied once: a second Apply sends the current page only, with the values shown.
    scales.clear();
    labels.clear();
    check236(d.updatePlot() && scales.isEmpty() && labels.isEmpty(),
             QStringLiteral("236e: the same edits were applied twice"));
    axisList->setCurrentRow(0);
    check236(edits(1)[1]->text() == QLatin1String("0.5"), QStringLiteral("236e: tick length shown after Apply"));
}

// 236f: "Custom Z Range" starts from the exact colour range.
void customZ236(ApplicationWindow *w)
{
    Matrix *m = w->newMatrix(w->generateUniqueName(QStringLiteral("Mat236")), 4, 5);
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 5; ++c)
            m->setCell(r, c, 101325.0 + 0.01 * (r * 5 + c));
    MultiLayer *ml = w->plotSpectrogram(m, Graph::ColorMap);
    Graph *g = ml->activeGraph();
    auto *sp = dynamic_cast<Spectrogram *>(g->plotItem(0));
    const QwtDoubleInterval was = sp->effectiveValueRange();
    GraphInspectorDock *dock = dock236(w, ml, GraphInspectorDock::PageTabCurve);
    click236(dock, "InspectorHeatmapCustomZCheck");
    check236(sp->hasCustomValueRange() && sp->effectiveValueRange().minValue() == was.minValue()
                     && sp->effectiveValueRange().maxValue() == was.maxValue(),
             QStringLiteral("236f: heatmap %1..%2 became %3..%4")
                     .arg(was.minValue(), 0, 'g', 17).arg(was.maxValue(), 0, 'g', 17)
                     .arg(sp->effectiveValueRange().minValue(), 0, 'g', 17)
                     .arg(sp->effectiveValueRange().maxValue(), 0, 'g', 17));
    enter236(dock, "InspectorHeatmapZMaxEdit", QStringLiteral("101326.5"));
    check236(sp->effectiveValueRange().minValue() == was.minValue()
                     && sp->effectiveValueRange().maxValue() == 101326.5,
             QStringLiteral("236f: Z Max of the heatmap"));

    Table *t = table236(w, { { 1, 2, 3, 4 }, { 101325.01, 101325.05, 101325.1, 101325.18 } });
    ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Scatter);
    g = ml->activeGraph();
    auto *dc = dynamic_cast<DataCurve *>(g->curve(0));
    DataCurve::PointColorMap pcm;
    pcm.enabled = true;
    pcm.zColumn = t->colName(2);
    dc->setPointColorMap(pcm);
    double lo = 0, hi = 0;
    dc->pointColorRange(&lo, &hi);
    dock = dock236(w, ml, GraphInspectorDock::PageTabCurve);
    click236(dock, "InspectorPointMapCustomZCheck");
    const DataCurve::PointColorMap now = dc->pointColorMap();
    check236(!now.autoRange && now.zMin == lo && now.zMax == hi,
             QStringLiteral("236f: points %1..%2 became %3..%4")
                     .arg(lo, 0, 'g', 17).arg(hi, 0, 'g', 17).arg(now.zMin, 0, 'g', 17).arg(now.zMax, 0, 'g', 17));
    enter236(dock, "InspectorPointMapZMaxEdit", QStringLiteral("101326"));
    check236(dc->pointColorMap().zMin == lo && dc->pointColorMap().zMax == 101326,
             QStringLiteral("236f: Z Max of the points"));
}

// 236g: a new range above the old one can be typed one limit at a time.
void typedRange236(ApplicationWindow *w)
{
    const int y = QwtPlot::yLeft;
    Table *t = table236(w, { { 1, 2, 3, 4 } });
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
    Graph *g = ml->activeGraph();
    g->setScale(y, 0.5, 4.5);
    GraphInspectorDock *dock = dock236(w, ml, GraphInspectorDock::PageTabAxis);
    selectAxis236(dock, y);
    QLineEdit *lo = field236<QLineEdit>(dock, "InspectorAxisMinEdit");
    QLineEdit *hi = field236<QLineEdit>(dock, "InspectorAxisMaxEdit");
    if (!lo || !hi)
        return;
    const int steps = ml->undoStack()->count();
    enter236(dock, "InspectorAxisMinEdit", QStringLiteral("10"));
    check236(range236(g, y) == QLatin1String("0.5..4.5") && lo->text() == QLatin1String("10")
                     && lo->property("pendingEdit").toBool() && ml->undoStack()->count() == steps,
             QStringLiteral("236g: Min above Max: %1, field '%2'").arg(range236(g, y), lo->text()));
    enter236(dock, "InspectorAxisMaxEdit", QStringLiteral("20"));
    check236(range236(g, y) == QLatin1String("10..20") && !lo->property("pendingEdit").toBool()
                     && !hi->property("pendingEdit").toBool(),
             QStringLiteral("236g: 10 and 20 typed: %1").arg(range236(g, y)));
    enter236(dock, "InspectorAxisMaxEdit", QStringLiteral("5"));
    enter236(dock, "InspectorAxisMinEdit", QStringLiteral("1"));
    check236(range236(g, y) == QLatin1String("1..5"),
             QStringLiteral("236g: 5 and 1 typed: %1").arg(range236(g, y)));

    // A text that is no number is marked, said, and does not hinder the other controls.
    w->statusBar()->clearMessage();
    enter236(dock, "InspectorAxisMinEdit", QStringLiteral("1..5"));
    check236(range236(g, y) == QLatin1String("1..5") && lo->property("pendingEdit").toBool()
                     && w->statusBar()->currentMessage().contains(QLatin1String("1..5")),
             QStringLiteral("236g: no hint for a wrong number"));
    click236(dock, "InspectorAxisReverseCheck");
    check236(inverted236(g, y) && range236(g, y) == QLatin1String("1..5")
                     && lo->text() == QLatin1String("1") && !lo->property("pendingEdit").toBool(),
             QStringLiteral("236g: a wrong number blocked Reverse Axis"));
}

// 236h: "Adjacent Col" does not take a measured series of the graph as the errors of its neighbour.
void adjacentError236(ApplicationWindow *w)
{
    Table *t = table236(w, { { 1, 2, 3, 4 }, { 5, 6, 7, 8 }, { 0.1, 0.1, 0.2, 0.2 } });
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1), t->colName(2) }, Graph::Line);
    Graph *g = ml->activeGraph();
    auto pick = [&](int curve) {
        Graph::GraphSelection sel;
        sel.kind = Graph::GraphSelection::Curve;
        sel.primaryId = curve;
        g->setCurrentSelection(sel, false);
        return dock236(w, ml, GraphInspectorDock::PageTabCurve);
    };
    GraphInspectorDock *dock = pick(0);
    w->statusBar()->clearMessage();
    click236(dock, "InspectorAdjacentErrorButton");
    check236(g->curves() == 2, QStringLiteral("236h: a plotted series was used as errors"));
    check236(!w->statusBar()->currentMessage().isEmpty(), QStringLiteral("236h: no message"));
    // An ordinary column that is not plotted is used as before, and named.
    dock = pick(1);
    w->statusBar()->clearMessage();
    click236(dock, "InspectorAdjacentErrorButton");
    check236(g->curves() == 3 && w->statusBar()->currentMessage().contains(t->colName(3)),
             QStringLiteral("236h: the column used is not named: '%1'").arg(w->statusBar()->currentMessage()));
}

// 236k: OK on the "Special Ticks" page of the axes dialog, with nothing changed there, keeps the
// category names given to the axis: the axis went back to 1, 2, 3 when the project was opened.
void specialTicksPage236(ApplicationWindow *w)
{
    Table *t = table236(w, { { 1, 2, 3 } });
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::VerticalBars);
    Graph *g = ml->activeGraph();
    g->setCategoryLabels(QwtPlot::xBottom,
                         { QStringLiteral("Al"), QStringLiteral("Zn"), QStringLiteral("Mg") });
    const QString before = snapshot236(ml);
    check236(before.contains(QLatin1String("<ToriCategoryAxis")), QStringLiteral("236k: no names"));
    AxesDialog dlg;
    dlg.setGraph(g);
    auto *page = dlg.findChild<QWidget *>(QStringLiteral("AxesDialogSpecialTicksPage"));
    auto *tabs = dlg.findChild<QTabWidget *>();
    check236(page && tabs, QStringLiteral("236k: page not found"));
    if (!page || !tabs)
        return;
    tabs->setCurrentWidget(page);
    QMetaObject::invokeMethod(&dlg, "updatePlot");
    check236(snapshot236(ml).contains(QLatin1String("<ToriCategoryAxis")),
             QStringLiteral("236k: category names lost: ") + difference236(before, snapshot236(ml)));
}

// 236i: the object list of a project opened in place shows the layers and curves.
void openedInPlace236(ApplicationWindow *w, const QString &lang)
{
    Table *t = table236(w, { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } });
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1), t->colName(2) }, Graph::Line);
    ml->addLayer()->insertCurve(t, t->colName(1), Graph::Line);
    w->activateSubWindow(ml);
    pump236();
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("in_place.sciprj"));
    const QString name = ml->name();
    check236(w->writeProjectFile(w->projectFolder(), path), QStringLiteral("236i: save"));

    auto *fresh = new ApplicationWindow();
    fresh->applyUserSettings();
    fresh->switchToLanguage(lang);
    fresh->resize(1280, 900);
    fresh->show();
    GraphInspectorDock *dock = fresh->graphInspectorDock();
    dock->show();
    pump236();
    const QJsonObject reply = fresh->pythonAutomationServer()->handleRpcRequest(QJsonObject{
            { "jsonrpc", "2.0" },
            { "id", 1 },
            { "method", "app.open_project" },
            { "params", QJsonObject{ { "path", path }, { "force", true } } } });
    check236(!reply.contains(QStringLiteral("error")), QStringLiteral("236i: open"));
    pump236(200);
    check236(dock->targetMultiLayer() && dock->targetMultiLayer()->name() == name,
             QStringLiteral("236i: target of the inspector"));
    QTreeWidgetItem *page = dock->objectTree()->topLevelItem(0);
    check236(page && page->childCount() >= 2 && page->child(0)->childCount() > 0,
             QStringLiteral("236i: the page has %1 rows").arg(page ? page->childCount() : -1));

    // A page that is the target already gets its layers while its signals are blocked, as on
    // loading, and is made the target again afterwards.
    MultiLayer *loading = fresh->newGraph(QStringLiteral("Loading236"));
    dock->setTargetMultiLayer(loading, true);
    loading->blockSignals(true);
    loading->addLayer();
    loading->blockSignals(false);
    dock->setTargetMultiLayer(loading);
    int layers = 0;
    for (QTreeWidgetItemIterator it(dock->objectTree()); *it; ++it)
        layers += (*it)->text(0).startsWith(GraphInspectorDock::tr("Layer %1").section(QLatin1Char('%'), 0, 0));
    check236(layers == 2, QStringLiteral("236i: %1 of 2 layers listed").arg(layers));

    fresh->savedProject();
    fresh->setOleEmbeddedMode(true);
    delete fresh;
}

// 236j: each control of the Axis page changes its own property on every kind of axis, and one
// Undo brings the page back.
void axisSweep236(ApplicationWindow *w)
{
    const int x = QwtPlot::xBottom;
    const QStringList kinds = { QStringLiteral("linear"), QStringLiteral("log"),
                                QStringLiteral("reversed"), QStringLiteral("broken"),
                                QStringLiteral("date"), QStringLiteral("category") };
    const QStringList steps = { QStringLiteral("minor"), QStringLiteral("reverse"),
                                QStringLiteral("precision"), QStringLiteral("grid"),
                                QStringLiteral("direction"), QStringLiteral("length"),
                                QStringLiteral("width"), QStringLiteral("title size"),
                                QStringLiteral("max") };
    for (const QString &kind : kinds) {
        Table *t = kind == QLatin1String("date")
                ? table236(w, { { 1, 2, 3, 4 } }, dates236(4, 577))
                : table236(w, { { 1, 2, 3, 4 } });
        if (kind == QLatin1String("category")) {
            t->column(0)->setColumnMode(SciDAVis::ColumnMode::Text);
            for (int r = 0; r < 4; ++r)
                t->column(0)->setTextAt(r, QStringLiteral("S%1").arg(r + 1));
        }
        MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
        Graph *g = ml->activeGraph();
        if (kind == QLatin1String("log"))
            g->setScale(x, 0.123456789012, 987.654321098, 0, 5, 8, 1);
        else if (kind == QLatin1String("reversed"))
            g->setScale(x, 0.123456789012, 4.98765432109, 0.5, 5, 1, 0, true);
        else if (kind == QLatin1String("linear") || kind == QLatin1String("broken"))
            g->setScale(x, 0.123456789012, 4.98765432109, 0.5);
        if (kind == QLatin1String("broken")) {
            Graph::AxisBreakSpec brk;
            brk.enabled = true;
            brk.breakFrom = 1.23456789012;
            brk.breakTo = 3.21098765432;
            g->setAxisBreak(x, brk);
        }
        ml->undoStack()->clear();
        GraphInspectorDock *dock = dock236(w, ml, GraphInspectorDock::PageTabAxis);
        selectAxis236(dock, x);
        for (const QString &what : steps) {
            g = ml->activeGraph();
            const QString before = snapshot236(ml);
            const int count = ml->undoStack()->index();
            const QString range = range236(g, x);
            const double top = upper236(g, x), bottom = lower236(g, x);
            const bool inv = inverted236(g, x);
            const auto type = g->axesType().value(x);
            const double step = g->axisStep(x);
            const Graph::AxisBreakSpec brk = g->axisBreak(x);
            const QString label = label236(g, x, bottom);
            const bool log = Plot::isLog10ScaleEngine(g->plotWidget()->axisScaleEngine(x));
            auto bump = [&](const char *name) {
                if (QSpinBox *b = field236<QSpinBox>(dock, name))
                    b->setValue(b->value() + 1);
                pump236();
            };
            if (what == QLatin1String("minor"))
                combo236(dock, "InspectorMinorTicksCombo", kind == QLatin1String("log") ? 2 : 4);
            else if (what == QLatin1String("reverse"))
                click236(dock, "InspectorAxisReverseCheck");
            else if (what == QLatin1String("precision")) {
                if (!field236<QSpinBox>(dock, "InspectorTickPrecisionSpin")->isEnabled())
                    continue;
                field236<QSpinBox>(dock, "InspectorTickPrecisionSpin")->setValue(7);
                pump236();
            } else if (what == QLatin1String("grid"))
                click236(dock, "InspectorMajorGridCheck");
            else if (what == QLatin1String("direction")) {
                auto *cb = dock->findChild<QComboBox *>(QStringLiteral("InspectorTickDirectionCombo"));
                check236(cb != nullptr, QStringLiteral("236j: tick direction list"));
                if (cb)
                    cb->setCurrentIndex((cb->currentIndex() + 1) % 3);
                pump236();
            } else if (what == QLatin1String("length"))
                bump("InspectorMajorTickLengthSpin");
            else if (what == QLatin1String("width"))
                bump("InspectorFrameLineWidthSpin");
            else if (what == QLatin1String("title size")) {
                if (auto *b = field236<QDoubleSpinBox>(dock, "InspectorAxisTitleSize"))
                    b->setValue(b->value() + 1);
                pump236();
            } else if (kind == QLatin1String("date"))
                enter236(dock, "InspectorAxisMaxEdit", QStringLiteral("2026-03-01 10:00:00"));
            else
                enter236(dock, "InspectorAxisMaxEdit", kind == QLatin1String("log") ? QStringLiteral("5000") : QStringLiteral("6.5"));
            const QString at = QStringLiteral("236j: %1 on a %2 axis: ").arg(what, kind);
            if (what == QLatin1String("max"))
                check236(lower236(g, x) == bottom && upper236(g, x) != top, at + range236(g, x));
            else
                check236(range236(g, x) == range, at + range + QStringLiteral(" became ") + range236(g, x));
            check236(inverted236(g, x) == (what == QLatin1String("reverse") ? !inv : inv), at + QStringLiteral("direction"));
            check236(g->axesType().value(x) == type && g->axisStep(x) == step
                             && log == Plot::isLog10ScaleEngine(g->plotWidget()->axisScaleEngine(x)),
                     at + QStringLiteral("type or step changed (%1, %2)").arg(step).arg(g->axisStep(x)));
            check236(g->axisBreak(x).enabled == brk.enabled && g->axisBreak(x).breakFrom == brk.breakFrom
                             && g->axisBreak(x).breakTo == brk.breakTo,
                     at + QStringLiteral("the break changed"));
            if (kind == QLatin1String("date") || kind == QLatin1String("category"))
                check236(label236(g, x, bottom) == label, at + label236(g, x, bottom));
            check236(ml->undoStack()->index() == count + 1,
                     at + QStringLiteral("%1 undo steps").arg(ml->undoStack()->index() - count));
            ml->undoStack()->undo();
            pump236();
            check236(snapshot236(ml) == before,
                     at + QStringLiteral("Undo: ") + difference236(before, snapshot236(ml)));
            dock->refreshAll(false);
        }
    }
}

QString widths236(Table *t)
{
    // The table stores the width that is saved, the view shows it. A new column of the Origin
    // style is shown at 135 whatever is stored.
    QStringList out;
    for (int c = 0; c < t->numCols(); ++c) {
        const int shown = t->columnWidth(c), stored = t->d_future_table->columnWidth(c);
        out << (shown == stored || (t->isOriginProStyle() && shown == 135)
                        ? QString::number(shown)
                        : QStringLiteral("%1(stored %2)").arg(shown).arg(stored));
    }
    return out.join(QLatin1Char(' '));
}

// 236l: no change of a header, its Undo, or reopening the project resizes a column.
void columnWidths236(ApplicationWindow *w, bool originStyle)
{
    const QString style = originStyle ? QStringLiteral("Origin style") : QStringLiteral("default style");
    Table *t = table236(w, { { 3, 1, 2 }, { 4, 5, 6 }, { 7, 8, 9 } });
    t->resize(900, 500);
    t->show();
    w->activateSubWindow(t);
    t->setOriginProStyle(originStyle);
    pump236();
    auto *view = t->findChild<TableViewWidget *>();
    QUndoStack *undo = t->d_future_table->undoStack();
    check236(view && undo, QStringLiteral("236l: setup"));
    if (!view || !undo)
        return;
    const auto reset = [&]() {
        view->clearSelection();
        undo->clear(); // index() stands still at the undo limit
        t->setColWidths({ QStringLiteral("150"), QStringLiteral("170"), QStringLiteral("190"), QStringLiteral("210") });
        pump236(20);
    };
    const QString want = QStringLiteral("150 170 190 210");
    using Action = std::function<void()>;
    const auto column = [&](int c) { return t->d_future_table->column(c); };
    const QVector<QPair<QString, Action>> actions = {
        { QStringLiteral("role"), [&] { click236(t, "WorksheetRoleXBtn"); } },
        { QStringLiteral("designation"), [&] { t->d_future_table->setSelectionAs(SciDAVis::yErr); } },
        { QStringLiteral("rename"), [&] { column(3)->setName(QStringLiteral("Zz")); } },
        { QStringLiteral("long name"), [&] { column(3)->setLongName(QStringLiteral("Long")); } },
        { QStringLiteral("units"), [&] { column(3)->setUnits(QStringLiteral("MPa")); } },
        { QStringLiteral("comment"), [&] { column(3)->setComment(QStringLiteral("abc")); } },
        { QStringLiteral("formula"), [&] { column(3)->setFormula(Interval<int>(0, 2), QStringLiteral("i")); } },
        { QStringLiteral("type"), [&] { column(3)->setColumnMode(SciDAVis::ColumnMode::Text); } },
        { QStringLiteral("sort"), [&] { t->d_future_table->sortColumns(column(1), { column(1), column(3) }, true); } },
        { QStringLiteral("add rows"), [&] { t->d_future_table->appendRows(5); } },
        { QStringLiteral("insert column"), [&] { t->insertCols(1, 1); } },
        { QStringLiteral("append column"), [&] { t->addCol(); } },
        { QStringLiteral("remove column"), [&] { t->d_future_table->removeColumns(3, 1); } },
        { QStringLiteral("move column"), [&] { t->d_future_table->moveColumn(3, 1); } },
        { QStringLiteral("comments off and on"), [&] { t->showComments(false); pump236(20); t->showComments(true); } },
    };
    for (const auto &a : actions) {
        for (const QVector<int> &selected : { QVector<int>(), QVector<int>{ 3 }, QVector<int>{ 0, 1, 2, 3 } }) {
            if (selected.isEmpty() && (a.first == QLatin1String("role") || a.first == QLatin1String("designation")))
                continue;
            reset();
            for (int c : selected)
                t->setCellsSelected(0, c, t->numRows() - 1, c);
            pump236(20);
            QStringList names;
            for (int c : selected)
                names << QString::number(c + 1);
            const QString at = QStringLiteral("236l: %1, %2, columns selected '%3': ").arg(style, a.first, names.join(QLatin1Char(' ')));
            check236(widths236(t) == want, at + QStringLiteral("before: ") + widths236(t));
            const int index = undo->index();
            a.second();
            pump236(20);
            const QString now = widths236(t);
            QString expected = want;
            if (a.first == QLatin1String("insert column"))
                expected.replace(QLatin1String("150 "), QStringLiteral("150 %1 ").arg(t->columnWidth(1)));
            else if (a.first == QLatin1String("append column"))
                expected += QStringLiteral(" %1").arg(t->columnWidth(4));
            else if (a.first == QLatin1String("remove column"))
                expected = QStringLiteral("150 170 190");
            else if (a.first == QLatin1String("move column"))
                expected = QStringLiteral("150 210 170 190");
            check236(now == expected, at + now);
            for (int c = 0; c < t->numCols(); ++c)
                check236(t->columnWidth(c) <= 210, at + QStringLiteral("column %1 is wide: %2").arg(c + 1).arg(now));
            while (undo->index() > index)
                undo->undo();
            pump236(20);
            check236(widths236(t) == want, at + QStringLiteral("Undo: ") + widths236(t));
        }
    }

    // Another style of the user interface and back.
    reset();
    for (const bool on : { !originStyle, originStyle, !originStyle, originStyle }) {
        t->setOriginProStyle(on);
        pump236(20);
        check236(widths236(t) == want, QStringLiteral("236l: from %1, switched to %2: ").arg(style).arg(on) + widths236(t));
    }

    for (int c = 0; c < t->numCols(); ++c)
        t->setCellsSelected(0, c, t->numRows() - 1, c);
    click236(t, "WorksheetRoleXBtn");
    undo->undo();
    pump236(20);
    check236(widths236(t) == want, QStringLiteral("236l: before saving: ") + widths236(t));
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("widths.sciprj"));
    check236(w->writeProjectFile(w->projectFolder(), path), QStringLiteral("236l: save"));
    if (ApplicationWindow *back = w->openProject(path)) {
        Table *r = back->table(t->name());
        check236(r && widths236(r) == want, QStringLiteral("236l: reopened: ") + (r ? widths236(r) : QString()));
        back->savedProject();
        back->setOleEmbeddedMode(true);
        delete back;
    } else {
        check236(false, QStringLiteral("236l: not reopened"));
    }
}

// 236m: a 3D graph is the same when created, after an edit back to the same data and reopened.
void same3D236(ApplicationWindow *w)
{
    QTemporaryDir dir;
    const auto image = [&](Graph3D *g) {
        for (int i = 0; i < 50 && (i == 0 || g->size() != QSize(420, 360)); ++i) {
            g->showNormal();
            g->resize(420, 360);
            pump236(20);
        }
        const QString png = dir.filePath(QStringLiteral("g.png"));
        QString err;
        check236(g->exportImageChecked(png, 100, false, &err, 96), QStringLiteral("236m: ") + err);
        return QImage(png).convertToFormat(QImage::Format_RGB32);
    };
    struct Case { QString name; QString what; QImage picture; int style; int point; bool empty; };
    QVector<Case> cases;
    static const char *const kinds[] = { "scatter", "trajectory", "bars", "ribbon", "cross hairs", "cones", "matrix" };
    for (int kind = 0; kind < 7; ++kind) {
        for (int n : { 1, 3 }) {
            if (kind == 6 && n == 1)
                continue; // refused with a message
            const bool holes = n > 1;
            const QString what = QStringLiteral("236m: %1, %2 points%3").arg(QLatin1String(kinds[kind])).arg(n)
                                         .arg(holes ? QStringLiteral(", with empty cells") : QString());
            Graph3D *g = nullptr;
            std::function<void(double)> edit;
            double first = 12;
            if (kind == 6) {
                Matrix *m = w->newMatrix(w->generateUniqueName(QStringLiteral("M236")), n, 3);
                for (int r = 0; r < n; ++r)
                    for (int c = 0; c < 3; ++c)
                        m->setCell(r, c, holes && r == n - 1 && c == 2 ? qQNaN() : 12 + (r * 7 + c * 5) % 11);
                w->activateSubWindow(m);
                w->plot3DMatrix(Qwt3D::FILLEDMESH);
                g = qobject_cast<Graph3D *>(w->activeWindow());
                edit = [m](double v) { m->setCell(0, 0, v); m->notifyChanges(); };
            } else {
                QVector<double> y, z;
                for (int i = 0; i < n; ++i) {
                    y << 1 + (i * 3) % 5;
                    z << 12 + (i * 7) % 11;
                }
                Table *t = table236(w, { y, z });
                if (holes)
                    t->d_future_table->insertRows(1, 2);
                t->column(2)->setPlotDesignation(SciDAVis::Z);
                const int col = kind == 3 ? 1 : 2;
                first = kind == 3 ? y.at(0) : z.at(0);
                g = kind == 3 ? w->dataPlot3D(t, t->colName(1))
                              : w->dataPlotXYZ(t, 0, 1, 2, kind == 1 ? Graph3D::Trajectory
                                                                     : (kind == 2 ? Graph3D::Bars : Graph3D::Scatter));
                if (g && kind == 4)
                    g->setCrossMesh();
                if (g && kind == 5)
                    g->setConesMesh();
                edit = [t, col](double v) { t->setCell(0, col, v); };
            }
            check236(g != nullptr, what + QStringLiteral(": no graph"));
            if (!g)
                continue;
            const QImage made = image(g);
            const int style = g->sp->plotStyle();
            edit(13.5);
            pump236(20);
            edit(first);
            pump236(20);
            const bool empty = n == 1 && kind == 3; // only gets another base zoom
            const QImage edited = image(g);
            check236(empty || made == edited, what + QStringLiteral(": another picture after the edit"));
            check236(empty || int(g->sp->plotStyle()) == style,
                     what + QStringLiteral(": plot style %1 became %2").arg(style).arg(int(g->sp->plotStyle())));
            cases.append({ g->name(), what, edited, style, int(g->pointType()), empty });
        }
    }
    const QString path = dir.filePath(QStringLiteral("p.sciprj"));
    check236(w->writeProjectFile(w->projectFolder(), path), QStringLiteral("236m: save"));
    ApplicationWindow *back = w->openProject(path);
    check236(back != nullptr, QStringLiteral("236m: not reopened"));
    if (!back)
        return;
    pump236(400);
    for (const Case &c : cases) {
        Graph3D *r = nullptr;
        for (MyWidget *win : back->windowsList())
            if (win->name() == c.name)
                r = qobject_cast<Graph3D *>(win);
        check236(r != nullptr, c.what + QStringLiteral(": not reopened"));
        if (!r)
            continue;
        const QImage again = image(r);
        check236(again == c.picture, c.what + QStringLiteral(": another picture when reopened (%1x%2, %3x%4)")
                                                      .arg(again.width()).arg(again.height()).arg(c.picture.width()).arg(c.picture.height()));
        check236((c.empty || int(r->sp->plotStyle()) == c.style) && int(r->pointType()) == c.point,
                 c.what + QStringLiteral(": plot style %1 reopened as %2").arg(c.style).arg(int(r->sp->plotStyle())));
    }
    back->savedProject();
    back->setOleEmbeddedMode(true);
    delete back;
}

// 236n: the axis dialog shows, and writes, the axis it was opened for.
void dialogAxis236(ApplicationWindow *w)
{
    const int x = QwtPlot::xBottom, y = QwtPlot::yLeft;
    Table *t = table236(w, { { 1, 2, 3, 4 } });
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
    Graph *g = ml->activeGraph();
    g->setAxisTitle(x, QStringLiteral("Strain"));
    g->setAxisTitle(y, QStringLiteral("Stress"));
    g->setTickLabelTransform(x, 1.0, QStringLiteral("p"), QStringLiteral("q"));
    const auto align = [](AxesDialog &d) {
        return d.findChild<QComboBox *>(QStringLiteral("AxesDialogAxisTitleAlignment"));
    };
    for (int way = 0; way < 3; ++way) {
        const QString what = QStringLiteral("236n: way %1: ").arg(way);
        const QString before = snapshot236(ml);
        const int undoIndex = ml->undoStack()->index();
        AxesDialog dlg;
        dlg.setGraph(g);
        if (way == 0) {
            dlg.setCurrentQwtAxis(y); // double click, mini toolbar, inspector
        } else if (way == 1) {
            dlg.setCurrentScale(QwtScaleDraw::LeftScale);
        } else {
            dlg.setCurrentQwtAxis(x);
            for (QListWidget *l : dlg.findChildren<QListWidget *>())
                if (dlg.findChild<QTabWidget *>()->widget(0)->isAncestorOf(l))
                    l->setCurrentRow(1); // Left on the Scale page, then the Title page
        }
        dlg.showTitlePage();
        QComboBox *box = align(dlg);
        check236(box, what + QStringLiteral("no alignment box"));
        if (!box)
            return;
        QStringList texts;
        for (QTextEdit *e : box->parentWidget()->findChildren<QTextEdit *>())
            texts << e->toPlainText();
        check236(texts.contains(QStringLiteral("Stress")),
                 what + QStringLiteral("the Title page of the Left axis reads '%1'").arg(texts.join('|')));
        box->setCurrentIndex(box->currentIndex() == 0 ? 1 : 0);
        QMetaObject::invokeMethod(&dlg, "updatePlot");
        check236(g->axisTitle(y) == QLatin1String("Stress") && g->axisTitle(x) == QLatin1String("Strain")
                         && g->tickPrefix(y).isEmpty() && g->tickPrefix(x) == QLatin1String("p"),
                 what + QStringLiteral("titles '%1' '%2', prefix '%3'")
                                .arg(g->axisTitle(x), g->axisTitle(y), g->tickPrefix(y)));
        const QStringList a = before.split('\n'), b = snapshot236(ml).split('\n');
        for (int i = 0; i < qMin(a.size(), b.size()); ++i)
            check236(a.at(i) == b.at(i) || a.at(i).startsWith(QLatin1String("AxesTitleAlignment")),
                     what + QStringLiteral("changed too: ") + a.at(i) + QStringLiteral(" -> ") + b.at(i));
        while (ml->undoStack()->index() > undoIndex)
            ml->undoStack()->undo();
    }
}

QString ticks236(Graph *g, int axis)
{
    QStringList out;
    for (double v : g->plotWidget()->axisScaleDiv(axis)->ticks(QwtScaleDiv::MajorTick))
        out << QString::number(v, 'g', 6);
    std::sort(out.begin(), out.end());
    return out.join(' ');
}

// 236o: one field of the Scale page leaves the major ticks alone.
void dialogTicks236(ApplicationWindow *w)
{
    const int x = QwtPlot::xBottom;
    Table *t = table236(w, { { 1, 2, 3, 4, 5, 6 } });
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
    Graph *g = ml->activeGraph();
    g->setScale(x, 0.1, 5.9);
    const QString ticks = ticks236(g, x);
    const int most = g->plotWidget()->axisMaxMajor(x);
    AxesDialog dlg;
    dlg.setGraph(g);
    dlg.setCurrentQwtAxis(x);
    QCheckBox *invert = nullptr;
    for (QCheckBox *c : dlg.findChildren<QCheckBox *>())
        if (c->text() == AxesDialog::tr("Inverted"))
            invert = c;
    check236(invert, QStringLiteral("236o: no Inverted box"));
    if (!invert)
        return;
    invert->click();
    QMetaObject::invokeMethod(&dlg, "updatePlot");
    check236(inverted236(g, x) && ticks236(g, x) == ticks && g->plotWidget()->axisMaxMajor(x) == most,
             QStringLiteral("236o: Inverted: ticks %1 became %2").arg(ticks, ticks236(g, x)));
    bool edited = false; // the number itself still works
    for (QSpinBox *b : dlg.findChildren<QSpinBox *>()) {
        if (b->toolTip() == AxesDialog::tr("Number of major ticks along the axis")) {
            b->setValue(10);
            QMetaObject::invokeMethod(&dlg, "updatePlot");
            check236(ticks236(g, x) == QLatin1String("1 2 3 4 5"),
                     QStringLiteral("236o: 10 major ticks: ") + ticks236(g, x));
            edited = true;
        }
    }
    check236(edited, QStringLiteral("236o: no box for the major ticks"));
}

// 236p: one field of the Histogram page leaves the other two exact.
void dialogBins236(ApplicationWindow *w)
{
    const double lo = 1.23456789012678; // 12 digits round it up
    Table *t = table236(w, { { lo, lo, 2.5, 3.1, 4.7, 5.9 } });
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Histogram);
    QwtHistogram *h = nullptr;
    for (QwtPlotItem *it : ml->activeGraph()->plotWidget()->itemList())
        if (auto *c = dynamic_cast<QwtHistogram *>(it))
            h = c;
    check236(h, QStringLiteral("236p: no histogram"));
    if (!h)
        return;
    h->setBinning(false, 1.0, lo, 6.23456789012678);
    h->loadData();
    const double first = h->y(0);
    PlotDialog dlg(true, w);
    dlg.setMultiLayer(ml);
    dlg.selectCurve(0);
    QCheckBox *automatic = nullptr;
    for (QCheckBox *c : dlg.findChildren<QCheckBox *>())
        if (c->text() == PlotDialog::tr("Automatic Binning"))
            automatic = c;
    QTabWidget *tabs = nullptr;
    for (QTabWidget *tw : dlg.findChildren<QTabWidget *>())
        for (int i = 0; automatic && i < tw->count(); ++i)
            if (tw->widget(i)->isAncestorOf(automatic)) {
                tabs = tw;
                tw->setCurrentIndex(i);
            }
    check236(tabs, QStringLiteral("236p: no Histogram page"));
    if (!tabs)
        return;
    const QList<QLineEdit *> boxes = tabs->currentWidget()->findChildren<QLineEdit *>();
    check236(boxes.size() == 3, QStringLiteral("236p: %1 boxes").arg(boxes.size()));
    if (boxes.size() != 3)
        return;
    boxes.at(0)->setText(QLocale().toString(0.5));
    bool ok = false;
    QMetaObject::invokeMethod(&dlg, "acceptParams", Q_RETURN_ARG(bool, ok));
    check236(ok && h->binSize() == 0.5 && h->begin() == lo && h->end() == 6.23456789012678
                     && h->y(0) == first,
             QStringLiteral("236p: bin size: begin %1, end %2, first bin %3 (was %4)")
                     .arg(h->begin(), 0, 'g', 17).arg(h->end(), 0, 'g', 17).arg(h->y(0)).arg(first));
}

// 236q: another line style of a pie keeps the width of its outline, which the box shows rounded.
void dialogPie236(ApplicationWindow *w)
{
    Table *t = table236(w, { { 30, 45, 25 } });
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Pie);
    auto *pie = dynamic_cast<QwtPieCurve *>(ml->activeGraph()->curve(0));
    check236(pie, QStringLiteral("236q: no pie"));
    if (!pie)
        return;
    QPen pen = pie->pen();
    pen.setWidthF(1.5);
    pie->setPen(pen);
    PlotDialog dlg(true, w);
    dlg.setMultiLayer(ml);
    dlg.selectCurve(0);
    QComboBox *style = nullptr;
    for (QComboBox *c : dlg.findChildren<QComboBox *>())
        if (c->count() == 5 && c->itemText(1) == QLatin1String("- - -"))
            style = c;
    QTabWidget *tabs = nullptr;
    for (QTabWidget *tw : dlg.findChildren<QTabWidget *>())
        for (int i = 0; style && i < tw->count(); ++i)
            if (tw->widget(i)->isAncestorOf(style)) {
                tabs = tw;
                tw->setCurrentIndex(i);
            }
    check236(tabs, QStringLiteral("236q: no Pie page"));
    if (!tabs)
        return;
    style->setCurrentIndex(1);
    bool ok = false;
    QMetaObject::invokeMethod(&dlg, "acceptParams", Q_RETURN_ARG(bool, ok));
    check236(ok && pie->pen().style() == Qt::DashLine && pie->pen().widthF() == 1.5,
             QStringLiteral("236q: the outline of 1.5 became %1").arg(pie->pen().widthF()));
    QSpinBox *width = nullptr;
    for (QSpinBox *b : style->parentWidget()->findChildren<QSpinBox *>())
        width = b;
    check236(width, QStringLiteral("236q: no box for the width"));
    if (!width)
        return;
    width->setValue(4);
    QMetaObject::invokeMethod(&dlg, "acceptParams", Q_RETURN_ARG(bool, ok));
    check236(ok && pie->pen().widthF() == 4.0,
             QStringLiteral("236q: the width 4 became %1").arg(pie->pen().widthF()));
}

// 236r: the legend of a new stacked bar graph does not lie over the bars.
int barsUnderLegend236(Graph *g)
{
    int hits = 0;
    const QRectF box = QRectF(g->legend()->rect()).adjusted(2, 2, -2, -2);
    for (int i = 0; i < g->curves(); ++i)
        if (auto *b = dynamic_cast<QwtBarCurve *>(g->curve(i)))
            for (const QRectF &r : b->barRects(g->plotWidget()->canvasMap(b->xAxis()),
                                               g->plotWidget()->canvasMap(b->yAxis())))
                hits += r.normalized().intersects(box) ? 1 : 0;
    return hits;
}

void stackedLegend236(ApplicationWindow *w)
{
    Table *t = table236(w, { { 3, 5, 4, 6, 5 }, { 4, 3, 5, 4, 6 }, { 2, 4, 3, 5, 4 } });
    const QStringList names{ QStringLiteral("Alpha"), QStringLiteral("Beta"), QStringLiteral("Gamma") };
    for (int c = 0; c < 3; ++c)
        t->setColName(c + 1, names.at(c));
    const QSize size = w->size();
    for (int kind = 0; kind < 12; ++kind) {
        const bool rpc = kind >= 4, flat = kind & 1, percent = kind & 2, narrow = kind >= 8;
        const QString what = QStringLiteral("236r: %1%2%3%4: ")
                                     .arg(rpc ? "rpc" : "menu", flat ? " horizontal" : "",
                                          percent ? " 100%" : "", narrow ? " narrow" : "");
        w->resize(narrow ? QSize(700, 520) : size); // the page of a new graph follows the window
        pump236(20);
        MultiLayer *ml = nullptr;
        if (rpc) {
            const QJsonObject reply = w->pythonAutomationServer()->handleRpcRequest(QJsonObject{
                    { "jsonrpc", "2.0" },
                    { "id", 1 },
                    { "method", "plot.stacked_bars" },
                    { "params", QJsonObject{ { "table", t->name() },
                                             { "x_col", 0 },
                                             { "y_cols", QJsonArray{ 1, 2, 3 } },
                                             { "horizontal", flat },
                                             { "percent_100", percent } } } });
            check236(!reply.contains(QStringLiteral("error")), what + QStringLiteral("refused"));
        } else {
            w->activateSubWindow(t);
            if (percent)
                flat ? w->plotStackedHorizontalBars100() : w->plotStackedBars100();
            else
                flat ? w->plotStackedHorizontalBars() : w->plotStackedBars();
        }
        pump236(80);
        ml = qobject_cast<MultiLayer *>(w->d_workspace.activeSubWindow());
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check236(g && g->curves() == 3 && g->legend(), what + QStringLiteral("no graph"));
        if (!g || !g->legend())
            continue;
        // as created, and with the preset for new graphs (the program applies it a moment later)
        for (int preset = 0; preset < (narrow ? 1 : 2); ++preset) {
            if (preset)
                ml->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
            pump236(40);
            const int v = flat ? QwtPlot::xBottom : QwtPlot::yLeft;
            check236(upper236(g, v) >= (percent ? 100.0 : 15.0) && lower236(g, v) == 0.0,
                     what + QStringLiteral("range ") + range236(g, v));
            // the 100 % graph of the menu fills its frame, 0..100 %, on purpose
            const int hits = barsUnderLegend236(g);
            check236(hits == 0 || (percent && !flat && !rpc),
                     what + QStringLiteral("the legend covers %1 bars (preset %2)").arg(hits).arg(preset));
        }
        if (kind == 0) { // new data rescales the axis; the room for the legend stays
            t->setCell(0, 1, 3.5);
            t->notifyChanges();
            pump236(200);
            check236(barsUnderLegend236(g) == 0,
                     what + QStringLiteral("after an edit the legend covers %1 bars").arg(barsUnderLegend236(g)));
            t->setCell(0, 1, 3);
            t->notifyChanges();
        }
    }
    w->resize(size);
}

// 236s: the number of major ticks goes back to the value the dialog was opened with.
void ticksThereAndBack236(ApplicationWindow *w)
{
    const int x = QwtPlot::xBottom;
    Table *t = table236(w, { { 1, 2, 3, 4, 5, 6 } });
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
    Graph *g = ml->activeGraph();
    g->setScale(x, 0, 10);
    const QString ticks = ticks236(g, x);
    AxesDialog dlg;
    dlg.setGraph(g);
    dlg.setCurrentQwtAxis(x);
    QSpinBox *box = nullptr;
    for (QSpinBox *b : dlg.findChildren<QSpinBox *>())
        if (b->toolTip() == AxesDialog::tr("Number of major ticks along the axis"))
            box = b;
    check236(box, QStringLiteral("236s: no box for the major ticks"));
    if (!box)
        return;
    const int shown = box->value();
    for (int other : { 3, 11 }) {
        box->setValue(other);
        QMetaObject::invokeMethod(&dlg, "updatePlot");
        check236(ticks236(g, x) != ticks, QStringLiteral("236s: %1 does nothing").arg(other));
        box->setValue(shown);
        QMetaObject::invokeMethod(&dlg, "updatePlot");
        check236(ticks236(g, x) == ticks,
                 QStringLiteral("236s: %1, then %2 again: ticks %3").arg(other).arg(shown).arg(ticks236(g, x)));
    }
}

// 236t: a break switched on for a log axis leaves it a log axis.
void logBreak236(ApplicationWindow *w)
{
    const int y = QwtPlot::yLeft;
    for (int log = 0; log < 2; ++log) {
        for (int dialog = 0; dialog < 2; ++dialog) {
            Table *t = table236(w, { { 1, 10, 100, 1000, 10000 } });
            MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
            Graph *g = ml->activeGraph();
            g->setScale(y, 1, 10000, 0, 5, 9, log ? 1 : 0);
            const QString ticks = ticks236(g, y);
            const QString what = QStringLiteral("236t: log %1, dialog %2: ").arg(log).arg(dialog);
            const auto isLog = [g] {
                return Plot::isLog10ScaleEngine(g->plotWidget()->axisScaleEngine(QwtPlot::yLeft));
            };
            const auto checkOn = [&] {
                const Graph::AxisBreakSpec b = g->axisBreak(y);
                check236(b.enabled && b.log10Before == bool(log) && b.log10After == bool(log),
                         what + QStringLiteral("break on %1, log %2 / %3")
                                        .arg(b.enabled).arg(b.log10Before).arg(b.log10After));
                const double from = log ? std::pow(10.0, 1.4) : 1 + 0.35 * 9999;
                const double to = log ? std::pow(10.0, 2.6) : 1 + 0.65 * 9999;
                check236(qAbs(b.breakFrom / from - 1) < 1e-6 && qAbs(b.breakTo / to - 1) < 1e-6,
                         what + QStringLiteral("break %1..%2").arg(b.breakFrom).arg(b.breakTo));
            };
            if (dialog) {
                AxesDialog dlg;
                dlg.setGraph(g);
                QCheckBox *on = nullptr;
                for (QCheckBox *c : dlg.findChildren<QCheckBox *>())
                    if (c->text() == AxesDialog::tr("Enable Axis Break"))
                        on = c;
                check236(on, what + QStringLiteral("no box"));
                if (!on)
                    return;
                QWidget *page = on;
                for (QTabWidget *tabs : dlg.findChildren<QTabWidget *>())
                    for (int i = 0; i < tabs->count(); ++i)
                        if (tabs->widget(i)->isAncestorOf(on)) {
                            tabs->setCurrentIndex(i);
                            page = tabs->widget(i);
                        }
                for (QListWidget *l : page->findChildren<QListWidget *>())
                    l->setCurrentRow(1); // left
                on->click();
                QMetaObject::invokeMethod(&dlg, "updatePlot");
                checkOn();
                on->click();
                QMetaObject::invokeMethod(&dlg, "updatePlot");
            } else {
                GraphInspectorDock *dock = dock236(w, ml, GraphInspectorDock::PageTabAxis);
                selectAxis236(dock, y);
                click236(dock, "InspectorAxisBreakCheck");
                checkOn();
                click236(dock, "InspectorAxisBreakCheck");
            }
            check236(!g->axisBreak(y).enabled && isLog() == bool(log) && ticks236(g, y) == ticks,
                     what + QStringLiteral("off: log %1, ticks %2, were %3")
                                    .arg(isLog()).arg(ticks236(g, y), ticks));
        }
    }
}

// 236u: a pasted format also colours an axis that follows the colour of its curve.
void pastedAxisColour236(ApplicationWindow *w)
{
    const int r = QwtPlot::yRight;
    for (int painter = 0; painter < 2; ++painter) {
        MultiLayer *ml[2];
        for (MultiLayer *&m : ml) {
            Table *t = table236(w, { { 1, 2, 3 }, { 10, 20, 40 } });
            m = w->multilayerPlot(t, { t->colName(1), t->colName(2) }, Graph::Line);
            Graph *g = m->activeGraph();
            g->curve(1)->setYAxis(r);
            g->plotWidget()->enableAxis(r, true);
            g->setAxisColorManual(r, false);
            g->setAxisColorAuto(r, true);
        }
        Graph *a = ml[0]->activeGraph(), *b = ml[1]->activeGraph();
        const QColor blue(0, 0, 200);
        const QString black = QStringLiteral("#000000");
        a->setAxisColorManual(r, true);
        const QStringList four = { black, blue.name(), black, black };
        a->setAxesColors(four);
        a->setAxesNumColors(four);
        a->setAxisTitleColor(r, blue);
        const auto colours = [r](Graph *g) {
            return g->axesColors().value(r) + QLatin1Char(' ') + g->axesNumColors().value(r)
                    + QLatin1Char(' ') + g->axisTitleColor(r).name();
        };
        const QString what = QStringLiteral("236u: painter %1: ").arg(painter);
        check236(colours(a) != colours(b) && b->isAxisColorAuto(r),
                 what + QStringLiteral("before: %1 | %2").arg(colours(a), colours(b)));
        const auto paste = [&](Graph *from, Graph *to) {
            if (painter) {
                FormatPainter *fp = FormatPainter::instance();
                check236(fp->pickUp(from, { Graph::GraphSelection::Layer, -1, -1 })
                                 && fp->applyTo(to, { Graph::GraphSelection::Layer, -1, -1 }),
                         what + QStringLiteral("refused"));
                fp->cancel();
            } else {
                w->copyGraphFormatFrom(from->multiLayerParent());
                w->pasteGraphFormatTo(to->multiLayerParent(), ApplicationWindow::FormatDefaultSafe);
            }
            pump236();
        };
        const QString automatic = colours(b);
        paste(a, b);
        check236(colours(b) == colours(a), what + colours(b) + QStringLiteral(" after paste"));
        b->setAxisTitle(r, QStringLiteral("new"));
        check236(colours(b) == colours(a), what + colours(b) + QStringLiteral(" after a new title"));
        b->setAxisColorManual(r, false); // from an automatic axis: it stays automatic
        b->setAxisColorAuto(r, true);
        a->setAxisColorManual(r, false);
        a->setAxisColorAuto(r, true);
        paste(a, b);
        check236(b->isAxisColorAuto(r) && colours(b) == automatic,
                 what + colours(b) + QStringLiteral(" from an automatic axis"));
    }
}

// 236w: the titles stay while the sheets of all curves are hidden, as in a workbook that shows
// another sheet, and a result sheet that is shown does not count as data.
void titlesOfHiddenSheets236(ApplicationWindow *w)
{
    Table *t = table236(w, { { 1, 2, 3 } });
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
    Graph *g = ml->activeGraph();
    const auto titles = [g] { return g->axisTitle(QwtPlot::xBottom) + QLatin1Char('|') + g->axisTitle(QwtPlot::yLeft); };
    const QString before = titles();
    check236(before.size() > 2, QStringLiteral("236w: no titles"));
    Column *x = new Column(QStringLiteral("rx"), QVector<double>({ 1, 2, 3 }));
    Column *y = new Column(QStringLiteral("ry"), QVector<double>({ 2, 3, 4 }));
    x->setPlotDesignation(SciDAVis::X);
    y->setPlotDesignation(SciDAVis::Y);
    Table *r = w->newHiddenTable(w->generateUniqueName(QStringLiteral("Result236")), QString(), { x, y });
    check236(g->insertCurve(r, r->colName(0), r->colName(1), Graph::Line),
             QStringLiteral("236w: no second curve"));
    for (bool user : { true, false, true }) {
        for (bool result : { false, true }) {
            user ? w->activateSubWindow(t) : w->hideWindow(t);
            result ? w->activateSubWindow(r) : w->hideWindow(r);
            check236((t->status() == MyWidget::Hidden) != user && (r->status() == MyWidget::Hidden) != result,
                     QStringLiteral("236w: the sheets are not shown or hidden"));
            g->refreshAutoAxisTitlesFromColumns();
            check236(titles() == before, QStringLiteral("236w: data %1, result %2: %3 became %4")
                                                 .arg(user).arg(result).arg(before, titles()));
        }
    }
}

// 236v: Preferences > OK does not separate a journal page from its fonts for the next session.
void journalPageAndFonts236()
{
    QSettings &st = ApplicationWindow::getSettings();
    QMap<QString, QVariant> saved;
    for (const QString &k : st.allKeys())
        saved.insert(k, st.value(k));
    const auto start = [] {
        auto *a = new ApplicationWindow();
        a->applyUserSettings();
        return a;
    };
    const auto stop = [](ApplicationWindow *a) {
        a->savedProject();
        a->setOleEmbeddedMode(true);
        delete a;
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    };
    const auto graph = [](ApplicationWindow *a) {
        Table *t = table236(a, { { 1, 2, 3, 4 } });
        MultiLayer *ml = a->multilayerPlot(t, { t->colName(1) }, Graph::Line);
        pump236();
        return ml;
    };
    const auto look = [](MultiLayer *ml) {
        Graph *g = ml->activeGraph();
        return QStringLiteral("unit %1, %2 x %3, %4 / %5 pt")
                .arg(int(ml->pageUnit())).arg(ml->pageWidthPhysical()).arg(ml->pageHeightPhysical())
                .arg(g->axisTitleFont(QwtPlot::xBottom).pointSizeF())
                .arg(g->axisFont(QwtPlot::xBottom).pointSizeF());
    };
    st.setValue("/2DPlots/LastGraphSettings/HasSettings", false);
    enum { NoDialog, Unchanged, OtherWidth, OtherWidthFirst, Cases };
    for (int c = 0; c < Cases; ++c) {
        st.setValue("/2DPlots/LastGraphSettings/HasSettings", false);
        st.sync();
        ApplicationWindow *a = start();
        const auto preferences = [&](bool change) {
            ConfigDialog dlg(a);
            if (change) {
                if (auto *b = field236<QSpinBox>(&dlg, "ConfigDefaultFrameLineWidth"))
                    b->setValue(b->value() == 3 ? 2 : 3);
            }
            dlg.apply();
            pump236();
        };
        if (c == OtherWidthFirst)
            preferences(true);
        MultiLayer *ml = graph(a);
        const QString normal = look(ml);
        ml->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
        pump236();
        const QString journal = look(ml);
        check236(journal != normal && ml->pageUnit() == MultiLayer::UnitMm,
                 QStringLiteral("236v: the preset gives ") + journal);
        if (c == Unchanged || c == OtherWidth)
            preferences(c == OtherWidth);
        a->saveSettings();
        st.sync();
        const int width = a->axesLineWidth;
        stop(a);

        ApplicationWindow *b = start();
        MultiLayer *next = graph(b);
        const bool keeps = c == NoDialog || c == Unchanged;
        check236(look(next) == (keeps ? journal : normal),
                 QStringLiteral("236v: case %1: the next session draws on %2, not %3")
                         .arg(c).arg(look(next), keeps ? journal : normal));
        check236(keeps || b->axesLineWidth == width,
                 QStringLiteral("236v: case %1: the frame width is lost").arg(c));
        stop(b);
        for (const QString &k : st.allKeys())
            if (!saved.contains(k))
                st.remove(k);
        for (auto it = saved.constBegin(); it != saved.constEnd(); ++it)
            st.setValue(it.key(), it.value());
        st.sync();
    }
}

//! The ink on the canvas of \a g in parts of its area (\a red: only the red ink), and the box of the
//! ink darker than pure red, i.e. of the label of a red reference line, in parts of the canvas.
struct Ink236
{
    double amount = 0.0;
    QRectF label;
};

Ink236 ink236(Graph *g, bool red)
{
    QWidget *canvas = g->plotWidget()->canvas();
    QImage img(canvas->size(), QImage::Format_RGB32);
    img.fill(Qt::white); // seen where the canvas is transparent
    canvas->render(&img);
    QRect box;
    double sum = 0.0;
    for (int y = 0; y < img.height(); ++y) {
        for (int x = 0; x < img.width(); ++x) {
            const QRgb p = img.pixel(x, y);
            const int redness = qMax(0, qRed(p) - qGreen(p));
            sum += (red ? redness : 255 - qGray(p)) / 255.0;
            if (redness > 76 && qRed(p) <= 245)
                box |= QRect(x, y, 1, 1);
        }
    }
    Ink236 ink;
    ink.amount = sum / qMax(1, img.width() * img.height());
    ink.label = QRectF(double(box.x()) / img.width(), double(box.y()) / img.height(),
                       double(box.width()) / img.width(), double(box.height()) / img.height());
    return ink;
}

// 236x: reference lines, histograms and the frames of polar and ternary plots grow with the page
// zoom like the rest of the graph.
void pageZoom236(ApplicationWindow *w)
{
    const auto page = [&](MultiLayer *ml) {
        ml->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
        if (Legend *leg = ml->activeGraph()->legend())
            leg->setVisible(false);
        w->activateSubWindow(ml);
        pump236();
        return ml;
    };
    const auto zoomed = [](MultiLayer *ml, double zoom) {
        ml->setPageZoom(zoom);
        pump236();
        check236(qAbs(ml->activeGraph()->plotWidget()->displayFontScale() - zoom) < 1e-6,
                 QStringLiteral("236x: the page zoom is not %1").arg(zoom));
    };
    const auto compare = [&](const QString &what, MultiLayer *ml, bool red, bool place) {
        Graph *g = ml->activeGraph();
        zoomed(ml, 1.0);
        const Ink236 one = ink236(g, red);
        check236(one.amount > 0.0, QStringLiteral("236x: no %1").arg(what));
        for (double zoom : { 1.6, 3.0 }) {
            zoomed(ml, zoom);
            const Ink236 big = ink236(g, red);
            const double ratio = big.amount / one.amount;
            check236(ratio > 0.85 && ratio < 1.18,
                     QStringLiteral("236x: %1: at %2 there is %3 times the ink").arg(what).arg(zoom).arg(ratio));
            if (place)
                check236(qAbs(big.label.left() - one.label.left()) < 0.03
                                 && qAbs(big.label.top() - one.label.top()) < 0.03
                                 && qAbs(big.label.width() - one.label.width()) < 0.04
                                 && qAbs(big.label.height() - one.label.height()) < 0.03,
                         QStringLiteral("236x: %1: at %2 it is at %3 %4, %5 x %6, not at %7 %8, %9 x %10")
                                 .arg(what).arg(zoom).arg(big.label.x()).arg(big.label.y())
                                 .arg(big.label.width()).arg(big.label.height()).arg(one.label.x())
                                 .arg(one.label.y()).arg(one.label.width()).arg(one.label.height()));
        }
    };

    QVector<double> ys;
    for (int i = 1; i <= 21; ++i)
        ys << i * i / 4.0;
    Table *t = table236(w, { ys });
    for (int orientation : { 0, 1 }) {
        for (bool label : { false, true }) {
            MultiLayer *ml = page(w->multilayerPlot(t, { t->colName(1) }, Graph::Line));
            ml->activeGraph()->curve(0)->setPen(QPen(Qt::black, 1.0));
            Graph::ReferenceLineSpec line;
            line.orientation = orientation;
            line.value = orientation == 0 ? 75.0 : 8.0;
            line.color = QColor(255, 0, 0);
            line.style = Qt::SolidLine;
            line.width = 8.0; // one pixel more or less does not matter
            if (label)
                line.label = QStringLiteral("Yield 75 MPa");
            ml->activeGraph()->addReferenceLine(line);
            compare(QStringLiteral("reference line %1, label %2").arg(orientation).arg(label), ml,
                    true, label);
        }
    }

    MultiLayer *bars = page(w->multilayerPlot(t, { t->colName(1) }, Graph::Histogram));
    if (QwtPlotCurve *c = bars->activeGraph()->curve(0)) {
        c->setBrush(Qt::NoBrush);
        c->setPen(QPen(QColor(255, 0, 0), 6.0));
    }
    compare(QStringLiteral("histogram"), bars, true, false);

    MultiLayer *polar = page(w->multilayerPlot(t, { t->colName(1) }, Graph::Line));
    polar->activeGraph()->setupPolarPlot({ 0, 60, 120, 180 }, { 1, 2, 3, 4 }, QStringLiteral("P"), false);
    MultiLayer *ternary = page(w->multilayerPlot(t, { t->colName(1) }, Graph::Line));
    ternary->activeGraph()->setupTernaryPlot(QStringLiteral("Al"), QStringLiteral("Zn"), QStringLiteral("Mg"));
    for (MultiLayer *ml : { polar, ternary }) {
        for (int i = 0; i < ml->activeGraph()->curves(); ++i)
            ml->activeGraph()->curve(i)->setVisible(false);
        compare(ml == polar ? QStringLiteral("polar plot") : QStringLiteral("ternary plot"), ml, false, false);
    }
}

// 236y: a copied arrow, image or text has the same size on the page in the graph it is pasted
// into, also when that one is shown at another zoom, and an arrow keeps its whole line style.
void pasteAtOtherZoom236(ApplicationWindow *w)
{
    Table *t = table236(w, { { 0, 20, 40, 60, 80, 100 } });
    const auto graph = [&](double zoom) {
        MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
        ml->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
        w->activateSubWindow(ml);
        ml->setPageZoom(zoom);
        pump236();
        return ml->activeGraph();
    };
    Graph *from = graph(1.6);
    ArrowMarker arrow;
    arrow.setStartPoint(2, 30);
    arrow.setEndPoint(4, 50);
    QPen pen(QColor(200, 0, 0), 1.5, Qt::CustomDashLine, Qt::SquareCap, Qt::RoundJoin);
    pen.setDashPattern({ 5, 2, 1, 2 });
    pen.setCosmetic(false);
    arrow.setLinePen(pen);
    from->addArrow(&arrow);
    QImage img(60, 40, QImage::Format_ARGB32);
    img.fill(Qt::blue);
    ImageMarker *im = from->addImage(img);
    im->setRect(100, 80, 96, 64);
    Legend text(from->plotWidget());
    text.setText(QStringLiteral("note"));
    text.setOrigin(QPoint(160, 200));
    const long textId = from->insertTextMarker(&text);

    for (double zoom : { 1.0, 1.6, 2.5 }) {
        Graph *to = graph(zoom);
        const double k = zoom / 1.6;
        const QString what = QStringLiteral("236y: at %1: ").arg(zoom);
        const auto paste = [&](long key) {
            from->setSelectedMarker(key);
            const QList<long> keys = to->pasteCopiedMarkers(from->captureSelectedMarkers());
            check236(keys.size() == 1, what + QStringLiteral("nothing pasted"));
            return keys.value(0, -1);
        };
        const auto closeTo = [](const QPoint &a, const QPointF &b) {
            return qAbs(a.x() - b.x()) <= 1.01 && qAbs(a.y() - b.y()) <= 1.01;
        };
        ArrowMarker *a = from->arrow(from->lineMarkerKeys().first());
        ArrowMarker *b = to->arrow(paste(from->lineMarkerKeys().first()));
        const QPoint d0 = a->endPoint() - a->startPoint(), d1 = b->endPoint() - b->startPoint();
        check236(closeTo(d1, QPointF(d0) * k), what + QStringLiteral("arrow of %1 x %2 px became %3 x %4 px")
                                                           .arg(d0.x()).arg(d0.y()).arg(d1.x()).arg(d1.y()));
        check236(closeTo(b->startPoint(), QPointF(a->startPoint()) * k + QPointF(15, 15)),
                 what + QStringLiteral("the arrow is at another place"));
        check236(b->linePen() == a->linePen(), what + QStringLiteral("the line of the arrow changed"));

        ImageMarker *c = from->imageMarker(from->imageMarkerKeys().first());
        ImageMarker *d = to->imageMarker(paste(from->imageMarkerKeys().first()));
        const QSize s0 = c->rect().size(), s1 = d->rect().size();
        check236(closeTo(QPoint(s1.width(), s1.height()), QPointF(s0.width(), s0.height()) * k),
                 what + QStringLiteral("image of %1 x %2 px became %3 x %4 px")
                                .arg(s0.width()).arg(s0.height()).arg(s1.width()).arg(s1.height()));

        Legend *e = from->textMarker(textId);
        Legend *f = to->textMarker(paste(textId));
        check236(closeTo(f->rect().topLeft(), QPointF(e->rect().topLeft()) * k + QPointF(15, 15)),
                 what + QStringLiteral("the text is at another place"));

        // "Copy format" of an arrow
        to->addArrow(&arrow);
        ArrowMarker *plain = to->arrow(to->lineMarkerKeys().last());
        plain->setLinePen(QPen(Qt::black, 1.0));
        Graph::GraphSelection sel;
        sel.kind = Graph::GraphSelection::ArrowAnnotation;
        sel.primaryId = from->lineMarkerKeys().first();
        FormatPainter *painter = FormatPainter::instance();
        check236(painter->pickUp(from, sel), what + QStringLiteral("no arrow format"));
        sel.primaryId = to->lineMarkerKeys().last();
        check236(painter->applyTo(to, sel), what + QStringLiteral("the arrow format does not fit"));
        check236(plain->linePen() == a->linePen(), what + QStringLiteral("the pasted arrow format differs"));
    }
}

// 236z: OK in the geometry dialog, with nothing changed, gives back the geometry it was opened
// with, also outside the page and larger than 2000 px.
void imageGeometry236(ApplicationWindow *w)
{
    for (const QRect &r : { QRect(20, 30, 200, 100), QRect(-120, -45, 300, 90), QRect(-5000, 6000, 5200, 2600) }) {
        ImageDialog d(w);
        QRect got;
        QObject::connect(&d, &ImageDialog::setGeometry,
                         [&](int x, int y, int width, int height) { got = QRect(x, y, width, height); });
        d.setOrigin(r.topLeft());
        d.setSize(r.size());
        QMetaObject::invokeMethod(&d, "accept");
        check236(got == r, QStringLiteral("236z: %1 %2, %3 x %4 became %5 %6, %7 x %8")
                                   .arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height())
                                   .arg(got.x()).arg(got.y()).arg(got.width()).arg(got.height()));
    }
    ImageDialog d(w);
    d.setOrigin(QPoint(10, 10));
    d.setSize(QSize(100, 100));
    int negative = 0;
    for (QSpinBox *b : d.findChildren<QSpinBox *>())
        negative += b->minimum() < 0;
    check236(negative == 2, QStringLiteral("236z: a negative position cannot be typed"));

    // The fields of the inspector do not change an image that is larger than their usual range.
    Table *t = table236(w, { { 1, 2, 3, 4 } });
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
    Graph *g = ml->activeGraph();
    QImage img(60, 40, QImage::Format_ARGB32);
    img.fill(Qt::blue);
    ImageMarker *im = g->addImage(img);
    im->setRect(-2500, -2600, 6000, 5000);
    Graph::GraphSelection sel;
    sel.kind = Graph::GraphSelection::ImageAnnotation;
    sel.primaryId = g->imageMarkerKeys().first();
    g->setCurrentSelection(sel, false);
    GraphInspectorDock *dock = dock236(w, ml, GraphInspectorDock::PageTabLegend);
    QVector<QSpinBox *> boxes;
    for (QSpinBox *b : dock->findChildren<QSpinBox *>())
        if (b->suffix() == QLatin1String(" px") && b->isVisible())
            boxes << b;
    const QRect before = im->rect();
    check236(boxes.size() == 4, QStringLiteral("236z: %1 fields for the image").arg(boxes.size()));
    if (boxes.size() == 4) {
        boxes.at(0)->setValue(boxes.at(0)->value() + 7);
        pump236();
        const QRect after = im->rect();
        check236(after == before.translated(7, 0),
                 QStringLiteral("236z: inspector, X + 7: %1 %2, %3 x %4 became %5 %6, %7 x %8")
                         .arg(before.x()).arg(before.y()).arg(before.width()).arg(before.height())
                         .arg(after.x()).arg(after.y()).arg(after.width()).arg(after.height()));
    }
}

// 236aa: the fill of a curve keeps its share of the opacity, whatever is typed on the way.
void opacityKeepsFill236(ApplicationWindow *w)
{
    Table *t = table236(w, { { 1, 2, 3, 4 } });
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
    Graph *g = ml->activeGraph();
    QwtPlotCurve *c = g->curve(0);
    c->setPen(QPen(QColor(200, 0, 0), 2.0));
    c->setBrush(QBrush(QColor(200, 0, 0, 65)));
    Graph::GraphSelection sel;
    sel.kind = Graph::GraphSelection::Curve;
    sel.primaryId = 0;
    g->setCurrentSelection(sel, false);
    GraphInspectorDock *dock = dock236(w, ml, GraphInspectorDock::PageTabCurve);
    QSpinBox *box = field236<QSpinBox>(dock, "InspectorCurveOpacity");
    if (!box)
        return;
    const auto typed = [&](const QString &digits) {
        QLineEdit *ed = box->findChild<QLineEdit *>();
        const int steps = ml->undoStack()->count();
        ed->selectAll();
        for (const QChar &ch : digits) {
            QKeyEvent press(QEvent::KeyPress, Qt::Key_0 + ch.digitValue(), Qt::NoModifier, QString(ch));
            QApplication::sendEvent(box, &press);
            pump236(10);
        }
        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"));
        QApplication::sendEvent(box, &enter);
        pump236();
        check236(ml->undoStack()->count() <= steps + 1, QStringLiteral("236aa: more than one step"));
    };
    const auto check = [&](const QString &what, int line, int fill) {
        const QwtPlotCurve *now = g->curve(0);
        check236(now->pen().color().alpha() == line && now->brush().color().alpha() == fill,
                 QStringLiteral("236aa: %1: line %2, fill %3").arg(what)
                         .arg(now->pen().color().alpha()).arg(now->brush().color().alpha()));
    };
    typed(QStringLiteral("50"));
    check(QStringLiteral("50"), 127, 32);
    typed(QStringLiteral("100"));
    check(QStringLiteral("50, 100"), 255, 65);
    typed(QStringLiteral("0"));
    check(QStringLiteral("0"), 0, 0);
    typed(QStringLiteral("100"));
    check(QStringLiteral("0, 100"), 255, 65);
    for (int v : { 5, 1, 0, 1, 5, 100 }) // the arrows of the box
        box->setValue(v);
    check(QStringLiteral("steps to 0 and back"), 255, 65);
    // A fill changed in between is the new one.
    typed(QStringLiteral("50"));
    g->curve(0)->setBrush(QBrush(QColor(200, 0, 0, 128)));
    typed(QStringLiteral("100"));
    check(QStringLiteral("another fill at 50"), 255, 255);
}

// 236ab: the texts of the boxes to tick on the Curve page fit into the panel as it opens.
void curvePageTexts236(ApplicationWindow *w)
{
    Table *t = table236(w, { { 1, 2, 3, 4 } });
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::LineSymbols);
    Graph::GraphSelection sel;
    sel.kind = Graph::GraphSelection::Curve;
    sel.primaryId = 0;
    ml->activeGraph()->setCurrentSelection(sel, false);
    GraphInspectorDock *dock = dock236(w, ml, GraphInspectorDock::PageTabCurve);
    // as the program shows it: below the object manager, which is narrower
    const bool managerMode = dock->isOriginProObjectManagerMode();
    dock->setOriginProObjectManagerMode(true);
    dock->switchToInspectorPage(GraphInspectorDock::PageTabCurve);
    pump236();
    // the part of the box inside all the widgets around it
    const auto shown = [](QWidget *b) {
        QRect r = b->rect();
        for (QWidget *p = b->parentWidget(); p && !p->isWindow(); p = p->parentWidget()) {
            const QPoint at = b->mapTo(p, QPoint(0, 0));
            const QRect seen = r.translated(at) & p->rect().adjusted(0, -100000, 0, 100000);
            r = seen.translated(-at);
        }
        return r.width();
    };
    int seen = 0;
    for (QCheckBox *b : dock->findChildren<QCheckBox *>()) {
        if (!b->isVisible() || b->text().isEmpty())
            continue;
        ++seen;
        check236(qMin(b->width(), shown(b)) >= b->sizeHint().width(),
                 QStringLiteral("236ab: '%1' needs %2 px and has %3").arg(b->text())
                         .arg(b->sizeHint().width()).arg(shown(b)));
    }
    check236(seen > 0, QStringLiteral("236ab: no boxes"));
    dock->setOriginProObjectManagerMode(managerMode);
}

// 236ac: names given to an axis do not come back after another source of the labels was chosen.
void oldNamesGone236(ApplicationWindow *w)
{
    Table *words = w->newTable(w->generateUniqueName(QStringLiteral("Words236")), 3, 2);
    words->setColumnType(0, SciDAVis::ColumnMode::Text);
    words->setText(0, 0, QStringLiteral("one"));
    words->setText(1, 0, QStringLiteral("two"));
    words->setText(2, 0, QStringLiteral("three"));
    const int x = QwtPlot::xBottom;
    enum { Column, Numeric, Header, Inspector, Cases };
    for (int bars : { 0, 1 }) {
        for (int c = 0; c < Cases; ++c) {
            Table *t = table236(w, { { 5, 6, 7 } });
            MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, bars ? Graph::VerticalBars : Graph::Line);
            Graph *g = ml->activeGraph();
            g->setCategoryLabels(x, { QStringLiteral("asRolled"), QStringLiteral("T6"), QStringLiteral("T7") });
            Plot *p = g->plotWidget();
            const auto show = [&](Graph::AxisType type, const QString &info, Table *source) {
                g->showAxis(x, type, info, source, true, p->getMajorTicksType()[x], p->getMinorTicksType()[x],
                            true, g->axisColor(x), p->axisLabelFormat(x), p->axisLabelPrecision(x),
                            g->labelsRotation(x), 0, QString(), g->axisNumbersColor(x));
            };
            const auto shown = [&](Graph *of) {
                QStringList l;
                for (int i = 1; i <= 3; ++i)
                    l << label236(of, x, i);
                return l.join(QLatin1Char('|'));
            };
            const QString before = ml->captureUndoSnapshot();
            if (c == Column)
                show(Graph::AxisType::Txt, words->colName(0), words);
            else if (c == Numeric)
                show(Graph::AxisType::Numeric, QString(), nullptr);
            else if (c == Header)
                show(Graph::AxisType::ColHeader, words->name(), words);
            else {
                GraphInspectorDock *dock = dock236(w, ml, GraphInspectorDock::PageTabAxis);
                selectAxis236(dock, x);
                for (QComboBox *cb : dock->findChildren<QComboBox *>()) {
                    const int at = cb->findData(words->colName(0));
                    if (at >= 0 && cb->findData(QStringLiteral("__custom__")) >= 0) {
                        cb->setCurrentIndex(at);
                        emit cb->activated(at);
                    }
                }
            }
            pump236();
            const QString chosen = shown(ml->activeGraph());
            const QString what = QStringLiteral("236ac: bars %1, case %2: ").arg(bars).arg(c);
            check236(!chosen.contains(QLatin1String("T6")), what + QStringLiteral("the names stay: ") + chosen);
            if (c != Inspector)
                ml->pushUndoSnapshot(QStringLiteral("labels"), before);
            ml->undoStack()->undo();
            pump236();
            g = ml->activeGraph();
            check236(shown(g).contains(QLatin1String("T6")), what + QStringLiteral("Undo: ") + shown(g));
            ml->undoStack()->redo();
            pump236();
            g = ml->activeGraph();
            check236(shown(g) == chosen, what + QStringLiteral("%1 is %2 after Undo and Redo").arg(chosen, shown(g)));
        }
    }
}

} // namespace

int runSuite236ReviewInspector(ApplicationWindow *mw)
{
    g236Failures = 0;
    if (!mw)
        return 1;

    for (const QString &lang : { QStringLiteral("en"), QStringLiteral("ja") }) {
        auto *w = new ApplicationWindow();
        w->applyUserSettings();
        w->switchToLanguage(lang);
        w->resize(1280, 900);
        w->show();
        pump236();
        engineering236(w);
        dateFormat236(w);
        exactRange236(w);
        allPanelsOne236(w);
        surfaceDialog236(w);
        customZ236(w);
        typedRange236(w);
        adjacentError236(w);
        specialTicksPage236(w);
        axisSweep236(w);
        openedInPlace236(w, lang);
        columnWidths236(w, lang == QLatin1String("en")); // no texts of the language in these two
        if (lang == QLatin1String("ja"))
            same3D236(w);
        dialogAxis236(w);
        dialogTicks236(w);
        dialogBins236(w);
        dialogPie236(w);
        stackedLegend236(w);
        ticksThereAndBack236(w);
        logBreak236(w);
        pastedAxisColour236(w);
        titlesOfHiddenSheets236(w);
        if (lang == QLatin1String("en")) { // no texts of the language in these two
            pageZoom236(w);
            pasteAtOtherZoom236(w);
        }
        imageGeometry236(w);
        opacityKeepsFill236(w);
        curvePageTexts236(w);
        oldNamesGone236(w);
        w->savedProject();
        w->setOleEmbeddedMode(true);
        delete w;
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }

    journalPageAndFonts236();

    if (g236Failures == 0)
        std::cout << "[PASS] Suite 236 passed.\n";
    return g236Failures == 0 ? 0 : 1;
}
