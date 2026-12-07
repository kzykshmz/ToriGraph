#include "ole_test_common.h"
#include "GraphInspectorDock.h"
#include "ModernRibbonAndHud.h"
#include "CanvasInlineTextEditor.h"

#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QTemporaryDir>
#include <QToolButton>
#include <QUndoStack>

#include <cmath>
#include <iostream>

// Suite 130: layout, menus and ribbon (graph operation improvements, docs/ToriGraph_グラフ操作改善候補_2026-12-07.md).
// 描画枠の大きさを図の属性として持つ設計（改善候補 2・3・21・22）、曲線と凡例の右クリック
// （6・19）、表示倍率（16）、正方形枠とプリセットの知らせ（13・24・25）、リボンの配色（27）、
// 縦横比の用語（34）を、実際の操作の流れで確かめる。
namespace {
int failures130 = 0;
#define CHECK130(condition, message)                                                               \
    do {                                                                                          \
        if (!(condition)) {                                                                       \
            std::cerr << "[FAIL] 130: " << message << " (line " << __LINE__ << ")\n";             \
            ++failures130;                                                                         \
        }                                                                                         \
    } while (0)

// 新しい ApplicationWindow は設定ファイルの「前回のグラフ」(2DPlots/LastGraphSettings) を
// 新規グラフに引き継ぐ。前のスイートが正方形の mm ページを保存していると、130b の「旧来の
// px ページ」が mm ページ＋固定枠で作られてしまう（58,69,79,130 の順でのみ失敗した）。
// スイートの開始時に設定ファイルを控えて前回のグラフを消し、終わったら元に戻す。
struct SettingsFileRestore130
{
    QList<QPair<QString, QVariant>> before;
    SettingsFileRestore130()
    {
        QSettings &st = ApplicationWindow::getSettings();
        st.sync();
        for (const QString &k : st.allKeys())
            before << qMakePair(k, st.value(k));
        st.remove(QStringLiteral("2DPlots/LastGraphSettings"));
        st.sync();
    }
    ~SettingsFileRestore130()
    {
        QSettings &st = ApplicationWindow::getSettings();
        st.clear();
        for (const auto &kv : before)
            st.setValue(kv.first, kv.second);
        st.sync();
    }
    SettingsFileRestore130(const SettingsFileRestore130 &) = delete;
    SettingsFileRestore130 &operator=(const SettingsFileRestore130 &) = delete;
};

void pump130(int ms = 60)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms)
        QApplication::processEvents(QEventLoop::AllEvents, 20);
}

MultiLayer *graph130(ApplicationWindow *window, const QString &name, int curves = 1)
{
    Table *table = window->newTable(name, 6, 1 + curves);
    if (!table)
        return nullptr;
    for (int row = 0; row < 6; ++row) {
        table->setCell(row, 0, row);
        for (int c = 1; c <= curves; ++c)
            table->setCell(row, c, row * row * c);
    }
    QStringList cols;
    for (int c = 1; c <= curves; ++c)
        cols << name + QStringLiteral("_") + QString::number(c + 1);
    return window->multilayerPlot(table, cols, Graph::LineSymbols);
}

bool nearMm(const QSizeF &a, const QSizeF &b, double tol = 0.6)
{
    return a.isValid() && b.isValid() && std::fabs(a.width() - b.width()) <= tol
            && std::fabs(a.height() - b.height()) <= tol;
}

std::string mmText(const QSizeF &s)
{
    return QStringLiteral("%1x%2").arg(s.width(), 0, 'f', 2).arg(s.height(), 0, 'f', 2).toStdString();
}

QMenu *subMenu130(QMenu *menu, const char *objectName)
{
    for (QAction *a : menu->actions()) {
        if (a->menu() && a->menu()->objectName() == QLatin1String(objectName))
            return a->menu();
    }
    return nullptr;
}

QAction *actionWithData130(QMenu *menu, const QVariant &data)
{
    if (!menu)
        return nullptr;
    for (QAction *a : menu->actions()) {
        if (a->data() == data)
            return a;
    }
    return nullptr;
}
} // namespace

