#include "ole_test_common.h"

#include <QElapsedTimer>
#include <QKeyEvent>
#include <QPointer>
#include <QScrollArea>
#include <QSpinBox>
#include <QTreeWidget>
#include <QUndoStack>

#include <iostream>

// =============================================================================
// Suite 141: "Plot details" (PlotDialog) Cancel keeps the edits made elsewhere
// (docs/ToriGraph_GUI使いやすさ監査_2026-12-07.md, rank 1)
//   The dialog is modeless: while it is open the same graph can be edited in the inspector, the
//   right-click menu, the mini toolbar or on the canvas. Cancel used to put the graph's Undo
//   stack back to where it was when the dialog opened, so those edits were lost too.
//   141a an Undo step made elsewhere, then a dialog edit, then Cancel: only the dialog edit goes
//   141b the same with the window's close button
//   141c the same with Esc
//   141d Cancel without a dialog edit keeps an edit made elsewhere
//   141e Undo made elsewhere while the dialog is open is not redone by Cancel
//   141f Apply, an edit elsewhere, another dialog edit, Cancel: the applied edit and the edit
//        made elsewhere stay, the last dialog edit goes
// =============================================================================
namespace {

int g141Failures = 0;

#define CHECK141(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")" << std::endl;            \
            ++g141Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractiveGuard141
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    QString prevPreset;
    NonInteractiveGuard141()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed()),
          prevPreset(MultiLayer::newGraphStylePresetId())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard141()
    {
        MultiLayer::setNewGraphStylePresetId(prevPreset);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

void pump141(int n = 6)
{
    for (int i = 0; i < n; ++i)
        QApplication::processEvents();
}

//! Runs the event loop for \a ms (the dialog applies an edit 200 ms after it is made).
void wait141(int ms)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
        QCoreApplication::sendPostedEvents();
    }
}

QPointer<PlotDialog> openDialog141(ApplicationWindow *w, MultiLayer *ml)
{
    PlotDialog *pd = new PlotDialog(true, w);
    pd->setAttribute(Qt::WA_DeleteOnClose);
    pd->setMultiLayer(ml);
    pd->show();
    pump141();
    return pd;
}

//! Selects the curve \a index of the first layer in the dialog's tree.
bool selectCurveItem141(PlotDialog *pd, int index)
{
    QTreeWidget *tree = pd ? pd->findChild<QTreeWidget *>() : nullptr;
    QTreeWidgetItem *page = tree ? tree->topLevelItem(0) : nullptr;
    QTreeWidgetItem *layer = page && page->childCount() > 0 ? page->child(0) : nullptr;
    if (!layer || index >= layer->childCount())
        return false;
    layer->setExpanded(true);
    tree->setCurrentItem(layer->child(index));
    pump141();
    return tree->currentItem() == layer->child(index);
}

//! The symbol size box of the Symbol page (showing \a size).
QSpinBox *symbolSizeBox141(PlotDialog *pd, int size)
{
    QWidget *symPage =
            pd ? pd->findChild<QWidget *>(QStringLiteral("PlotDialogSymbolPage")) : nullptr;
    for (QSpinBox *sb : symPage ? symPage->findChildren<QSpinBox *>() : QList<QSpinBox *>()) {
        if (sb->maximum() >= 50 && sb->suffix().isEmpty() && sb->value() == size)
            return sb;
    }
    return nullptr;
}

//! A dialog edit: curve 0's symbol size becomes \a newSize (shown at once by the dialog).
bool dialogEditSymbolSize141(PlotDialog *pd, int oldSize, int newSize)
{
    if (!selectCurveItem141(pd, 0))
        return false;
    QSpinBox *sb = symbolSizeBox141(pd, oldSize);
    if (!sb)
        return false;
    sb->setValue(newSize);
    wait141(450);
    return true;
}

