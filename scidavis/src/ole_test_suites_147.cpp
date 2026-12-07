#include "ole_test_common.h"
#include "AxesDialog.h"
#include "CanvasInlineTextEditor.h"
#include "ColorButton.h"
#include "GraphMiniToolbar.h"

#include <QComboBox>
#include <QElapsedTimer>
#include <QGroupBox>
#include <QListWidget>
#include <QPointer>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QUndoStack>

#include <functional>
#include <iostream>

// =============================================================================
// Suite 147: the details of an axis title open the same dialog from every entry point
// (docs/ToriGraph_GUI使いやすさ監査_2026-12-07.md, 順位 27)
//   147a the mini toolbar's Details..., the inline editor's Details... and the axis title's
//        Properties... (right-click / double-click signal) all open the Axes dialog on its Axis
//        page with that axis selected (the last two used to open a one-title TextDialog)
//   147b the Axes dialog has the title colour and alignment the TextDialog had: a change is
//        applied to that axis only and one Undo takes it back; an untouched Apply leaves an
//        unset title colour unset
//   147c "Apply Tick & Axis Style to All 4 Axes" takes the title colour and alignment along
//   147d the axis / tick-label colour picked before switching to another axis is applied
//   147e a canvas frame colour changed on its own is applied (ColorButton emits changed only)
//   147f changing only the tick-label colour leaves an unset axis title colour unset
// =============================================================================

namespace {

int g147Failures = 0;

#define CHECK147(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 147: " << msg << " (line " << __LINE__ << ")" << std::endl;       \
            ++g147Failures;                                                                        \
        }                                                                                          \
    } while (0)

void pump147(int ms = 60)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms)
        QApplication::processEvents(QEventLoop::AllEvents, 20);
}

struct Caught147
{
    bool seen = false;
    QString className;
    bool onAxisPage = false;
    int row = -1;
};

//! Runs \a trigger, catches the modal dialog it opens, notes what it is and rejects it.
Caught147 catchDialog147(const std::function<void()> &trigger)
{
    Caught147 r;
    QTimer poll;
    poll.setInterval(20);
    QObject::connect(&poll, &QTimer::timeout, [&]() {
        QWidget *m = QApplication::activeModalWidget();
        if (!m || r.seen)
            return;
        r.seen = true;
        r.className = QString::fromLatin1(m->metaObject()->className());
        auto *list = m->findChild<QListWidget *>(QStringLiteral("AxesDialogAxisTitlesList"));
        auto *tabs = m->findChild<QTabWidget *>();
        if (list) {
            r.row = list->currentRow();
            r.onAxisPage = tabs && tabs->currentWidget() && tabs->currentWidget()->isAncestorOf(list);
        }
        if (auto *d = qobject_cast<QDialog *>(m))
            d->reject();
        else
            m->close();
    });
    poll.start();
    qApp->setProperty("torigraph_noninteractive", QVariant());
    trigger();
    QElapsedTimer t;
    t.start();
    while (!r.seen && t.elapsed() < 5000)
        QApplication::processEvents(QEventLoop::AllEvents, 20);
    poll.stop();
    qApp->setProperty("torigraph_noninteractive", true);
    pump147();
    return r;
}

int rowOf147(int qwtAxis)
{
    switch (qwtAxis) {
    case QwtPlot::xBottom:
        return 0;
    case QwtPlot::yLeft:
        return 1;
    case QwtPlot::xTop:
        return 2;
    case QwtPlot::yRight:
        return 3;
    default:
        return -1;
    }
}

const char *axisName147(int qwtAxis)
{
    switch (qwtAxis) {
    case QwtPlot::xBottom:
        return "bottom";
    case QwtPlot::yLeft:
        return "left";
    case QwtPlot::xTop:
        return "top";
    case QwtPlot::yRight:
        return "right";
    default:
        return "?";
    }
}

void checkCaught147(const Caught147 &c, int qwtAxis, const char *entry)
{
    CHECK147(c.seen, "147a: " << entry << " (" << axisName147(qwtAxis) << ") opened no dialog");
    if (!c.seen)
        return;
    CHECK147(c.className == QLatin1String("AxesDialog"),
             "147a: " << entry << " (" << axisName147(qwtAxis) << ") opened "
                      << c.className.toStdString() << " instead of the Axes dialog");
    if (c.className != QLatin1String("AxesDialog"))
        return;
    CHECK147(c.onAxisPage, "147a: " << entry << " did not show the Axis page");
    CHECK147(c.row == rowOf147(qwtAxis), "147a: " << entry << " (" << axisName147(qwtAxis)
                                                  << ") selected row " << c.row);
}

