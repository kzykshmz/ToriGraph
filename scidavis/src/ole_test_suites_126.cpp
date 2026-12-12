#include "ole_test_common.h"
#include "FitDialog.h"
#include "Note.h"
#include "PolynomialFit.h"
#include "future/core/Project.h"

#include <QElapsedTimer>
#include <QUndoCommand>
#include <QUndoStack>

#include <iostream>

// Suite 126: deleting a graph or a note can be undone (A-1), and so can "Delete Fit Curves" in
// the fit dialog (A-2). Only the user's deletions are kept: windows the program closes are not.
// 126g-i (R4E-01): curves held for a table or column removal come back into a graph deleted after
// it and restored by Undo (one and two layers, Redo and Undo again).

namespace {
int failures126 = 0;
#define CHECK126(condition, message)                                                               \
    do {                                                                                          \
        if (!(condition)) {                                                                       \
            std::cerr << "[FAIL] 126: " << message << " (line " << __LINE__ << ")\n";             \
            ++failures126;                                                                         \
        }                                                                                         \
    } while (0)

void pump126(int ms = 60)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
}

MultiLayer *graph126(ApplicationWindow *window, const QString &name)
{
    Table *table = window->newTable(name, 6, 2);
    if (!table)
        return nullptr;
    for (int row = 0; row < 6; ++row) {
        table->setCell(row, 0, row);
        table->setCell(row, 1, 2.0 * row + 1.0);
    }
    return window->multilayerPlot(table, QStringList() << name + QStringLiteral("_2"),
                                  Graph::LineSymbols);
}

MultiLayer *graphNamed126(ApplicationWindow *window, const QString &name)
{
    return qobject_cast<MultiLayer *>(window->window(name));
}

//! A step of the user's in a graph's own history (content does not matter here).
class Mark126 final : public QUndoCommand
{
public:
    explicit Mark126(int *counter) : QUndoCommand(QStringLiteral("mark126")), d_counter(counter) { }
    void undo() override { --*d_counter; }
    void redo() override { ++*d_counter; }

private:
    int *d_counter;
};

//! Deletes \a w as the user does from the menu (Ctrl+W), with no question asked.
void userDelete126(ApplicationWindow *window, MyWidget *w)
{
    window->activateSubWindow(w);
    pump126();
    window->closeActiveWindow();
    pump126();
}

//! What a layer shows: its curves (title, colour, error bars) and its legend text.
struct LayerState126
{
    QStringList curves; //!< "title|type|colour" of each curve, in order
    QString legend;
    bool operator==(const LayerState126 &o) const
    {
        return curves == o.curves && legend == o.legend;
    }
};

QList<LayerState126> layerStates126(MultiLayer *ml)
{
    QList<LayerState126> out;
    if (!ml)
        return out;
    for (QWidget *w : ml->graphPtrs()) {
        auto *g = qobject_cast<Graph *>(w);
        if (!g)
            continue;
        LayerState126 s;
        for (int i = 0; i < g->curves(); ++i) {
            QwtPlotCurve *c = g->curve(i);
            s.curves << QStringLiteral("%1|%2|%3")
                                .arg(c ? c->title().text() : QStringLiteral("?"))
                                .arg(g->curveType(i))
                                .arg(c ? c->pen().color().name() : QString());
        }
        s.legend = g->legendText();
        out << s;
    }
    return out;
}

int curveCount126(MultiLayer *ml)
{
    int n = 0;
    for (const LayerState126 &s : layerStates126(ml))
        n += s.curves.size();
    return n;
}

std::string describe126(const QList<LayerState126> &states)
{
    QStringList parts;
    for (const LayerState126 &s : states)
        parts << QStringLiteral("[%1 / legend %2]").arg(s.curves.join(QStringLiteral(", ")),
                                                        QString(s.legend).replace('\n', ' '));
    return parts.join(QStringLiteral(" ")).toStdString();
}

//! A table (X, Y, Y error) and a graph of Y with error bars in a colour of its own; with
//! \a twoLayers, a second layer plots the error column as a scatter.
MultiLayer *errorGraph126(ApplicationWindow *window, const QString &name, bool twoLayers,
                          Table **tableOut)
{
    Table *t = window->newTable(name, 6, 3);
    if (tableOut)
        *tableOut = t;
    if (!t)
        return nullptr;
    t->setColPlotDesignation(2, SciDAVis::yErr);
    for (int row = 0; row < 6; ++row) {
        t->setCell(row, 0, row);
        t->setCell(row, 1, 2.0 * row + 1.0);
        t->setCell(row, 2, 0.25 + 0.05 * row);
    }
    MultiLayer *ml = window->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    if (!g)
        return ml;
    g->addErrorBars(t->colName(1), t, t->colName(2), QwtErrorPlotCurve::Vertical, 1, 8,
                    QColor(20, 120, 40));
    if (QwtPlotCurve *c = g->curve(0)) {
        QPen pen = c->pen();
        pen.setColor(QColor(200, 30, 40));
        c->setPen(pen);
    }
    if (twoLayers) {
        if (Graph *g2 = ml->addLayer()) {
            g2->insertCurve(t, t->colName(2), Graph::Scatter);
            if (QwtPlotCurve *c = g2->curve(0)) {
                QPen pen = c->pen();
                pen.setColor(QColor(30, 40, 210));
                c->setPen(pen);
            }
            g2->newLegend();
        }
    }
    pump126();
    return ml;
}