//! An edit made elsewhere, as the inspector / mini toolbar make it: one snapshot Undo step.
void externalColour141(MultiLayer *ml, int curveIndex, const QColor &c)
{
    Graph *g = ml ? ml->activeGraph() : nullptr;
    QwtPlotCurve *cv = g ? g->curve(curveIndex) : nullptr;
    if (!cv)
        return;
    const QString before = ml->captureUndoSnapshot();
    QPen p = cv->pen();
    p.setColor(c);
    cv->setPen(p);
    g->replot();
    ml->pushUndoSnapshot(QStringLiteral("External colour 141"), before);
    emit ml->modifiedPlot();
    pump141();
}

QRgb colour141(MultiLayer *ml, int curveIndex)
{
    Graph *g = ml ? ml->activeGraph() : nullptr;
    QwtPlotCurve *cv = g ? g->curve(curveIndex) : nullptr;
    return cv ? cv->pen().color().rgb() : 0;
}

int symbolSize141(MultiLayer *ml, int curveIndex)
{
    Graph *g = ml ? ml->activeGraph() : nullptr;
    QwtPlotCurve *cv = g ? g->curve(curveIndex) : nullptr;
    return cv ? cv->symbol().size().width() : -1;
}

std::string rgbStr141(QRgb c)
{
    return QColor(c).name().toStdString();
}

} // namespace

