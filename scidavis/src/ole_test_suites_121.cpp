#include "ole_test_common.h"
#include "Plot.h"

#include <qwt_plot_layout.h>

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QGuiApplication>
#include <QHeaderView>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <QUndoStack>

#include <algorithm>
#include <cmath>
#include <iostream>

// =============================================================================
// Suite 121: "Plot details" (PlotDialog) layer geometry and opening size
//   121a a graph made by hand (ISIJ 85 mm preset for new graphs), an empty new graph and a
//        plain pixel-page graph all have a square layer frame (the plot area the axes enclose),
//        also at the view zoom the window opens with (the zoom magnifies the frame exactly)
//   121b the Layer page shows the position and size of the frame, not of the whole layer
//        widget with its tick labels and axis titles
//   121c typing a frame size resizes the layer so that its frame has that size; the frame keeps
//        its top-left corner, the fonts keep their size, the page's layer canvas size follows,
//        and one Undo restores the previous frame
//   121d "Keep aspect ratio" works on the frame: the other side follows, the ratio follows
//        a lock, and the applied frame has the ratio
//   121e the frame size entered survives save -> reopen
//   121f the dialog opens large enough for the tree item names and the layer page (no
//        horizontal scroll bar in the tree, no scroll bars around the tab pages) and within
//        the screen
// =============================================================================
namespace {

int g121Failures = 0;

#define CHECK121(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")" << std::endl;            \
            ++g121Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractiveGuard121
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    QString prevPreset;
    NonInteractiveGuard121()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed()),
          prevPreset(MultiLayer::newGraphStylePresetId())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard121()
    {
        MultiLayer::setNewGraphStylePresetId(prevPreset);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

void pump121(int n = 6)
{
    for (int i = 0; i < n; ++i)
        QApplication::processEvents();
}

//! The layer frame (canvas rectangle) of \a g in the page's coordinates.
QRect frame121(Graph *g)
{
    if (!g || !g->plotWidget())
        return QRect();
    Plot *p = g->plotWidget();
    p->updateLayout();
    return p->plotLayout()->canvasRect().translated(g->pos() + p->pos());
}

std::string rectStr121(const QRect &r)
{
    return "(" + std::to_string(r.x()) + "," + std::to_string(r.y()) + " "
            + std::to_string(r.width()) + "x" + std::to_string(r.height()) + ")";
}

Table *makeTable121(ApplicationWindow *w, const QString &name, const QString &yName)
{
    Table *t = w->newTable(name, 12, 2);
    if (!t)
        return nullptr;
    t->column(0)->setName(QStringLiteral("Time"));
    t->column(1)->setName(yName);
    for (int r = 0; r < 12; ++r) {
        t->setCell(r, 0, r * 0.5);
        t->setCell(r, 1, 3.0 + std::sin(r * 0.7) * 2.0 + r * 0.1);
    }
    return t;
}

//! A graph made as by hand: interactive while created, with the ISIJ preset for new graphs.
MultiLayer *makeHandGraph121(ApplicationWindow *w, Table *t)
{
    MultiLayer::setNewGraphStylePresetId(QStringLiteral("isij_85mm"));
    qApp->setProperty("torigraph_noninteractive", QVariant());
    MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
    pump121();
    qApp->setProperty("torigraph_noninteractive", true);
    MultiLayer::setNewGraphStylePresetId(QString());
    return ml;
}

template<typename T>
T *child121(QWidget *root, const char *name)
{
    return root ? root->findChild<T *>(QString::fromLatin1(name)) : nullptr;
}

bool applyDialog121(PlotDialog *pd)
{
    bool ok = false;
    const bool invoked = QMetaObject::invokeMethod(pd, "acceptParams", Qt::DirectConnection,
                                                   Q_RETURN_ARG(bool, ok));
    pump121();
    return invoked && ok;
}

double axisPt121(Graph *g, int axis)
{
    const QFont f = g->axisFont(axis);
    return f.pointSizeF() > 0 ? f.pointSizeF() : double(f.pointSize());
}

void closeGraph121(MultiLayer *ml)
{
    if (!ml)
        return;
    ml->askOnCloseEvent(false);
    ml->close();
    pump121(3);
}

} // namespace