//! Undo / Redo as the user does it with a worksheet active (worksheets walk the project
//! history; a restored graph starts a history of its own).
void undoFrom126(ApplicationWindow *window, MyWidget *active, bool redo = false)
{
    if (active) {
        window->activateSubWindow(active);
        pump126();
    }
    if (redo)
        window->redo();
    else
        window->undo();
    pump126();
}
} // namespace

int runSuite126UndoWindowDeletion(ApplicationWindow *)
{
    std::cout << "[INFO] Running Suite 126: undo of graph / note deletion and fit-curve cleanup...\n";
    failures126 = 0;
    const QVariant previousInteractive = qApp->property("torigraph_noninteractive");
    const bool previousQuit = QApplication::quitOnLastWindowClosed();
    qApp->setProperty("torigraph_noninteractive", true);
    QApplication::setQuitOnLastWindowClosed(false);

    auto *window = new ApplicationWindow();
    window->applyUserSettings();
    window->confirmCloseTable = false;
    window->confirmClosePlot2D = false;
    window->confirmCloseFolder = false;
    window->confirmCloseNotes = false;
    window->resize(1200, 800);
    window->show();
    pump126();
    QUndoStack *projectStack = window->project() ? window->project()->undoStack() : nullptr;
    CHECK126(projectStack, "project undo stack missing");

    MultiLayer *victim = graph126(window, QStringLiteral("Del126"));
    MultiLayer *front = graph126(window, QStringLiteral("Front126"));
    CHECK126(victim && front && victim->activeGraph() && front->activeGraph(),
             "test graphs missing");
    if (victim && front && projectStack) {
        const QString victimName = victim->name(); // the graph's name, not its table's
        victim->setWindowLabel(QStringLiteral("label 126"));
        victim->setCaptionPolicy(MyWidget::Both);
        const int curves = victim->activeGraph()->curves();
        const QString title = victim->activeGraph()->saveTitle();
        int frontMarks = 0;
        front->undoStack()->push(new Mark126(&frontMarks)); // an edit made before the deletion

        // 126a: Ctrl+W deletes the graph; Ctrl+Z brings it back even though another graph
        // (with its own history) is active.
        CHECK126(graphNamed126(window, victimName) == victim, "graph lookup by name failed");
        userDelete126(window, victim);
        CHECK126(!graphNamed126(window, victimName), "graph was not deleted");
        window->activateSubWindow(front);
        pump126();
        QAction *undoAction = window->findChild<QAction *>(QStringLiteral("actionUndo"));
        CHECK126(undoAction && undoAction->isEnabled(),
                 "Undo must be offered right after a deletion");
        window->undo();
        pump126();
        MultiLayer *back = graphNamed126(window, victimName);
        CHECK126(back, "Undo did not restore the deleted graph");
        CHECK126(frontMarks == 1, "Undo reverted the active graph's edit instead of the deletion");
        if (back && back->activeGraph()) {
            CHECK126(back->activeGraph()->curves() == curves, "restored graph lost its curves");
            CHECK126(back->activeGraph()->saveTitle() == title, "restored graph lost its title");
            CHECK126(back->windowLabel() == QLatin1String("label 126")
                             && back->captionPolicy() == MyWidget::Both,
                     "restored graph lost its label");
        }

        // 126b: Redo deletes it again, Undo restores it again.
        window->redo();
        pump126();
        CHECK126(!graphNamed126(window, victimName), "Redo did not delete the graph again");
        window->undo();
        pump126();
        CHECK126(graphNamed126(window, victimName), "second Undo did not restore the graph");

        // 126c: a newer edit of another graph comes first; the deletion is undone after it.
        back = graphNamed126(window, victimName);
        if (back) {
            userDelete126(window, back);
            window->activateSubWindow(front);
            pump126();
            front->undoStack()->push(new Mark126(&frontMarks));
            CHECK126(frontMarks == 2, "test mark not applied");
            window->undo();
            pump126();
            CHECK126(frontMarks == 1, "Undo skipped the newer edit of the active graph");
            CHECK126(!graphNamed126(window, victimName),
                     "Undo restored the deletion before the newer edit");
            Table *source = window->table(QStringLiteral("Del126"));
            if (source) {
                window->activateSubWindow(source); // worksheets walk the project history
                pump126();
                window->undo();
                pump126();
            }
            CHECK126(graphNamed126(window, victimName),
                     "the deletion could not be undone from a worksheet");
        }

        // 126d: a window the program closes is not kept for Undo.
        MultiLayer *temp = graph126(window, QStringLiteral("Temp126"));
        CHECK126(temp, "temporary graph missing");
        if (temp) {
            const QString tempName = temp->name();
            const int before = projectStack->count();
            temp->askOnCloseEvent(false);
            window->closeWindow(temp);
            pump126();
            CHECK126(!graphNamed126(window, tempName), "program close did not close the graph");
            CHECK126(projectStack->count() == before,
                     "a window closed by the program added an Undo step");
        }
    }

    // 126e: notes come back with their text.
    if (Note *note = window->newNote(QStringLiteral("Note126"))) {
        note->setText(QStringLiteral("keep this 126"));
        userDelete126(window, note);
        CHECK126(!window->window(QStringLiteral("Note126")), "note was not deleted");
        window->undo();
        pump126();
        auto *restored = qobject_cast<Note *>(window->window(QStringLiteral("Note126")));
        CHECK126(restored && restored->text() == QLatin1String("keep this 126"),
                 "Undo did not restore the note and its text");
    } else {
        CHECK126(false, "note missing");
    }

    // 126f (A-2): "Delete Fit Curves" can be undone.
    MultiLayer *fitPage = graph126(window, QStringLiteral("Fit126"));
    Graph *fitGraph = fitPage ? fitPage->activeGraph() : nullptr;
    CHECK126(fitGraph, "fit graph missing");
    if (fitPage && fitGraph) {
        const int dataCurves = fitGraph->curves();
        LinearFit fit(window, fitGraph, fitGraph->curvesList().value(0));
        fit.fit();
        pump126();
        const int withFit = fitGraph->curves();
        CHECK126(!fitGraph->fitCurvesList().isEmpty() && withFit > dataCurves,
                 "the linear fit added no fit curve");
        {
            FitDialog dialog(window);
            dialog.setGraph(fitGraph);
            dialog.deleteFitCurves();
            pump126();
        }
        CHECK126(fitGraph->curves() == dataCurves && fitGraph->fitCurvesList().isEmpty(),
                 "Delete Fit Curves left fit curves");
        window->activateSubWindow(fitPage);
        pump126();
        window->undo();
        pump126();
        Graph *after = fitPage->activeGraph();
        CHECK126(after && after->curves() == withFit, "Undo did not bring the fit curves back");
    }

    // 126g-i (R4E-01): curves held for the Undo of a table or column removal come back into
    // a graph deleted after that removal and restored by Undo (the restored graph is a new
    // window: the held curves used to look for the old one and were dropped).
    Table *aux = window->newTable(QStringLiteral("Aux126"), 3, 2);
    CHECK126(aux, "auxiliary table missing");

    // 126g: table deleted, then the graph; Undo x2, then Redo x2 and Undo x2 again.
    {
        Table *t = nullptr;
        MultiLayer *g = errorGraph126(window, QStringLiteral("TblG126"), false, &t);
        CHECK126(g && t && curveCount126(g) == 2, "126g: graph with error bars missing");
        if (g && t && aux) {
            const QString gName = g->name();
            const QString tName = t->name();
            const QList<LayerState126> before = layerStates126(g);
            userDelete126(window, t);
            CHECK126(!window->table(tName) && curveCount126(g) == 0,
                     "126g: deleting the table left curves in the graph: "
                             << describe126(layerStates126(g)));
            userDelete126(window, g);
            CHECK126(!graphNamed126(window, gName), "126g: graph was not deleted");
            for (int round = 0; round < 2; ++round) {
                undoFrom126(window, aux); // the graph
                MultiLayer *back = graphNamed126(window, gName);
                CHECK126(back, "126g: Undo did not restore the graph (round " << round << ")");
                undoFrom126(window, aux); // the table
                back = graphNamed126(window, gName);
                CHECK126(window->table(tName),
                         "126g: Undo did not restore the table (round " << round << ")");
                const QList<LayerState126> after = layerStates126(back);
                CHECK126(back && after == before,
                         "126g: curves after Undo x2 (round "
                                 << round << "): " << describe126(after)
                                 << " expected " << describe126(before));
                if (round == 0) {
                    undoFrom126(window, aux, true); // the table goes again
                    CHECK126(!window->table(tName),
                             "126g: Redo did not delete the table again");
                    back = graphNamed126(window, gName);
                    CHECK126(back && curveCount126(back) == 0,
                             "126g: Redo of the table removal left curves: "
                                     << describe126(layerStates126(back)));
                    undoFrom126(window, aux, true); // the graph goes again
                    CHECK126(!graphNamed126(window, gName),
                             "126g: Redo did not delete the graph again");
                }
            }
        }
    }

    // 126h: a column deleted, then the graph; Undo x2.
    {
        Table *t = nullptr;
        MultiLayer *g = errorGraph126(window, QStringLiteral("ColG126"), false, &t);
        CHECK126(g && t && curveCount126(g) == 2, "126h: graph with error bars missing");
        if (g && t && t->d_future_table && aux) {
            const QString gName = g->name();
            const QList<LayerState126> before = layerStates126(g);
            window->activateSubWindow(t);
            pump126();
            t->d_future_table->removeColumns(1, 1); // Y: its curve and its error bars go
            pump126();
            CHECK126(t->numCols() == 2 && curveCount126(g) == 0,
                     "126h: removing the column left curves: " << describe126(layerStates126(g)));
            userDelete126(window, g);
            CHECK126(!graphNamed126(window, gName), "126h: graph was not deleted");
            undoFrom126(window, t); // the graph
            MultiLayer *back = graphNamed126(window, gName);
            CHECK126(back, "126h: Undo did not restore the graph");
            undoFrom126(window, t); // the column
            CHECK126(t->numCols() == 3, "126h: Undo did not restore the column");
            back = graphNamed126(window, gName);
            const QList<LayerState126> after = layerStates126(back);
            CHECK126(back && after == before,
                     "126h: curves after Undo x2: " << describe126(after) << " expected "
                                                    << describe126(before));

            // the error column alone: the error bars go, their curve stays; they hang on it
            // again in the restored graph (found by its key)
            if (back) {
                window->activateSubWindow(t);
                pump126();
                t->d_future_table->removeColumns(2, 1);
                pump126();
                CHECK126(curveCount126(back) == 1,
                         "126h: removing the error column left " << curveCount126(back)
                                                                 << " curves (expected 1)");
                userDelete126(window, back);
                CHECK126(!graphNamed126(window, gName), "126h: graph was not deleted again");
                undoFrom126(window, t); // the graph
                undoFrom126(window, t); // the error column
                MultiLayer *again = graphNamed126(window, gName);
                const QList<LayerState126> errAfter = layerStates126(again);
                CHECK126(t->numCols() == 3 && again && errAfter == before,
                         "126h: error bars after Undo x2: " << describe126(errAfter)
                                                            << " expected " << describe126(before));
                Graph *ag = again ? again->activeGraph() : nullptr;
                auto *er = (ag && ag->curves() == 2)
                        ? dynamic_cast<QwtErrorPlotCurve *>(ag->curve(1))
                        : nullptr;
                CHECK126(er && er->masterCurve() == dynamic_cast<DataCurve *>(ag->curve(0)),
                         "126h: restored error bars do not hang on their curve");
            }
        }
    }

    // 126i: a graph with two layers: table deleted, then the graph; Undo x2.
    {
        Table *t = nullptr;
        MultiLayer *g = errorGraph126(window, QStringLiteral("TwoG126"), true, &t);
        CHECK126(g && t && g->layers() == 2 && curveCount126(g) == 3,
                 "126i: two-layer graph missing: " << describe126(layerStates126(g)));
        if (g && t && aux && g->layers() == 2) {
            const QString gName = g->name();
            const QString tName = t->name();
            const QList<LayerState126> before = layerStates126(g);
            userDelete126(window, t);
            CHECK126(curveCount126(g) == 0, "126i: deleting the table left curves");
            userDelete126(window, g);
            undoFrom126(window, aux); // the graph
            undoFrom126(window, aux); // the table
            MultiLayer *back = graphNamed126(window, gName);
            CHECK126(window->table(tName), "126i: Undo did not restore the table");
            const QList<LayerState126> after = layerStates126(back);
            CHECK126(back && after == before,
                     "126i: curves after Undo x2: " << describe126(after) << " expected "
                                                    << describe126(before));
        }
    }

    qApp->setProperty("torigraph_noninteractive", true);
    window->savedProject();
    window->setOleEmbeddedMode(true);
    delete window;
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    qApp->setProperty("torigraph_noninteractive", previousInteractive);
    QApplication::setQuitOnLastWindowClosed(previousQuit);
    if (failures126 == 0)
        std::cout << "[PASS] Suite 126 undo of window deletion passed\n";
    return failures126 == 0 ? 0 : 1;
}