int runSuite141PlotDialogCancelKeepsOutsideEdits(ApplicationWindow *)
{
    std::cout << "[INFO] Running Suite 141: Plot details Cancel keeps edits made elsewhere...\n";
    g141Failures = 0;
    NonInteractiveGuard141 guard;

    ApplicationWindow *w = new ApplicationWindow();
    w->applyUserSettings();
    w->confirmClosePlot2D = false;
    w->confirmCloseTable = false;
    MultiLayer::setNewGraphStylePresetId(QString());
    w->resize(1280, 860);
    w->show();
    pump141();

    Table *t = w->newTable(QStringLiteral("Cancel141"), 8, 3);
    CHECK141(t != nullptr, "141: table");
    MultiLayer *ml = nullptr;
    if (t) {
        for (int r = 0; r < 8; ++r) {
            t->setCell(r, 0, r * 1.0);
            t->setCell(r, 1, 1.0 + r * 0.5);
            t->setCell(r, 2, 3.0 - r * 0.25);
        }
        ml = w->multilayerPlot(t,
                               QStringList() << QStringLiteral("Cancel141_2")
                                             << QStringLiteral("Cancel141_3"),
                               Graph::LineSymbols);
    }
    Graph *g = ml ? ml->activeGraph() : nullptr;
    QUndoStack *st = ml ? ml->undoStack() : nullptr;
    CHECK141(g && g->curves() >= 2 && st, "141: graph with two curves");
    if (!g || g->curves() < 2 || !st) {
        w->savedProject();
        w->setOleEmbeddedMode(true);
        delete w;
        return 1;
    }
    pump141();
    const int size0 = symbolSize141(ml, 0);

    // The three ways to cancel (141a Cancel button, 141b close button, 141c Esc).
    enum CancelWay { ByCancel, ByClose, ByEsc };
    const struct
    {
        CancelWay way;
        const char *tag;
        QColor colour;
    } ways[] = { { ByCancel, "141a", QColor(220, 20, 30) },
                 { ByClose, "141b", QColor(20, 160, 40) },
                 { ByEsc, "141c", QColor(130, 30, 200) } };
    for (const auto &c : ways) {
        QPointer<PlotDialog> pd = openDialog141(w, ml);
        CHECK141(pd, c.tag << ": dialog");
        if (!pd)
            continue;
        externalColour141(ml, 1, c.colour);
        const int idxOutside = st->index();
        CHECK141(colour141(ml, 1) == c.colour.rgb(), c.tag << ": the edit elsewhere");
        CHECK141(dialogEditSymbolSize141(pd, size0, size0 + 6), c.tag << ": dialog edit");
        CHECK141(symbolSize141(ml, 0) == size0 + 6,
                 c.tag << ": dialog edit not shown: " << symbolSize141(ml, 0));
        if (c.way == ByCancel) {
            pd->reject();
        } else if (c.way == ByClose) {
            pd->close();
        } else {
            QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
            QApplication::sendEvent(pd.data(), &esc);
        }
        pump141();
        CHECK141(!pd || !pd->isVisible(), c.tag << ": the dialog stayed open");
        CHECK141(colour141(ml, 1) == c.colour.rgb(),
                 c.tag << ": Cancel undid the edit made elsewhere: curve 2 is "
                       << rgbStr141(colour141(ml, 1)) << " (want " << rgbStr141(c.colour.rgb())
                       << ")");
        CHECK141(symbolSize141(ml, 0) == size0,
                 c.tag << ": Cancel kept the dialog edit: " << symbolSize141(ml, 0) << " (want "
                       << size0 << ")");
        CHECK141(st->index() == idxOutside,
                 c.tag << ": Undo index " << st->index() << " (want " << idxOutside << ")");
        if (pd)
            delete pd.data();
        pump141();
    }

    // 141d: Cancel without a dialog edit keeps an edit made elsewhere.
    {
        QPointer<PlotDialog> pd = openDialog141(w, ml);
        const QColor c(10, 90, 210);
        externalColour141(ml, 0, c);
        const int idxOutside = st->index();
        if (pd)
            pd->reject();
        pump141();
        CHECK141(colour141(ml, 0) == c.rgb(),
                 "141d: Cancel undid the edit made elsewhere: " << rgbStr141(colour141(ml, 0)));
        CHECK141(st->index() == idxOutside, "141d: Undo index " << st->index());
        if (pd)
            delete pd.data();
        pump141();
    }

    // 141e: Undo made elsewhere while the dialog is open stays undone after Cancel.
    {
        const QRgb before = colour141(ml, 1);
        externalColour141(ml, 1, QColor(240, 160, 0));
        QPointer<PlotDialog> pd = openDialog141(w, ml);
        st->undo(); // Ctrl+Z in the main window
        pump141();
        CHECK141(colour141(ml, 1) == before, "141e: Undo elsewhere");
        const int idxUndone = st->index();
        if (pd)
            pd->reject();
        pump141();
        CHECK141(colour141(ml, 1) == before,
                 "141e: Cancel redid the step undone elsewhere: " << rgbStr141(colour141(ml, 1)));
        CHECK141(st->index() == idxUndone,
                 "141e: Undo index " << st->index() << " (want " << idxUndone << ")");
        if (pd)
            delete pd.data();
        pump141();
    }

    // 141f: Apply, edit elsewhere, dialog edit, Cancel.
    {
        QPointer<PlotDialog> pd = openDialog141(w, ml);
        CHECK141(dialogEditSymbolSize141(pd, size0, size0 + 3), "141f: first dialog edit");
        bool applied = false;
        const bool invoked = pd && QMetaObject::invokeMethod(pd.data(), "acceptParams",
                                                             Qt::DirectConnection,
                                                             Q_RETURN_ARG(bool, applied));
        pump141();
        CHECK141(invoked && applied, "141f: Apply");
        const QColor c(0, 150, 150);
        externalColour141(ml, 1, c);
        CHECK141(dialogEditSymbolSize141(pd, size0 + 3, size0 + 9), "141f: second dialog edit");
        CHECK141(symbolSize141(ml, 0) == size0 + 9, "141f: second dialog edit not shown");
        if (pd)
            pd->reject();
        pump141();
        CHECK141(symbolSize141(ml, 0) == size0 + 3,
                 "141f: symbol size after Cancel " << symbolSize141(ml, 0) << " (want "
                                                  << size0 + 3 << ")");
        CHECK141(colour141(ml, 1) == c.rgb(),
                 "141f: Cancel undid the edit made elsewhere: " << rgbStr141(colour141(ml, 1)));
        if (pd)
            delete pd.data();
        pump141();
    }

    ml->askOnCloseEvent(false);
    ml->close();
    pump141(3);
    w->savedProject();
    w->setOleEmbeddedMode(true);
    delete w;
    pump141();

    if (g141Failures == 0)
        std::cout << "[PASS] Suite 141 Plot details Cancel keeps edits made elsewhere passed\n";
    return g141Failures == 0 ? 0 : 1;
}