int runSuite121PlotDialogLayerFrameGeometry(ApplicationWindow * /*mw*/)
{
    g121Failures = 0;
    NonInteractiveGuard121 guard;

    ApplicationWindow *w = new ApplicationWindow();
    w->applyUserSettings();
    w->confirmClosePlot2D = false;
    w->confirmCloseTable = false;
    MultiLayer::setNewGraphStylePresetId(QString());
    w->resize(1280, 860);
    w->show();
    pump121();

    QTemporaryDir tmp;
    CHECK121(tmp.isValid(), "121: QTemporaryDir failed");

    Table *t = makeTable121(w, QStringLiteral("SimpleXYSample1"),
                            QStringLiteral("AbsorbedHydrogenConcentrationByThermalDesorption"));
    CHECK121(t != nullptr, "121: table");

    // =========================================================================
    // 121a: the frame of a new graph is square
    // =========================================================================
    MultiLayer *ml = t ? makeHandGraph121(w, t) : nullptr;
    Graph *g = ml ? ml->activeGraph() : nullptr;
    CHECK121(ml && g, "121a: graph made by hand");
    if (ml && g) {
        CHECK121(ml->pageUnit() == MultiLayer::UnitMm, "121a: the ISIJ preset was not applied");
        const QRect fr = frame121(g);
        std::cout << "[INFO] 121a ISIJ graph: layer " << rectStr121(g->geometry()) << " frame "
                  << rectStr121(fr) << " canvas size " << ml->layerCanvasSize().width() << "x"
                  << ml->layerCanvasSize().height() << " zoom " << ml->pageZoom() << "\n";
        // The view zoom magnifies the frame exactly (tick lengths and pen widths do not grow
        // with it, so scaling the whole layer rectangle bent a square frame: 375 x 365 at 160 %).
        {
            const QRect frZoomed = frame121(g);
            const double z = ml->pageZoom();
            ml->setPageZoom(1.0);
            pump121();
            const QRect fr100 = frame121(g);
            std::cout << "[INFO] 121a at 100 %: frame " << rectStr121(fr100) << "\n";
            CHECK121(fr100.width() > 50 && std::abs(fr100.width() - fr100.height()) <= 1,
                     "121a: the frame at 100 % is not square: " << rectStr121(fr100));
            ml->setPageZoom(1.75);
            pump121();
            const QRect fr175 = frame121(g);
            CHECK121(std::abs(fr175.width() - qRound(fr100.width() * 1.75)) <= 1
                             && std::abs(fr175.height() - qRound(fr100.height() * 1.75)) <= 1,
                     "121a: the frame at 175 % is not the 100 % frame magnified: "
                             << rectStr121(fr100) << " -> " << rectStr121(fr175));
            ml->setPageZoom(z);
            pump121();
            CHECK121(frame121(g) == frZoomed, "121a: zooming back changed the frame: "
                                                      << rectStr121(frZoomed) << " -> "
                                                      << rectStr121(frame121(g)));
        }
        CHECK121(fr.width() > 50 && std::abs(fr.width() - fr.height()) <= 1,
                 "121a: the frame of a new ISIJ graph is not square: " << rectStr121(fr));
        CHECK121(g->width() != fr.width() || g->height() != fr.height(),
                 "121a: the layer has no decorations outside the frame (test premise)");
    }
    {
        MultiLayer::setNewGraphStylePresetId(QStringLiteral("isij_85mm"));
        qApp->setProperty("torigraph_noninteractive", QVariant());
        MultiLayer *empty = w->newGraph(QStringLiteral("Empty121"));
        pump121();
        qApp->setProperty("torigraph_noninteractive", true);
        MultiLayer::setNewGraphStylePresetId(QString());
        Graph *eg = empty ? empty->activeGraph() : nullptr;
        CHECK121(eg != nullptr, "121a: empty new graph");
        if (eg) {
            const QRect fr = frame121(eg);
            std::cout << "[INFO] 121a empty graph: frame " << rectStr121(fr) << "\n";
            CHECK121(fr.width() > 50 && std::abs(fr.width() - fr.height()) <= 1,
                     "121a: the frame of an empty new graph is not square: " << rectStr121(fr));
        }
        closeGraph121(empty);

        MultiLayer *plain =
                w->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
        pump121();
        Graph *pg = plain ? plain->activeGraph() : nullptr;
        CHECK121(pg != nullptr, "121a: plain graph");
        if (pg) {
            const QRect fr = frame121(pg);
            std::cout << "[INFO] 121a plain graph: frame " << rectStr121(fr) << "\n";
            CHECK121(fr.width() > 50 && std::abs(fr.width() - fr.height()) <= 1,
                     "121a: the frame of a plain pixel-page graph is not square: "
                             << rectStr121(fr));
        }
        closeGraph121(plain);
    }

    // =========================================================================
    // 121f: the opening size (checked first, on the untouched graph)
    // =========================================================================
    QPointer<PlotDialog> pd;
    if (ml && g) {
        pd = new PlotDialog(true, w);
        pd->setAttribute(Qt::WA_DeleteOnClose);
        pd->setMultiLayer(ml);
        pd->show();
        pump121();

        QTreeWidget *tree = pd->findChild<QTreeWidget *>();
        QScrollArea *scroll = child121<QScrollArea>(pd, "PlotDialogContentScrollArea");
        QTabWidget *tabs = scroll ? qobject_cast<QTabWidget *>(scroll->widget()) : nullptr;
        CHECK121(tree && scroll && tabs, "121f: dialog widgets not found");
        if (tree)
            tree->expandAll();
        pump121(2);
        QScreen *scr = w->screen() ? w->screen() : QGuiApplication::primaryScreen();
        const QRect avail = scr ? scr->availableGeometry() : QRect();
        const QRect outer = pd->frameGeometry();
        std::cout << "[INFO] 121f dialog " << pd->width() << "x" << pd->height() << " (frame "
                  << rectStr121(outer) << ") on screen " << rectStr121(avail) << "\n";
        CHECK121(!avail.isValid()
                         || (pd->width() <= avail.width() && pd->height() <= avail.height()),
                 "121f: the dialog is larger than the screen: " << pd->width() << "x"
                                                                 << pd->height());
        // The sizes below are only promised when the screen can hold the whole tree next to the
        // tab pages at their minimum width. A fixed "1100 px wide" test failed on full HD
        // (1920x1032 work area), where tree (~1010 px) + tab pages (~850 px) + frame no longer fit.
        const int need = tree ? static_cast<QAbstractItemView *>(tree)->sizeHintForColumn(0) : 0;
        const int have = tree ? tree->viewport()->width() : 0;
        const int tabsMinW = tabs ? tabs->minimumSizeHint().width() : 0;
        // Everything around the two viewports (splitter handle, frames, margins, window frame).
        const int chromeW = (tree && scroll)
                ? std::max(0, outer.width() - have - scroll->viewport()->width())
                : 0;
        const int requiredW = need + tabsMinW + chromeW;
        const bool roomy = avail.isValid() && avail.height() >= 640
                && requiredW <= avail.width() - 24;
        std::cout << "[INFO] 121f width needed for tree + tab pages: " << requiredW
                  << " px (tree " << need << ", tab pages min " << tabsMinW << ", frame "
                  << chromeW << "); screen " << avail.width() << " px -> "
                  << (roomy ? "checked" : "skipped (screen too narrow)") << "\n";
        if (tree && tabs && scroll && roomy) {
            std::cout << "[INFO] 121f tree needs " << need << " px, viewport " << have
                      << " px; tab page hint " << tabs->sizeHint().width() << "x"
                      << tabs->sizeHint().height() << ", viewport "
                      << scroll->viewport()->width() << "x" << scroll->viewport()->height()
                      << "\n";
            CHECK121(need > 0 && have >= need,
                     "121f: the tree item names are cut (" << need << " px needed, " << have
                                                           << " px shown)");
            CHECK121(!tree->horizontalScrollBar()->isVisible(),
                     "121f: the tree needs a horizontal scroll bar on opening");
            CHECK121(tabs->tabText(tabs->currentIndex()) == QObject::tr("Layer")
                             || tabs->currentWidget() != nullptr,
                     "121f: no tab page shown");
            CHECK121(!scroll->horizontalScrollBar()->isVisible()
                             && !scroll->verticalScrollBar()->isVisible(),
                     "121f: the layer page does not fit (scroll bars around the tab pages)");
            CHECK121(scroll->viewport()->width() >= tabs->minimumSizeHint().width()
                             && scroll->viewport()->height() >= tabs->minimumSizeHint().height(),
                     "121f: the tab pages are squeezed below their minimum size");
            for (const char *name :
                 { "PlotDialogLayerFrameX", "PlotDialogLayerFrameWidth",
                   "PlotDialogLayerFrameHeight", "PlotDialogLayerAspectRatio" }) {
                QWidget *sb = child121<QWidget>(pd, name);
                CHECK121(sb && sb->isVisible() && sb->width() >= sb->minimumSizeHint().width(),
                         "121f: " << name << " is squeezed");
            }
        }
    }

    // =========================================================================
    // 121b: the Layer page shows the frame
    // =========================================================================
    QSpinBox *bx = child121<QSpinBox>(pd, "PlotDialogLayerFrameX");
    QSpinBox *by = child121<QSpinBox>(pd, "PlotDialogLayerFrameY");
    QSpinBox *bw = child121<QSpinBox>(pd, "PlotDialogLayerFrameWidth");
    QSpinBox *bh = child121<QSpinBox>(pd, "PlotDialogLayerFrameHeight");
    QCheckBox *keep = child121<QCheckBox>(pd, "PlotDialogLayerKeepAspect");
    QDoubleSpinBox *ratio = child121<QDoubleSpinBox>(pd, "PlotDialogLayerAspectRatio");
    CHECK121(bx && by && bw && bh && keep && ratio, "121b: frame controls not found");
    const bool haveControls = pd && g && bx && by && bw && bh && keep && ratio;
    QRect fr0;
    if (haveControls) {
        fr0 = frame121(g);
        CHECK121(bx->value() == fr0.x() && by->value() == fr0.y() && bw->value() == fr0.width()
                         && bh->value() == fr0.height(),
                 "121b: the dialog shows (" << bx->value() << "," << by->value() << " "
                                            << bw->value() << "x" << bh->value()
                                            << ") instead of the frame " << rectStr121(fr0));
        CHECK121(bw->value() != g->width() || bh->value() != g->height(),
                 "121b: the dialog still shows the whole layer widget size");
        CHECK121(keep->isChecked() && std::fabs(ratio->value() - 1.0) < 1e-6,
                 "121b: a new graph should keep a 1:1 frame (keep " << keep->isChecked()
                                                                    << ", ratio " << ratio->value()
                                                                    << ")");
    }

    // =========================================================================
    // 121c: typing a frame size
    // =========================================================================
    if (haveControls) {
        const double xPt = axisPt121(g, QwtPlot::xBottom);
        const double yPt = axisPt121(g, QwtPlot::yLeft);
        const int undo0 = ml->undoStack() ? ml->undoStack()->count() : -1;
        keep->setChecked(false);
        bw->setValue(300);
        bh->setValue(250);
        CHECK121(bw->value() == 300 && bh->value() == 250,
                 "121c: unlocked width / height were linked");
        CHECK121(applyDialog121(pd), "121c: Apply failed");
        const QRect fr = frame121(g);
        std::cout << "[INFO] 121c frame after Apply " << rectStr121(fr) << ", layer "
                  << rectStr121(g->geometry()) << "\n";
        CHECK121(fr.width() == 300 && fr.height() == 250,
                 "121c: the frame did not take the size entered: " << rectStr121(fr));
        CHECK121(fr.topLeft() == fr0.topLeft(),
                 "121c: the frame moved: " << rectStr121(fr0) << " -> " << rectStr121(fr));
        CHECK121(g->width() > fr.width() && g->height() > fr.height(),
                 "121c: the axis decorations are no longer outside the frame");
        CHECK121(std::fabs(axisPt121(g, QwtPlot::xBottom) - xPt) < 1e-6
                         && std::fabs(axisPt121(g, QwtPlot::yLeft) - yPt) < 1e-6,
                 "121c: the fonts were scaled with the frame");
        CHECK121(ml->layerCanvasSize() == QSize(300, 250),
                 "121c: the page's layer canvas size did not follow: "
                         << ml->layerCanvasSize().width() << "x"
                         << ml->layerCanvasSize().height());
        CHECK121(!ml->keepAspectRatio(), "121c: the aspect ratio stayed locked");
        CHECK121(ml->undoStack() && ml->undoStack()->count() == undo0 + 1,
                 "121c: Apply left " << (ml->undoStack() ? ml->undoStack()->count() : -1) - undo0
                                     << " undo steps instead of 1");
        if (ml->undoStack() && ml->undoStack()->canUndo()) {
            ml->undoStack()->undo();
            pump121();
            Graph *gu = ml->activeGraph();
            const QRect fu = frame121(gu);
            CHECK121(gu && fu.size() == fr0.size() && fu.topLeft() == fr0.topLeft(),
                     "121c: Undo did not restore the frame: " << rectStr121(fu) << " vs "
                                                              << rectStr121(fr0));
            CHECK121(ml->keepAspectRatio(), "121c: Undo did not restore the aspect lock");
            ml->undoStack()->redo();
            pump121();
            g = ml->activeGraph();
            CHECK121(g && frame121(g).size() == QSize(300, 250),
                     "121c: Redo did not bring the frame back: " << rectStr121(frame121(g)));
        }
    }

    // =========================================================================
    // 121d: keep aspect ratio works on the frame
    // =========================================================================
    if (pd) {
        pd->close();
        pump121();
    }
    if (ml && g) {
        pd = new PlotDialog(true, w);
        pd->setAttribute(Qt::WA_DeleteOnClose);
        pd->setMultiLayer(ml);
        pd->show();
        pump121();
        bx = child121<QSpinBox>(pd, "PlotDialogLayerFrameX");
        bw = child121<QSpinBox>(pd, "PlotDialogLayerFrameWidth");
        bh = child121<QSpinBox>(pd, "PlotDialogLayerFrameHeight");
        keep = child121<QCheckBox>(pd, "PlotDialogLayerKeepAspect");
        ratio = child121<QDoubleSpinBox>(pd, "PlotDialogLayerAspectRatio");
    }
    if (pd && g && bw && bh && keep && ratio) {
        CHECK121(bw->value() == 300 && bh->value() == 250,
                 "121d: reopened dialog shows " << bw->value() << "x" << bh->value());
        keep->setChecked(true);
        CHECK121(std::fabs(ratio->value() - 1.2) < 1e-3,
                 "121d: locking did not take the frame's ratio 300/250: " << ratio->value());
        ratio->setValue(1.0);
        CHECK121(bh->value() == bw->value(),
                 "121d: ratio 1 did not make height = width (" << bw->value() << "x"
                                                               << bh->value() << ")");
        bw->setValue(280);
        CHECK121(bh->value() == 280, "121d: height did not follow width: " << bh->value());
        bh->setValue(260);
        CHECK121(bw->value() == 260, "121d: width did not follow height: " << bw->value());
        bw->setValue(280);
        CHECK121(applyDialog121(pd), "121d: Apply failed");
        const QRect fr = frame121(g);
        CHECK121(fr.width() == 280 && fr.height() == 280,
                 "121d: locked frame after Apply " << rectStr121(fr));
        CHECK121(ml->keepAspectRatio() && std::fabs(ml->targetAspectRatio() - 1.0) < 1e-6,
                 "121d: the graph did not keep the 1:1 lock (keep " << ml->keepAspectRatio()
                                                                    << ", ratio "
                                                                    << ml->targetAspectRatio()
                                                                    << ")");
        ratio->setValue(2.0);
        CHECK121(bh->value() == 140, "121d: ratio 2 gave height " << bh->value());
        // Back to a 300 x 250 unlocked frame for the save / reopen check.
        keep->setChecked(false);
        bw->setValue(300);
        bh->setValue(250);
        CHECK121(applyDialog121(pd), "121d: second Apply failed");
        CHECK121(frame121(g).size() == QSize(300, 250),
                 "121d: second Apply gave " << rectStr121(frame121(g)));
        pd->close();
        pump121();
    }

    // =========================================================================
    // 121e: the frame size survives save -> reopen
    // =========================================================================
    if (ml && g && tmp.isValid()) {
        const QString name = ml->name();
        const QRect frBefore = frame121(g);
        const QString path = tmp.filePath(QStringLiteral("frame121.sciprj"));
        CHECK121(w->writeProjectFile(w->projectFolder(), path), "121e: save failed");
        ApplicationWindow *re = w->openProject(path);
        CHECK121(re != nullptr, "121e: reopen failed");
        if (re) {
            pump121(10);
            MultiLayer *rml = nullptr;
            for (MyWidget *mw2 : re->windowsList()) {
                if (mw2 && mw2->name() == name)
                    rml = qobject_cast<MultiLayer *>(mw2);
            }
            Graph *rg = rml ? rml->activeGraph() : nullptr;
            CHECK121(rg != nullptr, "121e: graph missing after reopening");
            if (rg) {
                const QRect fr = frame121(rg);
                std::cout << "[INFO] 121e frame before " << rectStr121(frBefore) << ", after "
                          << rectStr121(fr) << "\n";
                CHECK121(std::abs(fr.width() - frBefore.width()) <= 1
                                 && std::abs(fr.height() - frBefore.height()) <= 1,
                         "121e: the frame size changed on reopening: " << rectStr121(frBefore)
                                                                       << " -> "
                                                                       << rectStr121(fr));
                PlotDialog *rpd = new PlotDialog(true, re);
                rpd->setMultiLayer(rml);
                QSpinBox *rw = child121<QSpinBox>(rpd, "PlotDialogLayerFrameWidth");
                QSpinBox *rh = child121<QSpinBox>(rpd, "PlotDialogLayerFrameHeight");
                CHECK121(rw && rh && rw->value() == fr.width() && rh->value() == fr.height(),
                         "121e: the reopened dialog does not show the frame size");
                delete rpd;
                pump121();
            }
            re->savedProject();
            re->setOleEmbeddedMode(true);
            delete re;
            pump121();
        }
    }

    closeGraph121(ml);
    w->savedProject();
    w->setOleEmbeddedMode(true);
    delete w;
    pump121();

    if (g121Failures == 0)
        std::cout << "[PASS] Suite 121 Plot details layer frame geometry passed" << std::endl;
    return g121Failures == 0 ? 0 : 1;
}
