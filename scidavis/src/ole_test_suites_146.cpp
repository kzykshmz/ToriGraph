#include "ole_test_common.h"
#include "GraphInspectorDock.h"
#include "QwtErrorPlotCurve.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QPushButton>
#include <QSpinBox>
#include <QUndoStack>

#include <cmath>
#include <iostream>

// =============================================================================
// Suite 146: inspector edits that reach every target
//   146a "Edit all curves together": hollow symbols, symbol edge and fill colours follow all
//        curves, one Undo step (audit item 28)
//   146b error-bar width and cap follow the error bars of every curve edited together (item 28)
//   146c the legend / note typeface box changes only the legend's (or note's) typeface, keeps
//        size and bold and the plot frame, one Undo step (audit item 26)
// =============================================================================

namespace {
int failures146 = 0;
#define CHECK146(condition, message)                                                               \
    do {                                                                                          \
        if (!(condition)) {                                                                       \
            std::cerr << "[FAIL] 146: " << message << " (line " << __LINE__ << ")\n";             \
            ++failures146;                                                                         \
        }                                                                                         \
    } while (0)

void pump146(int ms = 80)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms)
        QApplication::processEvents(QEventLoop::AllEvents, 20);
}

Table *table146(ApplicationWindow *w, const QString &name)
{
    Table *t = w->newTable(name, 6, 5);
    if (!t)
        return nullptr;
    for (int r = 0; r < 6; ++r) {
        t->setCell(r, 0, r);
        t->setCell(r, 1, r * r);
        t->setCell(r, 2, 2.0 * r + 3.0);
        t->setCell(r, 3, 0.5);
        t->setCell(r, 4, 30.0 - r);
    }
    return t;
}

MultiLayer *graph146(ApplicationWindow *w, Table *t)
{
    if (!t)
        return nullptr;
    const QStringList names = { t->name() + QStringLiteral("_2"), t->name() + QStringLiteral("_3"),
                                t->name() + QStringLiteral("_5") };
    MultiLayer *ml = w->multilayerPlot(t, names, Graph::LineSymbols);
    if (ml) {
        w->activateSubWindow(ml);
        ml->show();
        pump146();
    }
    return ml;
}

QVector<int> dataCurves146(Graph *g)
{
    QVector<int> out;
    for (int k = 0; g && k < g->curves(); ++k)
        if (g->curve(k) && g->curveType(k) != Graph::ErrorBars)
            out.append(k);
    return out;
}

QVector<QwtErrorPlotCurve *> errorBars146(Graph *g)
{
    QVector<QwtErrorPlotCurve *> out;
    for (int k = 0; g && k < g->curves(); ++k)
        if (auto *er = dynamic_cast<QwtErrorPlotCurve *>(g->curve(k)))
            out.append(er);
    return out;
}

// Picks curve 0 on the curve page and ticks "Edit all curves together".
bool editAll146(GraphInspectorDock *dock, MultiLayer *ml, QCheckBox *applyAll)
{
    Graph *g = ml->activeGraph();
    dock->setTargetMultiLayer(ml, true);
    dock->switchToInspectorPage(GraphInspectorDock::PageTabCurve);
    g->setCurrentSelection({ Graph::GraphSelection::Curve, 0, -1 });
    pump146();
    if (!applyAll->isChecked())
        applyAll->click();
    pump146();
    return applyAll->isChecked();
}

bool sameRect146(const QRect &a, const QRect &b)
{
    return std::abs(a.x() - b.x()) <= 1 && std::abs(a.y() - b.y()) <= 1
            && std::abs(a.width() - b.width()) <= 1 && std::abs(a.height() - b.height()) <= 1;
}
} // namespace