int runSuite130LayoutMenusRibbon(ApplicationWindow *)
{
    std::cout << "[INFO] Running Suite 130: plot frame size, menus and ribbon...\n";
    failures130 = 0;
    // Declared before the window, so it restores the file after the window is gone.
    const SettingsFileRestore130 settingsRestore130;
    const QVariant previousInteractive = qApp->property("torigraph_noninteractive");
    const bool previousQuit = QApplication::quitOnLastWindowClosed();
    qApp->setProperty("torigraph_noninteractive", true);
    QApplication::setQuitOnLastWindowClosed(false);

    auto *window = new ApplicationWindow();
    window->applyUserSettings();
    window->confirmCloseTable = false;
    window->confirmClosePlot2D = false;
    window->confirmCloseFolder = false;
    window->resize(1280, 850);
    window->show();

    // ---- 130a: 描画枠の大きさ（100 % 表示の mm）は図の属性で、操作のたびに変わらない ----------
    {
        MultiLayer *ml = graph130(window, QStringLiteral("Frame130"));
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK130(ml && g, "130a: graph missing");
        if (ml && g) {
            window->activateSubWindow(ml);
            ml->setPageSizePhysical(100.0, 100.0, MultiLayer::UnitMm, 300);
            ml->applySquareCanvasFrame70Percent();
            pump130();
            const QSizeF f0 = ml->frameSizeMm();
            CHECK130(ml->hasFixedFrameSize() && f0.isValid()
                             && std::fabs(f0.width() - f0.height()) < 0.05,
                     "130a: square 70% must store a square frame size, got " << mmText(f0));
            CHECK130(nearMm(ml->measuredFrameSizeMm(), f0),
                     "130a: drawn frame " << mmText(ml->measuredFrameSizeMm())
                                          << " differs from stored " << mmText(f0));

            ml->setPageSizePhysical(120.0, 95.0, MultiLayer::UnitMm, 300);
            pump130();
            CHECK130(nearMm(ml->measuredFrameSizeMm(), f0),
                     "130a: page size change resized the frame: "
                             << mmText(ml->measuredFrameSizeMm()) << " vs " << mmText(f0));
            ml->setKeepAspectRatio(false);
            ml->setKeepAspectRatio(true);
            pump130();
            CHECK130(nearMm(ml->measuredFrameSizeMm(), f0),
                     "130a: aspect lock toggle resized the frame: "
                             << mmText(ml->measuredFrameSizeMm()));
            ml->setPageZoom(1.6);
            pump130();
            CHECK130(nearMm(ml->measuredFrameSizeMm(), f0),
                     "130a: 160% zoom changed the frame in mm: "
                             << mmText(ml->measuredFrameSizeMm()));
            ml->setPageZoom(1.0);
            g->setScale(QwtPlot::yLeft, 0.0, 1234567.0);
            g->replot();
            ml->arrangeLayers(false, false);
            pump130();
            CHECK130(nearMm(ml->measuredFrameSizeMm(), f0),
                     "130a: wide tick numbers after an axis range change resized the frame: "
                             << mmText(ml->measuredFrameSizeMm()));
            // ページが小さすぎるときは小さく描くが、決めた大きさは忘れない。
            ml->setPageSizePhysical(70.0, 70.0, MultiLayer::UnitMm, 300);
            pump130();
            CHECK130(ml->frameSizeClampedByPage() && nearMm(ml->frameSizeMm(), f0, 0.06)
                             && ml->measuredFrameSizeMm().width() < f0.width() - 1.0,
                     "130a: a too small page must draw the frame smaller but keep its size: "
                             << mmText(ml->measuredFrameSizeMm()) << " stored "
                             << mmText(ml->frameSizeMm()));
            ml->setPageSizePhysical(140.0, 140.0, MultiLayer::UnitMm, 300);
            pump130();
            CHECK130(!ml->frameSizeClampedByPage() && nearMm(ml->measuredFrameSizeMm(), f0),
                     "130a: enlarging the page must bring the frame size back: "
                             << mmText(ml->measuredFrameSizeMm()));
            ml->setPanelLabels(true, MultiLayer::PanelLabelPlacement(0), QStringLiteral("(%a)"),
                               10.0);
            pump130();
            CHECK130(nearMm(ml->measuredFrameSizeMm(), f0),
                     "130a: panel labels resized the frame: " << mmText(ml->measuredFrameSizeMm()));
            ml->setPanelLabels(false, MultiLayer::PanelLabelPlacement(0), QStringLiteral("(%a)"),
                               10.0);

            // 右 Y 軸をインスペクタのボタンで出しても描画枠は同じ大きさ（以前は 70 % に戻った）。
            GraphInspectorDock *dock = window->graphInspectorDock();
            CHECK130(dock, "130a: inspector missing");
            if (dock) {
                dock->setTargetMultiLayer(ml, true);
                dock->setCollapsedRail(false);
                dock->show();
                pump130();
                const QString rightText = QCoreApplication::translate("GraphInspectorDock",
                                                                      "+ Link Right-Y Axis");
                QPushButton *rightBtn = nullptr;
                for (QPushButton *b : dock->findChildren<QPushButton *>()) {
                    if (b->text() == rightText)
                        rightBtn = b;
                }
                CHECK130(rightBtn, "130a: right-Y button not found");
                if (rightBtn) {
                    rightBtn->click();
                    pump130();
                    CHECK130(g->plotWidget()->axisEnabled(QwtPlot::yRight),
                             "130a: right Y axis was not enabled");
                    CHECK130(nearMm(ml->measuredFrameSizeMm(), f0),
                             "130a: enabling the right Y axis resized the frame: "
                                     << mmText(ml->measuredFrameSizeMm()) << " vs "
                                     << mmText(f0));
                }

                // 改善候補 3: インスペクタの「描画枠 幅/高さ (mm)」は 1 段の Undo で効く。
                auto *spinW =
                        dock->findChild<QDoubleSpinBox *>(QStringLiteral("InspectorFrameWidthMm"));
                auto *spinH =
                        dock->findChild<QDoubleSpinBox *>(QStringLiteral("InspectorFrameHeightMm"));
                CHECK130(spinW && spinH, "130a: inspector frame size spin boxes missing");
                if (spinW && spinH) {
                    dock->refreshAll();
                    pump130();
                    CHECK130(std::fabs(spinW->value() - ml->frameSizeMm().width()) < 0.06,
                             "130a: inspector frame width " << spinW->value() << " != "
                                                            << ml->frameSizeMm().width());
                    const int undoBefore = ml->undoStack()->count();
                    const QSizeF before = ml->frameSizeMm();
                    spinW->setValue(48.0);
                    pump130();
                    CHECK130(std::fabs(ml->frameSizeMm().width() - 48.0) < 0.06,
                             "130a: inspector frame width did not apply: "
                                     << mmText(ml->frameSizeMm()));
                    CHECK130(std::fabs(ml->measuredFrameSizeMm().width() - 48.0) < 0.6,
                             "130a: frame not drawn at 48 mm: "
                                     << mmText(ml->measuredFrameSizeMm()));
                    CHECK130(ml->undoStack()->count() == undoBefore + 1,
                             "130a: frame width change must be one Undo step");
                    ml->undoStack()->undo();
                    pump130();
                    CHECK130(nearMm(ml->frameSizeMm(), before, 0.06),
                             "130a: Undo did not restore the frame size: "
                                     << mmText(ml->frameSizeMm()));
                    dock->refreshAll();
                    pump130();
                    CHECK130(std::fabs(spinW->value() - before.width()) < 0.06,
                             "130a: inspector frame width did not follow Undo");
                }
            }

            // 保存: 決めた大きさはスナップショット（＝プロジェクト）に書かれる。
            const QString snap = ml->captureUndoSnapshot();
            CHECK130(snap.contains(QLatin1String("<ToriFrameSize")),
                     "130a: frame size missing from the saved graph");
        }
    }

    // ---- 130b: 旧来の px ページ（決めた大きさなし）は大きさを書かない ---------------------------
    {
        MultiLayer *ml = graph130(window, QStringLiteral("Legacy130"));
        CHECK130(ml, "130b: graph missing");
        if (ml) {
            CHECK130(!ml->hasFixedFrameSize(), "130b: a plain pixel page must not fix the frame");
            const QString snap = ml->captureUndoSnapshot();
            CHECK130(!snap.contains(QLatin1String("<ToriFrameSize")),
                     "130b: legacy graph must not write a frame size");
            // 改善候補 21: 手で作る新しいグラフの既定は、新規グラフのプリセット（既定 isij_85mm、
            // 85 x 85 mm のページ）で決まる。プリセット「なし」を選んだ人には px のページを残す。
            CHECK130(MultiLayer::defaultBuiltInStylePresets().first().id
                             == QLatin1String("isij_85mm"),
                     "130b: the default new-graph preset must be the 85 mm page");
        }
    }

    // ---- 130c: 書き出しダイアログの寸法 = 実際の切り出し範囲（改善候補 21） -------------------
    {
        MultiLayer *ml = graph130(window, QStringLiteral("Export130"));
        QTemporaryDir tmp;
        CHECK130(ml && tmp.isValid(), "130c: setup failed");
        if (ml && tmp.isValid()) {
            const QSizeF mm = ml->exportSourceSizeMm();
            const QString png = tmp.filePath(QStringLiteral("e130.png"));
            ml->exportImage(png, 100, false, 300);
            const QImage img(png);
            CHECK130(!img.isNull() && mm.isValid(), "130c: export failed");
            if (!img.isNull() && mm.isValid()) {
                const double expW = mm.width() / 25.4 * 300.0;
                const double expH = mm.height() / 25.4 * 300.0;
                CHECK130(std::fabs(img.width() - expW) <= expW * 0.03 + 3
                                 && std::fabs(img.height() - expH) <= expH * 0.03 + 3,
                         "130c: exported " << img.width() << "x" << img.height()
                                           << " px but the dialog size says " << mmText(mm)
                                           << " mm (" << expW << "x" << expH << " px)");
            }
        }
    }

    // ---- 130d: 曲線の右クリックに 色・線幅・線種・記号（改善候補 6） ----------------------------
    {
        MultiLayer *ml = graph130(window, QStringLiteral("Curve130"));
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK130(g && g->curves() > 0, "130d: graph missing");
        if (g && g->curves() > 0) {
            window->activateSubWindow(ml);
            pump130();
            QMenu *menu = window->showCurveContextMenuImpl(g->curveKey(0));
            CHECK130(menu, "130d: curve menu missing");
            if (menu) {
                QMenu *colors = subMenu130(menu, "CurveQuickColorMenu");
                QMenu *widths = subMenu130(menu, "CurveQuickWidthMenu");
                QMenu *styles = subMenu130(menu, "CurveQuickLineStyleMenu");
                QMenu *symbols = subMenu130(menu, "CurveQuickSymbolMenu");
                CHECK130(colors && widths && styles && symbols,
                         "130d: quick style submenus missing");
                // 上の方（曲線名と区切りのすぐ後）に並ぶ。
                const QList<QAction *> acts = menu->actions();
                int colorPos = -1;
                for (int i = 0; i < acts.size(); ++i) {
                    if (colors && acts[i] == colors->menuAction())
                        colorPos = i;
                }
                CHECK130(colorPos >= 0 && colorPos <= 2,
                         "130d: color menu not at the top: " << colorPos);
                CHECK130(styles && styles->actions().size() == 6, "130d: six line styles expected");
                CHECK130(widths && widths->actions().size() == 5, "130d: five widths expected");

                const int undo0 = ml->undoStack()->count();
                if (QAction *red = actionWithData130(colors, QColor(Qt::red))) {
                    red->trigger();
                    QwtPlotCurve *c = g->curve(0);
                    CHECK130(c->pen().color() == QColor(Qt::red), "130d: line color not red");
                    CHECK130(c->symbol().pen().color() == QColor(Qt::red),
                             "130d: symbol edge not red");
                    CHECK130(ml->undoStack()->count() == undo0 + 1,
                             "130d: color must be one Undo step");
                } else {
                    CHECK130(false, "130d: red missing from color menu");
                }
                if (QAction *w15 = actionWithData130(widths, 1.5)) {
                    w15->trigger();
                    CHECK130(std::fabs(g->curve(0)->pen().widthF() - 1.5) < 1e-6,
                             "130d: width 1.5 pt");
                } else {
                    CHECK130(false, "130d: 1.5 pt missing");
                }
                if (QAction *dd = actionWithData130(styles, int(Qt::DashDotDotLine))) {
                    dd->trigger();
                    CHECK130(g->curve(0)->pen().style() == Qt::DashDotDotLine, "130d: dash-dot-dot");
                } else {
                    CHECK130(false, "130d: dash-dot-dot missing");
                }
                if (QAction *dia = actionWithData130(symbols, int(QwtSymbol::Diamond))) {
                    dia->trigger();
                    CHECK130(g->curve(0)->symbol().style() == QwtSymbol::Diamond, "130d: diamond");
                    CHECK130(g->curve(0)->pen().color() == QColor(Qt::red)
                                     && std::fabs(g->curve(0)->pen().widthF() - 1.5) < 1e-6,
                             "130d: changing the symbol must keep the line color and width");
                } else {
                    CHECK130(false, "130d: diamond missing");
                }
                CHECK130(ml->undoStack()->count() == undo0 + 4,
                         "130d: four operations, four Undo steps");
                ml->undoStack()->undo();
                pump130();
                g = ml->activeGraph();
                CHECK130(g && g->curves() > 0
                                 && g->curve(0)->symbol().style() != QwtSymbol::Diamond,
                         "130d: Undo of symbol");
                delete menu;
            }
        }
    }

    // ---- 130e: 表示倍率（改善候補 16） -------------------------------------------------------
    {
        CHECK130(std::fabs(MultiLayer::nextPageZoomStep(1.6, false) - 1.5) < 1e-9,
                 "130e: 160% one step down must snap to 150%");
        double z = 1.6;
        for (int i = 0; i < 6 && std::fabs(z - 1.0) > 1e-9; ++i)
            z = MultiLayer::nextPageZoomStep(z, false);
        CHECK130(std::fabs(z - 1.0) < 1e-9, "130e: Ctrl+wheel must reach exactly 100%");
        CHECK130(std::fabs(MultiLayer::nextPageZoomStep(1.0, true) - 1.1) < 1e-9
                         && std::fabs(MultiLayer::nextPageZoomStep(0.9, false) - 0.75) < 1e-9,
                 "130e: zoom steps 75/90/100/110 expected");
        MultiLayer *ml = graph130(window, QStringLiteral("Zoom130"));
        CHECK130(ml, "130e: graph missing");
        if (ml) {
            window->activateSubWindow(ml);
            ml->setPageZoom(1.6);
            const int undo0 = ml->undoStack()->count();
            QAction *zoom100 = window->findChild<QAction *>(QStringLiteral("actionPageZoom100"));
            CHECK130(zoom100 && zoom100->shortcut() == QKeySequence(QStringLiteral("Ctrl+0")),
                     "130e: Ctrl+0 action missing");
            if (zoom100) {
                zoom100->trigger();
                CHECK130(std::fabs(ml->pageZoom() - 1.0) < 1e-9, "130e: Ctrl+0 must set 100%");
            }
            CHECK130(ml->undoStack()->count() == undo0, "130e: zoom must not be an Undo step");
        }
    }

    // ---- 130f: 正方形枠(70%) は目盛りの数・傾きを変えない（改善候補 13） -----------------------
    {
        MultiLayer *ml = graph130(window, QStringLiteral("Ticks130"));
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK130(g, "130f: graph missing");
        if (g) {
            ml->setPageSizePhysical(40.0, 40.0, MultiLayer::UnitMm, 300);
            g->plotWidget()->setAxisMaxMajor(QwtPlot::yLeft, 9);
            g->plotWidget()->setAxisMaxMajor(QwtPlot::xBottom, 9);
            const int rotBefore = g->labelsRotation(QwtPlot::xBottom);
            ml->applySquareCanvasFrame70Percent();
            CHECK130(g->plotWidget()->axisMaxMajor(QwtPlot::yLeft) == 9
                             && g->plotWidget()->axisMaxMajor(QwtPlot::xBottom) == 9,
                     "130f: square 70% changed the number of ticks");
            CHECK130(g->labelsRotation(QwtPlot::xBottom) == rotBefore,
                     "130f: square 70% changed the tick number rotation");
        }
    }

    // ---- 130g: 凡例の右クリックの先頭に「その場で編集 F2」、行を選べる（改善候補 19） ------------
    {
        MultiLayer *ml = graph130(window, QStringLiteral("Legend130"), 2);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        Legend *leg = g ? g->legend() : nullptr;
        CHECK130(leg, "130g: legend missing");
        if (leg) {
            window->activateSubWindow(ml);
            long legKey = -1;
            for (int k : g->textMarkerKeys()) {
                if (g->textMarker(k) == leg)
                    legKey = k;
            }
            g->setSelectedMarker(legKey);
            QMenu *menu = window->showMarkerPopupMenuImpl();
            CHECK130(menu && !menu->actions().isEmpty(), "130g: legend menu missing");
            if (menu && !menu->actions().isEmpty()) {
                QAction *first = menu->actions().first();
                CHECK130(first->objectName() == QLatin1String("MarkerInlineEditAction")
                                 && first->shortcut() == QKeySequence(Qt::Key_F2),
                         "130g: first entry must be inline edit with F2");
                QMenu *rows = subMenu130(menu, "MarkerLegendRowMenu");
                CHECK130(rows && rows->actions().size() == 2, "130g: two legend rows expected");
                if (rows && rows->actions().size() == 2) {
                    for (QAction *a : rows->actions()) {
                        CHECK130(!a->text().contains(QLatin1String("\\l("))
                                         && !a->text().contains(QLatin1String("\\c{"))
                                         && !a->text().contains(QLatin1String("%(")),
                                 "130g: row label shows raw tokens: " << a->text().toStdString());
                    }
                    const QString secondRow = rows->actions().at(1)->text();
                    rows->actions().at(1)->trigger();
                    pump130();
                    CanvasInlineTextEditor *ed = nullptr;
                    for (CanvasInlineTextEditor *e :
                         window->findChildren<CanvasInlineTextEditor *>()) {
                        if (e->isVisible())
                            ed = e;
                    }
                    CHECK130(ed, "130g: choosing a legend row did not open the inline editor");
                    if (ed) {
                        QLineEdit *le = ed->findChild<QLineEdit *>();
                        CHECK130(le && !secondRow.isEmpty() && le->text().contains(secondRow),
                                 "130g: editor opened on the wrong row: "
                                         << (le ? le->text().toStdString() : std::string("-"))
                                         << " expected " << secondRow.toStdString());
                    }
                    CanvasInlineTextEditor::cancelActiveForGraph(g);
                    pump130();
                }
                delete menu;
            }
        }
    }

    // ---- 130h: 辺のつまみで縦横比の固定が外れたら知らせ、変えた大きさを覚える（22） ------------
    {
        MultiLayer *ml = graph130(window, QStringLiteral("Resize130"));
        CHECK130(ml, "130h: graph missing");
        if (ml) {
            ml->setPageSizePhysical(100.0, 100.0, MultiLayer::UnitMm, 300);
            ml->applySquareCanvasFrame70Percent();
            CHECK130(ml->keepAspectRatio(), "130h: square frame must lock the aspect ratio");
            const int w = qRound(60.0 * MultiLayer::screenPxPerMm() * ml->pageZoom());
            const int h = qRound(40.0 * MultiLayer::screenPxPerMm() * ml->pageZoom());
            ml->syncAspectRatioAfterManualResize(double(w) / h, w, h, true);
            CHECK130(!ml->keepAspectRatio(), "130h: side handle must release the lock");
            CHECK130(!ml->lastLayoutNotice().isEmpty(),
                     "130h: release of the lock must be reported");
            CHECK130(std::fabs(ml->frameSizeMm().width() - 60.0) < 0.3
                             && std::fabs(ml->frameSizeMm().height() - 40.0) < 0.3,
                     "130h: resized frame not remembered: " << mmText(ml->frameSizeMm()));
            ml->setPageSizePhysical(110.0, 110.0, MultiLayer::UnitMm, 300);
            CHECK130(std::fabs(ml->measuredFrameSizeMm().width() - 60.0) < 0.6,
                     "130h: page change undid the mouse resize: "
                             << mmText(ml->measuredFrameSizeMm()));
        }
    }

    // ---- 130i: プリセットの知らせと変わる要素（改善候補 24・25） --------------------------------
    {
        MultiLayer *ml = graph130(window, QStringLiteral("Preset130"));
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK130(g && g->legend(), "130i: graph missing");
        if (g && g->legend()) {
            g->legend()->setTextColor(QColor(Qt::red));
            QFont tf = g->axisTitleFont(QwtPlot::xBottom);
            tf.setBold(true);
            g->setAxisTitleFont(QwtPlot::xBottom, tf);
            MultiLayer::GraphStylePresetSpec spec;
            CHECK130(MultiLayer::findStylePreset(QStringLiteral("isij_85mm"), &spec),
                     "130i: preset");
            const QStringList diff = ml->stylePresetChangedElements(spec);
            CHECK130(!diff.isEmpty(), "130i: the preset editor must list what changes");
            CHECK130(ml->applyStylePresetById(QStringLiteral("isij_85mm")), "130i: apply preset");
            const QString warn = ml->lastStylePresetWarnings().join(QLatin1Char(' '));
            const QString boldMsg =
                    QCoreApplication::translate("MultiLayer", "The preset removed bold from the %1.")
                            .section(QLatin1String("%1"), 0, 0);
            const QString colorMsg = QCoreApplication::translate(
                    "MultiLayer",
                    "The preset set the text color of the legend and annotations to black.");
            CHECK130(warn.contains(boldMsg),
                     "130i: dropped bold not reported: " << warn.toStdString());
            CHECK130(warn.contains(colorMsg),
                     "130i: reset text color not reported: " << warn.toStdString());
            const QStringList diffAfter = ml->stylePresetChangedElements(spec);
            CHECK130(diffAfter.size() < diff.size(),
                     "130i: after applying, fewer elements should differ ("
                             << diffAfter.join(QStringLiteral(" | ")).toStdString() << ")");
        }
    }

    // ---- 130j: リボンの「グラフの書式」に配色▼（改善候補 27） ----------------------------------
    {
        MultiLayer *ml = graph130(window, QStringLiteral("Palette130"), 2);
        ModernRibbonBar *rb = window->modernRibbonBar();
        CHECK130(ml && rb, "130j: setup failed");
        if (ml && rb) {
            window->activateSubWindow(ml);
            pump130();
            auto *btn = rb->findChild<QToolButton *>(QStringLiteral("RibbonFormatPaletteBtn"));
            auto *curveBtn = rb->findChild<QToolButton *>(QStringLiteral("RibbonFormatCurveBtn"));
            CHECK130(btn && btn->menu() && curveBtn, "130j: palette button missing");
            if (btn && curveBtn)
                CHECK130(btn->parentWidget() == curveBtn->parentWidget(),
                         "130j: palette must sit in the same group as Line & Symbol");
            if (btn && btn->menu()) {
                QMetaObject::invokeMethod(btn->menu(), "aboutToShow", Qt::DirectConnection);
                QAction *okabe = actionWithData130(btn->menu(),
                                                   QStringLiteral("Okabe-Ito (Colorblind Safe)"));
                CHECK130(okabe, "130j: Okabe-Ito missing");
                Graph *g = ml->activeGraph();
                if (okabe && g && g->curves() > 1) {
                    const QColor before0 = g->curve(0)->pen().color();
                    const QColor before1 = g->curve(1)->pen().color();
                    const int undo0 = ml->undoStack()->count();
                    okabe->trigger();
                    CHECK130(g->curve(0)->pen().color() != before0
                                     || g->curve(1)->pen().color() != before1,
                             "130j: palette did not recolor the curves");
                    CHECK130(ml->undoStack()->count() == undo0 + 1,
                             "130j: palette must be one Undo step");
                }
            }
        }
    }

    // ---- 130k: 縦横比の用語をそろえる（改善候補 34。日本語のときだけ） ----------------------------
    {
        const QString freeJa = QCoreApplication::translate("MultiLayer", "Free");
        if (freeJa != QLatin1String("Free")) {
            CHECK130(freeJa == QCoreApplication::translate("ModernRibbonBar", "Free")
                             && freeJa == QCoreApplication::translate("GraphInspectorDock", "Free"),
                     "130k: 'Free' must have one translation");
            CHECK130(QCoreApplication::translate("MultiLayer", "Keep Aspect Ratio")
                             == QCoreApplication::translate("MultiLayer", "Lock Aspect Ratio"),
                     "130k: keep/lock aspect ratio must read the same");
            CHECK130(QCoreApplication::translate("ApplicationWindow", "Fit Layers to Page")
                             != QStringLiteral("レイヤーをページに合わせる"),
                     "130k: 'fit layers to page' still has the ambiguous name");
        } else {
            std::cout << "[INFO] 130k: English UI, terminology check skipped\n";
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
    if (failures130 == 0)
        std::cout << "[PASS] Suite 130 layout, menus and ribbon passed\n";
    return failures130 == 0 ? 0 : 1;
}
