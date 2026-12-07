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