int runSuite146InspectorEditsReachEveryTarget(ApplicationWindow *)
{
    std::cout << "[INFO] Running Suite 146: inspector edits reach every target...\n";
    failures146 = 0;
    const QVariant previousInteractive = qApp->property("torigraph_noninteractive");
    const bool previousQuit = QApplication::quitOnLastWindowClosed();
    qApp->setProperty("torigraph_noninteractive", true);
    QApplication::setQuitOnLastWindowClosed(false);

    auto *window = new ApplicationWindow();
    window->applyUserSettings();
    window->confirmCloseTable = false;
    window->confirmClosePlot2D = false;
    window->confirmCloseFolder = false;
    window->resize(1280, 900);
    window->show();
    GraphInspectorDock *dock = window->graphInspectorDock();
    CHECK146(dock, "inspector missing");
    if (dock) {
        dock->setCollapsedRail(false);
        dock->show();
    }
    auto *applyAll = dock ? dock->findChild<QCheckBox *>(QStringLiteral("InspectorCurveApplyAll"))
                          : nullptr;
    CHECK146(applyAll, "edit-all box missing");

    const QColor red(200, 30, 30);
    const QColor green(20, 150, 60);
    const QColor blue(20, 60, 220);

    // ---- 146a: hollow, edge and fill colours for all curves (item 28) -------------------------
    if (dock && applyAll) {
        Table *t = table146(window, QStringLiteral("Sym146"));
        MultiLayer *ml = graph146(window, t);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK146(g && dataCurves146(g).size() == 3, "146a: three-curve graph missing");
        if (ml) { // the curve page is built when first shown
            dock->setTargetMultiLayer(ml, true);
            dock->switchToInspectorPage(GraphInspectorDock::PageTabCurve);
            pump146();
        }
        auto *hollow = dock->findChild<QCheckBox *>(QStringLiteral("InspectorCurveSymbolHollow"));
        QPushButton *edge = nullptr;
        QPushButton *fill = nullptr;
        for (QPushButton *b : dock->findChildren<QPushButton *>()) {
            const QString role = b->property("tgInspectorRole").toString();
            if (role == QLatin1String("SymbolEdgeColor"))
                edge = b;
            else if (role == QLatin1String("SymbolFillColor"))
                fill = b;
        }
        CHECK146(hollow && edge && fill, "146a: symbol fields missing");
        if (g && dataCurves146(g).size() == 3 && hollow && edge && fill) {
            const QColor cols[3] = { red, green, blue };
            for (int k = 0; k < 3; ++k) {
                QwtPlotCurve *c = g->curve(k);
                c->setPen(QPen(cols[k], 1.5));
                c->setSymbol(QwtSymbol(QwtSymbol::Ellipse, QBrush(cols[k]), QPen(cols[k], 1.0),
                                       QSize(9, 9)));
            }
            CHECK146(editAll146(dock, ml, applyAll), "146a: could not tick edit-all");
            CHECK146(hollow->isEnabled() && edge->isEnabled() && fill->isEnabled(),
                     "146a: hollow / edge / fill must be usable while editing all curves");

            // Hollow on: all three, one Undo step back to filled.
            int undo0 = ml->undoStack()->index();
            if (!hollow->isChecked())
                hollow->click();
            pump146();
            g = ml->activeGraph();
            for (int k = 0; k < 3; ++k)
                CHECK146(Graph::isSymbolWhiteHollow(g->curve(k)->symbol()),
                         "146a: curve " << k + 1 << " not hollow");
            CHECK146(ml->undoStack()->index() == undo0 + 1, "146a: hollow must be one Undo step");
            ml->undoStack()->undo();
            pump146(150);
            g = ml->activeGraph();
            for (int k = 0; k < 3 && g && g->curve(k); ++k)
                CHECK146(!Graph::isSymbolWhiteHollow(g->curve(k)->symbol())
                                 && g->curve(k)->symbol().brush().color() == cols[k],
                         "146a: Undo did not bring curve " << k + 1 << " back to filled");

            // Edge colour: the picker opens on curve 1's colour (unchanged in a test run) and the
            // colour goes to every curve.
            CHECK146(editAll146(dock, ml, applyAll), "146a: edit-all lost after Undo");
            undo0 = ml->undoStack()->index();
            edge->click();
            pump146();
            g = ml->activeGraph();
            for (int k = 0; k < 3; ++k)
                CHECK146(g->curve(k)->symbol().pen().color() == red,
                         "146a: symbol edge colour did not reach curve " << k + 1);
            CHECK146(ml->undoStack()->index() == undo0 + 1, "146a: edge colour must be one Undo step");
            ml->undoStack()->undo();
            pump146(150);
            g = ml->activeGraph();
            CHECK146(g && g->curve(2)->symbol().pen().color() == blue,
                     "146a: Undo did not restore the edge colour");

            CHECK146(editAll146(dock, ml, applyAll), "146a: edit-all lost after Undo (2)");
            undo0 = ml->undoStack()->index();
            fill->click();
            pump146();
            g = ml->activeGraph();
            for (int k = 0; k < 3; ++k)
                CHECK146(g->curve(k)->symbol().brush().color() == red,
                         "146a: symbol fill colour did not reach curve " << k + 1);
            CHECK146(ml->undoStack()->index() == undo0 + 1, "146a: fill colour must be one Undo step");
            ml->undoStack()->undo();
            pump146(150);
            g = ml->activeGraph();
            CHECK146(g && g->curve(1)->symbol().brush().color() == green,
                     "146a: Undo did not restore the fill colour");
        }
        if (applyAll->isChecked())
            applyAll->click();
    }

    // ---- 146b: error bars of every curve edited together (item 28) ----------------------------
    if (dock && applyAll) {
        Table *t = table146(window, QStringLiteral("Err146"));
        MultiLayer *ml = graph146(window, t);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        bool eb = g != nullptr;
        for (const char *col : { "_2", "_3", "_5" })
            eb = eb
                    && g->addErrorBars(t->name() + QLatin1String(col), t,
                                       t->name() + QStringLiteral("_4"));
        CHECK146(eb && errorBars146(g).size() == 3, "146b: three sets of error bars missing");
        auto *width = dock->findChild<QDoubleSpinBox *>(QStringLiteral("InspectorErrorBarWidth"));
        auto *cap = dock->findChild<QSpinBox *>(QStringLiteral("InspectorErrorBarCap"));
        CHECK146(width && cap, "146b: error-bar fields missing");
        if (eb && errorBars146(g).size() == 3 && width && cap) {
            CHECK146(editAll146(dock, ml, applyAll), "146b: could not tick edit-all");
            CHECK146(width->isVisibleTo(dock) && width->isEnabled(),
                     "146b: error-bar fields not shown while editing all curves");
            const double w0 = errorBars146(g).first()->widthF();
            const double w = (std::fabs(w0 - 3.5) < 0.01) ? 2.5 : 3.5;
            int undo0 = ml->undoStack()->index();
            width->setValue(w);
            pump146();
            g = ml->activeGraph();
            for (QwtErrorPlotCurve *er : errorBars146(g))
                CHECK146(std::fabs(er->widthF() - w) < 0.01,
                         "146b: error-bar width did not reach every curve (" << er->widthF()
                                                                             << ")");
            CHECK146(ml->undoStack()->index() == undo0 + 1, "146b: width must be one Undo step");
            ml->undoStack()->undo();
            pump146(150);
            g = ml->activeGraph();
            for (QwtErrorPlotCurve *er : errorBars146(g))
                CHECK146(std::fabs(er->widthF() - w0) < 0.01, "146b: Undo did not restore widths");

            CHECK146(editAll146(dock, ml, applyAll), "146b: edit-all lost after Undo");
            const int c0 = errorBars146(g).first()->capLength();
            const int c = (c0 == 14) ? 12 : 14;
            undo0 = ml->undoStack()->index();
            cap->setValue(c);
            pump146();
            g = ml->activeGraph();
            for (QwtErrorPlotCurve *er : errorBars146(g))
                CHECK146(er->capLength() == c, "146b: cap did not reach every curve");
            CHECK146(ml->undoStack()->index() == undo0 + 1, "146b: cap must be one Undo step");
            ml->undoStack()->undo();
            pump146(150);
        }
        if (applyAll->isChecked())
            applyAll->click();
    }

    // ---- 146c: legend / note typeface (item 26) -----------------------------------------------
    if (dock) {
        Table *t = table146(window, QStringLiteral("Leg146"));
        MultiLayer *ml = graph146(window, t);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        if (g && !g->legend())
            g->newLegend();
        CHECK146(g && g->legend(), "146c: legend missing");
        auto *family = dock->findChild<QComboBox *>(QStringLiteral("InspectorLegendFontFamily"));
        CHECK146(family, "146c: legend typeface box missing");
        if (g && g->legend() && family) {
            QFont lf(QStringLiteral("Arial"));
            lf.setPointSizeF(13.0);
            lf.setBold(true);
            g->legend()->setFont(lf);
            QFont axisFont = g->axisTitleFont(QwtPlot::xBottom);
            axisFont.setFamily(QStringLiteral("Arial"));
            g->setAxisTitleFont(QwtPlot::xBottom, axisFont);
            g->replot();
            g->setCurrentSelection(Graph::GraphSelection());
            dock->setTargetMultiLayer(ml, true);
            dock->switchToInspectorPage(GraphInspectorDock::PageTabLegend);
            pump146(150);
            CHECK146(family->isEnabled(), "146c: legend typeface box disabled");
            CHECK146(family->currentData().toString() == QLatin1String("Arial"),
                     "146c: box does not show the legend's typeface");
            const int tnr = family->findData(QStringLiteral("Times New Roman"));
            CHECK146(tnr >= 0, "146c: Times New Roman not offered");
            const QRect frameBefore = MultiLayer::layerFrameRect(g);
            const QRect canvasBefore = g->plotWidget()->canvas()->geometry();
            const int undo0 = ml->undoStack()->index();
            family->setCurrentIndex(tnr);
            emit family->activated(tnr);
            pump146(250);
            g = ml->activeGraph();
            Legend *leg = g ? g->legend() : nullptr;
            CHECK146(leg && leg->font().family() == QLatin1String("Times New Roman"),
                     "146c: legend typeface not changed");
            CHECK146(leg && std::fabs(leg->font().pointSizeF() - 13.0) < 0.01 && leg->font().bold(),
                     "146c: legend size / bold must stay");
            CHECK146(g && g->axisTitleFont(QwtPlot::xBottom).family() == QLatin1String("Arial"),
                     "146c: the legend typeface must not change the axis titles");
            CHECK146(g && sameRect146(MultiLayer::layerFrameRect(g), frameBefore)
                             && sameRect146(g->plotWidget()->canvas()->geometry(), canvasBefore),
                     "146c: the legend typeface moved the plot frame");
            CHECK146(ml->undoStack()->index() == undo0 + 1, "146c: typeface must be one Undo step");
            ml->undoStack()->undo();
            pump146(150);
            g = ml->activeGraph();
            CHECK146(g && g->legend() && g->legend()->font().family() == QLatin1String("Arial"),
                     "146c: Undo did not restore the legend typeface");

            // A text label picked: the same box changes that label only.
            Legend proto(g->plotWidget());
            proto.setText(QStringLiteral("Note146"));
            QFont nf(QStringLiteral("Arial"));
            nf.setPointSizeF(11.0);
            proto.setFont(nf);
            const long key = g->insertTextMarker(&proto);
            g->setCurrentSelection(
                    Graph::GraphSelection { Graph::GraphSelection::TextAnnotation, int(key), -1 });
            dock->setTargetMultiLayer(ml, true);
            dock->switchToInspectorPage(GraphInspectorDock::PageTabLegend);
            pump146(150);
            CHECK146(family->isEnabled(), "146c: typeface box disabled for a text label");
            const int yu = family->findData(QStringLiteral("Times New Roman"));
            family->setCurrentIndex(yu);
            emit family->activated(yu);
            pump146(250);
            g = ml->activeGraph();
            Legend *note = g ? g->textMarker(key) : nullptr;
            CHECK146(note && note->font().family() == QLatin1String("Times New Roman")
                             && std::fabs(note->font().pointSizeF() - 11.0) < 0.01,
                     "146c: the text label's typeface did not change");
            CHECK146(g && g->legend() && g->legend()->font().family() == QLatin1String("Arial"),
                     "146c: a text label's typeface must leave the legend alone");
        }
    }

    window->savedProject();
    window->setOleEmbeddedMode(true);
    delete window;
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    qApp->setProperty("torigraph_noninteractive", previousInteractive);
    QApplication::setQuitOnLastWindowClosed(previousQuit);

    if (failures146 == 0)
        std::cout << "[PASS] Suite 146 inspector edits reach every target passed\n";
    return failures146 == 0 ? 0 : 1;
}