int hAlign147(Graph *g, int qwtAxis)
{
    return g->axisTitleAlignment(qwtAxis) & Qt::AlignHorizontal_Mask;
}

//! Sets the title colour / alignment of \a qwtAxis in a new Axes dialog and applies it.
bool applyTitleStyle147(Graph *g, int qwtAxis, const QColor &c, int alignIndex, bool allAxes)
{
    AxesDialog dlg;
    dlg.setGraph(g);
    dlg.showAxesPage();
    dlg.setCurrentQwtAxis(qwtAxis);
    auto *color = dlg.findChild<ColorButton *>(QStringLiteral("AxesDialogAxisTitleColor"));
    auto *align = dlg.findChild<QComboBox *>(QStringLiteral("AxesDialogAxisTitleAlignment"));
    CHECK147(color && align, "147b: the Axis page has no title colour / alignment box");
    if (!color || !align)
        return false;
    CHECK147(align->count() == 3, "147b: alignment has " << align->count() << " items");
    if (c.isValid())
        color->setColor(c);
    if (alignIndex >= 0)
        align->setCurrentIndex(alignIndex);
    if (allAxes)
        dlg.applyTickAndAxisStyleToAllAxes();
    return dlg.updatePlot();
}

} // namespace

int runSuite147AxisTitleDetails(ApplicationWindow *)
{
    std::cout << "[INFO] Running Suite 147: axis title details...\n";
    g147Failures = 0;
    const QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    const bool prevQuit = QApplication::quitOnLastWindowClosed();
    const bool prevMini = GraphMiniToolbar::isMiniToolbarEnabled();
    QApplication::setQuitOnLastWindowClosed(false);
    qApp->setProperty("torigraph_noninteractive", true);

    // Safety net: never leave a modal dialog open.
    QTimer guardTimer;
    guardTimer.setInterval(6000);
    QObject::connect(&guardTimer, &QTimer::timeout, []() {
        if (auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
            d->reject();
    });
    guardTimer.start();

    auto *w = new ApplicationWindow();
    w->applyUserSettings();
    w->confirmCloseTable = false;
    w->confirmClosePlot2D = false;
    w->confirmCloseFolder = false;
    w->resize(1280, 900);
    w->show();
    pump147();

    Table *t = w->newTable(QStringLiteral("AxTitle147"), 6, 2);
    for (int r = 0; t && r < 6; ++r) {
        t->setCell(r, 0, r);
        t->setCell(r, 1, r * r);
    }
    MultiLayer *ml = t ? w->multilayerPlot(t, QStringList() << QStringLiteral("AxTitle147_2"),
                                           Graph::LineSymbols)
                       : nullptr;
    Graph *g = ml ? ml->activeGraph() : nullptr;
    CHECK147(g != nullptr, "test graph missing");
    if (ml && g) {
        w->activateSubWindow(ml);
        ml->show();
        pump147();
        const QList<int> axes = { QwtPlot::xBottom, QwtPlot::yLeft, QwtPlot::xTop,
                                  QwtPlot::yRight };

        // ---- 147a: every entry point ----------------------------------------------------------
        // Properties... in the axis title's right-click menu (and a double-click on a title
        // without the inline editor) emit these signals.
        for (int ax : axes) {
            const Caught147 c = catchDialog147([g, ax]() {
                if (ax == QwtPlot::xBottom)
                    emit g->xAxisTitleDblClicked();
                else if (ax == QwtPlot::yLeft)
                    emit g->yAxisTitleDblClicked();
                else if (ax == QwtPlot::xTop)
                    emit g->topAxisTitleDblClicked();
                else
                    emit g->rightAxisTitleDblClicked();
            });
            checkCaught147(c, ax, "Properties...");
        }

        // The inline editor's Details... button.
        for (int ax : { int(QwtPlot::yRight), int(QwtPlot::xBottom) }) {
            const Caught147 c = catchDialog147([g, ax]() {
                CanvasInlineTextEditor *ed =
                        CanvasInlineTextEditor::openForAxisTitle(g, ax, QRect(300, 300, 120, 20));
                QToolButton *details = nullptr;
                if (ed) {
                    const QString want =
                            QCoreApplication::translate("CanvasInlineTextEditor", "Details...");
                    for (QToolButton *b : ed->findChildren<QToolButton *>()) {
                        if (b->text() == want)
                            details = b;
                    }
                }
                CHECK147(details != nullptr, "147a: the inline editor has no Details... button");
                if (details)
                    details->click();
            });
            checkCaught147(c, ax, "inline editor Details...");
        }

        // The mini toolbar's Details... on an axis title.
        GraphMiniToolbar::setMiniToolbarEnabled(true);
        GraphMiniToolbar *bar = GraphMiniToolbar::instance();
        CHECK147(bar != nullptr, "147a: no mini toolbar");
        if (bar && g->plotWidget()) {
            for (int ax : { int(QwtPlot::yLeft), int(QwtPlot::xTop) }) {
                const Caught147 c = catchDialog147([bar, g, ax]() {
                    bar->popupForAxisTitle(g, ax,
                                           g->plotWidget()->canvas()->mapToGlobal(QPoint(40, 40)));
                    QMetaObject::invokeMethod(bar, "onPopupTimerTimeout", Qt::DirectConnection);
                    QMetaObject::invokeMethod(bar, "onOpenDetails", Qt::DirectConnection);
                });
                checkCaught147(c, ax, "mini toolbar Details...");
            }
            bar->cancelScheduledAndHide();
        }
        GraphMiniToolbar::setMiniToolbarEnabled(prevMini);

        // ---- 147b: title colour and alignment in the Axes dialog, one Undo --------------------
        g = ml->activeGraph();
        QUndoStack *us = ml->undoStack();
        CHECK147(us != nullptr, "147b: no undo stack");
        if (g && us) {
            const QColor leftBefore = g->axisTitleColor(QwtPlot::yLeft);
            const int leftAlignBefore = hAlign147(g, QwtPlot::yLeft);
            const QColor bottomBefore = g->axisTitleColor(QwtPlot::xBottom);
            const int bottomAlignBefore = hAlign147(g, QwtPlot::xBottom);
            const QColor red(200, 30, 40);
            const int idx0 = us->index();
            CHECK147(applyTitleStyle147(g, QwtPlot::yLeft, red, 1, false),
                     "147b: updatePlot failed");
            pump147();
            g = ml->activeGraph();
            CHECK147(g && g->axisTitleColor(QwtPlot::yLeft) == red,
                     "147b: the left title colour was not applied");
            CHECK147(g && hAlign147(g, QwtPlot::yLeft) == Qt::AlignLeft,
                     "147b: the left title alignment was not applied: "
                             << (g ? hAlign147(g, QwtPlot::yLeft) : -1));
            CHECK147(g && g->axisTitleColor(QwtPlot::xBottom) == bottomBefore
                             && hAlign147(g, QwtPlot::xBottom) == bottomAlignBefore,
                     "147b: the bottom title changed too");
            CHECK147(us->index() == idx0 + 1,
                     "147b: one Apply made " << (us->index() - idx0) << " undo steps");
            if (us->index() > idx0)
                us->undo();
            pump147();
            g = ml->activeGraph();
            CHECK147(g && g->axisTitleColor(QwtPlot::yLeft) == leftBefore
                             && hAlign147(g, QwtPlot::yLeft) == leftAlignBefore,
                     "147b: Undo did not put the left title colour / alignment back");

            // An untouched Apply on the Axis page keeps the top title as it was.
            if (g) {
                const QColor topBefore = g->axisTitleColor(QwtPlot::xTop);
                const int topFlagsBefore = g->axisTitleAlignment(QwtPlot::xTop);
                CHECK147(applyTitleStyle147(g, QwtPlot::xTop, QColor(), -1, false),
                         "147b: untouched updatePlot failed");
                pump147();
                g = ml->activeGraph();
                CHECK147(g && g->axisTitleColor(QwtPlot::xTop) == topBefore
                                 && g->axisTitleAlignment(QwtPlot::xTop) == topFlagsBefore,
                         "147b: an untouched Apply changed the top title colour / flags");
            }
        }

        // ---- 147c: Apply Tick & Axis Style to All 4 Axes -------------------------------------
        g = ml->activeGraph();
        if (g) {
            const QColor blue(20, 60, 200);
            CHECK147(applyTitleStyle147(g, QwtPlot::yLeft, blue, 2, true),
                     "147c: updatePlot failed");
            pump147();
            g = ml->activeGraph();
            for (int ax : axes) {
                CHECK147(g && g->axisTitleColor(ax) == blue,
                         "147c: the " << axisName147(ax) << " title colour was not applied");
                CHECK147(g && hAlign147(g, ax) == Qt::AlignRight,
                         "147c: the " << axisName147(ax) << " title alignment was not applied");
            }
        }
        // ---- 147d: the axis and tick-label colour buttons count as edits ----------------------
        // ColorButton picks its colour itself and only emits changed(QColor); a colour set there
        // must survive switching to another axis before Apply.
        g = ml->activeGraph();
        if (g) {
            const QColor green(10, 140, 60);
            const QColor purple(120, 30, 150);
            AxesDialog dlg;
            dlg.setGraph(g);
            dlg.showAxesPage();
            dlg.setCurrentQwtAxis(QwtPlot::yLeft);
            auto *axCol = dlg.findChild<ColorButton *>(QStringLiteral("AxesDialogAxisColor"));
            auto *numCol =
                    dlg.findChild<ColorButton *>(QStringLiteral("AxesDialogAxisNumbersColor"));
            CHECK147(axCol && numCol, "147d: no axis / tick-label colour button");
            if (axCol && numCol) {
                axCol->setColor(green);
                numCol->setColor(purple);
                dlg.setCurrentQwtAxis(QwtPlot::xBottom);
                pump147();
                CHECK147(dlg.updatePlot(), "147d: updatePlot failed");
                pump147();
                g = ml->activeGraph();
                CHECK147(g && g->axisColor(QwtPlot::yLeft) == green,
                         "147d: the left axis colour set before switching axes was lost");
                CHECK147(g && g->axisNumbersColor(QwtPlot::yLeft) == purple,
                         "147d: the left tick-label colour set before switching axes was lost");
            }
        }

        // ---- 147e: a new canvas frame colour on its own is applied ---------------------------
        g = ml->activeGraph();
        if (g) {
            const QColor orange(230, 120, 10);
            AxesDialog dlg;
            dlg.setGraph(g);
            dlg.showGeneralPage();
            auto *frCol =
                    dlg.findChild<ColorButton *>(QStringLiteral("AxesDialogCanvasFrameColor"));
            auto *framed = frCol ? qobject_cast<QGroupBox *>(frCol->parentWidget()) : nullptr;
            CHECK147(frCol && framed, "147e: no canvas frame colour button");
            if (frCol && framed) {
                if (!framed->isChecked()) {
                    framed->setChecked(true);
                    CHECK147(dlg.updatePlot(), "147e: updatePlot (frame on) failed");
                    pump147();
                }
                frCol->setColor(orange);
                CHECK147(dlg.updatePlot(), "147e: updatePlot failed");
                pump147();
                g = ml->activeGraph();
                CHECK147(g && g->canvasFrameColor() == orange,
                         "147e: a canvas frame colour changed on its own was not applied");
            }
        }

        // ---- 147f: changing only the tick-label colour leaves an unset title colour unset ------
        // (an unset title colour follows the tick-label colour; Apply must not pin the old one)
        g = ml->activeGraph();
        if (g) {
            g->setAxisTitleColor(QwtPlot::xBottom, QColor());
            if (!g->axisTitleColor(QwtPlot::xBottom).isValid()) {
                const QColor red(200, 20, 20);
                AxesDialog dlg;
                dlg.setGraph(g);
                dlg.showAxesPage();
                dlg.setCurrentQwtAxis(QwtPlot::xBottom);
                auto *numCol = dlg.findChild<ColorButton *>(
                        QStringLiteral("AxesDialogAxisNumbersColor"));
                CHECK147(numCol != nullptr, "147f: no tick-label colour button");
                if (numCol) {
                    numCol->setColor(red);
                    CHECK147(dlg.updatePlot(), "147f: updatePlot failed");
                    pump147();
                    g = ml->activeGraph();
                    CHECK147(g && g->axisNumbersColor(QwtPlot::xBottom) == red,
                             "147f: the tick-label colour was not applied");
                    CHECK147(g && !g->axisTitleColor(QwtPlot::xBottom).isValid(),
                             "147f: the unset bottom title colour was pinned to "
                                     << g->axisTitleColor(QwtPlot::xBottom)
                                                .name()
                                                .toStdString());
                }
            } else {
                std::cout << "[INFO] 147f skipped: the title colour cannot be unset\n";
            }
        }
    }

    guardTimer.stop();
    qApp->setProperty("torigraph_noninteractive", true);
    w->savedProject();
    w->setOleEmbeddedMode(true);
    delete w;
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
    QApplication::setQuitOnLastWindowClosed(prevQuit);

    if (g147Failures == 0)
        std::cout << "[PASS] Suite 147 axis title details\n";
    return g147Failures;
}
