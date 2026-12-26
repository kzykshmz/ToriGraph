/***************************************************************************
    File                 : GraphMiniToolbar.cpp
    Project              : ToriGraph / SciDAVis
    Description          : OriginPro-style slimmed zero-flash floating mini-toolbar
 ***************************************************************************/
#include "GraphMiniToolbar.h"
#include "ApplicationWindow.h"
#include "ArrowMarker.h"
#include "AxesDialog.h"
#include "ColorHistory.h"
#include "CanvasInlineTextEditor.h"
#include "CurveStyleOps.h"
#include "ExtraPlotTypes.h"
#include "FormatPainter.h"
#include "Graph.h"
#include "GraphInspectorDock.h"
#include "Grid.h"
#include "I18nJapanese.h"
#include "IconLoader.h"
#include "Legend.h"
#include "ModernRibbonAndHud.h"
#include "ModernUiTheme.h"
#include "MultiLayer.h"
#include "Plot.h"
#include "PlotCurve.h"
#include "PlotStyleLimits.h"
#include "QwtErrorPlotCurve.h"
#include "ScaleDraw.h"
#include "ScalePicker.h"
#include "Table.h"
#include "UxNavigation.h"
#include "MyParser.h"
#include "SafeModalDialog.h"
#include "future/core/column/Column.h"

#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QInputDialog>
#include <QCoreApplication>
#include <QCursor>
#include <QElapsedTimer>
#include <QFontDialog>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMdiSubWindow>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QPalette>
#include <QPixmap>
#include <QRegularExpression>
#include <QScreen>
#include <QSignalBlocker>
#include <QSize>
#include <QStatusBar>
#include <QStyle>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVector>
#include <QWidgetAction>

#include <algorithm>
#include <cmath>
#include <limits>

#include <qwt_plot.h>
#include <qwt_plot_canvas.h>
#include <qwt_plot_curve.h>
#include <qwt_scale_div.h>
#include <qwt_scale_draw.h>
#include <qwt_scale_engine.h>
#include <qwt_scale_widget.h>
#include <qwt_text_label.h>
#include <qwt_symbol.h>

namespace {

constexpr int kPopupDelayMs = 180;
constexpr int kMergeMiniFont = 4101;
constexpr int kMergeMiniWidth = 4102;
constexpr int kMergeMiniSymSize = 4103;
constexpr int kMergeMiniTitleFont = 4104;
constexpr int kMergeMiniGraphTitleFont = 4105;

QElapsedTimer &scheduleClock()
{
    static QElapsedTimer s_clock;
    return s_clock;
}

ApplicationWindow *findAppWindow(QWidget *from)
{
    for (QWidget *w = from; w != nullptr; w = w->parentWidget()) {
        if (auto *app = qobject_cast<ApplicationWindow *>(w))
            return app;
    }
    if (qApp) {
        const QWidgetList tops = QApplication::topLevelWidgets();
        for (QWidget *tw : tops) {
            if (auto *app = qobject_cast<ApplicationWindow *>(tw))
                return app;
        }
    }
    return nullptr;
}

int resolveMasterCurveIndex(Graph *g, int curveIdx)
{
    if (g && curveIdx >= 0 && curveIdx < g->curves()) {
        if (auto *er = dynamic_cast<QwtErrorPlotCurve *>(g->curve(curveIdx))) {
            if (DataCurve *mc = er->masterCurve()) {
                const int mi = g->curveIndex(mc);
                if (mi >= 0)
                    return mi;
            }
        }
    }
    return curveIdx;
}

int findExplicitYErrColumnForCurve(Table *tbl, int colIdx)
{
    if (!tbl || colIdx < 0 || colIdx >= tbl->numCols())
        return -1;
    if (colIdx + 1 < tbl->numCols() && tbl->colPlotDesignation(colIdx + 1) == SciDAVis::yErr)
        return colIdx + 1;
    for (int c = colIdx + 1; c < tbl->numCols(); ++c) {
        const int desig = tbl->colPlotDesignation(c);
        if (desig == SciDAVis::Y)
            break;
        if (desig == SciDAVis::yErr)
            return c;
    }
    return -1;
}

QIcon miniToolbarDuotoneIcon(const QString &semanticId, bool checkable)
{
    if (semanticId.isEmpty())
        return QIcon();
    if (!checkable)
        return IconLoader::duotoneIcon(semanticId, 16, false);
    // DuotoneSvgIconEngine ignores QIcon::State and addPixmap(), so build a pixmap-backed
    // QIcon so checked buttons on the #0F6CBD blue fill render crisp inverted icons.
    QIcon ico;
    for (double dpr : { 1.0, 2.0 }) {
        const QPixmap offPx = IconLoader::duotonePixmap(semanticId, 16, dpr, false);
        const QPixmap onPx = IconLoader::duotonePixmap(semanticId, 16, dpr, true);
        if (!offPx.isNull())
            ico.addPixmap(offPx, QIcon::Normal, QIcon::Off);
        if (!onPx.isNull())
            ico.addPixmap(onPx, QIcon::Normal, QIcon::On);
    }
    return ico;
}

QIcon menuLightSurfaceIcon(const QIcon &src)
{
    if (src.isNull())
        return QIcon();
    QIcon out;
    const QPixmap px1x = src.pixmap(QSize(16, 16), QIcon::Normal, QIcon::Off);
    if (!px1x.isNull()) {
        out.addPixmap(px1x, QIcon::Normal, QIcon::Off);
        out.addPixmap(px1x, QIcon::Normal, QIcon::On);
        out.addPixmap(px1x, QIcon::Active, QIcon::Off);
        out.addPixmap(px1x, QIcon::Active, QIcon::On);
    }
    const QPixmap px2x = src.pixmap(QSize(32, 32), QIcon::Normal, QIcon::Off);
    if (!px2x.isNull() && px2x.size() != px1x.size()) {
        QPixmap hi = px2x;
        hi.setDevicePixelRatio(2.0);
        out.addPixmap(hi, QIcon::Normal, QIcon::Off);
        out.addPixmap(hi, QIcon::Normal, QIcon::On);
        out.addPixmap(hi, QIcon::Active, QIcon::Off);
        out.addPixmap(hi, QIcon::Active, QIcon::On);
    }
    return out.isNull() ? src : out;
}

QIcon makeColorSwatchIcon(const QColor &color, bool hollowSymbol)
{
    QIcon icon;
    for (int dpr : { 1, 2 }) {
        QPixmap pm(16 * dpr, 16 * dpr);
        pm.setDevicePixelRatio(dpr);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QColor c = color.isValid() ? color : QColor(Qt::black);
        p.setBrush(c);
        p.setPen(QPen(QColor(100, 116, 139, 190), 1.0));
        p.drawRoundedRect(QRectF(1.5, 1.5, 13.0, 13.0), 3.2, 3.2);
        if (hollowSymbol) {
            p.setBrush(Qt::white);
            p.setPen(QPen(c.darker(115), 1.3));
            p.drawEllipse(QPointF(8.0, 8.0), 3.3, 3.3);
        }
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

QIcon makeHollowSymbolIcon(const QColor &strokeNormal, const QColor &strokeChecked)
{
    QIcon icon;
    auto buildState = [](const QColor &fg, bool checkedState) {
        QPixmap pm(32, 32);
        pm.setDevicePixelRatio(2.0);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(checkedState ? QColor(Qt::white) : fg, 1.8));
        p.setBrush(Qt::white);
        p.drawEllipse(QPointF(8.0, 8.0), 5.0, 5.0);
        p.end();
        return pm;
    };
    icon.addPixmap(buildState(strokeNormal, false), QIcon::Normal, QIcon::Off);
    icon.addPixmap(buildState(strokeChecked, true), QIcon::Normal, QIcon::On);
    return icon;
}

QIcon makeRightYAxisIcon(const QColor &strokeNormal)
{
    QIcon icon;
    auto buildState = [](const QColor &fg, const QColor &accent, bool on) {
        QPixmap pm(32, 32);
        pm.setDevicePixelRatio(2.0);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QColor base = on ? QColor(Qt::white) : fg;
        const QColor hi = on ? QColor(Qt::white) : accent;
        p.setPen(QPen(base, 1.3));
        p.drawLine(QPointF(2.5, 13.5), QPointF(13.5, 13.5));
        p.drawLine(QPointF(2.5, 2.5), QPointF(2.5, 13.5));
        p.setPen(QPen(hi, 2.1));
        p.drawLine(QPointF(13.0, 2.5), QPointF(13.0, 13.5));
        p.drawLine(QPointF(10.8, 4.5), QPointF(13.0, 4.5));
        p.drawLine(QPointF(10.8, 8.0), QPointF(13.0, 8.0));
        p.drawLine(QPointF(10.8, 11.5), QPointF(13.0, 11.5));
        p.end();
        return pm;
    };
    const QColor accent(0x0F, 0x6C, 0xBD);
    icon.addPixmap(buildState(strokeNormal, accent, false), QIcon::Normal, QIcon::Off);
    icon.addPixmap(buildState(strokeNormal, accent, true), QIcon::Normal, QIcon::On);
    return icon;
}

QIcon makeAutoPlaceLegendIcon(const QColor &strokeNormal)
{
    QIcon icon;
    QPixmap pm(32, 32);
    pm.setDevicePixelRatio(2.0);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor accent(0x0F, 0x6C, 0xBD);
    p.setPen(QPen(strokeNormal, 1.3));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(2.0, 2.0, 12.0, 12.0), 2.0, 2.0);
    p.setPen(QPen(strokeNormal, 1.2));
    p.drawLine(QPointF(3.5, 12.0), QPointF(7.5, 8.5));
    p.drawLine(QPointF(7.5, 8.5), QPointF(12.2, 10.5));
    p.setPen(QPen(accent, 1.4));
    p.setBrush(QColor(accent.red(), accent.green(), accent.blue(), 55));
    p.drawRoundedRect(QRectF(7.6, 3.4, 5.0, 3.8), 1.0, 1.0);
    p.end();
    icon.addPixmap(pm);
    return icon;
}

QIcon makeSymbolShapeIcon(QwtSymbol::Style symStyle, const QColor &col, bool hollow)
{
    QIcon icon;
    for (int dpr : { 1, 2 }) {
        QPixmap pm(16 * dpr, 16 * dpr);
        pm.setDevicePixelRatio(dpr);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QColor stroke = col.isValid() ? col : QColor(0x1E, 0x29, 0x3B);
        if (symStyle == QwtSymbol::NoSymbol) {
            p.setPen(QPen(QColor(0x64, 0x74, 0x8B), 1.4));
            p.drawLine(QPointF(3.0, 13.0), QPointF(13.0, 3.0));
            p.drawEllipse(QPointF(8.0, 8.0), 4.6, 4.6);
        } else {
            QwtSymbol sym(symStyle, hollow ? QBrush(Qt::white) : QBrush(stroke),
                          QPen(stroke, 1), QSize(9, 9));
            sym.draw(&p, QPoint(8, 8));
        }
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

QIcon makeMatchRightYIcon(const QColor &curveCol)
{
    QIcon icon;
    for (int dpr : { 1, 2 }) {
        QPixmap pm(16 * dpr, 16 * dpr);
        pm.setDevicePixelRatio(dpr);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QColor col = curveCol.isValid() ? curveCol : QColor(0x0F, 0x6C, 0xBD);
        p.setPen(QPen(col, 1.5));
        p.drawLine(QPointF(2.0, 11.0), QPointF(6.5, 6.0));
        p.drawLine(QPointF(6.5, 6.0), QPointF(10.0, 8.5));
        p.setPen(QPen(col, 2.2));
        p.drawLine(QPointF(13.0, 2.5), QPointF(13.0, 13.5));
        p.drawLine(QPointF(10.5, 4.5), QPointF(13.0, 4.5));
        p.drawLine(QPointF(10.5, 8.0), QPointF(13.0, 8.0));
        p.drawLine(QPointF(10.5, 11.5), QPointF(13.0, 11.5));
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

QIcon makeReverseAxisIcon(const QColor &strokeNormal)
{
    QIcon icon;
    auto buildState = [](const QColor &fg, bool checkedState) {
        QPixmap pm(32, 32);
        pm.setDevicePixelRatio(2.0);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QColor c = checkedState ? QColor(Qt::white) : fg;
        p.setPen(QPen(c, 1.6));
        p.drawLine(QPointF(3.0, 5.5), QPointF(13.0, 5.5));
        p.drawLine(QPointF(10.2, 3.2), QPointF(13.0, 5.5));
        p.drawLine(QPointF(10.2, 7.8), QPointF(13.0, 5.5));
        p.drawLine(QPointF(13.0, 10.5), QPointF(3.0, 10.5));
        p.drawLine(QPointF(5.8, 8.2), QPointF(3.0, 10.5));
        p.drawLine(QPointF(5.8, 12.8), QPointF(3.0, 10.5));
        p.end();
        return pm;
    };
    icon.addPixmap(buildState(strokeNormal, false), QIcon::Normal, QIcon::Off);
    icon.addPixmap(buildState(strokeNormal, true), QIcon::Normal, QIcon::On);
    return icon;
}

void registerMiniToolbarTranslations()
{
    static bool s_registered = false;
    if (s_registered)
        return;
    s_registered = true;
    auto reg = [](const char *en, const char *ja) {
        ToriGraphFullJapaneseTranslator::registerExtraTranslation(QString::fromUtf8(en),
                                                                  QString::fromUtf8(ja));
    };
    // Shape names are generic English words ("Square" is also a pen cap style, "Cross" a
    // fill pattern), so they are registered for this toolbar's tr() context only (H1).
    auto regCtx = [](const char *en, const char *ja) {
        ToriGraphFullJapaneseTranslator::registerContextTranslation(
                QStringLiteral("GraphMiniToolbar"), QString::fromUtf8(en), QString::fromUtf8(ja));
    };
    reg("Alt+F10: move the keyboard focus into this toolbar (Tab: next button, Esc: back to the graph)",
        "Alt+F10: キーボードでこのツールバーに移動 (Tab: 次のボタン、Esc: グラフに戻る)");
    reg("Select Symbol Shape", "シンボル形状を選択");
    regCtx("Color", "色");
    regCtx("Text color", "文字色");
    regCtx("More...", "その他...");
    regCtx("Line style", "線種");
    regCtx("Solid", "実線");
    regCtx("Dash", "破線");
    regCtx("Dot", "点線");
    regCtx("Dash dot", "一点鎖線");
    regCtx("Width %1 pt", "線幅 %1 pt");
    regCtx("Symbol %1 pt", "記号 %1 pt");
    regCtx("Size %1 pt", "文字 %1 pt");
    reg("Enter font size", "文字サイズを入力");
    reg("Axis labels and title (pt)", "目盛りラベルと軸タイトル (pt)");
    reg("Text size (pt)", "文字サイズ (pt)");
    reg("Change Line Style", "線種を変更");
    reg("Change Symbol Shape", "シンボル形状を変更");
    regCtx("Circle", "丸 (●)");
    regCtx("Square", "四角 (■)");
    regCtx("Up Triangle", "上三角 (▲)");
    regCtx("Down Triangle", "下三角 (▼)");
    regCtx("Diamond", "ひし形 (◆)");
    regCtx("Star", "星 (★)");
    regCtx("Cross", "バツ (×)");
    regCtx("Mean", "平均");
    regCtx("Off", "なし");
    reg("None (No Symbol)", "なし (シンボル非表示)");
    reg("None (Hide Line)", "なし (線を非表示)");
    reg("Decrease Line Width", "線幅を細くする");
    reg("Increase Line Width", "線幅を太くする");
    reg("Decrease Line Width (current: %1 pt)", "線幅を細くする (現在: %1 pt)");
    reg("Increase Line Width (current: %1 pt)", "線幅を太くする (現在: %1 pt)");
    reg("Line Width: %1 pt — click to choose a preset", "線幅: %1 pt (クリックでプリセットを選択)");
    reg("Line Width: Off (Scatter mode) — click to show line",
        "線幅: なし (散布図モード・クリックで線を表示)");
    reg("Line is hidden (Scatter mode) — click + or the width readout to show line",
        "線は非表示です (散布図モード)。+ または幅の数値を押すと線を表示します");
    reg("Show Line (currently hidden in Scatter mode)", "線を表示 (現在、散布図モードで非表示)");
    reg("Decrease Symbol Size", "シンボルを小さくする");
    reg("Increase Symbol Size", "シンボルを大きくする");
    reg("Decrease Symbol Size (current: %1 pt)", "シンボルを小さくする (現在: %1 pt)");
    reg("Increase Symbol Size (current: %1 pt)", "シンボルを大きくする (現在: %1 pt)");
    reg("Symbol Size: %1 pt — click to choose a preset",
        "シンボルサイズ: %1 pt (クリックでプリセットを選択)");
    reg("Symbol Size: Off — click to show symbols", "シンボルサイズ: なし (クリックでシンボルを表示)");
    reg("Symbols are hidden — click + or the size readout to show symbols",
        "シンボルは非表示です。+ またはサイズの数値を押すとシンボルを表示します");
    reg("Show Symbols (currently hidden)", "シンボルを表示 (現在非表示)");
    reg("Match Y-Right Axis Color", "右Y軸の色をこの曲線に合わせる");
    reg("Match Right-Y Axis Color", "右Y軸の色を曲線に合わせる");
    reg("Clear Masked Points", "マスク点をすべて解除");
    reg("Hide Error Bars", "エラーバーを非表示");
    reg("Show Error Bars", "エラーバーを表示");
    reg("Attach Adjacent Error Column (%1)", "隣接するエラー列 (%1) をエラーバーとして追加");
    reg("Add Error Bars / Error Band...", "エラーバー / エラーバンドを追加...");
    reg("Add Error Band...", "エラーバンドを追加...");
    reg("No adjacent Y-error column found. Open Add Error Bars... to choose an error column or percentage.",
        "隣接する Y エラー列が見つかりません。「エラーバーの追加...」から列または割合を指定してください。");
    reg("Rescale This Axis", "この軸を再スケール");
    reg("Reverse Axis", "軸を反転");
    reg("Scale: Log10 — click for Linear", "スケール: 対数 (Log10) (クリックで線形)");
    reg("Scale: Linear — click for Log10", "スケール: 線形 (クリックで対数 Log10)");
    reg("Reverse Axis: On — click for Normal", "軸を反転: オン (クリックで通常)");
    reg("Reverse Axis: Off — click to Reverse", "軸を反転: オフ (クリックで反転)");
    reg("Ticks: Inward — click for Outward", "目盛り: 内向き (クリックで外向き)");
    reg("Ticks: Outward — click for Inward", "目盛り: 外向き (クリックで内向き)");
    reg("Opposite Axis Line: On — click to Hide", "対向軸線: オン (クリックで非表示)");
    reg("Opposite Axis Line: Off — click to Show", "対向軸線: オフ (クリックで表示)");
    reg("Toggle y = 0 Reference Line", "y = 0 参照線の表示切替");
    reg("Toggle x = 0 Reference Line", "x = 0 参照線の表示切替");
    reg("y = 0 Reference Line: On — click to Remove", "y = 0 参照線: オン (クリックで削除)");
    reg("y = 0 Reference Line: Off — click to Add", "y = 0 参照線: オフ (クリックで追加)");
    reg("x = 0 Reference Line: On — click to Remove", "x = 0 参照線: オン (クリックで削除)");
    reg("x = 0 Reference Line: Off — click to Add", "x = 0 参照線: オフ (クリックで追加)");
    reg("Add Mean Reference Line", "平均値の参照線を追加");
    reg("Add Reference Line...", "参照線を追加...");
    reg("Rescale All (Ctrl+R)", "再スケール (Ctrl+R)");
    reg("Box Inward Frame", "四辺枠 (内向き目盛り)");
    reg("Open-L Frame", "L字枠");
    reg("Select Text Color", "文字色を選択");
    reg("Change Text Color", "文字色を変更");
    reg("Grayscale & Basic", "グレースケール・基本色");
    reg("Custom Color...", "カスタム色...");
    reg("Toggle Subscript", "下付き文字を切替");
    reg("Toggle Superscript", "上付き文字を切替");
    reg("Subscript (x\u2082)", "下付き文字 (x\u2082)");
    reg("Superscript (x\u00B2)", "上付き文字 (x\u00B2)");
    reg("Edit Labels", "項目を編集");
    reg("Edit individual legend labels inline (double-click any line for sub/superscripts)",
        "凡例の各行を個別にインライン編集します (上付き・下付きも対応)");
    reg("Line %1: %2", "行 %1: %2");
    reg("Reset the legend to the default curve names? Manual edits to legend labels will be overwritten.",
        "凡例を既定の曲線名に戻しますか? 手動で編集した凡例テキストは上書きされます。");
    reg("Decrease Text Font Size", "文字サイズを小さくする");
    reg("Increase Text Font Size", "文字サイズを大きくする");
    reg("Lock Aspect", "縦横比固定");
    reg("Lock / Unlock Aspect Ratio (Free Resize)", "縦横比固定 / 自由リサイズを切替");
    reg("Toggle Aspect Ratio Lock", "縦横比固定の切替");
    reg("Open full Axis settings dialog", "軸の詳細設定ダイアログを開く");
    reg("Open full Curve settings dialog", "曲線の詳細設定ダイアログを開く");
    reg("Open full Legend / Text settings dialog", "凡例・テキストの詳細設定ダイアログを開く");
    reg("Open full Layer / Page settings dialog", "レイヤ・ページの詳細設定ダイアログを開く");
    // Direct-click 3-band smart popover strings (context-scoped, zero competitor branding)
    regCtx("Selected Graph Element", "選択されたグラフ要素");
    regCtx("Bottom X Axis — Scale & Frame", "下X軸 — スケール・枠・目盛");
    regCtx("Left Y Axis — Scale & Frame", "左Y軸 — スケール・枠・目盛");
    regCtx("Top Frame (X Scale & Frame)", "上枠線（X軸スケール・枠）");
    regCtx("Top X Axis — Scale & Frame", "上X軸 — スケール・枠・目盛");
    regCtx("Right Frame (Y Scale & Frame)", "右枠線（Y軸スケール・枠）");
    regCtx("Right Y Axis — Scale & Frame", "右Y軸 — スケール・枠・目盛");
    regCtx("Bottom X Axis — Tick Numbers", "下X軸 — 目盛数字");
    regCtx("Left Y Axis — Tick Numbers", "左Y軸 — 目盛数字");
    regCtx("Top X Axis — Tick Numbers", "上X軸 — 目盛数字");
    regCtx("Right Y Axis — Tick Numbers", "右Y軸 — 目盛数字");
    regCtx("Bottom X Axis Label", "下X軸ラベル");
    regCtx("Left Y Axis Label", "左Y軸ラベル");
    regCtx("Top X Axis Label", "上X軸ラベル");
    regCtx("Right Y Axis Label", "右Y軸ラベル");
    regCtx("Graph Title", "グラフタイトル");
    regCtx("Legend", "凡例");
    regCtx("Text Label", "テキストラベル");
    regCtx("Curve: %1", "曲線: %1");
    regCtx("Plot Area & Frame", "グラフ枠・ページ");
    regCtx("Arrow / Line", "矢印・直線");
    regCtx("Reference Line", "基準線");
    regCtx("Min", "最小");
    regCtx("Max", "最大");
    regCtx("Step", "目盛間隔");
    regCtx("Axis Minimum", "軸の最小値");
    regCtx("Axis Maximum", "軸の最大値");
    regCtx("Tick Interval", "目盛間隔");
    regCtx("Auto", "自動");
    regCtx("Auto (%1)", "自動(%1)");
    regCtx("Log10 ticks use powers of 10", "対数軸の目盛は10のべき乗で自動配置されます");
    regCtx("Modify Axis Scale", "軸スケールを変更");
    regCtx("Font", "フォント");
    regCtx("Select Font Family", "フォント種類を選択");
    regCtx("Other Typeface...", "その他のフォント...");
    regCtx("Change Font", "フォントを変更");
    regCtx("Bold", "太字");
    regCtx("Italic", "斜体");
    regCtx("Toggle Bold", "太字を切替");
    regCtx("Toggle Italic", "斜体を切替");
    regCtx("Change Text Style", "文字スタイルを変更");
    regCtx("Label Text", "ラベル文字");
    regCtx("Legend or Annotation Text", "凡例・注釈テキスト");
    regCtx("Enter label text...", "ラベル文字を入力...");
    regCtx("Insert Greek / Symbol", "ギリシャ文字・記号を挿入");
    regCtx("Edit Text", "テキストを編集");
    regCtx("Row %1", "行 %1");
    regCtx("Select Legend Row to Edit", "編集する凡例行を選択");
    regCtx("Invalid axis scale value", "軸スケールの値が不正です");
    regCtx("Edit Legend / Annotation", "凡例・テキストを編集");
    regCtx("Inward", "内向");
    regCtx("Outward", "外向");
    regCtx("Log", "対数");
    regCtx("Ticks %1 pt", "目盛 %1 pt");
    regCtx("Title %1 pt", "題 %1 pt");
    regCtx("Box", "枠");
    regCtx("Place", "自動配置");
    regCtx("Horiz", "横並び");
    regCtx("Axis Break...", "軸の途中省略...");
    regCtx("Select Text Color (tick numbers & axis title, this axis only)",
           "文字色を選択（目盛り数字・軸タイトル、この軸のみ）");
    regCtx("Tick numbers font: %1 — %2", "目盛り数字のフォント: %1 — %2");
    regCtx("Toggle Bold for tick numbers — %1", "目盛り数字の太字を切替 — %1");
    regCtx("Toggle Italic for tick numbers — %1", "目盛り数字の斜体を切替 — %1");
    regCtx("Select Axis Title Color (this axis only)", "軸タイトルの文字色を選択（この軸のみ）");
}

QString formatCompactPt(double val)
{
    const double rounded = std::round(val * 10.0) / 10.0;
    if (std::fabs(rounded - std::round(rounded)) < 1e-4)
        return QString::number(static_cast<int>(std::lround(rounded)));
    return QString::number(rounded, 'f', 1);
}

bool legendTextAllLinesEndWithTag(const QString &text, const QString &closeTag)
{
    static const QRegularExpression reTokens(
            QStringLiteral("^(\\s*(?:\\\\[cp]\\{[^}]*\\}|\\\\l\\([^)]*\\))\\s*)*"));
    const QStringList lines = text.split(QLatin1Char('\n'));
    bool anyLabel = false;
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);
        const QRegularExpressionMatch m = reTokens.match(line);
        const int start = m.hasMatch() ? m.capturedLength(0) : 0;
        const QString label = line.mid(start).trimmed();
        if (label.isEmpty())
            continue;
        anyLabel = true;
        if (!label.endsWith(closeTag))
            return false;
    }
    return anyLabel;
}

QString readableLegendLinePreview(Graph *g, const QString &rawLine)
{
    static const QRegularExpression reTok(
            QStringLiteral("^(\\s*(?:\\\\[cp]\\{(\\d+)\\}|\\\\l\\((\\d+)\\))\\s*)*"));
    static const QRegularExpression rePlaceholder(QStringLiteral("^%\\((\\d+)\\)$"));
    QString line = rawLine;
    if (line.endsWith(QLatin1Char('\r')))
        line.chop(1);
    const QRegularExpressionMatch m = reTok.match(line);
    QString label = m.hasMatch() ? line.mid(m.capturedLength(0)).trimmed() : line.trimmed();
    const QRegularExpressionMatch pm = rePlaceholder.match(label);
    if (pm.hasMatch() && g) {
        const int idx = pm.captured(1).toInt() - 1;
        if (idx >= 0 && idx < g->curves()) {
            const QString resolved = g->resolvedAutoCurveLabel(idx);
            if (!resolved.isEmpty())
                label = resolved;
            else if (g->curve(idx))
                label = g->curve(idx)->title().text();
        }
    }
    label.remove(QRegularExpression(QStringLiteral("<[^>]+>")));
    return label.trimmed();
}

double effectivePenWidthF(const QPen &pen, double fallback = 1.0)
{
    if (pen.widthF() > 0.0)
        return pen.widthF();
    if (pen.width() > 0)
        return double(pen.width());
    return fallback;
}

struct MiniBarPalette {
    QColor surfaceBg { 0xFF, 0xFF, 0xFF };
    QColor surfaceAltBg { 0xF8, 0xFA, 0xFC };
    QColor borderStrong { 0xC8, 0xD1, 0xDC };
    QColor borderSubtle { 0xE2, 0xE8, 0xF0 };
    QColor textPrimary { 0x1E, 0x29, 0x3B };
    QColor accent { 0x0F, 0x6C, 0xBD };
    QColor accentHover { 0x11, 0x5E, 0xA3 };
    QColor accentSoftBg { 0xEF, 0xF6, 0xFF };
};

MiniBarPalette miniBarPalette()
{
    return MiniBarPalette {};
}

} // namespace

bool GraphMiniToolbar::s_enabled = true;
QPointer<GraphMiniToolbar> GraphMiniToolbar::s_instance = nullptr;
QPointer<QCoreApplication> GraphMiniToolbar::s_bound_app = nullptr;
bool GraphMiniToolbar::s_shutting_down = false;

GraphMiniToolbar::GraphMiniToolbar(QWidget *parent)
    : QFrame(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus),
      d_layout(nullptr),
      d_popup_timer(nullptr),
      d_target(TargetCanvas),
      d_graph(nullptr),
      d_axis_id(QwtPlot::xBottom),
      d_curve_index(-1),
      d_legend(nullptr),
      d_popup_pending(false),
      d_filter_installed(false),
      d_in_modal_dialog(false)
{
    registerMiniToolbarTranslations();
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    setFocusPolicy(Qt::NoFocus);
    setObjectName(QStringLiteral("GraphMiniToolbar"));
    setToolTip(tr("Alt+F10: move the keyboard focus into this toolbar (Tab: next button, Esc: back to the graph)"));

    auto *rows = new QVBoxLayout(this);
    rows->setContentsMargins(5, 4, 5, 4);
    rows->setSpacing(3);

    d_header_badge_lbl = new QLabel(this);
    d_header_badge_lbl->setObjectName(QStringLiteral("MiniTargetHeaderLabel"));
    d_header_badge_lbl->setAccessibleName(tr("Selected Graph Element"));
    d_header_badge_lbl->setMinimumWidth(0);
    d_header_badge_lbl->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    d_header_badge_lbl->setProperty("miniHeaderBadge", true);
    rows->addWidget(d_header_badge_lbl);

    d_primary_row_layout = new QHBoxLayout();
    d_primary_row_layout->setContentsMargins(0, 0, 0, 0);
    d_primary_row_layout->setSpacing(2);
    rows->addLayout(d_primary_row_layout);

    d_layout = new QHBoxLayout();
    d_layout->setContentsMargins(0, 0, 0, 0);
    d_layout->setSpacing(2);
    rows->addLayout(d_layout);

    d_rows_layout = rows;

    d_popup_timer = new QTimer(this);
    d_popup_timer->setSingleShot(true);
    d_popup_timer->setInterval(kPopupDelayMs);
    connect(d_popup_timer, &QTimer::timeout, this, &GraphMiniToolbar::onPopupTimerTimeout);

    // One timer each, restarted by the latest change: a check left over from an earlier focus
    // change must not end a later activation or dismiss a later popup.
    d_activation_timer = new QTimer(this);
    d_activation_timer->setSingleShot(true);
    d_activation_timer->setInterval(400);
    connect(d_activation_timer, &QTimer::timeout, this, [this]() { d_activating = false; });
    d_background_timer = new QTimer(this);
    d_background_timer->setObjectName(QStringLiteral("MiniToolbarBackgroundTimer"));
    d_background_timer->setSingleShot(true);
    d_background_timer->setInterval(400);
    connect(d_background_timer, &QTimer::timeout, this, [this]() {
        if ((d_keyboard_mode || isVisible())
            && QGuiApplication::applicationState() != Qt::ApplicationActive) {
            if (d_keyboard_mode)
                leaveKeyboardFocus(false);
            else
                cancelScheduledAndHide();
        }
    });
    connect(qApp, &QGuiApplication::applicationStateChanged, this,
            [this](Qt::ApplicationState state) {
                if (state == Qt::ApplicationActive)
                    d_background_timer->stop();
            });

    applyThemeStyle();
}

GraphMiniToolbar::~GraphMiniToolbar()
{
    if (d_popup_timer)
        d_popup_timer->stop();
    if (d_filter_installed && qApp) {
        qApp->removeEventFilter(this);
        d_filter_installed = false;
    }
    if (s_instance.data() == this)
        s_instance.clear();
}

void GraphMiniToolbar::shutdownForQuit()
{
    d_in_modal_dialog = false;
    d_keyboard_mode = false;
    d_activating = false;
    d_popup_pending = false;
    if (d_popup_timer && d_popup_timer->isActive())
        d_popup_timer->stop();
    if (d_filter_installed && qApp) {
        qApp->removeEventFilter(this);
        d_filter_installed = false;
    }
    if (isVisible())
        hide();
    if (s_instance.data() == this)
        s_instance.clear();
    deleteLater();
}

GraphMiniToolbar *GraphMiniToolbar::instance()
{
    if (!qApp || QCoreApplication::closingDown())
        return nullptr;
    if (s_bound_app.data() != qApp) {
        s_bound_app = qApp;
        s_shutting_down = false;
        QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, []() {
            s_shutting_down = true;
            if (GraphMiniToolbar *bar = s_instance.data())
                bar->shutdownForQuit();
        });
    }
    if (s_shutting_down)
        return nullptr;
    if (!s_instance)
        s_instance = new GraphMiniToolbar(nullptr);
    return s_instance.data();
}

void GraphMiniToolbar::setMiniToolbarEnabled(bool enabled)
{
    s_enabled = enabled;
    if (!enabled) {
        if (GraphMiniToolbar *bar = instance())
            bar->cancelScheduledAndHide();
    }
}

bool GraphMiniToolbar::isMiniToolbarEnabled()
{
    return s_enabled;
}

Graph *GraphMiniToolbar::currentGraph() const
{
    return d_graph.data();
}

void GraphMiniToolbar::applyThemeStyle()
{
    static bool s_applying = false;
    if (s_applying)
        return;
    s_applying = true;
    const auto pal = miniBarPalette();
    const QString qss = QStringLiteral(
            "QFrame#GraphMiniToolbar {"
            "  background-color: %1;"
            "  border: 1px solid %2;"
            "  border-radius: 8px;"
            "}"
            "QToolButton {"
            "  font-family: 'Yu Gothic UI', 'Segoe UI', 'Meiryo UI', sans-serif;"
            "  font-size: 10pt;"
            "  font-weight: 600;"
            "  color: %3;"
            "  background-color: %4;"
            "  border: 1px solid %5;"
            "  border-radius: 5px;"
            "  padding: 1px 4px;"
            "  min-height: 22px;"
            "}"
            "QToolButton[miniStepper=\"true\"] {"
            "  padding: 1px 3px;"
            "}"
            "QToolButton[miniReadout=\"true\"] {"
            "  font-size: 9.5pt;"
            "  font-weight: 600;"
            "  padding: 1px 3px;"
            "}"
            "QToolButton:hover {"
            "  background-color: %6;"
            "  color: %7;"
            "  border-color: %7;"
            "}"
            "QToolButton:checked {"
            "  background-color: %7;"
            "  color: #FFFFFF;"
            "  border-color: %8;"
            "}"
            "QToolButton:disabled {"
            "  color: #94A3B8;"
            "  background-color: #F1F5F9;"
            "  border-color: %5;"
            "}"
            "QLabel[miniReadoutLabel=\"true\"] {"
            "  font-family: 'Yu Gothic UI', 'Segoe UI', 'Meiryo UI', sans-serif;"
            "  font-size: 9.5pt;"
            "  font-weight: 600;"
            "  color: %3;"
            "  padding: 0 3px;"
            "  background: transparent;"
            "}"
            "QLabel#MiniTargetHeaderLabel {"
            "  font-family: 'Yu Gothic UI', 'Segoe UI', 'Meiryo UI', sans-serif;"
            "  font-size: 8.5pt;"
            "  font-weight: 700;"
            "  color: %7;"
            "  background-color: %6;"
            "  border: 1px solid %5;"
            "  border-radius: 4px;"
            "  padding: 1px 6px;"
            "}"
            "QLineEdit[miniInlineEdit=\"true\"] {"
            "  font-family: 'Arial', 'Yu Gothic UI', sans-serif;"
            "  font-size: 9.5pt;"
            "  font-weight: 400;"
            "  color: %3;"
            "  background-color: #FFFFFF;"
            "  border: 1px solid %2;"
            "  border-radius: 4px;"
            "  padding: 1px 5px;"
            "  min-height: 24px;"
            "}"
            "QLineEdit[miniInlineEdit=\"true\"]:focus {"
            "  border: 1.5px solid %7;"
            "}"
            "QLineEdit[miniInlineEdit=\"true\"]:disabled {"
            "  background-color: #F1F5F9;"
            "  color: #94A3B8;"
            "}"
            "QLineEdit[miniInvalid=\"true\"] {"
            "  border: 1.5px solid #DC2626;"
            "  background-color: #FEF2F2;"
            "}")
                          .arg(pal.surfaceBg.name(), pal.borderStrong.name(),
                               pal.textPrimary.name(), pal.surfaceAltBg.name(),
                               pal.borderSubtle.name(), pal.accentSoftBg.name(),
                               pal.accent.name(), pal.accentHover.name());
    const QFont btnFont(QStringLiteral("Yu Gothic UI"), 10, QFont::DemiBold);
    if (font() != btnFont)
        setFont(btnFont);
    if (styleSheet() != qss)
        setStyleSheet(qss);
    s_applying = false;
}

void GraphMiniToolbar::cancelScheduledAndHide()
{
    // H5: while the activation moves from the main window to the bar (Alt+F10), the MDI area
    // reports "no active sub-window" and the application window asks the bar to hide.
    if (d_keyboard_mode && d_activating && d_graph && d_graph->isVisible())
        return;
    d_popup_pending = false;
    if (d_popup_timer && d_popup_timer->isActive())
        d_popup_timer->stop();
    if (isVisible()) {
        hide();
    } else if (d_filter_installed && qApp && !d_in_modal_dialog) {
        qApp->removeEventFilter(this);
        d_filter_installed = false;
    }
}

void GraphMiniToolbar::ensureEventFilterInstalled()
{
    if (!d_filter_installed && qApp) {
        qApp->installEventFilter(this);
        d_filter_installed = true;
    }
}

namespace {
QElapsedTimer &keyboardExitGraceClock()
{
    static QElapsedTimer clock;
    return clock;
}

bool isInKeyboardExitGrace()
{
    return keyboardExitGraceClock().isValid() && keyboardExitGraceClock().elapsed() < 350;
}
} // namespace

void GraphMiniToolbar::schedulePopup(const QPoint &globalPos)
{
    if (d_keyboard_mode) {
        // Do NOT flush here: popupFor*() already updated d_target/d_graph/d_axis_id/d_legend.
        // Hide before changing window flags and restore activation to the graph window so X11
        // and Win32 do not cancel d_popup_pending via a delayed deactivate event.
        const QPointer<QWidget> back = d_return_focus;
        QWidget *hostWin = (back && back->window()) ? back->window()
                         : (d_graph && d_graph->window()) ? d_graph->window()
                                                          : nullptr;
        d_return_focus.clear();
        if (QWidget *fw = QApplication::focusWidget(); fw && (fw == this || isAncestorOf(fw)))
            fw->clearFocus();
        d_keyboard_mode = false;
        d_activating = false;
        keyboardExitGraceClock().start();
        if (hostWin)
            hostWin->activateWindow();
        if (isVisible())
            hide();
        if (!(windowFlags() & Qt::WindowDoesNotAcceptFocus))
            setAcceptsFocus(false);
        if (hostWin)
            hostWin->activateWindow();
    }
    d_scheduled_global_pos = globalPos;
    d_press_origin_global = globalPos;
    d_popup_pending = true;
    scheduleClock().start();
    ensureEventFilterInstalled();
    d_popup_timer->start(kPopupDelayMs);
}

static void clearRowWidgets(QHBoxLayout *row, QObject *filterOwner = nullptr)
{
    if (!row)
        return;
    QLayoutItem *child = nullptr;
    while ((child = row->takeAt(0)) != nullptr) {
        if (QWidget *w = child->widget()) {
            if (w->hasFocus())
                w->clearFocus();
            if (filterOwner)
                w->removeEventFilter(filterOwner);
            w->setObjectName(QString());
            w->hide();
            w->deleteLater();
        }
        delete child;
    }
}

static void setInlineEditInvalid(QLineEdit *ed, bool invalid, const QString &tooltip)
{
    if (!ed)
        return;
    ed->setProperty("miniInvalid", invalid);
    if (!tooltip.isEmpty())
        ed->setToolTip(tooltip);
    if (QStyle *st = ed->style()) {
        st->unpolish(ed);
        st->polish(ed);
    }
    ed->update();
}

static QString shortFontFamilyLabel(const QString &family)
{
    QString f = family.trimmed();
    if (f.isEmpty())
        f = QStringLiteral("Arial");
    if (f.length() > 11)
        return f.left(10) + QStringLiteral("\u2026 \u25BE");
    return f + QStringLiteral(" \u25BE");
}

static QStringList splitLegendLinesPreservingEmptyMini(const QString &raw)
{
    QString norm = raw;
    norm.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    norm.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    if (norm.isEmpty())
        return QStringList{ QString() };
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    return norm.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
#else
    return norm.split(QLatin1Char('\n'), QString::KeepEmptyParts);
#endif
}

void GraphMiniToolbar::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    if (d_emphasized_band != 1 && d_emphasized_band != 2)
        return;

    QList<QHBoxLayout *> bandRows;
    if (d_emphasized_band == 1) {
        if (d_primary_row_layout)
            bandRows.append(d_primary_row_layout);
        bandRows += d_primary_extra_rows;
    } else {
        if (d_layout)
            bandRows.append(d_layout);
        bandRows += d_extra_rows;
    }

    QList<QRect> rowRects;
    bool stopAtUtility = false;
    for (QHBoxLayout *row : bandRows) {
        if (!row || stopAtUtility)
            continue;
        QRect rowRect;
        for (int i = 0; i < row->count(); ++i) {
            QWidget *w = row->itemAt(i)->widget();
            if (!w || w->isHidden())
                continue;
            if (d_emphasized_band == 2) {
                auto isBandStop = [this](const QString &nm) {
                    return nm == QLatin1String("MiniMoreActions")
                            || nm == QLatin1String("MiniFormatPainter")
                            || nm.contains(QLatin1String("Details"))
                            || (d_target == TargetAxis && d_emphasize_tick_text
                                && nm == QLatin1String("MiniAxisTitleFontDec"));
                };
                if (isBandStop(w->objectName())) {
                    stopAtUtility = true;
                    break;
                }
                if (auto *f = qobject_cast<QFrame *>(w); f && f->frameShape() == QFrame::VLine) {
                    // Skip trailing separator right before excluded controls.
                    if (i + 1 < row->count()) {
                        QWidget *nw = row->itemAt(i + 1)->widget();
                        if (nw && isBandStop(nw->objectName())) {
                            stopAtUtility = true;
                            break;
                        }
                    }
                }
            }
            const QRect g = w->geometry();
            if (g.isValid() && !g.isEmpty())
                rowRect = rowRect.isValid() ? rowRect.united(g) : g;
        }
        if (rowRect.isValid() && !rowRect.isEmpty())
            rowRects.append(rowRect.adjusted(-3, -1, 3, 1));
    }
    if (rowRects.isEmpty())
        return;

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(QColor(0xF8, 0xFB, 0xFF));
    p.setPen(QPen(QColor(0x93, 0xC5, 0xFD), 1.0));
    for (const QRect &rr : rowRects)
        p.drawRoundedRect(QRectF(rr), 4.5, 4.5);
}

void GraphMiniToolbar::clearPrimaryRow()
{
    if (QWidget *fw = QApplication::focusWidget(); fw && (fw == this || isAncestorOf(fw)))
        fw->clearFocus();
    d_axis_min_edit.clear();
    d_axis_max_edit.clear();
    d_axis_step_edit.clear();
    d_title_inline_edit.clear();
    d_legend_inline_edit.clear();
    d_legend_inline_prefix.clear();
    d_legend_inline_multiline = false;
    if (d_primary_row_layout)
        clearRowWidgets(d_primary_row_layout, this);
    for (QHBoxLayout *row : d_primary_extra_rows) {
        clearRowWidgets(row, this);
        if (d_rows_layout)
            d_rows_layout->removeItem(row);
        delete row;
    }
    d_primary_extra_rows.clear();
    if (d_primary_row_layout) {
        d_primary_row_layout->setContentsMargins(0, 0, 0, 0);
        d_primary_row_layout->invalidate();
    }
    if (d_rows_layout)
        d_rows_layout->invalidate();
}

void GraphMiniToolbar::clearButtons()
{
    if (QWidget *fw = QApplication::focusWidget(); fw && (fw == this || isAncestorOf(fw)))
        fw->clearFocus();
    clearPrimaryRow();
    if (d_layout)
        clearRowWidgets(d_layout, this);
    for (QHBoxLayout *row : d_extra_rows) {
        clearRowWidgets(row, this);
        if (d_rows_layout)
            d_rows_layout->removeItem(row);
        delete row;
    }
    d_extra_rows.clear();
    if (d_layout)
        d_layout->invalidate();
    if (d_rows_layout)
        d_rows_layout->invalidate();
    d_emphasized_band = 0;
}

void GraphMiniToolbar::updateHeaderBadge()
{
    if (!d_header_badge_lbl)
        return;
    QString text;
    QString tip;
    Plot *p = d_graph ? d_graph->plotWidget() : nullptr;
    switch (d_target) {
    case TargetAxis: {
        const bool mirrorX = p
                && (p->isMirrorOppositeAxis(QwtPlot::xBottom, QwtPlot::xTop)
                    || !p->axisEnabled(QwtPlot::xTop));
        const bool mirrorY = p
                && (p->isMirrorOppositeAxis(QwtPlot::yLeft, QwtPlot::yRight)
                    || !p->axisEnabled(QwtPlot::yRight));
        if (d_axis_id == QwtPlot::xBottom) {
            text = d_emphasize_tick_text ? tr("Bottom X Axis — Tick Numbers")
                                         : tr("Bottom X Axis — Scale & Frame");
        } else if (d_axis_id == QwtPlot::yLeft) {
            text = d_emphasize_tick_text ? tr("Left Y Axis — Tick Numbers")
                                         : tr("Left Y Axis — Scale & Frame");
        } else if (d_axis_id == QwtPlot::xTop) {
            if (d_emphasize_tick_text)
                text = tr("Top X Axis — Tick Numbers");
            else if (mirrorX)
                text = tr("Top Frame (X Scale & Frame)");
            else
                text = tr("Top X Axis — Scale & Frame");
        } else {
            if (d_emphasize_tick_text)
                text = tr("Right Y Axis — Tick Numbers");
            else if (mirrorY)
                text = tr("Right Frame (Y Scale & Frame)");
            else
                text = tr("Right Y Axis — Scale & Frame");
        }
        break;
    }
    case TargetAxisTitle:
        if (d_axis_id == QwtPlot::xBottom)
            text = tr("Bottom X Axis Label");
        else if (d_axis_id == QwtPlot::yLeft)
            text = tr("Left Y Axis Label");
        else if (d_axis_id == QwtPlot::xTop)
            text = tr("Top X Axis Label");
        else
            text = tr("Right Y Axis Label");
        break;
    case TargetGraphTitle:
        text = tr("Graph Title");
        break;
    case TargetLegend:
        text = (d_graph && d_legend == d_graph->legend()) ? tr("Legend") : tr("Text Label");
        break;
    case TargetCurve: {
        QString cname;
        if (d_graph && d_curve_index >= 0 && d_curve_index < d_graph->curves()) {
            cname = d_graph->resolvedAutoCurveLabel(d_curve_index);
            if (cname.trimmed().isEmpty() && d_graph->curve(d_curve_index))
                cname = d_graph->curve(d_curve_index)->title().text();
            cname.remove(QRegularExpression(QStringLiteral("<[^>]+>")));
            cname = cname.trimmed();
        }
        tip = tr("Curve: %1").arg(cname);
        if (cname.length() > 26)
            cname = cname.left(25) + QStringLiteral("\u2026");
        text = tr("Curve: %1").arg(cname);
        break;
    }
    case TargetCanvas:
        text = tr("Plot Area & Frame");
        break;
    case TargetArrow:
        text = tr("Arrow / Line");
        break;
    case TargetReferenceLine:
        text = tr("Reference Line");
        break;
    }
    d_header_badge_lbl->setText(text);
    d_header_badge_lbl->setToolTip(tip.isEmpty() ? text : tip);
    d_header_badge_lbl->setAccessibleName(text);
}

void GraphMiniToolbar::updateRowEmphasis()
{
    if (d_target == TargetAxis)
        d_emphasized_band = d_emphasize_tick_text ? 2 : 1;
    else if (d_target == TargetAxisTitle || d_target == TargetGraphTitle
             || d_target == TargetLegend)
        d_emphasized_band = 1;
    else
        d_emphasized_band = 0;
    update();
}

void GraphMiniToolbar::enableInlineLineEditFocus(QLineEdit *ed)
{
    if (!ed)
        return;
    ed->setProperty("miniInlineEdit", true);
    ed->setProperty("_syncedText", ed->text());
    ed->setProperty("miniInvalid", false);
    ed->setFocusPolicy(Qt::StrongFocus);
    ed->installEventFilter(this);
    connect(ed, &QLineEdit::textEdited, this, [ed]() {
        if (ed->property("miniInvalid").toBool())
            setInlineEditInvalid(ed, false, ed->accessibleName());
    });
}

void GraphMiniToolbar::activateFocusForWidget(QWidget *target)
{
    if (!isVisible() || !target || !isAncestorOf(target))
        return;
    const bool wasKeyboard = d_keyboard_mode;
    const bool hadFocus = target->hasFocus();
    if (!d_keyboard_mode) {
        QWidget *fw = QApplication::focusWidget();
        if (!fw && d_graph && d_graph->window())
            fw = d_graph->window()->focusWidget();
        if (fw && fw != this && !isAncestorOf(fw))
            d_return_focus = fw;
        else if (d_graph)
            d_return_focus = d_graph.data();
        d_keyboard_mode = true;
        d_activating = true;
        d_activation_timer->start();
        setAcceptsFocus(true);
    }
    activateWindow();
    QPointer<QWidget> guard(target);
    QTimer::singleShot(0, this, [guard, wasKeyboard, hadFocus]() {
        if (guard && guard->isVisible() && guard->isEnabled()) {
            guard->setFocus(Qt::MouseFocusReason);
            if (auto *le = qobject_cast<QLineEdit *>(guard.data());
                le && (!wasKeyboard || !hadFocus)) {
                le->selectAll();
            }
        }
    });
}

bool GraphMiniToolbar::flushDirtyInlineEdits()
{
    if (d_committing_inline || !d_graph)
        return d_graph != nullptr;
    auto isDirty = [](const QPointer<QLineEdit> &ed) -> bool {
        return ed && ed->isEnabled() && ed->text() != ed->property("_syncedText").toString();
    };
    if (d_target == TargetAxis) {
        if (isDirty(d_axis_min_edit) || isDirty(d_axis_max_edit) || isDirty(d_axis_step_edit))
            return tryCommitAxisInlineScale();
    } else if (d_target == TargetAxisTitle || d_target == TargetGraphTitle) {
        if (isDirty(d_title_inline_edit))
            onTitleInlineTextCommit();
    } else if (d_target == TargetLegend) {
        if (isDirty(d_legend_inline_edit))
            onLegendInlineTextCommit();
    }
    return d_graph != nullptr;
}

int GraphMiniToolbar::resolveScaleTargetAxis(const Graph *g, int axisId) const
{
    if (!g || !g->plotWidget())
        return axisId;
    const Plot *p = g->plotWidget();
    if (axisId == QwtPlot::xTop
        && (p->isMirrorOppositeAxis(QwtPlot::xBottom, QwtPlot::xTop)
            || !p->axisEnabled(QwtPlot::xTop))) {
        return QwtPlot::xBottom;
    }
    if (axisId == QwtPlot::yRight
        && (p->isMirrorOppositeAxis(QwtPlot::yLeft, QwtPlot::yRight)
            || !p->axisEnabled(QwtPlot::yRight))) {
        return QwtPlot::yLeft;
    }
    return axisId;
}

QString GraphMiniToolbar::pickFontFamilyMenu(QWidget *anchorWidget, const QString &currentFamily)
{
    if (!d_graph || ApplicationWindow::isNonInteractiveContext(d_graph))
        return QString();
    QMenu menu;
    const QStringList families = {
        QStringLiteral("Arial"),       QStringLiteral("Helvetica"),
        QStringLiteral("Times New Roman"), QStringLiteral("Calibri"),
        QStringLiteral("DejaVu Sans"), QStringLiteral("Yu Gothic UI"),
        QStringLiteral("Meiryo UI"),   QStringLiteral("MS Gothic"),
        QStringLiteral("MS Mincho"),   QStringLiteral("Symbol")
    };
    const QString curNorm = currentFamily.trimmed();
    for (const QString &fam : families) {
        QAction *act = menu.addAction(fam);
        act->setData(fam);
        act->setCheckable(true);
        if (fam.compare(curNorm, Qt::CaseInsensitive) == 0)
            act->setChecked(true);
    }
    menu.addSeparator();
    QAction *otherAct = menu.addAction(tr("Other Typeface..."));

    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> safeG(d_graph);
    QAction *picked = execNonOverlappingMenu(menu, anchorWidget);
    if (!self)
        return QString();
    if (picked == otherAct && safeG) {
        const QFont initial(curNorm.isEmpty() ? QStringLiteral("Arial") : curNorm);
        QWidget *dlgParent = safeG->window();
        if (dlgParent == safeG.data())
            dlgParent = nullptr;
        SafeWidgetGuard<QFontDialog> dlgGuard{
            QPointer<QFontDialog>(new QFontDialog(initial, dlgParent))
        };
        if (!dlgGuard.ptr) {
            d_in_modal_dialog = false;
            return QString();
        }
        dlgGuard.ptr->setWindowTitle(tr("Select Font Family"));
        const int res = dlgGuard.ptr->exec();
        if (!self)
            return QString();
        if (!dlgGuard.ptr) {
            d_in_modal_dialog = false;
            return QString();
        }
        const bool ok = (res == QDialog::Accepted);
        const QFont chosen = ok ? dlgGuard.ptr->selectedFont() : QFont();
        d_in_modal_dialog = false;
        return (ok && safeG) ? chosen.family() : QString();
    }
    d_in_modal_dialog = false;
    return (picked && safeG) ? picked->data().toString() : QString();
}

QString GraphMiniToolbar::pickGreekSymbolMenu(QWidget *anchorWidget)
{
    if (!d_graph || ApplicationWindow::isNonInteractiveContext(d_graph))
        return QString();
    static const QStringList kSymbols = {
        QStringLiteral("\u03B1"), QStringLiteral("\u03B2"), QStringLiteral("\u03B3"),
        QStringLiteral("\u03B4"), QStringLiteral("\u03B5"), QStringLiteral("\u03B8"),
        QStringLiteral("\u03BB"), QStringLiteral("\u03BC"), QStringLiteral("\u03C0"),
        QStringLiteral("\u03C1"), QStringLiteral("\u03C3"), QStringLiteral("\u03C4"),
        QStringLiteral("\u03C6"), QStringLiteral("\u03C9"), QStringLiteral("\u0394"),
        QStringLiteral("\u03A9"), QStringLiteral("\u00B1"), QStringLiteral("\u00D7"),
        QStringLiteral("\u00F7"), QStringLiteral("\u00B0"), QStringLiteral("\u00C5"),
        QStringLiteral("\u00B5m"), QStringLiteral("\u2103")
    };
    QMenu menu;
    QString chosen;
    QWidget *panel = new QWidget(&menu);
    QGridLayout *grid = new QGridLayout(panel);
    grid->setContentsMargins(6, 6, 6, 6);
    grid->setSpacing(3);
    const int cols = 6;
    for (int i = 0; i < kSymbols.size(); ++i) {
        const QString sym = kSymbols.at(i);
        QToolButton *btn = new QToolButton(panel);
        btn->setText(sym);
        btn->setToolTip(sym);
        btn->setAccessibleName(sym);
        btn->setFixedSize(30, 26);
        btn->setStyleSheet(QStringLiteral(
                "QToolButton { font-family: 'Arial', 'Yu Gothic UI'; font-size: 10pt; "
                "background: #F8FAFC; border: 1px solid #CBD5E1; border-radius: 4px; }"
                "QToolButton:hover { background: #EFF6FF; border-color: #0F6CBD; color: #0F6CBD; }"));
        connect(btn, &QToolButton::clicked, &menu, [&chosen, &menu, sym]() {
            chosen = sym;
            menu.close();
        });
        grid->addWidget(btn, i / cols, i % cols);
    }
    QWidgetAction *wa = new QWidgetAction(&menu);
    wa->setDefaultWidget(panel);
    menu.addAction(wa);
    QPointer<GraphMiniToolbar> self(this);
    execNonOverlappingMenu(menu, anchorWidget);
    if (!self)
        return QString();
    d_in_modal_dialog = false;
    return chosen;
}

int GraphMiniToolbar::resolvedLegendEditLineIndex() const
{
    if (!d_legend || !d_graph || d_graph->legend() != d_legend)
        return -1;
    const QStringList lines = splitLegendLinesPreservingEmptyMini(d_legend->text());
    if (lines.isEmpty())
        return 0;
    if (d_legend_line_index >= 0 && d_legend_line_index < lines.size())
        return d_legend_line_index;
    for (int i = 0; i < lines.size(); ++i) {
        const QString &ln = lines.at(i);
        if (ln.contains(QStringLiteral("\\l(")) || ln.contains(QStringLiteral("\\c{"))
            || ln.contains(QStringLiteral("\\p{")))
            return i;
    }
    for (int i = 0; i < lines.size(); ++i) {
        if (!lines.at(i).trimmed().isEmpty())
            return i;
    }
    return 0;
}

int GraphMiniToolbar::wrapWidthLimit() const
{
    // The graph window, less a margin; never narrower than a usable bar.
    int limit = 0;
    if (d_graph) {
        if (MultiLayer *ml = d_graph->multiLayerParent())
            limit = ml->width() - 12;
    }
    return std::max(limit, 360);
}

void GraphMiniToolbar::wrapRowsToFit()
{
    if (!d_layout || !d_rows_layout)
        return;
    // The rows are filled from the widths the widgets ask for. The bar itself can still come out
    // wider: a label whose minimum width is above its size hint, or other typefaces (an English
    // Windows has no 'Yu Gothic UI'). The CI runner got a 511 px bar in a 520 px graph window
    // (Suite 145b), which no Japanese PC showed. So measure the bar after wrapping and wrap
    // again within less room while it is still too wide. Polished first, so that the widths
    // are those of the style sheet's fonts (a label's size hint does not polish it).
    ensurePolished();
    const int margins = d_rows_layout->contentsMargins().left()
            + d_rows_layout->contentsMargins().right();
    const int firstBudget = wrapWidthLimit() - margins;
    // The frame line (style sheet border) is allowed on top, as it always was.
    const int allowed = wrapWidthLimit() + contentsMargins().left() + contentsMargins().right();
    auto barWidth = [this]() {
        if (d_primary_row_layout)
            d_primary_row_layout->invalidate();
        for (QHBoxLayout *row : d_primary_extra_rows)
            row->invalidate();
        d_layout->invalidate();
        for (QHBoxLayout *row : d_extra_rows)
            row->invalidate();
        d_rows_layout->invalidate();
        return std::max(sizeHint().width(), minimumSizeHint().width());
    };
    int budget = firstBudget;
    int bestBudget = budget;
    int bestWidth = std::numeric_limits<int>::max();
    for (int pass = 0; pass < 4; ++pass) {
        wrapRowsWithin(budget);
        const int width = barWidth();
        // A group wider than the room (a very narrow graph window) cannot be split: stop once
        // less room no longer makes the bar narrower.
        const bool narrower = width < bestWidth;
        if (narrower) {
            bestWidth = width;
            bestBudget = budget;
        }
        const int over = width - allowed;
        if (over <= 0 || !narrower || budget - over < 40)
            break;
        budget -= over;
    }
    if (budget != bestBudget)
        wrapRowsWithin(bestBudget);
}

int GraphMiniToolbar::wrapRowsWithin(int limit)
{
    int rowsCount = 0;
    if (d_primary_row_layout) {
        if (d_primary_row_layout->count() > 0 || !d_primary_extra_rows.isEmpty()) {
            const int primInsert = d_rows_layout->indexOf(d_primary_row_layout) + 1;
            rowsCount += wrapBandLayoutWithin(d_primary_row_layout, d_primary_extra_rows,
                                              primInsert, limit);
        }
    }
    if (d_layout) {
        const int secInsert = d_rows_layout->indexOf(d_layout) + 1;
        rowsCount += wrapBandLayoutWithin(d_layout, d_extra_rows, secInsert, limit);
    }
    return std::max(1, rowsCount);
}

int GraphMiniToolbar::wrapBandLayoutWithin(QHBoxLayout *mainRow, QList<QHBoxLayout *> &extraRows,
                                           int insertIndexInRowsLayout, int limit)
{
    if (!mainRow || !d_rows_layout)
        return 0;
    // Start from one row again (the graph window may have been resized since).
    auto restore = [mainRow](QWidget *w) {
        if (w->property("_miniWrapHiddenSep").toBool()) {
            w->setProperty("_miniWrapHiddenSep", false);
            w->show();
        }
        mainRow->addWidget(w);
    };
    for (int i = mainRow->count() - 1; i >= 0; --i) {
        if (!mainRow->itemAt(i)->widget())
            delete mainRow->takeAt(i); // stretch of a wrapped first row
    }
    for (QHBoxLayout *row : extraRows) {
        while (QLayoutItem *item = row->takeAt(0)) {
            if (QWidget *w = item->widget())
                restore(w);
            delete item;
        }
    }
    // Buttons added while the bar is shown (a rebuild after a click) are only shown later by
    // QLayout (queued _q_showIfNotHidden), so here they are still hidden and would count as
    // zero width: the bar did not wrap, then grew into one long row. Show them now; buttons
    // hidden on purpose (setVisible(false), wrapped separators) keep ExplicitShowHide.
    if (isVisible()) {
        for (int i = 0; i < mainRow->count(); ++i) {
            QWidget *w = mainRow->itemAt(i)->widget();
            if (w && w->isHidden() && !w->testAttribute(Qt::WA_WState_ExplicitShowHide))
                w->show();
        }
    }
    auto removeExtraRows = [this, &extraRows]() {
        for (QHBoxLayout *row : extraRows) {
            d_rows_layout->removeItem(row);
            delete row;
        }
        extraRows.clear();
    };
    mainRow->invalidate();
    if (mainRow->sizeHint().width() <= limit) {
        if (!extraRows.isEmpty())
            removeExtraRows();
        mainRow->invalidate();
        d_rows_layout->invalidate();
        return 1;
    }

    // The row in groups, each opened by a separator line; the groups fill rows in order.
    auto isSeparator = [](QWidget *w) {
        auto *f = qobject_cast<QFrame *>(w);
        return f && f->frameShape() == QFrame::VLine;
    };
    const int spacing = std::max(0, mainRow->spacing());
    QList<QList<QWidget *>> groups;
    QList<int> groupWidths;
    for (int i = 0; i < mainRow->count(); ++i) {
        QLayoutItem *item = mainRow->itemAt(i);
        QWidget *w = item->widget();
        if (!w)
            continue;
        if (groups.isEmpty() || isSeparator(w)) {
            groups.append(QList<QWidget *>());
            groupWidths.append(0);
        }
        groups.last().append(w);
        if (!w->isHidden())
            groupWidths.last() += item->sizeHint().width() + spacing;
    }
    QList<QList<QWidget *>> rows;
    int rowWidth = 0;
    for (int gi = 0; gi < groups.size(); ++gi) {
        // A separator that would open a row is hidden, so it does not count there.
        const int sepW = (isSeparator(groups[gi].first()) && !groups[gi].first()->isHidden())
                ? groups[gi].first()->sizeHint().width() + spacing
                : 0;
        if (rows.isEmpty() || (rowWidth + groupWidths[gi] > limit && !rows.last().isEmpty())) {
            rows.append(QList<QWidget *>());
            rowWidth = groupWidths[gi] - (rows.size() > 1 ? sepW : 0);
        } else {
            rowWidth += groupWidths[gi];
        }
        rows.last() += groups[gi];
    }
    if (rows.size() <= 1) {
        if (!extraRows.isEmpty())
            removeExtraRows();
        mainRow->invalidate();
        d_rows_layout->invalidate();
        return 1;
    }

    while (extraRows.size() < rows.size() - 1) {
        auto *row = new QHBoxLayout();
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(mainRow->spacing());
        d_rows_layout->insertLayout(insertIndexInRowsLayout + extraRows.size(), row);
        extraRows.append(row);
    }
    while (extraRows.size() > rows.size() - 1) {
        QHBoxLayout *row = extraRows.takeLast();
        d_rows_layout->removeItem(row);
        delete row;
    }
    for (int r = 1; r < rows.size(); ++r) {
        QHBoxLayout *row = extraRows.at(r - 1);
        for (int k = 0; k < rows[r].size(); ++k) {
            QWidget *w = rows[r][k];
            mainRow->removeWidget(w);
            row->addWidget(w);
            if (k == 0 && isSeparator(w) && !w->isHidden()) {
                w->setProperty("_miniWrapHiddenSep", true);
                w->hide();
            }
        }
        row->addStretch(1);
    }
    mainRow->addStretch(1);
    mainRow->invalidate();
    for (QHBoxLayout *row : extraRows)
        row->invalidate();
    d_rows_layout->invalidate();
    return rows.size();
}

QToolButton *GraphMiniToolbar::addRowBtn(QHBoxLayout *row, const QString &text,
                                         const QString &tooltip, const char *slotName,
                                         bool checkable, bool checked,
                                         const QString &semanticIconId)
{
    QToolButton *btn = new QToolButton(this);
    btn->setText(text);
    btn->setToolTip(tooltip);
    btn->setAccessibleName(!text.isEmpty() ? text : tooltip);
    btn->setFocusPolicy(Qt::TabFocus);
    btn->setCheckable(checkable);
    if (checkable)
        btn->setChecked(checked);
    const QFont btnFont(QStringLiteral("Yu Gothic UI"), 10, QFont::DemiBold);
    btn->setFont(btnFont);
    if (!semanticIconId.isEmpty()) {
        btn->setProperty("_tg_semantic_icon", semanticIconId);
        const QIcon ico = miniToolbarDuotoneIcon(semanticIconId, checkable);
        if (!ico.isNull()) {
            btn->setIcon(ico);
            btn->setIconSize(QSize(16, 16));
            btn->setToolButtonStyle(text.isEmpty() ? Qt::ToolButtonIconOnly
                                                   : Qt::ToolButtonTextBesideIcon);
        }
    } else if (!text.isEmpty()) {
        btn->setToolButtonStyle(Qt::ToolButtonTextOnly);
    }
    if (!text.isEmpty()) {
        btn->ensurePolished();
        const int textPx = qMax(QFontMetrics(btnFont).horizontalAdvance(text),
                                btn->fontMetrics().horizontalAdvance(text));
        const int iconExtra = !semanticIconId.isEmpty() ? 46 : 26;
        btn->setMinimumSize(qMax(30, textPx + iconExtra), 28);
        btn->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    } else {
        btn->setMinimumSize(32, 28);
    }
    connect(btn, SIGNAL(clicked()), this, slotName);
    if (row)
        row->addWidget(btn);
    return btn;
}

QToolButton *GraphMiniToolbar::addActionBtn(const QString &text, const QString &tooltip,
                                            const char *slotName, bool checkable, bool checked,
                                            const QString &semanticIconId)
{
    return addRowBtn(d_layout, text, tooltip, slotName, checkable, checked, semanticIconId);
}

void GraphMiniToolbar::addSeparatorLineTo(QHBoxLayout *row)
{
    const auto pal = miniBarPalette();
    QFrame *sep = new QFrame(this);
    sep->setFrameShape(QFrame::VLine);
    sep->setFrameShadow(QFrame::Plain);
    sep->setStyleSheet(QStringLiteral("color: %1;").arg(pal.borderSubtle.name()));
    sep->setFixedHeight(16);
    if (row)
        row->addWidget(sep);
}

void GraphMiniToolbar::addSeparatorLine()
{
    addSeparatorLineTo(d_layout);
}

void GraphMiniToolbar::foldSecondaryActions(int first, int last)
{
    if (!d_layout || first < 0 || last < first || last >= d_layout->count())
        return;
    auto *more = new QToolButton(this);
    more->setObjectName(QStringLiteral("MiniMoreActions"));
    more->setText(tr("More..."));
    more->setToolTip(tr("More..."));
    more->setAccessibleName(tr("More..."));
    more->setToolButtonStyle(Qt::ToolButtonTextOnly);
    QFont moreFont = font();
    moreFont.setPointSize(10);
    moreFont.setWeight(QFont::DemiBold);
    more->setFont(moreFont);
    more->ensurePolished();
    more->setMinimumSize(qMax(48,
                              qMax(QFontMetrics(moreFont).horizontalAdvance(more->text()),
                                   more->fontMetrics().horizontalAdvance(more->text()))
                                      + 14),
                         24);
    more->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    more->setFocusPolicy(Qt::TabFocus);
    QList<QPointer<QToolButton>> buttons;
    for (int i = first; i <= last; ++i) {
        QLayoutItem *item = d_layout->takeAt(first);
        QWidget *widget = item->widget();
        if (auto *button = qobject_cast<QToolButton *>(widget)) {
            button->setParent(more);
            button->hide();
            buttons.append(button);
        } else if (widget) {
            widget->deleteLater();
        }
        delete item;
    }
    d_layout->insertWidget(first, more);
    connect(more, &QToolButton::clicked, this, [this, more, buttons]() {
        QMenu menu;
        QMap<QAction *, QPointer<QToolButton>> targets;
        for (const auto &button : buttons) {
            if (!button)
                continue;
            const QString semId = button->property("_tg_semantic_icon").toString();
            const QIcon menuIco = !semId.isEmpty()
                    ? menuLightSurfaceIcon(IconLoader::duotoneIcon(semId, 16, false))
                    : menuLightSurfaceIcon(button->icon());
            QAction *action = menu.addAction(menuIco, button->toolTip());
            action->setCheckable(button->isCheckable());
            action->setChecked(button->isChecked());
            action->setEnabled(button->isEnabled());
            targets.insert(action, button);
        }
        QPointer<GraphMiniToolbar> self(this);
        QPointer<Graph> graph(d_graph);
        const auto target = d_target;
        const int axis = d_axis_id;
        const int curve = d_curve_index;
        const long curveKey = graph && target == TargetCurve && curve >= 0
                        && curve < graph->curves() ? graph->curveKey(curve) : -1;
        Legend *legend = d_legend;
        QAction *chosen = execNonOverlappingMenu(menu, more);
        if (!self)
            return;
        d_in_modal_dialog = false;
        if (!graph || d_graph != graph || d_target != target || d_axis_id != axis
            || d_curve_index != curve || d_legend != legend)
            return;
        if (target == TargetCurve
            && (curve < 0 || curve >= graph->curves() || graph->curveKey(curve) != curveKey))
            return;
        if (target == TargetLegend && !isLegendValid())
            return;
        const auto button = targets.value(chosen);
        if (button && button->isEnabled())
            button->click();
    });
}

QRect GraphMiniToolbar::computeAvailableBounds(const QPoint &anchorGlobal) const
{
    return ToriUx::workspacePopupBounds(d_graph, anchorGlobal, true);
}

QPoint GraphMiniToolbar::computeBarPosition(const QPoint &anchorGlobal, const QRect &avail) const
{
    const QRect canvasAvoid = ToriUx::graphCanvasRectGlobal(d_graph);
    const QRect plotAvoid = ToriUx::graphPlotRectGlobal(d_graph);
    const QRect targetAvoid = targetAvoidRectGlobal();
    QRect primaryAvoid = canvasAvoid;
    if (targetAvoid.isValid())
        primaryAvoid = primaryAvoid.isValid() ? primaryAvoid.united(targetAvoid) : targetAvoid;
    QRect secondaryAvoid = plotAvoid;
    if (targetAvoid.isValid())
        secondaryAvoid = secondaryAvoid.isValid() ? secondaryAvoid.united(targetAvoid) : targetAvoid;

    ToriUx::PopupAnchorSide prefSide = ToriUx::PopupAnchorSide::Above;
    if (d_target == TargetAxisTitle) {
        if (d_axis_id == QwtPlot::xBottom)
            prefSide = ToriUx::PopupAnchorSide::Below;
        else if (d_axis_id == QwtPlot::yLeft)
            prefSide = ToriUx::PopupAnchorSide::Left;
        else if (d_axis_id == QwtPlot::yRight)
            prefSide = ToriUx::PopupAnchorSide::Right;
    } else if (d_target == TargetAxis) {
        if (d_axis_id == QwtPlot::xBottom)
            prefSide = ToriUx::PopupAnchorSide::Below;
        else if (d_axis_id == QwtPlot::yLeft)
            prefSide = ToriUx::PopupAnchorSide::Left;
        else if (d_axis_id == QwtPlot::yRight)
            prefSide = ToriUx::PopupAnchorSide::Right;
    }

    const QSize barSz(std::max(1, width()), std::max(1, height()));

    // Keep the toolbar horizontally within MultiLayer first when tiled beside another window,
    // expanding to full workspace bounds if Above/Below inside MultiLayer cannot clear the canvas.
    if (d_graph) {
        if (MultiLayer *ml = d_graph->multiLayerParent()) {
            if (ml->isVisible()) {
                const QRect mlGlobal(ml->mapToGlobal(QPoint(0, 0)), ml->size());
                const QRect mlBand(mlGlobal.left(), avail.top(), mlGlobal.width(), avail.height());
                const QRect mlClipped = mlBand.intersected(avail);
                if (mlClipped.width() >= barSz.width() && mlClipped.height() >= barSz.height()) {
                    const QPoint ptInMl = ToriUx::placeRectOutsideAvoid(
                            barSz, anchorGlobal, primaryAvoid, secondaryAvoid, mlClipped,
                            prefSide, QRect(), 8);
                    if (!primaryAvoid.isValid() || !QRect(ptInMl, barSz).intersects(primaryAvoid))
                        return ptInMl;
                }
            }
        }
    }

    return ToriUx::placeRectOutsideAvoid(barSz, anchorGlobal, primaryAvoid, secondaryAvoid, avail,
                                         prefSide, QRect(), 8);
}

void GraphMiniToolbar::reclampToAvailableBounds()
{
    QPoint refGlobal = d_last_anchor_global;
    if (refGlobal.isNull()) {
        if (d_graph && d_graph->isVisible())
            refGlobal = d_graph->mapToGlobal(d_graph->rect().center());
        else if (!pos().isNull())
            refGlobal = pos();
        else
            refGlobal = QCursor::pos();
    }
    const QRect avail = computeAvailableBounds(refGlobal);
    const QRect curRect(pos(), size());
    const QRect canvasAvoid = ToriUx::graphCanvasRectGlobal(d_graph);
    const QRect targetAvoid = targetAvoidRectGlobal();
    const bool insideAvail = avail.contains(curRect);
    const bool touchesCanvas = canvasAvoid.isValid() && curRect.intersects(canvasAvoid);
    const bool touchesTarget = targetAvoid.isValid() && curRect.intersects(targetAvoid);
    if (insideAvail && !touchesCanvas && !touchesTarget)
        return;

    const QPoint pt = computeBarPosition(refGlobal, avail);
    if (pt != pos())
        move(pt);
}

QRect GraphMiniToolbar::targetAvoidRectGlobal() const
{
    if (!d_graph || !d_graph->plotWidget())
        return QRect();
    Plot *p = d_graph->plotWidget();
    QWidget *w = nullptr;
    if (d_target == TargetAxisTitle && d_axis_id >= 0 && d_axis_id < QwtPlot::axisCnt)
        w = p->axisWidget(d_axis_id);
    else if (d_target == TargetGraphTitle)
        w = p->titleLabel();
    if (w && w->isVisible())
        return QRect(w->mapToGlobal(QPoint(0, 0)), w->size());
    if (d_target == TargetLegend && d_legend && p->canvas()) {
        const QRect r = d_legend->rect();
        if (r.isValid())
            return QRect(p->canvas()->mapToGlobal(r.topLeft()), r.size());
    }
    return QRect();
}

void GraphMiniToolbar::showNearGlobalPos(const QPoint &globalPos)
{
    d_last_anchor_global = globalPos;
    // H5: a normal popup never takes the focus from the canvas
    if (!d_keyboard_mode && !(windowFlags() & Qt::WindowDoesNotAcceptFocus))
        setAcceptsFocus(false);
    applyThemeStyle();
    wrapRowsToFit();
    adjustSize();

    const QRect avail = computeAvailableBounds(globalPos);
    const QPoint pt = computeBarPosition(globalPos, avail);

    move(pt);
    ensureEventFilterInstalled();
    show();
    // Showing can still widen the bar (the style sheet reaches widgets added since the last
    // polish). Wider than the graph window allows: wrap once more and place it again.
    if (width() > wrapWidthLimit() + contentsMargins().left() + contentsMargins().right()) {
        wrapRowsToFit();
        adjustSize();
        move(computeBarPosition(globalPos, computeAvailableBounds(globalPos)));
    }
    raise();
}

void GraphMiniToolbar::popupForCanvas(Graph *g, const QPoint &globalPos)
{
    cancelScheduledAndHide();
    d_target = TargetCanvas;
    d_graph = g;
    d_emphasize_tick_text = false;
    d_curve_index = -1;
    d_curve_point_index = -1;
    d_legend = nullptr;
    d_legend_line_index = -1;
    d_arrow_key = -1;
    d_ref_line_index = -1;
    if (!s_enabled || !g || !g->plotWidget() || ApplicationWindow::isNonInteractiveContext(g))
        return;
    schedulePopup(globalPos);
}

void GraphMiniToolbar::popupForCurve(Graph *g, int curveIndex, const QPoint &globalPos,
                                     int pointIndex)
{
    cancelScheduledAndHide();
    if (!s_enabled || !g || curveIndex < 0 || curveIndex >= g->curves())
        return;
    if (ApplicationWindow::isNonInteractiveContext(g))
        return;
    const int resolvedIdx = resolveMasterCurveIndex(g, curveIndex);
    if (resolvedIdx < 0 || resolvedIdx >= g->curves() || !g->curve(resolvedIdx))
        return;

    d_target = TargetCurve;
    d_graph = g;
    d_emphasize_tick_text = false;
    d_curve_index = resolvedIdx;
    d_curve_point_index = (resolvedIdx == curveIndex) ? pointIndex : -1;
    d_legend = nullptr;
    d_legend_line_index = -1;
    d_arrow_key = -1;
    d_ref_line_index = -1;
    schedulePopup(globalPos);
}

void GraphMiniToolbar::popupForAxis(Graph *g, int qwtAxisId, const QPoint &globalPos,
                                    bool emphasizeTickText)
{
    cancelScheduledAndHide();
    if (!s_enabled || !g || qwtAxisId < 0 || qwtAxisId >= QwtPlot::axisCnt)
        return;
    if (ApplicationWindow::isNonInteractiveContext(g))
        return;
    if (!g->plotWidget())
        return;

    d_target = TargetAxis;
    d_graph = g;
    d_axis_id = qwtAxisId;
    d_emphasize_tick_text = emphasizeTickText;
    d_curve_index = -1;
    d_curve_point_index = -1;
    d_legend = nullptr;
    d_legend_line_index = -1;
    d_arrow_key = -1;
    d_ref_line_index = -1;
    schedulePopup(globalPos);
}

void GraphMiniToolbar::popupForLegend(Graph *g, Legend *legend, const QPoint &globalPos,
                                      int legendLineIndex)
{
    cancelScheduledAndHide();
    if (!s_enabled || !g || !legend)
        return;
    if (ApplicationWindow::isNonInteractiveContext(g))
        return;

    d_target = TargetLegend;
    d_graph = g;
    d_emphasize_tick_text = false;
    d_legend = legend;
    d_legend_line_index = legendLineIndex;
    d_curve_index = -1;
    d_curve_point_index = -1;
    d_arrow_key = -1;
    d_ref_line_index = -1;
    schedulePopup(globalPos);
}

void GraphMiniToolbar::popupForAxisTitle(Graph *g, int qwtAxisId, const QPoint &globalPos)
{
    cancelScheduledAndHide();
    if (!s_enabled || !g || qwtAxisId < 0 || qwtAxisId >= QwtPlot::axisCnt || !g->plotWidget())
        return;
    if (ApplicationWindow::isNonInteractiveContext(g))
        return;
    d_target = TargetAxisTitle;
    d_graph = g;
    d_axis_id = qwtAxisId;
    d_emphasize_tick_text = false;
    d_curve_index = -1;
    d_curve_point_index = -1;
    d_legend = nullptr;
    d_legend_line_index = -1;
    d_arrow_key = -1;
    d_ref_line_index = -1;
    schedulePopup(globalPos);
}

void GraphMiniToolbar::popupForGraphTitle(Graph *g, const QPoint &globalPos)
{
    cancelScheduledAndHide();
    if (!s_enabled || !g || !g->plotWidget() || ApplicationWindow::isNonInteractiveContext(g))
        return;
    d_target = TargetGraphTitle;
    d_graph = g;
    d_emphasize_tick_text = false;
    d_curve_index = -1;
    d_curve_point_index = -1;
    d_legend = nullptr;
    d_legend_line_index = -1;
    d_arrow_key = -1;
    d_ref_line_index = -1;
    schedulePopup(globalPos);
}

void GraphMiniToolbar::popupForArrow(Graph *g, long arrowKey, const QPoint &globalPos)
{
    cancelScheduledAndHide();
    if (!s_enabled || !g || !g->arrow(arrowKey) || ApplicationWindow::isNonInteractiveContext(g))
        return;
    d_target = TargetArrow;
    d_graph = g;
    d_emphasize_tick_text = false;
    d_curve_index = -1;
    d_curve_point_index = -1;
    d_legend = nullptr;
    d_legend_line_index = -1;
    d_arrow_key = arrowKey;
    d_ref_line_index = -1;
    schedulePopup(globalPos);
}

void GraphMiniToolbar::popupForReferenceLine(Graph *g, int refLineIndex, const QPoint &globalPos)
{
    cancelScheduledAndHide();
    if (!s_enabled || !g || refLineIndex < 0 || refLineIndex >= g->referenceLines().size()
        || ApplicationWindow::isNonInteractiveContext(g))
        return;
    d_target = TargetReferenceLine;
    d_graph = g;
    d_emphasize_tick_text = false;
    d_curve_index = -1;
    d_curve_point_index = -1;
    d_legend = nullptr;
    d_legend_line_index = -1;
    d_arrow_key = -1;
    d_ref_line_index = refLineIndex;
    schedulePopup(globalPos);
}

bool GraphMiniToolbar::axisFontAppliesToAllAxes() const
{
    // The Inspector owns the setting (its "All 4 axes" check box); the toolbar follows it.
    if (ApplicationWindow *app = findAppWindow(d_graph ? static_cast<QWidget *>(d_graph.data())
                                                       : nullptr)) {
        if (GraphInspectorDock *dock = app->graphInspectorDock()) {
            if (auto *box = dock->findChild<QCheckBox *>(
                        QStringLiteral("InspectorLockAllAxesFont")))
                return box->isChecked();
        }
    }
    return true;
}

void GraphMiniToolbar::onPopupTimerTimeout()
{
    if (!d_popup_pending)
        return;
    d_popup_pending = false;

    if (!s_enabled || !d_graph || !d_graph->isVisible()
        || ApplicationWindow::isNonInteractiveContext(d_graph)) {
        cancelScheduledAndHide();
        return;
    }

    if (MultiLayer *ml = d_graph->multiLayerParent()) {
        if (!ml->isVisible() || ml->isRestoringSnapshot()) {
            cancelScheduledAndHide();
            return;
        }
    }

    if (d_target == TargetCurve) {
        d_curve_index = resolveMasterCurveIndex(d_graph, d_curve_index);
        if (d_curve_index < 0 || d_curve_index >= d_graph->curves()
            || !d_graph->curve(d_curve_index)) {
            cancelScheduledAndHide();
            return;
        }
    } else if (d_target == TargetAxis) {
        if (d_axis_id < 0 || d_axis_id >= QwtPlot::axisCnt || !d_graph->plotWidget()) {
            cancelScheduledAndHide();
            return;
        }
    } else if (d_target == TargetLegend) {
        if (!isLegendValid()) {
            cancelScheduledAndHide();
            return;
        }
    } else if (d_target == TargetCanvas || d_target == TargetGraphTitle) {
        if (!d_graph->plotWidget()) {
            cancelScheduledAndHide();
            return;
        }
    } else if (d_target == TargetAxisTitle) {
        if (d_axis_id < 0 || d_axis_id >= QwtPlot::axisCnt || !d_graph->plotWidget()) {
            cancelScheduledAndHide();
            return;
        }
    } else if (d_target == TargetArrow) {
        if (!d_graph->arrow(d_arrow_key)) {
            cancelScheduledAndHide();
            return;
        }
    } else if (d_target == TargetReferenceLine) {
        if (d_ref_line_index < 0 || d_ref_line_index >= d_graph->referenceLines().size()) {
            cancelScheduledAndHide();
            return;
        }
    } else {
        cancelScheduledAndHide();
        return;
    }

    rebuildCurrentButtons();
    showNearGlobalPos(d_scheduled_global_pos);
}

void GraphMiniToolbar::rebuildCurrentButtons()
{
    if (d_keyboard_mode) {
        // H5: the focused button is about to be replaced; keep the keyboard inside the bar
        QTimer::singleShot(0, this, [this]() {
            if (d_keyboard_mode && isVisible() && !isAncestorOf(QApplication::focusWidget()))
                enterKeyboardFocus();
        });
    }
    clearButtons();
    if (!d_graph)
        return;
    // However the build below ends, a bar wider than the graph window goes into two rows.
    struct WrapOnExit {
        GraphMiniToolbar *bar;
        ~WrapOnExit() { bar->wrapRowsToFit(); }
    } wrapOnExit{ this };

    const auto pal = miniBarPalette();

    if (d_target == TargetCurve) {
        d_curve_index = resolveMasterCurveIndex(d_graph, d_curve_index);
        QwtPlotCurve *c = (d_curve_index >= 0 && d_curve_index < d_graph->curves())
                ? d_graph->curve(d_curve_index)
                : nullptr;
        if (!c)
            return;

        const QColor curCol = (c->style() != QwtPlotCurve::NoCurve) ? c->pen().color()
                                                                    : c->symbol().pen().color();
        const bool isHollow = Graph::isSymbolWhiteHollow(c->symbol());
        const bool hasLine = (c->style() != QwtPlotCurve::NoCurve);
        const bool hasSym = (c->symbol().style() != QwtSymbol::NoSymbol);

        // 0. Which curve is selected, and stepping to the next one (curves drawn on top of
        //    each other are hard to pick with the mouse).
        int selectableCurves = 0;
        for (int i = 0; i < d_graph->curves(); ++i) {
            if (d_graph->curveType(i) == Graph::ErrorBars)
                continue;
            if (QwtPlotItem *it = d_graph->plotItem(i); it && it->isVisible())
                ++selectableCurves;
        }
        QString curveName = d_graph->resolvedAutoCurveLabel(d_curve_index);
        if (curveName.trimmed().isEmpty())
            curveName = c->title().text();
        curveName.remove(QRegularExpression(QStringLiteral("<[^>]+>")));
        curveName = curveName.trimmed();
        QLabel *nameLbl = new QLabel(this);
        nameLbl->setObjectName(QStringLiteral("MiniCurveName"));
        nameLbl->setText(curveName.length() > 18 ? curveName.left(17) + QStringLiteral("\u2026")
                                                 : curveName);
        nameLbl->setToolTip(tr("Selected curve: %1. Click the same place again to select the "
                               "next curve drawn there.")
                                    .arg(curveName));
        nameLbl->setStyleSheet(QStringLiteral(
                "QLabel { font-weight: 600; padding: 0 3px; background: transparent; }"));
        d_layout->addWidget(nameLbl);
        if (selectableCurves > 1) {
            QToolButton *prevBtn = addActionBtn(QStringLiteral("\u25C0"),
                                                tr("Previous curve ([ key)"), SLOT(onCurvePrev()));
            prevBtn->setObjectName(QStringLiteral("MiniCurvePrev"));
            QToolButton *nextBtn = addActionBtn(QStringLiteral("\u25B6"), tr("Next curve (] key)"),
                                                SLOT(onCurveNext()));
            nextBtn->setObjectName(QStringLiteral("MiniCurveNext"));
        }
        addSeparatorLine();

        // 1. Color swatch
        QToolButton *colorBtn =
                addActionBtn(tr("Color"), tr("Select Curve Color"), SLOT(onCurvePickColor()));
        colorBtn->setObjectName(QStringLiteral("MiniCurveColor"));
        colorBtn->setIcon(makeColorSwatchIcon(curCol, isHollow));
        colorBtn->setIconSize(QSize(16, 16));
        colorBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

        addSeparatorLine();

        // 2-4. Line / Scatter / Line + Symbol
        addActionBtn(QString(), tr("Line"), SLOT(onCurveStyleLine()), true,
                     hasLine && !hasSym, QStringLiteral("plot-line"))
                ->setObjectName(QStringLiteral("MiniCurveLine"));
        addActionBtn(QString(), tr("Scatter"), SLOT(onCurveStyleScatter()), true,
                     !hasLine && hasSym, QStringLiteral("plot-scatter"))
                ->setObjectName(QStringLiteral("MiniCurveScatter"));
        addActionBtn(QString(), tr("Line + Symbol"), SLOT(onCurveStyleLineSymbol()), true,
                     hasLine && hasSym, QStringLiteral("plot-line-symbol"))
                ->setObjectName(QStringLiteral("MiniCurveLineSymbol"));

        // 5. Line width: - [readout pt] +
        const double curW = effectivePenWidthF(c->pen(), 1.0);
        const QString wStr = formatCompactPt(curW);
        QToolButton *wDecBtn = addActionBtn(
                QStringLiteral("\u2212"),
                hasLine ? tr("Decrease Line Width (current: %1 pt)").arg(wStr)
                        : tr("Line is hidden (Scatter mode) — click + or the width readout to show line"),
                SLOT(onCurveLineWidthDec()));
        wDecBtn->setObjectName(QStringLiteral("MiniCurveWidthDec"));
        wDecBtn->setProperty("miniStepper", true);
        wDecBtn->setEnabled(hasLine);

        QToolButton *wReadoutBtn = addActionBtn(
                hasLine ? tr("Width %1 pt").arg(wStr) : tr("Off"),
                hasLine ? tr("Line Width: %1 pt — click to choose a preset").arg(wStr)
                        : tr("Line Width: Off (Scatter mode) — click to show line"),
                SLOT(onCurvePickLineWidth()));
        wReadoutBtn->setObjectName(QStringLiteral("MiniCurveWidthReadout"));
        wReadoutBtn->setProperty("miniReadout", true);

        QToolButton *wIncBtn = addActionBtn(
                QStringLiteral("+"),
                hasLine ? tr("Increase Line Width (current: %1 pt)").arg(wStr)
                        : tr("Show Line (currently hidden in Scatter mode)"),
                SLOT(onCurveLineWidthInc()));
        wIncBtn->setObjectName(QStringLiteral("MiniCurveWidthInc"));
        wIncBtn->setProperty("miniStepper", true);

        QToolButton *lineStyleBtn = addActionBtn(tr("Line style"), tr("Line style"),
                                                SLOT(onCurvePickLineStyle()));
        lineStyleBtn->setEnabled(hasLine);
        lineStyleBtn->setObjectName(QStringLiteral("MiniLineStyle"));

        addSeparatorLine();

        // 6. Symbol shape quick picker (● ■ ▲ ▼ ◆ ★ × None)
        QToolButton *symShapeBtn =
                addActionBtn(QString(), tr("Select Symbol Shape"), SLOT(onCurvePickSymbolShape()));
        symShapeBtn->setObjectName(QStringLiteral("MiniCurveSymbolShape"));
        symShapeBtn->setIcon(makeSymbolShapeIcon(c->symbol().style(), curCol, isHollow));
        symShapeBtn->setIconSize(QSize(16, 16));
        symShapeBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);

        // 7. 1-click Hollow / Filled (○ / ●) toggle
        QToolButton *hollowBtn = addActionBtn(QString(), tr("Hollow Symbol (White Fill)"),
                                              SLOT(onCurveToggleHollowSymbol()), true, isHollow);
        hollowBtn->setObjectName(QStringLiteral("MiniCurveHollow"));
        hollowBtn->setIcon(makeHollowSymbolIcon(pal.textPrimary, Qt::white));
        hollowBtn->setIconSize(QSize(16, 16));
        hollowBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);

        // 8. Symbol size: - [readout pt] +
        const int curSymSz = hasSym ? qMax(1, c->symbol().size().width()) : 0;
        const QString sStr = QString::number(curSymSz);
        QToolButton *sDecBtn = addActionBtn(
                QStringLiteral("\u2212"),
                hasSym ? tr("Decrease Symbol Size (current: %1 pt)").arg(sStr)
                       : tr("Symbols are hidden — click + or the size readout to show symbols"),
                SLOT(onCurveSymbolSizeDec()));
        sDecBtn->setObjectName(QStringLiteral("MiniCurveSymbolSizeDec"));
        sDecBtn->setProperty("miniStepper", true);
        sDecBtn->setEnabled(hasSym);

        QToolButton *sReadoutBtn = addActionBtn(
                hasSym ? tr("Symbol %1 pt").arg(sStr) : tr("Off"),
                hasSym ? tr("Symbol Size: %1 pt — click to choose a preset").arg(sStr)
                       : tr("Symbol Size: Off — click to show symbols"),
                SLOT(onCurvePickSymbolSize()));
        sReadoutBtn->setObjectName(QStringLiteral("MiniCurveSymbolSizeReadout"));
        sReadoutBtn->setProperty("miniReadout", true);

        QToolButton *sIncBtn = addActionBtn(
                QStringLiteral("+"),
                hasSym ? tr("Increase Symbol Size (current: %1 pt)").arg(sStr)
                       : tr("Show Symbols (currently hidden)"),
                SLOT(onCurveSymbolSizeInc()));
        sIncBtn->setObjectName(QStringLiteral("MiniCurveSymbolSizeInc"));
        sIncBtn->setProperty("miniStepper", true);

        addSeparatorLine();

        // 9. Right-Y Axis toggle promoted to Row 1 + conditional Match Y-Right Axis Color
        const bool onRightY = (c->yAxis() == QwtPlot::yRight);
        QToolButton *rightYBtn = addActionBtn(QString(), tr("Assign to Right Y Axis"),
                                              SLOT(onCurveToggleRightY()), true, onRightY);
        rightYBtn->setObjectName(QStringLiteral("MiniCurveRightY"));
        rightYBtn->setIcon(makeRightYAxisIcon(pal.textPrimary));
        rightYBtn->setIconSize(QSize(16, 16));
        rightYBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);

        const int curveSetupStart = d_layout->count();
        if (onRightY) {
            QToolButton *matchYBtn =
                    addActionBtn(QString(), tr("Match Y-Right Axis Color"),
                                 SLOT(onCurveMatchRightYColor()));
            matchYBtn->setObjectName(QStringLiteral("MiniCurveMatchRightY"));
            matchYBtn->setIcon(makeMatchRightYIcon(curCol));
            matchYBtn->setIconSize(QSize(16, 16));
            matchYBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);
        }

        // 10. Error Bars toggle / safe menu
        bool errOn = false;
        bool hasAttachedErr = false;
        QString adjacentErrLabel;
        int maskedPts = 0;
        if (auto *errSelf = dynamic_cast<QwtErrorPlotCurve *>(c)) {
            hasAttachedErr = true;
            errOn = errSelf->isVisible();
        } else if (auto *dc = dynamic_cast<DataCurve *>(c)) {
            maskedPts = dc->maskedPointCount();
            const QList<DataCurve *> errs = dc->errorBarsList();
            hasAttachedErr = !errs.isEmpty();
            for (DataCurve *ec : errs) {
                if (ec && ec->isVisible()) {
                    errOn = true;
                    break;
                }
            }
            if (!hasAttachedErr && dc->table()) {
                const int colIdx = dc->table()->colIndex(dc->yColumnName());
                const int explicitIdx = findExplicitYErrColumnForCurve(dc->table(), colIdx);
                if (explicitIdx >= 0)
                    adjacentErrLabel = dc->table()->colLabel(explicitIdx);
            }
        }
        QString errTip;
        if (errOn)
            errTip = tr("Hide Error Bars");
        else if (hasAttachedErr)
            errTip = tr("Show Error Bars");
        else if (!adjacentErrLabel.isEmpty())
            errTip = tr("Attach Adjacent Error Column (%1)").arg(adjacentErrLabel);
        else
            errTip = tr("Add Error Bars / Error Band...");
        addActionBtn(QString(), errTip, SLOT(onCurveToggleErrorBars()),
                     true, errOn, QStringLiteral("error-bars"))
                ->setObjectName(QStringLiteral("MiniCurveErrorBars"));
        if (hasAttachedErr) {
            addActionBtn(QString(), tr("Error Bar Format..."), SLOT(onCurveErrorBarFormat()),
                         false, false, QStringLiteral("settings"))
                    ->setObjectName(QStringLiteral("MiniCurveErrorFormatBtn"));
        }

        // 11. Conditional Clear Mask button
        if (maskedPts > 0) {
            addSeparatorLine();
            addActionBtn(QString(), tr("Clear Masked Points"), SLOT(onCurveClearMask()),
                         false, false, QStringLiteral("unmask-points"))
                    ->setObjectName(QStringLiteral("MiniCurveClearMask"));
        }

        foldSecondaryActions(curveSetupStart, d_layout->count() - 1);

        if (d_curve_point_index >= 0 && d_curve_point_index < c->dataSize()) {
            addSeparatorLine();
            DataCurve *dc = dynamic_cast<DataCurve *>(c);
            const int tblRow = dc ? dc->tableRow(d_curve_point_index) : -1;
            const int rowOneBased = (tblRow >= 0 ? tblRow : d_curve_point_index) + 1;
            const bool ptMasked = dc && dc->isPointMasked(d_curve_point_index);
            QLabel *ptLbl = new QLabel(
                    tr("Row %1: (%2, %3)")
                            .arg(rowOneBased)
                            .arg(c->x(d_curve_point_index), 0, 'g', 5)
                            .arg(c->y(d_curve_point_index), 0, 'g', 5),
                    this);
            ptLbl->setObjectName(QStringLiteral("MiniCurvePointReadout"));
            ptLbl->setStyleSheet(QStringLiteral(
                    "QLabel { font-size: 9pt; font-weight: 600; padding: 0 3px; background: transparent; }"));
            d_layout->addWidget(ptLbl);
            addActionBtn(tr("Table"), tr("Open Table at Row %1").arg(rowOneBased),
                         SLOT(onCurveOpenPointTable()), false, false, QStringLiteral("table"))
                    ->setObjectName(QStringLiteral("MiniCurvePointTable"));
            if (dc) {
                addActionBtn(ptMasked ? tr("Unmask") : tr("Mask"),
                             ptMasked ? tr("Unmask This Point") : tr("Mask This Point"),
                             SLOT(onCurveToggleMaskPoint()), true, ptMasked,
                             QStringLiteral("unmask-points"))
                        ->setObjectName(QStringLiteral("MiniCurveToggleMaskPoint"));
            }
        }

        // 12. Full Curve settings dialog
        addSeparatorLine();
        addActionBtn(tr("Details..."), tr("Open full Curve settings dialog"),
                     SLOT(onOpenDetails()), false, false, QStringLiteral("settings"))
                ->setObjectName(QStringLiteral("MiniCurveDetails"));
    } else if (d_target == TargetAxis) {
        Plot *p = d_graph->plotWidget();
        if (!p)
            return;

        const int scaleAxisId = resolveScaleTargetAxis(d_graph, d_axis_id);
        const QwtScaleDiv *div = p->axisScaleDiv(scaleAxisId);
        const QwtScaleEngine *eng = p->axisScaleEngine(scaleAxisId);
        const ScaleDraw *sd = dynamic_cast<const ScaleDraw *>(p->axisScaleDraw(scaleAxisId));
        const double divFactor = (sd && std::fabs(sd->divideByFactor()) > 1e-15)
                ? sd->divideByFactor()
                : 1.0;
        const double absDivFactor = std::fabs(divFactor);

        bool isLog = false;
        bool isReversed = false;
        const Graph::AxisBreakSpec brk = d_graph->axisBreak(scaleAxisId);
        if (eng) {
            isReversed = eng->testAttribute(QwtScaleEngine::Inverted);
            isLog = brk.enabled ? (brk.log10Before && brk.log10After)
                                : Plot::isLog10ScaleEngine(eng);
        }
        const double rawStart = div ? div->lowerBound() : 0.0;
        const double rawEnd = div ? div->upperBound() : 1.0;
        const double rawStep = d_graph->axisStep(scaleAxisId);

        QString stepPlaceholder = tr("Auto");
        if (!isLog && div) {
            const QwtValueList majTicks = div->ticks(QwtScaleDiv::MajorTick);
            double autoDelta = 0.0;
            if (majTicks.size() >= 2)
                autoDelta = std::fabs(majTicks.at(1) - majTicks.at(0));
            else
                autoDelta = std::fabs(rawEnd - rawStart) / 5.0;
            if (std::isfinite(autoDelta) && autoDelta > 0.0) {
                stepPlaceholder = tr("Auto (%1)").arg(
                        QString::number(autoDelta / absDivFactor, 'g', 4));
            }
        }

        auto makeAxisLbl = [this](const QString &txt) {
            QLabel *lbl = new QLabel(txt, this);
            lbl->setProperty("miniReadoutLabel", true);
            return lbl;
        };

        // --- Primary band: Range (Min / Max / Step / Auto) | Frame / Ticks / Log ---
        d_primary_row_layout->addWidget(makeAxisLbl(tr("Min")));
        d_axis_min_edit = new QLineEdit(this);
        d_axis_min_edit->setObjectName(QStringLiteral("MiniAxisMinEdit"));
        d_axis_min_edit->setAccessibleName(tr("Axis Minimum"));
        d_axis_min_edit->setToolTip(tr("Axis Minimum"));
        d_axis_min_edit->setFixedWidth(48);
        d_axis_min_edit->setText(QString::number(rawStart / divFactor, 'g', 6));
        enableInlineLineEditFocus(d_axis_min_edit);
        connect(d_axis_min_edit, &QLineEdit::returnPressed, this,
                &GraphMiniToolbar::onAxisInlineScaleCommit);
        d_primary_row_layout->addWidget(d_axis_min_edit);

        d_primary_row_layout->addWidget(makeAxisLbl(tr("Max")));
        d_axis_max_edit = new QLineEdit(this);
        d_axis_max_edit->setObjectName(QStringLiteral("MiniAxisMaxEdit"));
        d_axis_max_edit->setAccessibleName(tr("Axis Maximum"));
        d_axis_max_edit->setToolTip(tr("Axis Maximum"));
        d_axis_max_edit->setFixedWidth(48);
        d_axis_max_edit->setText(QString::number(rawEnd / divFactor, 'g', 6));
        enableInlineLineEditFocus(d_axis_max_edit);
        connect(d_axis_max_edit, &QLineEdit::returnPressed, this,
                &GraphMiniToolbar::onAxisInlineScaleCommit);
        d_primary_row_layout->addWidget(d_axis_max_edit);

        d_primary_row_layout->addWidget(makeAxisLbl(tr("Step")));
        d_axis_step_edit = new QLineEdit(this);
        d_axis_step_edit->setObjectName(QStringLiteral("MiniAxisStepEdit"));
        d_axis_step_edit->setAccessibleName(tr("Tick Interval"));
        d_axis_step_edit->setFixedWidth(46);
        d_axis_step_edit->setPlaceholderText(stepPlaceholder);
        if (isLog) {
            d_axis_step_edit->setEnabled(false);
            d_axis_step_edit->setToolTip(tr("Log10 ticks use powers of 10"));
        } else {
            d_axis_step_edit->setToolTip(tr("Tick Interval"));
            if (rawStep > 0.0)
                d_axis_step_edit->setText(QString::number(rawStep / absDivFactor, 'g', 6));
        }
        enableInlineLineEditFocus(d_axis_step_edit);
        connect(d_axis_step_edit, &QLineEdit::returnPressed, this,
                &GraphMiniToolbar::onAxisInlineScaleCommit);
        d_primary_row_layout->addWidget(d_axis_step_edit);

        QToolButton *autoBtn = addRowBtn(d_primary_row_layout, tr("Auto"), tr("Rescale This Axis"),
                                         SLOT(onAxisAutoRange()), false, false,
                                         QStringLiteral("zoom-auto"));
        autoBtn->setObjectName(QStringLiteral("MiniAxisRescaleBtn"));

        addSeparatorLineTo(d_primary_row_layout);

        const int frameW = qMax(1, p->axesLinewidth());
        QToolButton *fwDec = addRowBtn(d_primary_row_layout, QStringLiteral("-"),
                                       tr("Decrease Frame Line Width"),
                                       SLOT(onFrameLineWidthDec()));
        fwDec->setProperty("miniStepper", true);
        fwDec->setObjectName(QStringLiteral("MiniAxisFrameWidthDec"));
        QToolButton *fwLbl = addRowBtn(d_primary_row_layout, tr("Line %1 px").arg(frameW),
                                       tr("Frame / Axis Line Width (px). Click to enter."),
                                       SLOT(onFramePickLineWidth()));
        fwLbl->setProperty("miniReadout", true);
        fwLbl->setObjectName(QStringLiteral("MiniAxisFrameWidth"));
        fwLbl->ensurePolished();
        fwLbl->setMinimumWidth(qMax(58,
                                    qMax(fwLbl->fontMetrics().horizontalAdvance(fwLbl->text()),
                                         QFontMetrics(fwLbl->font()).horizontalAdvance(
                                                 fwLbl->text()))
                                            + 14));
        QToolButton *fwInc = addRowBtn(d_primary_row_layout, QStringLiteral("+"),
                                       tr("Increase Frame Line Width"),
                                       SLOT(onFrameLineWidthInc()));
        fwInc->setProperty("miniStepper", true);
        fwInc->setObjectName(QStringLiteral("MiniAxisFrameWidthInc"));

        const int majTick = (d_axis_id < p->getMajorTicksType().size())
                ? p->getMajorTicksType().at(d_axis_id)
                : (int)ScaleDraw::Out;
        const bool ticksIn = (majTick == (int)ScaleDraw::In || majTick == (int)ScaleDraw::Both);

        QToolButton *ticksBtn = addRowBtn(d_primary_row_layout, ticksIn ? tr("Inward") : tr("Outward"),
                                          ticksIn ? tr("Ticks: Inward — click for Outward")
                                                  : tr("Ticks: Outward — click for Inward"),
                                          SLOT(onAxisToggleTicksInOut()), true, ticksIn,
                                          QStringLiteral("axis-ticks-in"));
        ticksBtn->setObjectName(QStringLiteral("MiniAxisTicksInOutBtn"));
        ticksBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

        QToolButton *logBtn = addRowBtn(d_primary_row_layout, tr("Log"),
                                        isLog ? tr("Scale: Log10 — click for Linear")
                                              : tr("Scale: Linear — click for Log10"),
                                        SLOT(onAxisToggleLog()), true, isLog,
                                        QStringLiteral("axis-log"));
        logBtn->setObjectName(QStringLiteral("MiniAxisLogBtn"));
        logBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

        // --- Secondary band: Font / Bold / Italic / Color / Tick / Title Sizes | More | FP | Details ---
        const QString scope = axisFontAppliesToAllAxes()
                ? tr("all 4 axes (Inspector: All 4 axes)")
                : tr("this axis only (Inspector: All 4 axes is off)");
        const QFont tickFont = d_graph->axisFont(d_axis_id);
        const QString tickFam = tickFont.family().trimmed().isEmpty() ? QStringLiteral("Arial")
                                                                      : tickFont.family();
        QToolButton *famBtn = addActionBtn(shortFontFamilyLabel(tickFam),
                                           tr("Tick numbers font: %1 — %2").arg(tickFam, scope),
                                           SLOT(onAxisPickFontFamily()));
        famBtn->setObjectName(QStringLiteral("MiniAxisFontFamilyBtn"));
        famBtn->setAccessibleName(tr("Select Font Family"));

        QToolButton *boldBtn = addActionBtn(QStringLiteral("B"),
                                            tr("Toggle Bold for tick numbers — %1").arg(scope),
                                            SLOT(onAxisToggleTickBold()), true, tickFont.bold());
        boldBtn->setObjectName(QStringLiteral("MiniAxisTickBoldBtn"));
        boldBtn->setAccessibleName(tr("Bold"));
        QFont bFont = boldBtn->font();
        bFont.setBold(true);
        boldBtn->setFont(bFont);

        QToolButton *italicBtn = addActionBtn(QStringLiteral("I"),
                                              tr("Toggle Italic for tick numbers — %1").arg(scope),
                                              SLOT(onAxisToggleTickItalic()), true,
                                              tickFont.italic());
        italicBtn->setObjectName(QStringLiteral("MiniAxisTickItalicBtn"));
        italicBtn->setAccessibleName(tr("Italic"));
        QFont iFont = italicBtn->font();
        iFont.setItalic(true);
        italicBtn->setFont(iFont);

        QToolButton *axisColorBtn = addActionBtn(
                tr("Text color"),
                tr("Select Text Color (tick numbers & axis title, this axis only)"),
                                                 SLOT(onAxisPickTextColor()));
        axisColorBtn->setIcon(makeColorSwatchIcon(d_graph->axisNumbersColor(d_axis_id), false));
        axisColorBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        axisColorBtn->setObjectName(QStringLiteral("MiniAxisTextColor"));
        addSeparatorLine();

        const double titlePt = currentFontPt(FontPart::AxisTitle);
        const double tickPt = currentFontPt(FontPart::AxisTicks);
        QToolButton *nDec = addActionBtn(QString(),
                                         tr("Tick numbers 1 pt smaller (%1)").arg(scope),
                                         SLOT(onAxisFontDec()), false, false,
                                         QStringLiteral("font-dec"));
        nDec->setObjectName(QStringLiteral("MiniAxisTickFontDec"));
        QToolButton *axFontLbl = addActionBtn(tr("Ticks %1 pt").arg(formatCompactPt(tickPt)),
                                              tr("Tick number size: %1 pt. Click to enter (%2)")
                                                      .arg(formatCompactPt(tickPt), scope),
                                              SLOT(onAxisPickFontSize()));
        axFontLbl->setProperty("miniReadout", true);
        axFontLbl->setObjectName(QStringLiteral("MiniAxisFontSize"));
        QToolButton *nInc = addActionBtn(QString(),
                                         tr("Tick numbers 1 pt larger (%1)").arg(scope),
                                         SLOT(onAxisFontInc()), false, false,
                                         QStringLiteral("font-inc"));
        nInc->setObjectName(QStringLiteral("MiniAxisTickFontInc"));

        addSeparatorLine();

        QToolButton *tDec = addActionBtn(QString(),
                                         tr("Axis title 1 pt smaller (%1)").arg(scope),
                                         SLOT(onAxisTitleFontDec()), false, false,
                                         QStringLiteral("font-dec"));
        tDec->setObjectName(QStringLiteral("MiniAxisTitleFontDec"));
        QToolButton *titleLbl = addActionBtn(tr("Title %1 pt").arg(formatCompactPt(titlePt)),
                                             tr("Axis title size: %1 pt. Click to enter (%2)")
                                                     .arg(formatCompactPt(titlePt), scope),
                                             SLOT(onAxisPickTitleFontSize()));
        titleLbl->setProperty("miniReadout", true);
        titleLbl->setObjectName(QStringLiteral("MiniAxisTitleFontSize"));
        QToolButton *tInc = addActionBtn(QString(),
                                         tr("Axis title 1 pt larger (%1)").arg(scope),
                                         SLOT(onAxisTitleFontInc()), false, false,
                                         QStringLiteral("font-inc"));
        tInc->setObjectName(QStringLiteral("MiniAxisTitleFontInc"));

        addSeparatorLine();

        int oppAxis = QwtPlot::xTop;
        if (d_axis_id == QwtPlot::xTop)
            oppAxis = QwtPlot::xBottom;
        else if (d_axis_id == QwtPlot::yLeft)
            oppAxis = QwtPlot::yRight;
        else if (d_axis_id == QwtPlot::yRight)
            oppAxis = QwtPlot::yLeft;
        const bool oppVisible = d_graph->isAxisBackboneVisible(oppAxis);

        const int axisSetupStart = d_layout->count();
        QToolButton *revBtn = addActionBtn(
                QString(),
                isReversed ? tr("Reverse Axis: On — click for Normal")
                           : tr("Reverse Axis: Off — click to Reverse"),
                SLOT(onAxisToggleReverse()), true, isReversed);
        revBtn->setObjectName(QStringLiteral("MiniAxisReverseBtn"));
        revBtn->setIcon(makeReverseAxisIcon(pal.textPrimary));
        revBtn->setIconSize(QSize(16, 16));
        revBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);

        addActionBtn(QString(),
                     oppVisible ? tr("Opposite Axis Line: On — click to Hide")
                                : tr("Opposite Axis Line: Off — click to Show"),
                     SLOT(onAxisToggleOppositeLine()), true, oppVisible,
                     QStringLiteral("frame-box-plain"))
                ->setObjectName(QStringLiteral("MiniAxisOppositeLineBtn"));
        const bool hasZeroY = GraphInspectorDock::hasZeroReferenceLine(d_graph, 0);
        const bool hasZeroX = GraphInspectorDock::hasZeroReferenceLine(d_graph, 1);
        addActionBtn(QStringLiteral("y=0"),
                     hasZeroY ? tr("y = 0 Reference Line: On — click to Remove")
                              : tr("y = 0 Reference Line: Off — click to Add"),
                     SLOT(onAxisToggleZeroYLine()), true, hasZeroY)
                ->setObjectName(QStringLiteral("MiniAxisZeroYBtn"));
        addActionBtn(QStringLiteral("x=0"),
                     hasZeroX ? tr("x = 0 Reference Line: On — click to Remove")
                              : tr("x = 0 Reference Line: Off — click to Add"),
                     SLOT(onAxisToggleZeroXLine()), true, hasZeroX)
                ->setObjectName(QStringLiteral("MiniAxisZeroXBtn"));
        addActionBtn(QString(), tr("Add Reference Line..."), SLOT(onAxisAddRefLineDialog()),
                     false, false, QStringLiteral("curve-add"))
                ->setObjectName(QStringLiteral("MiniAxisAddRefLineBtn"));
        addActionBtn(tr("Mean"), tr("Add Mean Reference Line"), SLOT(onAxisAddMeanLine()),
                     false, false, QStringLiteral("mean-line"))
                ->setObjectName(QStringLiteral("MiniAxisMeanBtn"));
        const bool axisGridOn = d_graph->grid()
                && ((d_axis_id == QwtPlot::xBottom || d_axis_id == QwtPlot::xTop)
                            ? d_graph->grid()->xEnabled()
                            : d_graph->grid()->yEnabled());
        addActionBtn(QString(), tr("Toggle Axis Grid"), SLOT(onAxisToggleGrid()), true, axisGridOn,
                     QStringLiteral("axis-grid"))
                ->setObjectName(QStringLiteral("MiniAxisGridBtn"));
        addActionBtn(QString(), tr("Axis Break..."), SLOT(onAxisOpenBreakDialog()), false, false,
                     QStringLiteral("axis-scale"))
                ->setObjectName(QStringLiteral("MiniAxisBreakBtn"));

        foldSecondaryActions(axisSetupStart, d_layout->count() - 1);
        addActionBtn(tr("Details..."), tr("Open full Axis settings dialog"),
                     SLOT(onOpenDetails()), false, false, QStringLiteral("settings"))
                ->setObjectName(QStringLiteral("MiniAxisDetailsBtn"));
    } else if (d_target == TargetCanvas) {
        const bool hasBottomLeft = d_graph->isAxisBackboneVisible(QwtPlot::xBottom)
                && d_graph->isAxisBackboneVisible(QwtPlot::yLeft);
        const bool hasTopRight = d_graph->isAxisBackboneVisible(QwtPlot::xTop)
                && d_graph->isAxisBackboneVisible(QwtPlot::yRight);
        bool hasTopCurve = false;
        bool hasRightCurve = false;
        for (int i = 0; i < d_graph->curves(); ++i) {
            if (QwtPlotCurve *cv = d_graph->curve(i)) {
                if (cv->xAxis() == QwtPlot::xTop)
                    hasTopCurve = true;
                if (cv->yAxis() == QwtPlot::yRight)
                    hasRightCurve = true;
            }
        }
        const bool topExpectedOpenL = hasTopCurve || d_graph->hasColorScaleOnAxis(QwtPlot::xTop);
        const bool rightExpectedOpenL =
                hasRightCurve || d_graph->hasColorScaleOnAxis(QwtPlot::yRight);
        Plot *p = d_graph->plotWidget();
        const int xMaj = (p && QwtPlot::xBottom < p->getMajorTicksType().size())
                ? p->getMajorTicksType().at(QwtPlot::xBottom)
                : (int)ScaleDraw::Out;
        const int yMaj = (p && QwtPlot::yLeft < p->getMajorTicksType().size())
                ? p->getMajorTicksType().at(QwtPlot::yLeft)
                : (int)ScaleDraw::Out;
        const bool boxInwardOn = hasBottomLeft && hasTopRight
                && (xMaj == (int)ScaleDraw::In || xMaj == (int)ScaleDraw::Both)
                && (yMaj == (int)ScaleDraw::In || yMaj == (int)ScaleDraw::Both);
        const bool gridZeroOn = d_graph->grid()
                && (d_graph->grid()->xZeroLineEnabled() || d_graph->grid()->yZeroLineEnabled());
        const bool openLOn = hasBottomLeft && !gridZeroOn
                && (d_graph->isAxisBackboneVisible(QwtPlot::xTop) == topExpectedOpenL)
                && (d_graph->isAxisBackboneVisible(QwtPlot::yRight) == rightExpectedOpenL)
                && !(topExpectedOpenL && rightExpectedOpenL);
        const bool gridOn = d_graph->grid()
                && d_graph->grid()->xEnabled() && d_graph->grid()->yEnabled();

        // 1. Rescale All (Ctrl+R) & quick curve/legend/text additions
        addActionBtn(QString(), tr("Rescale All (Ctrl+R)"), SLOT(onCanvasRescaleAll()),
                     false, false, QStringLiteral("zoom-auto"))
                ->setObjectName(QStringLiteral("MiniCanvasRescaleBtn"));
        addActionBtn(QString(), tr("Add/Remove Curves..."), SLOT(onCanvasAddCurves()),
                     false, false, QStringLiteral("plot-line-symbol"))
                ->setObjectName(QStringLiteral("MiniCanvasCurvesBtn"));
        addActionBtn(QString(), tr("New Legend"), SLOT(onCanvasNewLegend()),
                     false, false, QStringLiteral("legend"))
                ->setObjectName(QStringLiteral("MiniCanvasLegendBtn"));
        addActionBtn(QString(), tr("Add Text"), SLOT(onCanvasAddText()),
                     false, false, QStringLiteral("text-label"))
                ->setObjectName(QStringLiteral("MiniCanvasTextBtn"));
        addSeparatorLine();
        // Frame line width stepper
        const int frameW = p ? qMax(1, p->axesLinewidth()) : 1;
        QToolButton *cfDec = addActionBtn(QStringLiteral("-"), tr("Decrease Frame Line Width"),
                                          SLOT(onFrameLineWidthDec()));
        cfDec->setProperty("miniStepper", true);
        cfDec->setObjectName(QStringLiteral("MiniCanvasFrameWidthDec"));
        QToolButton *cfLbl = addActionBtn(tr("Frame %1 px").arg(frameW),
                                          tr("Frame / Axis Line Width (px). Click to enter."),
                                          SLOT(onFramePickLineWidth()));
        cfLbl->setProperty("miniReadout", true);
        cfLbl->setObjectName(QStringLiteral("MiniCanvasFrameWidth"));
        cfLbl->ensurePolished();
        cfLbl->setMinimumWidth(qMax(76,
                                    qMax(cfLbl->fontMetrics().horizontalAdvance(cfLbl->text()),
                                         QFontMetrics(cfLbl->font()).horizontalAdvance(
                                                 cfLbl->text()))
                                            + 26));
        QToolButton *cfInc = addActionBtn(QStringLiteral("+"), tr("Increase Frame Line Width"),
                                          SLOT(onFrameLineWidthInc()));
        cfInc->setProperty("miniStepper", true);
        cfInc->setObjectName(QStringLiteral("MiniCanvasFrameWidthInc"));
        addSeparatorLine();
        // 2-3. Box Inward / Open-L Frame quick buttons
        addActionBtn(QString(), tr("Box Inward Frame"), SLOT(onCanvasSetBoxInward()),
                     true, boxInwardOn, QStringLiteral("frame-box-inward"))
                ->setObjectName(QStringLiteral("MiniCanvasBoxInwardBtn"));
        addActionBtn(QString(), tr("Open-L Frame"), SLOT(onCanvasSetOpenL()),
                     true, openLOn, QStringLiteral("frame-open-l"))
                ->setObjectName(QStringLiteral("MiniCanvasOpenLBtn"));
        // 4. Major Grid
        addActionBtn(QString(), tr("Toggle Major Grid"), SLOT(onCanvasToggleMajorGrid()),
                     true, gridOn, QStringLiteral("axis-grid"))
                ->setObjectName(QStringLiteral("MiniCanvasMajorGridBtn"));
        addSeparatorLine();
        // 5-7. Lock Aspect Ratio toggle, Square Frame & Fit Page
        MultiLayer *ml = d_graph->multiLayerParent();
        const bool aspectLocked = ml ? ml->keepAspectRatio() : true;
        QToolButton *lockAspectBtn = new QToolButton(this);
        lockAspectBtn->setObjectName(QStringLiteral("MiniToolbarLockAspectBtn"));
        lockAspectBtn->setText(tr("Lock Aspect"));
        lockAspectBtn->setAccessibleName(tr("Lock Aspect"));
        lockAspectBtn->setToolTip(tr("Lock / Unlock Aspect Ratio (Free Resize)"));
        QFont lockFont = font();
        lockFont.setPointSize(10);
        lockFont.setWeight(QFont::DemiBold);
        lockAspectBtn->setFont(lockFont);
        lockAspectBtn->setFocusPolicy(Qt::TabFocus);
        lockAspectBtn->setCheckable(true);
        lockAspectBtn->setChecked(aspectLocked);
        const QIcon lockIco = miniToolbarDuotoneIcon(QStringLiteral("lock"), true);
        if (!lockIco.isNull()) {
            lockAspectBtn->setIcon(lockIco);
            lockAspectBtn->setIconSize(QSize(16, 16));
            lockAspectBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        }
        lockAspectBtn->ensurePolished();
        const int lockTextPx = qMax(
                QFontMetrics(lockAspectBtn->font()).horizontalAdvance(lockAspectBtn->text()),
                lockAspectBtn->fontMetrics().horizontalAdvance(lockAspectBtn->text()));
        lockAspectBtn->setMinimumSize(qMax(104, lockTextPx + 46), 28);
        lockAspectBtn->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
        connect(lockAspectBtn, &QToolButton::clicked, this, [this]() {
            if (!d_graph)
                return;
            MultiLayer *targetMl = d_graph->multiLayerParent();
            if (!targetMl)
                return;
            const QString beforeSnap = targetMl->captureUndoSnapshot();
            targetMl->setKeepAspectRatio(!targetMl->keepAspectRatio());
            targetMl->pushUndoSnapshot(tr("Toggle Aspect Ratio Lock"), beforeSnap);
            if (ApplicationWindow *app = findAppWindow(d_graph)) {
                if (GraphInspectorDock *dock = app->graphInspectorDock())
                    dock->syncInspectorFromSelection();
                if (ModernRibbonBar *rib = app->modernRibbonBar())
                    rib->syncCheckableStates();
            }
            rebuildCurrentButtons();
            adjustSize();
            reclampToAvailableBounds();
        });
        d_layout->addWidget(lockAspectBtn);

        addActionBtn(QStringLiteral("1:1"), tr("Square Frame (70%)"),
                     SLOT(onCanvasAspectSquare()))
                ->setObjectName(QStringLiteral("MiniCanvasSquareBtn"));
        addActionBtn(QString(), tr("Fit Page to Layers"), SLOT(onCanvasFitPageToLayers()),
                     false, false, QStringLiteral("layer-arrange"))
                ->setObjectName(QStringLiteral("MiniCanvasFitPageBtn"));

        // 8. Full Layer / Page settings dialog
        addSeparatorLine();
        addActionBtn(tr("Details..."), tr("Open full Axis / Frame settings dialog"),
                     SLOT(onOpenDetails()), false, false, QStringLiteral("settings"))
                ->setObjectName(QStringLiteral("MiniCanvasDetailsBtn"));
    } else if (d_target == TargetLegend) {
        if (!isLegendValid())
            return;

        const bool isMainLegend = (d_legend == d_graph->legend());
        const bool framed = (d_legend->frameStyle() != Legend::None);
        const bool transp = (d_legend->backgroundColor().alpha() == 0);
        const int nCols = qMax(1, d_legend->numColumns());
        const QString curTxt = d_legend->text();
        const bool hasSub = legendTextAllLinesEndWithTag(curTxt, QStringLiteral("</sub>"));
        const bool hasSup = legendTextAllLinesEndWithTag(curTxt, QStringLiteral("</sup>"));

        // --- Primary band: [Row N] [Inline text edit] [x2] [x^2] [αβ] [Edit] ---
        QString displayText;
        d_legend_inline_prefix.clear();
        d_legend_inline_multiline = false;
        if (isMainLegend) {
            const QStringList lines = splitLegendLinesPreservingEmptyMini(curTxt);
            const int idx = qBound(0, resolvedLegendEditLineIndex(), qMax(0, lines.size() - 1));
            d_legend_line_index = idx;
            if (lines.size() >= 2) {
                QToolButton *rowBtn = addRowBtn(d_primary_row_layout, tr("Row %1").arg(idx + 1) + QStringLiteral(" \u25BE"),
                                                tr("Select Legend Row to Edit"),
                                                SLOT(onLegendPickEditRow()));
                rowBtn->setObjectName(QStringLiteral("MiniLegendRowPickBtn"));
                rowBtn->setAccessibleName(tr("Select Legend Row to Edit"));
            }
            const QString rawLine = (idx >= 0 && idx < lines.size()) ? lines.at(idx) : QString();
            static const QRegularExpression reSymPrefix(
                    QStringLiteral("^(\\s*(?:\\\\[cp]\\{[^}]*\\}|\\\\l\\([^)]*\\))\\s*)*"));
            static const QRegularExpression rePurePlaceholder(QStringLiteral("^%\\((\\d+)\\)$"));
            const QRegularExpressionMatch pm = reSymPrefix.match(rawLine);
            d_legend_inline_prefix = pm.hasMatch() ? pm.captured(0) : QString();
            QString remainder = rawLine.mid(d_legend_inline_prefix.length());
            const QRegularExpressionMatch phm = rePurePlaceholder.match(remainder.trimmed());
            if (phm.hasMatch()) {
                const int oneBased = phm.captured(1).toInt();
                if (oneBased >= 1 && oneBased <= d_graph->curves()) {
                    const QString resolved = d_graph->resolvedAutoCurveLabel(oneBased - 1);
                    if (!resolved.isEmpty())
                        remainder = resolved;
                    else if (const QwtPlotCurve *cv = d_graph->curve(oneBased - 1))
                        remainder = cv->title().text();
                }
            }
            displayText = CanvasInlineTextEditor::htmlToOriginRichText(remainder);
        } else {
            QString norm = curTxt;
            norm.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
            norm.replace(QLatin1Char('\r'), QLatin1Char('\n'));
            if (norm.contains(QLatin1Char('\n'))) {
                d_legend_inline_multiline = true;
                norm.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
            }
            displayText = CanvasInlineTextEditor::htmlToOriginRichText(norm);
        }

        d_legend_inline_edit = new QLineEdit(this);
        d_legend_inline_edit->setObjectName(QStringLiteral("MiniLegendInlineEdit"));
        d_legend_inline_edit->setAccessibleName(tr("Legend or Annotation Text"));
        d_legend_inline_edit->setPlaceholderText(tr("Enter label text..."));
        d_legend_inline_edit->setToolTip(tr("Legend or Annotation Text"));
        d_legend_inline_edit->setMinimumWidth(105);
        d_legend_inline_edit->setMaximumWidth(220);
        d_legend_inline_edit->setText(displayText);
        if (isMainLegend && d_graph) {
            static const QRegularExpression reCurveIdx(
                    QStringLiteral("\\\\(?:l\\((\\d+)\\)|[cp]\\{(\\d+)\\})"));
            const QRegularExpressionMatch cm = reCurveIdx.match(d_legend_inline_prefix);
            if (cm.hasMatch()) {
                const int oneBased = !cm.captured(1).isEmpty() ? cm.captured(1).toInt()
                                                               : cm.captured(2).toInt();
                if (oneBased >= 1 && oneBased <= d_graph->curves()) {
                    d_legend_inline_edit->setProperty(
                            "_origCurveKey",
                            QVariant::fromValue<qlonglong>(d_graph->curveKey(oneBased - 1)));
                }
            }
        }
        enableInlineLineEditFocus(d_legend_inline_edit);
        connect(d_legend_inline_edit, &QLineEdit::returnPressed, this,
                &GraphMiniToolbar::onLegendInlineTextCommit);
        d_primary_row_layout->addWidget(d_legend_inline_edit);

        QToolButton *subBtn = addRowBtn(d_primary_row_layout, QStringLiteral("x\u2082"),
                                        tr("Subscript (x\u2082)"),
                                        SLOT(onLegendToggleSubscript()), false, hasSub);
        subBtn->setObjectName(QStringLiteral("MiniLegendSubscript"));
        QToolButton *supBtn = addRowBtn(d_primary_row_layout, QStringLiteral("x\u00B2"),
                                        tr("Superscript (x\u00B2)"),
                                        SLOT(onLegendToggleSuperscript()), false, hasSup);
        supBtn->setObjectName(QStringLiteral("MiniLegendSuperscript"));
        QToolButton *greekBtn = addRowBtn(d_primary_row_layout, QStringLiteral("\u03B1\u03B2"),
                                          tr("Insert Greek / Symbol"),
                                          SLOT(onLegendInsertGreek()));
        greekBtn->setObjectName(QStringLiteral("MiniLegendGreekBtn"));
        greekBtn->setAccessibleName(tr("Insert Greek / Symbol"));

        QToolButton *editBtn = addRowBtn(
                d_primary_row_layout, isMainLegend ? tr("Edit Labels") : tr("Edit"),
                isMainLegend
                        ? tr("Edit individual legend labels inline (double-click any line for sub/superscripts)")
                        : tr("Edit the text in place (F2)"),
                SLOT(onLegendEditInline()), false, false, QStringLiteral("text-label"));
        editBtn->setObjectName(isMainLegend ? QStringLiteral("MiniLegendEditLabels")
                                            : QStringLiteral("MiniLegendEdit"));

        // --- Secondary band: Font / Size / B / I / Color | Frame / AutoPlace / Horiz / More | FP | Details ---
        const QFont legFont = d_legend->font();
        const QString legFam = legFont.family().trimmed().isEmpty() ? QStringLiteral("Arial")
                                                                    : legFont.family();
        QToolButton *famBtn = addActionBtn(
                shortFontFamilyLabel(legFam),
                tr("Select Font Family") + QStringLiteral(": %1").arg(legFam),
                SLOT(onLegendPickFontFamily()));
        famBtn->setObjectName(QStringLiteral("MiniLegendFontFamilyBtn"));
        famBtn->setAccessibleName(tr("Select Font Family"));

        const double legPt = PlotStyleLimits::effectiveFontPointSizeF(legFont, 12.0);
        addActionBtn(QString(),
                     isMainLegend ? tr("Decrease Legend Font Size") : tr("Decrease Text Font Size"),
                     SLOT(onLegendFontDec()), false, false, QStringLiteral("font-dec"))
                ->setObjectName(QStringLiteral("MiniLegendFontDec"));
        QToolButton *legFontLbl = addActionBtn(tr("Size %1 pt").arg(formatCompactPt(legPt)),
                                               tr("Enter font size"),
                                               SLOT(onLegendPickFontSize()));
        legFontLbl->setProperty("miniReadout", true);
        legFontLbl->setObjectName(QStringLiteral("MiniLegendFontSize"));
        addActionBtn(QString(),
                     isMainLegend ? tr("Increase Legend Font Size") : tr("Increase Text Font Size"),
                     SLOT(onLegendFontInc()), false, false, QStringLiteral("font-inc"))
                ->setObjectName(QStringLiteral("MiniLegendFontInc"));

        QToolButton *boldBtn = addActionBtn(QStringLiteral("B"), tr("Toggle Bold"),
                                            SLOT(onLegendToggleBold()), true, legFont.bold());
        boldBtn->setObjectName(QStringLiteral("MiniLegendBoldBtn"));
        boldBtn->setAccessibleName(tr("Bold"));
        QFont bFont = boldBtn->font();
        bFont.setBold(true);
        boldBtn->setFont(bFont);

        QToolButton *italicBtn = addActionBtn(QStringLiteral("I"), tr("Toggle Italic"),
                                              SLOT(onLegendToggleItalic()), true, legFont.italic());
        italicBtn->setObjectName(QStringLiteral("MiniLegendItalicBtn"));
        italicBtn->setAccessibleName(tr("Italic"));
        QFont iFont = italicBtn->font();
        iFont.setItalic(true);
        italicBtn->setFont(iFont);

        QToolButton *txtColorBtn =
                addActionBtn(tr("Text color"), tr("Select Text Color"), SLOT(onLegendPickTextColor()));
        txtColorBtn->setObjectName(QStringLiteral("MiniLegendTextColor"));
        txtColorBtn->setIcon(makeColorSwatchIcon(d_legend->textColor(), false));
        txtColorBtn->setIconSize(QSize(16, 16));
        txtColorBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

        addSeparatorLine();

        QToolButton *boxBtn = addActionBtn(tr("Box"), tr("Box Frame"), SLOT(onLegendToggleFrame()),
                                           true, framed, QStringLiteral("frame-box-inward"));
        boxBtn->setObjectName(QStringLiteral("MiniLegendBoxFrame"));
        boxBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        if (isMainLegend) {
            QToolButton *autoPlaceBtn =
                    addActionBtn(tr("Place"), tr("Place in Empty Space (Avoid Data)"),
                                 SLOT(onLegendAutoPlace()), false, false);
            autoPlaceBtn->setObjectName(QStringLiteral("MiniLegendAutoPlace"));
            autoPlaceBtn->setIcon(makeAutoPlaceLegendIcon(pal.textPrimary));
            autoPlaceBtn->setIconSize(QSize(16, 16));
            autoPlaceBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

            QToolButton *horizBtn = addActionBtn(tr("Horiz"), tr("Horizontal Legend"),
                                                 SLOT(onLegendCycleColumns()), true, nCols > 1,
                                                 QStringLiteral("layer-arrange"));
            horizBtn->setObjectName(QStringLiteral("MiniLegendHorizontal"));
            horizBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        }

        addSeparatorLine();
        const int legendSetupStart = d_layout->count();
        addActionBtn(QString(), tr("Transparent Background"),
                     SLOT(onLegendToggleTransparent()), true, transp, QStringLiteral("legend"))
                ->setObjectName(QStringLiteral("MiniLegendTransparent"));
        if (isMainLegend) {
            addActionBtn(QString(), tr("Reconstruct Legend"), SLOT(onLegendReconstruct()),
                         false, false, QStringLiteral("recalc-now"))
                    ->setObjectName(QStringLiteral("MiniLegendReconstruct"));
        }
        if (legendSetupStart <= d_layout->count() - 1)
            foldSecondaryActions(legendSetupStart, d_layout->count() - 1);

        addActionBtn(tr("Details..."),
                     isMainLegend ? tr("Open Legend settings in Inspector")
                                  : tr("Open full Legend / Text settings dialog"),
                     SLOT(onOpenDetails()), false, false, QStringLiteral("settings"))
                ->setObjectName(QStringLiteral("MiniLegendDetails"));
    } else if (d_target == TargetArrow) {
        ArrowMarker *arr = d_graph->arrow(d_arrow_key);
        if (!arr)
            return;
        QToolButton *colBtn =
                addActionBtn(tr("Color"), tr("Select Line/Arrow Color"), SLOT(onArrowPickColor()));
        colBtn->setObjectName(QStringLiteral("MiniArrowColor"));
        colBtn->setIcon(makeColorSwatchIcon(arr->color(), false));
        colBtn->setIconSize(QSize(16, 16));
        colBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

        QToolButton *wBtn = addActionBtn(tr("Width %1 pt").arg(formatCompactPt(arr->widthF())),
                                         tr("Line Width"), SLOT(onArrowPickWidth()));
        wBtn->setObjectName(QStringLiteral("MiniArrowWidth"));
        wBtn->setProperty("miniReadout", true);
        addActionBtn(tr("Line style"), tr("Line style"), SLOT(onArrowPickLineStyle()))
                ->setObjectName(QStringLiteral("MiniArrowLineStyle"));
        addSeparatorLine();
        addActionBtn(tr("Start Arrow"), tr("Toggle Start Arrowhead"), SLOT(onArrowToggleStartHead()),
                     true, arr->hasStartArrow())
                ->setObjectName(QStringLiteral("MiniArrowStartHead"));
        addActionBtn(tr("End Arrow"), tr("Toggle End Arrowhead"), SLOT(onArrowToggleEndHead()),
                     true, arr->hasEndArrow())
                ->setObjectName(QStringLiteral("MiniArrowEndHead"));
        addSeparatorLine();
        addActionBtn(QString(), tr("Delete Selection"), SLOT(onArrowDelete()), false, false,
                     QStringLiteral("delete"))
                ->setObjectName(QStringLiteral("MiniArrowDelete"));
        addActionBtn(tr("Details..."), tr("Properties of the Selection..."), SLOT(onOpenDetails()),
                     false, false, QStringLiteral("settings"))
                ->setObjectName(QStringLiteral("MiniArrowDetails"));
    } else if (d_target == TargetReferenceLine) {
        const QVector<Graph::ReferenceLineSpec> lines = d_graph->referenceLines();
        if (d_ref_line_index < 0 || d_ref_line_index >= lines.size())
            return;
        const Graph::ReferenceLineSpec &spec = lines.at(d_ref_line_index);
        addActionBtn(spec.orientation == 0 ? tr("H (Y)") : tr("V (X)"),
                     tr("Toggle Horizontal / Vertical"), SLOT(onRefLineToggleOrientation()),
                     true, spec.orientation == 1)
                ->setObjectName(QStringLiteral("MiniRefLineOrientation"));
        const QString valTxt = spec.statMode.isEmpty() ? QString::number(spec.value, 'g', 5)
                                                       : spec.statMode;
        QToolButton *valBtn = addActionBtn(valTxt, tr("Edit Reference Value..."),
                                           SLOT(onRefLineEditValue()));
        valBtn->setObjectName(QStringLiteral("MiniRefLineValue"));
        valBtn->setProperty("miniReadout", true);
        QToolButton *colBtn = addActionBtn(tr("Color"), tr("Select Color"),
                                           SLOT(onRefLinePickColor()));
        colBtn->setObjectName(QStringLiteral("MiniRefLineColor"));
        colBtn->setIcon(makeColorSwatchIcon(spec.color, false));
        colBtn->setIconSize(QSize(16, 16));
        colBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        addActionBtn(tr("Line style"), tr("Line style"), SLOT(onRefLinePickLineStyle()))
                ->setObjectName(QStringLiteral("MiniRefLineLineStyle"));
        addSeparatorLine();
        addActionBtn(QString(), tr("Delete Reference Line"), SLOT(onRefLineDelete()), false, false,
                     QStringLiteral("delete"))
                ->setObjectName(QStringLiteral("MiniRefLineDelete"));
        addActionBtn(tr("Details..."), tr("Open Reference Line in Inspector"), SLOT(onOpenDetails()),
                     false, false, QStringLiteral("settings"))
                ->setObjectName(QStringLiteral("MiniRefLineDetails"));
    } else if (d_target == TargetAxisTitle || d_target == TargetGraphTitle) {
        Plot *p = d_graph->plotWidget();
        if (!p)
            return;
        const bool axisTitle = (d_target == TargetAxisTitle);
        const QString storedText = axisTitle ? d_graph->axisTitle(d_axis_id) : p->title().text();
        const QString displayText = CanvasInlineTextEditor::htmlToOriginRichText(storedText);

        // --- Primary band: [Inline label edit] [x2] [x^2] [αβ] [Edit] ---
        d_title_inline_edit = new QLineEdit(this);
        d_title_inline_edit->setObjectName(QStringLiteral("MiniTitleInlineEdit"));
        d_title_inline_edit->setAccessibleName(tr("Label Text"));
        d_title_inline_edit->setPlaceholderText(tr("Enter label text..."));
        d_title_inline_edit->setToolTip(tr("Label Text"));
        d_title_inline_edit->setMinimumWidth(105);
        d_title_inline_edit->setMaximumWidth(220);
        d_title_inline_edit->setText(displayText);
        enableInlineLineEditFocus(d_title_inline_edit);
        connect(d_title_inline_edit, &QLineEdit::returnPressed, this,
                &GraphMiniToolbar::onTitleInlineTextCommit);
        d_primary_row_layout->addWidget(d_title_inline_edit);

        QToolButton *subBtn = addRowBtn(d_primary_row_layout, QStringLiteral("x\u2082"),
                                        tr("Subscript (x\u2082)"), SLOT(onTitleSubscript()));
        subBtn->setObjectName(QStringLiteral("MiniTitleSubscript"));
        QToolButton *supBtn = addRowBtn(d_primary_row_layout, QStringLiteral("x\u00B2"),
                                        tr("Superscript (x\u00B2)"), SLOT(onTitleSuperscript()));
        supBtn->setObjectName(QStringLiteral("MiniTitleSuperscript"));
        QToolButton *greekBtn = addRowBtn(d_primary_row_layout, QStringLiteral("\u03B1\u03B2"),
                                          tr("Insert Greek / Symbol"),
                                          SLOT(onTitleInsertGreek()));
        greekBtn->setObjectName(QStringLiteral("MiniTitleGreekBtn"));
        greekBtn->setAccessibleName(tr("Insert Greek / Symbol"));
        addRowBtn(d_primary_row_layout, tr("Edit"), tr("Edit the text in place (F2)"),
                  SLOT(onTitleEditInline()), false, false, QStringLiteral("text-label"))
                ->setObjectName(QStringLiteral("MiniTitleEdit"));

        // --- Secondary band: Font / Size / B / I / Color | FP | Details ---
        const QFont curFont = axisTitle ? d_graph->axisTitleFont(d_axis_id) : p->title().font();
        const QString curFam = curFont.family().trimmed().isEmpty() ? QStringLiteral("Arial")
                                                                    : curFont.family();
        const QString scope = (axisTitle && axisFontAppliesToAllAxes())
                ? tr(" (all 4 axes)")
                : QString();

        QToolButton *famBtn = addActionBtn(
                shortFontFamilyLabel(curFam),
                tr("Select Font Family") + QStringLiteral(": %1%2").arg(curFam, scope),
                SLOT(onTitlePickFontFamily()));
        famBtn->setObjectName(QStringLiteral("MiniTitleFontFamilyBtn"));
        famBtn->setAccessibleName(tr("Select Font Family"));

        const double pt = currentFontPt(axisTitle ? FontPart::AxisTitle : FontPart::GraphTitle);
        addActionBtn(QString(), tr("Decrease Text Font Size") + scope, SLOT(onTitleFontDec()),
                     false, false, QStringLiteral("font-dec"))
                ->setObjectName(QStringLiteral("MiniTitleFontDec"));
        QToolButton *sizeLbl = addActionBtn(tr("Size %1 pt").arg(formatCompactPt(pt)),
                                            tr("Enter font size") + scope,
                                            SLOT(onTitlePickFontSize()));
        sizeLbl->setProperty("miniReadout", true);
        sizeLbl->setObjectName(QStringLiteral("MiniTitleFontSize"));
        addActionBtn(QString(), tr("Increase Text Font Size") + scope, SLOT(onTitleFontInc()),
                     false, false, QStringLiteral("font-inc"))
                ->setObjectName(QStringLiteral("MiniTitleFontInc"));
        addSeparatorLine();

        QToolButton *boldBtn = addActionBtn(QStringLiteral("B"), tr("Toggle Bold") + scope,
                                            SLOT(onTitleToggleBold()), true, curFont.bold());
        boldBtn->setObjectName(QStringLiteral("MiniTitleBoldBtn"));
        boldBtn->setAccessibleName(tr("Bold"));
        QFont bFont = boldBtn->font();
        bFont.setBold(true);
        boldBtn->setFont(bFont);

        QToolButton *italicBtn = addActionBtn(QStringLiteral("I"), tr("Toggle Italic") + scope,
                                              SLOT(onTitleToggleItalic()), true, curFont.italic());
        italicBtn->setObjectName(QStringLiteral("MiniTitleItalicBtn"));
        italicBtn->setAccessibleName(tr("Italic"));
        QFont iFont = italicBtn->font();
        iFont.setItalic(true);
        italicBtn->setFont(iFont);

        const QColor textCol = axisTitle ? d_graph->axisTitleColor(d_axis_id)
                                         : p->title().color();
        QToolButton *colorBtn = addActionBtn(
                tr("Text color"),
                axisTitle ? tr("Select Axis Title Color (this axis only)")
                          : tr("Select Text Color"),
                SLOT(onTitlePickTextColor()));
        colorBtn->setIcon(makeColorSwatchIcon(textCol.isValid() ? textCol : QColor(Qt::black),
                                              false));
        colorBtn->setIconSize(QSize(16, 16));
        colorBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        colorBtn->setObjectName(QStringLiteral("MiniTitleTextColor"));

        addSeparatorLine();
        addActionBtn(tr("Details..."),
                     axisTitle ? tr("Open full Axis settings dialog")
                               : tr("Open full Legend / Text settings dialog"),
                     SLOT(onOpenDetails()), false, false, QStringLiteral("settings"))
                ->setObjectName(QStringLiteral("MiniTitleDetails"));
    }

    // Item 7: Format Painter, just before the separator and "Details..." of every target
    if (d_layout->count() >= 2) {
        const FormatPainter *painter = FormatPainter::instance();
        QToolButton *painterBtn = addActionBtn(
                QString(),
                tr("Format Painter: copy the format of the selected curve, graph or text, then "
                   "click the target to paste it (double-click: paste several times, Esc: stop)"),
                SLOT(onFormatPainter()), true, painter && painter->isArmed(),
                QStringLiteral("format-copy"));
        painterBtn->setObjectName(QStringLiteral("MiniFormatPainter"));
        d_layout->removeWidget(painterBtn);
        d_layout->insertWidget(d_layout->count() - 1, painterBtn);
    }

    updateHeaderBadge();
    updateRowEmphasis();
}

QKeySequence GraphMiniToolbar::keyboardFocusShortcut()
{
    // F6 (previous window) and Ctrl+Shift+M (mask points) are taken; F10 is the Windows key
    // family for "move the keyboard into a bar" (F10 menu bar, Shift+F10 context menu).
    return QKeySequence(Qt::ALT | Qt::Key_F10);
}

void GraphMiniToolbar::setAcceptsFocus(bool accept)
{
    const bool wasVisible = isVisible();
    const QPoint p = pos();
    d_changing_flags = true;
    // Changing window flags re-creates (and hides) the native window.
    setWindowFlag(Qt::WindowDoesNotAcceptFocus, !accept);
    setAttribute(Qt::WA_ShowWithoutActivating, !accept);
    if (wasVisible) {
        move(p);
        show();
        raise();
    }
    d_changing_flags = false;
}

bool GraphMiniToolbar::enterKeyboardFocus()
{
    if (!isVisible())
        return false;
    if (!d_keyboard_mode) {
        QWidget *fw = QApplication::focusWidget();
        if (!fw && d_graph && d_graph->window())
            fw = d_graph->window()->focusWidget();
        if (fw && fw != this && !isAncestorOf(fw))
            d_return_focus = fw;
        else if (d_graph)
            d_return_focus = d_graph.data();
        d_keyboard_mode = true;
        d_activating = true;
        d_activation_timer->start();
        setAcceptsFocus(true);
    }
    activateWindow();
    QList<QHBoxLayout *> focusRows;
    if (d_primary_row_layout)
        focusRows.append(d_primary_row_layout);
    for (QHBoxLayout *r : d_primary_extra_rows) {
        if (r)
            focusRows.append(r);
    }
    if (d_layout)
        focusRows.append(d_layout);
    for (QHBoxLayout *r : d_extra_rows) {
        if (r)
            focusRows.append(r);
    }
    for (QHBoxLayout *row : focusRows) {
        for (int i = 0; row && i < row->count(); ++i) {
            QWidget *w = row->itemAt(i)->widget();
            if (!w || w->isHidden() || !w->isEnabled())
                continue;
            if (qobject_cast<QLineEdit *>(w) || qobject_cast<QToolButton *>(w)) {
                w->setFocus(Qt::TabFocusReason);
                return true;
            }
        }
    }
    return true;
}

void GraphMiniToolbar::leaveKeyboardFocus(bool returnFocus)
{
    const QPointer<QWidget> back = d_return_focus;
    QWidget *hostWin = (back && back->window()) ? back->window()
                     : (d_graph && d_graph->window()) ? d_graph->window()
                                                      : nullptr;
    const bool wasKeyboard = d_keyboard_mode;
    d_return_focus.clear();
    d_keyboard_mode = false;
    d_activating = false;
    if (wasKeyboard) {
        keyboardExitGraceClock().start();
        if (hostWin)
            hostWin->activateWindow();
    }
    cancelScheduledAndHide();
    setAcceptsFocus(false);
    if (hostWin && (returnFocus || wasKeyboard))
        hostWin->activateWindow();
    if (returnFocus && back)
        back->setFocus(Qt::OtherFocusReason);
}

void GraphMiniToolbar::retranslateUi()
{
    applyThemeStyle();
    setToolTip(tr("Alt+F10: move the keyboard focus into this toolbar (Tab: next button, Esc: back to the graph)"));
    if (d_header_badge_lbl)
        d_header_badge_lbl->setAccessibleName(tr("Selected Graph Element"));
    if (isVisible()) {
        rebuildCurrentButtons();
        adjustSize();
        reclampToAvailableBounds();
    } else {
        updateHeaderBadge();
    }
}

void GraphMiniToolbar::changeEvent(QEvent *event)
{
    if (event && event->type() == QEvent::LanguageChange) {
        retranslateUi();
    } else if (event && event->type() == QEvent::PaletteChange) {
        if (!property("_tg_theme_refresh_queued").toBool()) {
            setProperty("_tg_theme_refresh_queued", true);
            QPointer<GraphMiniToolbar> self(this);
            QTimer::singleShot(0, this, [self]() {
                if (!self)
                    return;
                self->setProperty("_tg_theme_refresh_queued", false);
                self->applyThemeStyle();
            });
        }
    }
    QFrame::changeEvent(event);
}

bool GraphMiniToolbar::eventFilter(QObject *watched, QEvent *event)
{
    if (d_in_modal_dialog || (!d_popup_pending && !isVisible()))
        return QFrame::eventFilter(watched, event);

    QWidget *w = qobject_cast<QWidget *>(watched);
    const bool insideSelf = (w != nullptr && (w == this || isAncestorOf(w)));

    switch (event->type()) {
    case QEvent::MouseButtonDblClick:
        if (!insideSelf) {
            (void)flushDirtyInlineEdits();
            if (d_keyboard_mode)
                leaveKeyboardFocus(false);
            else
                cancelScheduledAndHide();
        }
        break;
    case QEvent::MouseMove: {
        if (!insideSelf) {
            auto *me = static_cast<QMouseEvent *>(event);
            const int dist = (me->globalPos() - d_press_origin_global).manhattanLength();
            if (me->buttons() != Qt::NoButton && dist >= QApplication::startDragDistance()) {
                cancelScheduledAndHide();
            } else if (d_popup_pending && dist >= qMax(28, QApplication::startDragDistance() * 4)) {
                cancelScheduledAndHide();
            }
        }
        break;
    }
    case QEvent::MouseButtonPress: {
        if (!insideSelf) {
            auto *me = static_cast<QMouseEvent *>(event);
            const bool isPropagatingSchedulingClick = d_popup_pending
                    && scheduleClock().isValid() && scheduleClock().elapsed() < 25
                    && (me->globalPos() - d_press_origin_global).manhattanLength() <= 4;
            if (!isPropagatingSchedulingClick) {
                (void)flushDirtyInlineEdits();
                if (d_keyboard_mode)
                    leaveKeyboardFocus(false);
                else
                    cancelScheduledAndHide();
            }
        } else if (auto *ed = qobject_cast<QLineEdit *>(w)) {
            if (ed->property("miniInlineEdit").toBool() && ed->isEnabled())
                activateFocusForWidget(ed);
        }
        break;
    }
    case QEvent::Wheel:
        if (!insideSelf) {
            (void)flushDirtyInlineEdits();
            cancelScheduledAndHide();
        }
        break;
    case QEvent::KeyPress: {
        auto *ke = static_cast<QKeyEvent *>(event);
        const int key = ke->key();
        if (insideSelf) {
            if (auto *ed = qobject_cast<QLineEdit *>(w);
                ed && ed->property("miniInlineEdit").toBool()) {
                if (key == Qt::Key_Escape) {
                    const QList<QPointer<QLineEdit>> edits{
                        d_axis_min_edit, d_axis_max_edit, d_axis_step_edit,
                        d_title_inline_edit, d_legend_inline_edit
                    };
                    for (const QPointer<QLineEdit> &le : edits) {
                        if (!le)
                            continue;
                        le->setText(le->property("_syncedText").toString());
                        setInlineEditInvalid(le, false, le->accessibleName());
                    }
                    leaveKeyboardFocus(true);
                    return true;
                }
                if (key == Qt::Key_Return || key == Qt::Key_Enter)
                    return false;
            }
            // H5: Esc leaves the bar and returns to the canvas
            if (key == Qt::Key_Escape && d_keyboard_mode) {
                leaveKeyboardFocus(true);
                return true;
            }
            break;
        }
        // a bare modifier is the start of Alt+F10 and must not dismiss the bar
        if (key == Qt::Key_Alt || key == Qt::Key_Control || key == Qt::Key_Shift
            || key == Qt::Key_Meta || key == Qt::Key_AltGr)
            break;
        const Qt::KeyboardModifiers mods = ke->modifiers()
                & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
        if (isVisible() && QKeySequence(int(mods) | key) == keyboardFocusShortcut()
            && enterKeyboardFocus()) {
            return true;
        }
        cancelScheduledAndHide();
        break;
    }
    case QEvent::WindowDeactivate:
        if (d_keyboard_mode || d_changing_flags || isInKeyboardExitGrace())
            break; // the bar itself took or just returned the activation
        if (w && (w == d_graph || qobject_cast<QMdiSubWindow *>(w)
                  || (d_graph && w == d_graph->multiLayerParent()))) {
            cancelScheduledAndHide();
        }
        break;
    case QEvent::Hide:
    case QEvent::Close:
        if (w && d_graph && (w == d_graph || w == d_graph->multiLayerParent()))
            cancelScheduledAndHide();
        break;
    case QEvent::ApplicationDeactivate:
        if (d_keyboard_mode || d_changing_flags || isInKeyboardExitGrace()) {
            // Moving the activation from the main window to the bar (or back) can report a short
            // deactivation; only leave when the application really stays in the background.
            d_background_timer->start();
            break;
        }
        cancelScheduledAndHide();
        break;
    default:
        break;
    }
    return QFrame::eventFilter(watched, event);
}

void GraphMiniToolbar::hideEvent(QHideEvent *event)
{
    if (d_changing_flags) {
        // window re-created by setAcceptsFocus(); it is shown again right away
        QFrame::hideEvent(event);
        return;
    }
    d_background_timer->stop();
    if (d_keyboard_mode) {
        // dismissed by a click elsewhere while it had the keyboard: back to "never take focus"
        d_keyboard_mode = false;
        d_return_focus.clear();
        keyboardExitGraceClock().start();
        QTimer::singleShot(0, this, [this]() {
            if (!isVisible() && !d_keyboard_mode)
                setAcceptsFocus(false);
        });
    }
    if (!d_popup_pending && d_filter_installed && qApp && !d_in_modal_dialog) {
        qApp->removeEventFilter(this);
        d_filter_installed = false;
    }
    QFrame::hideEvent(event);
}

bool GraphMiniToolbar::isLegendValid() const
{
    if (!d_graph || !d_legend)
        return false;
    Plot *p = d_graph->plotWidget();
    if (!p)
        return false;
    const QList<int> keys = p->markerKeys();
    for (int k : keys) {
        if (p->marker(k) == d_legend)
            return true;
    }
    return false;
}

QString GraphMiniToolbar::beginGraphUndo() const
{
    if (d_graph) {
        if (MultiLayer *ml = d_graph->multiLayerParent())
            return ml->captureUndoSnapshot();
    }
    return QString();
}

void GraphMiniToolbar::commitGraphUndo(const QString &label, const QString &beforeSnapshot,
                                       int mergeId)
{
    if (d_graph && !beforeSnapshot.isEmpty()) {
        if (MultiLayer *ml = d_graph->multiLayerParent())
            ml->pushUndoSnapshot(label, beforeSnapshot, mergeId);
    }
}

QAction *GraphMiniToolbar::execNonOverlappingMenu(QMenu &menu, QWidget *anchorWidget)
{
    menu.ensurePolished();
    const QSize menuSz = menu.sizeHint().expandedTo(QSize(100, 32));
    QWidget *anchor = anchorWidget ? anchorWidget : this;
    while (anchor && anchor != this && !anchor->isVisible())
        anchor = anchor->parentWidget();
    if (!anchor || !anchor->isVisible())
        anchor = this;
    const QRect anchorRect(anchor->mapToGlobal(QPoint(0, 0)), anchor->size());
    QRect bounds = ToriUx::workspacePopupBounds(d_graph, anchorRect.center(), true);
    if (bounds.width() < menuSz.width() || bounds.height() < menuSz.height()) {
        QScreen *scr = QGuiApplication::screenAt(anchorRect.center());
        if (!scr)
            scr = screen();
        if (!scr)
            scr = QGuiApplication::primaryScreen();
        const QRect scrAvail = scr ? scr->availableGeometry().adjusted(4, 4, -4, -4)
                                   : QRect(0, 0, 1920, 1080);
        bounds = bounds.united(scrAvail).intersected(scrAvail);
    }

    const QRect canvasAvoid = ToriUx::graphCanvasRectGlobal(d_graph);
    auto fitsClean = [&](const QPoint &cand) -> bool {
        const QRect r(cand, menuSz);
        if (!bounds.contains(r))
            return false;
        if (canvasAvoid.isValid() && r.intersects(canvasAvoid))
            return false;
        if (r.intersects(anchorRect))
            return false;
        return true;
    };

    const int maxX = std::max(bounds.x(), bounds.x() + bounds.width() - menuSz.width());
    const int belowX = qBound(bounds.x(), anchorRect.left(), maxX);
    const QPoint belowPt(belowX, anchorRect.y() + anchorRect.height() + 2);
    const QPoint abovePt(belowX, anchorRect.y() - menuSz.height() - 2);
    QPoint menuPos;
    if (fitsClean(belowPt)) {
        menuPos = belowPt;
    } else if (fitsClean(abovePt)) {
        menuPos = abovePt;
    } else {
        menuPos = ToriUx::placeRectOutsideAvoid(
                menuSz, anchorRect.bottomLeft(), canvasAvoid, anchorRect, bounds,
                ToriUx::PopupAnchorSide::Above, anchorRect, 2);
    }

    d_in_modal_dialog = true;
    return menu.exec(menuPos);
}

QColor GraphMiniToolbar::pickColorWithPalettePopup(QWidget *anchorWidget, const QColor &initial,
                                                   const QString &dialogTitle)
{
    if (!d_graph || ApplicationWindow::isNonInteractiveContext(d_graph))
        return QColor();

    QMenu menu;
    QColor chosen;

    QWidget *panel = new QWidget(&menu);
    QVBoxLayout *vlay = new QVBoxLayout(panel);
    vlay->setContentsMargins(8, 6, 8, 8);
    vlay->setSpacing(5);

    auto addRow = [&](const QString &heading, const QList<QColor> &colors) {
        if (colors.isEmpty())
            return;
        QLabel *lbl = new QLabel(heading, panel);
        lbl->setStyleSheet(QStringLiteral(
                "QLabel { font-size: 8.5pt; font-weight: 600; color: #475569; background: transparent; }"));
        vlay->addWidget(lbl);

        QGridLayout *grid = new QGridLayout();
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setSpacing(4);
        const int maxCols = 8;
        const int count = qMin(colors.size(), 16);
        for (int i = 0; i < count; ++i) {
            const QColor col = colors.at(i);
            QToolButton *sw = new QToolButton(panel);
            sw->setFixedSize(22, 22);
            sw->setAutoRaise(false);
            sw->setToolTip(col.name().toUpper());
            const bool isCur = initial.isValid() && (col.rgb() == initial.rgb());
            const QString borderCss = isCur ? QStringLiteral("2px solid #0F6CBD")
                                            : QStringLiteral("1px solid #94A3B8");
            sw->setStyleSheet(QStringLiteral(
                    "QToolButton { background-color: %1; border: %2; border-radius: 4px; "
                    "min-width: 20px; min-height: 20px; padding: 0; }"
                    "QToolButton:hover { border: 2px solid #0F6CBD; }")
                                      .arg(col.name(), borderCss));
            connect(sw, &QToolButton::clicked, &menu, [&chosen, &menu, col]() {
                chosen = col;
                menu.close();
            });
            grid->addWidget(sw, i / maxCols, i % maxCols);
        }
        vlay->addLayout(grid);
    };

    // The same rows as the curve context menu's colour submenu (CurveStyleOps).
    for (const CurveStyleOps::ColorGroup &grp : CurveStyleOps::seriesColorGroups(8))
        addRow(grp.title, grp.colors);

    QWidgetAction *wa = new QWidgetAction(&menu);
    wa->setDefaultWidget(panel);
    menu.addAction(wa);
    menu.addSeparator();
    QAction *customAct = menu.addAction(tr("Custom Color..."));

    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> safeG(d_graph);
    QAction *pickedAct = execNonOverlappingMenu(menu, anchorWidget);
    if (!self)
        return QColor();
    if (!chosen.isValid() && pickedAct == customAct && safeG) {
        QWidget *dlgParent = safeG->window();
        if (dlgParent == safeG.data())
            dlgParent = nullptr;
        SafeWidgetGuard<QColorDialog> colorGuard{
            QPointer<QColorDialog>(new QColorDialog(initial, dlgParent))
        };
        if (!colorGuard.ptr) {
            d_in_modal_dialog = false;
            return QColor();
        }
        colorGuard.ptr->setWindowTitle(dialogTitle);
        const int cres = colorGuard.ptr->exec();
        if (!self)
            return QColor();
        if (!colorGuard.ptr) {
            d_in_modal_dialog = false;
            return QColor();
        }
        if (cres == QDialog::Accepted)
            chosen = colorGuard.ptr->selectedColor();
    }
    d_in_modal_dialog = false;
    if (safeG && chosen.isValid())
        ColorHistory::add(chosen);
    return safeG ? chosen : QColor();
}

void GraphMiniToolbar::onCurvePickColor()
{
    if (!d_graph || d_curve_index < 0 || d_curve_index >= d_graph->curves())
        return;
    QwtPlotCurve *c = d_graph->curve(d_curve_index);
    if (!c)
        return;

    const int origIdx = d_curve_index;
    const long origKey = d_graph->curveKey(origIdx);
    const QColor initial = (c->style() != QwtPlotCurve::NoCurve) ? c->pen().color()
                                                                 : c->symbol().pen().color();
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> safeG(d_graph);
    const QColor chosen = pickColorWithPalettePopup(
            qobject_cast<QWidget *>(sender()), initial, tr("Select Curve Color"));
    if (!self || !chosen.isValid() || !safeG || d_graph != safeG || d_target != TargetCurve
        || d_curve_index != origIdx || origIdx < 0 || origIdx >= safeG->curves()
        || safeG->curveKey(origIdx) != origKey) {
        return;
    }

    c = safeG->curve(origIdx);
    if (!c)
        return;

    const QString beforeSnap = beginGraphUndo();

    QPen pen = c->pen();
    pen.setColor(chosen);
    c->setPen(pen);

    QwtSymbol sym = c->symbol();
    const bool preserveHollowWhite = Graph::isSymbolWhiteHollow(sym);
    QPen spen = sym.pen();
    spen.setColor(chosen);
    if (spen.width() <= 0)
        spen.setWidth(1);
    sym.setPen(spen);
    if (preserveHollowWhite) {
        sym.setBrush(QBrush(Qt::white));
    } else if (sym.brush().style() != Qt::NoBrush) {
        QBrush sbr = sym.brush();
        sbr.setColor(chosen);
        sym.setBrush(sbr);
    }
    c->setSymbol(sym);

    if (c->brush().style() != Qt::NoBrush) {
        QBrush areaBr = c->brush();
        QColor areaCol = chosen;
        areaCol.setAlpha(c->brush().color().alpha() > 0 ? c->brush().color().alpha() : 70);
        areaBr.setColor(areaCol);
        c->setBrush(areaBr);
    }

    // The error bars are part of the series: they take the new colour too.
    if (auto *dc = dynamic_cast<DataCurve *>(c)) {
        for (DataCurve *ec : dc->errorBarsList()) {
            if (auto *er = dynamic_cast<QwtErrorPlotCurve *>(ec))
                er->setColor(chosen);
        }
    }

    safeG->replot();
    safeG->notifyChanges();
    commitGraphUndo(tr("Change Curve Color"), beforeSnap);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

static void convertMiniToolbarCurveType(Graph *g, int &curveIdx, Graph::CurveType newType,
                                        bool update = false)
{
    if (!g || curveIdx < 0 || curveIdx >= g->curves())
        return;
    QwtPlotCurve *cur = g->curve(curveIdx);
    const int oldType = g->curveType(curveIdx);
    const bool barTransition = ((oldType == Graph::VerticalBars || oldType == Graph::HorizontalBars)
                                != (newType == Graph::VerticalBars || newType == Graph::HorizontalBars));
    int ebBefore = 0;
    if (barTransition) {
        if (ApplicationWindow *app = findAppWindow(g)) {
            if (MultiLayer *ml = g->multiLayerParent())
                app->invalidateModelessGraphDialogs(ml);
        }
        if (auto *dc = dynamic_cast<DataCurve *>(cur)) {
            for (DataCurve *eb : dc->errorBarsList()) {
                const int ebi = g->curveIndex(eb);
                if (ebi >= 0 && ebi < curveIdx)
                    ++ebBefore;
            }
        }
    }
    g->setCurveType(curveIdx, newType, update);
    if (barTransition && g->curves() > 0)
        curveIdx = qBound(0, curveIdx - ebBefore, g->curves() - 1);
}

void GraphMiniToolbar::onCurvePickSymbolShape()
{
    if (!d_graph || d_curve_index < 0 || d_curve_index >= d_graph->curves())
        return;
    QwtPlotCurve *c = d_graph->curve(d_curve_index);
    if (!c)
        return;

    const QColor curCol = (c->style() != QwtPlotCurve::NoCurve) ? c->pen().color()
                                                                : c->symbol().pen().color();
    const bool isHollow = Graph::isSymbolWhiteHollow(c->symbol());

    struct ShapeChoice {
        QwtSymbol::Style style;
        QString label;
    };
    const ShapeChoice choices[] = {
        { QwtSymbol::Ellipse, tr("Circle") },
        { QwtSymbol::Rect, tr("Square") },
        { QwtSymbol::UTriangle, tr("Up Triangle") },
        { QwtSymbol::DTriangle, tr("Down Triangle") },
        { QwtSymbol::Diamond, tr("Diamond") },
        { QwtSymbol::Star1, tr("Star") },
        { QwtSymbol::XCross, tr("Cross") },
        { QwtSymbol::NoSymbol, tr("None (No Symbol)") }
    };

    QMenu menu;
    QAction *currentAct = nullptr;
    for (const auto &ch : choices) {
        QAction *act = menu.addAction(makeSymbolShapeIcon(ch.style, curCol, isHollow), ch.label);
        act->setData(static_cast<int>(ch.style));
        act->setCheckable(true);
        if (c->symbol().style() == ch.style) {
            act->setChecked(true);
            currentAct = act;
        }
    }
    if (currentAct)
        menu.setActiveAction(currentAct);

    const int origIdx = d_curve_index;
    const long origKey = d_graph->curveKey(origIdx);
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> safeG(d_graph);
    QAction *picked = execNonOverlappingMenu(menu, qobject_cast<QWidget *>(sender()));
    if (!self)
        return;
    d_in_modal_dialog = false;
    if (!picked || !safeG || d_graph != safeG || d_target != TargetCurve
        || d_curve_index != origIdx || origIdx < 0 || origIdx >= safeG->curves()
        || safeG->curveKey(origIdx) != origKey) {
        return;
    }

    c = safeG->curve(origIdx);
    if (!c)
        return;

    const auto nextStyle = static_cast<QwtSymbol::Style>(picked->data().toInt());
    if (nextStyle == c->symbol().style())
        return;

    const QString beforeSnap = beginGraphUndo();
    SavedSymbolState st = d_saved_symbol_states.value(origKey);

    QwtSymbol sym = c->symbol();
    if (nextStyle == QwtSymbol::NoSymbol) {
        if (sym.style() != QwtSymbol::NoSymbol) {
            st.style = (int)sym.style();
            st.size = qMax(5, sym.size().width());
            st.penWidth = qMax(0.5, effectivePenWidthF(sym.pen(), 1.0));
            st.hollowWhite = Graph::isSymbolWhiteHollow(sym);
            st.noFill = (!st.hollowWhite && sym.brush().style() == Qt::NoBrush);
            d_saved_symbol_states.insert(origKey, st);
        }
        sym.setStyle(QwtSymbol::NoSymbol);
        c->setSymbol(sym);
        if (c->style() == QwtPlotCurve::NoCurve) {
            c->setStyle(QwtPlotCurve::Lines);
            QPen lp = c->pen();
            if (lp.style() == Qt::NoPen)
                lp.setStyle(Qt::SolidLine);
            if (lp.widthF() <= 0.0 && lp.width() <= 0)
                lp.setWidthF(2.0);
            c->setPen(lp);
        }
        convertMiniToolbarCurveType(safeG, d_curve_index, Graph::Line, false);
        if (QwtPlotCurve *after = safeG->curve(d_curve_index))
            after->setSymbol(sym);
        d_saved_symbol_states.insert(safeG->curveKey(d_curve_index), st);
    } else {
        const bool wasNoSym = (sym.style() == QwtSymbol::NoSymbol);
        const QColor col = curCol.isValid() ? curCol : QColor(Qt::black);
        sym.setStyle(nextStyle);
        const int sz = wasNoSym ? qMax(7, st.size) : qMax(5, sym.size().width());
        sym.setSize(QSize(sz, sz));
        QPen sp = sym.pen();
        if (wasNoSym || !sp.color().isValid())
            sp.setColor(col);
        if (wasNoSym || (sp.widthF() <= 0.0 && sp.width() <= 0))
            sp.setWidthF(qMax(0.5, st.penWidth));
        sym.setPen(sp);
        if (wasNoSym) {
            if (st.hollowWhite)
                sym.setBrush(QBrush(Qt::white));
            else if (st.noFill)
                sym.setBrush(Qt::NoBrush);
            else
                sym.setBrush(QBrush(col));
        }
        const bool hasLineNow = (c->style() != QwtPlotCurve::NoCurve);
        c->setSymbol(sym);
        convertMiniToolbarCurveType(safeG, d_curve_index,
                                    hasLineNow ? Graph::LineSymbols : Graph::Scatter, false);
        c = safeG->curve(d_curve_index);
        if (c)
            c->setSymbol(sym);

        st.style = (int)nextStyle;
        st.size = sz;
        st.penWidth = qMax(0.5, effectivePenWidthF(sym.pen(), 1.0));
        st.hollowWhite = Graph::isSymbolWhiteHollow(sym);
        st.noFill = (!st.hollowWhite && sym.brush().style() == Qt::NoBrush);
        d_saved_symbol_states.insert(safeG->curveKey(d_curve_index), st);
    }

    safeG->replot();
    safeG->notifyChanges();
    commitGraphUndo(tr("Change Symbol Shape"), beforeSnap);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onCurvePickLineStyle()
{
    if (!d_graph || d_curve_index < 0 || d_curve_index >= d_graph->curves())
        return;
    const QwtPlotCurve *curve = d_graph->curve(d_curve_index);
    if (!curve || curve->style() == QwtPlotCurve::NoCurve)
        return;
    const int index = d_curve_index;
    const long key = d_graph->curveKey(index);
    const Qt::PenStyle current = curve->pen().style();
    QMenu menu;
    const QStringList names = { tr("Solid"), tr("Dash"), tr("Dot"), tr("Dash dot") };
    const Qt::PenStyle styles[] = { Qt::SolidLine, Qt::DashLine, Qt::DotLine, Qt::DashDotLine };
    for (int i = 0; i < names.size(); ++i) {
        QAction *action = menu.addAction(names[i]);
        action->setData(int(styles[i]));
        action->setCheckable(true);
        action->setChecked(current == styles[i]);
    }
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> graph(d_graph);
    QAction *picked = execNonOverlappingMenu(menu, qobject_cast<QWidget *>(sender()));
    if (!self)
        return;
    d_in_modal_dialog = false;
    if (!picked || !graph || d_graph != graph || d_target != TargetCurve
        || d_curve_index != index || index >= graph->curves() || graph->curveKey(index) != key)
        return;
    QwtPlotCurve *target = graph->curve(index);
    const auto style = static_cast<Qt::PenStyle>(picked->data().toInt());
    if (!target || target->style() == QwtPlotCurve::NoCurve || target->pen().style() == style)
        return;
    const QString before = beginGraphUndo();
    QPen pen = target->pen();
    pen.setStyle(style);
    target->setPen(pen);
    graph->replot();
    graph->notifyChanges();
    commitGraphUndo(tr("Change Line Style"), before);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onCurvePickLineWidth()
{
    if (!d_graph || d_curve_index < 0 || d_curve_index >= d_graph->curves())
        return;
    QwtPlotCurve *c = d_graph->curve(d_curve_index);
    if (!c)
        return;

    const bool hasLine = (c->style() != QwtPlotCurve::NoCurve);
    const bool hasSym = (c->symbol().style() != QwtSymbol::NoSymbol);
    const double curW = hasLine ? effectivePenWidthF(c->pen(), 1.0) : 0.0;

    QMenu menu;
    if (hasSym) {
        QAction *offAct = menu.addAction(tr("None (Hide Line)"));
        offAct->setData(0.0);
        offAct->setCheckable(true);
        offAct->setChecked(!hasLine);
        menu.addSeparator();
    }
    const double presets[] = { 0.5, 1.0, 1.5, 2.0, 3.0, 4.0 };
    for (double w : presets) {
        QAction *act = menu.addAction(QStringLiteral("%1 pt").arg(formatCompactPt(w)));
        act->setData(w);
        act->setCheckable(true);
        if (hasLine && std::fabs(curW - w) < 0.05)
            act->setChecked(true);
    }

    const int origIdx = d_curve_index;
    const long origKey = d_graph->curveKey(origIdx);
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> safeG(d_graph);
    QAction *picked = execNonOverlappingMenu(menu, qobject_cast<QWidget *>(sender()));
    if (!self)
        return;
    d_in_modal_dialog = false;
    if (!picked || !safeG || d_graph != safeG || d_target != TargetCurve
        || d_curve_index != origIdx || origIdx < 0 || origIdx >= safeG->curves()
        || safeG->curveKey(origIdx) != origKey) {
        return;
    }

    c = safeG->curve(origIdx);
    if (!c)
        return;

    const double nextW = picked->data().toDouble();
    if (nextW <= 0.0) {
        if (c->symbol().style() != QwtSymbol::NoSymbol)
            applyCurveLineSymbolMode(1); // Scatter
        return;
    }

    const QString beforeSnap = beginGraphUndo();
    const bool wasNoLine = (c->style() == QwtPlotCurve::NoCurve);
    if (wasNoLine) {
        c->setStyle(QwtPlotCurve::Lines);
        const bool symNow = (c->symbol().style() != QwtSymbol::NoSymbol);
        convertMiniToolbarCurveType(safeG, d_curve_index,
                                    symNow ? Graph::LineSymbols : Graph::Line, false);
        c = safeG->curve(d_curve_index);
        if (!c)
            return;
        c->setStyle(QwtPlotCurve::Lines);
    }
    QPen pen = c->pen();
    if (pen.style() == Qt::NoPen)
        pen.setStyle(Qt::SolidLine);
    if (wasNoLine && !pen.color().isValid())
        pen.setColor(c->symbol().pen().color().isValid() ? c->symbol().pen().color()
                                                         : QColor(Qt::black));
    pen.setWidthF(qBound(0.5, nextW, 20.0));
    c->setPen(pen);
    safeG->replot();
    safeG->notifyChanges();
    commitGraphUndo(tr("Change Line Width"), beforeSnap, kMergeMiniWidth);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onCurveLineWidthDec()
{
    if (!d_graph || d_curve_index < 0 || d_curve_index >= d_graph->curves())
        return;
    QwtPlotCurve *c = d_graph->curve(d_curve_index);
    if (!c || c->style() == QwtPlotCurve::NoCurve)
        return;
    const QString beforeSnap = beginGraphUndo();
    QPen pen = c->pen();
    const double curW = effectivePenWidthF(pen, 1.0);
    const double nextW = qBound(0.5, std::round((curW - 0.5) * 10.0) / 10.0, 20.0);
    pen.setWidthF(nextW);
    c->setPen(pen);
    d_graph->replot();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Change Line Width"), beforeSnap, kMergeMiniWidth);
    if (isVisible()) {
        rebuildCurrentButtons();
        adjustSize();
        reclampToAvailableBounds();
    }
}

void GraphMiniToolbar::onCurveLineWidthInc()
{
    if (!d_graph || d_curve_index < 0 || d_curve_index >= d_graph->curves())
        return;
    QwtPlotCurve *c = d_graph->curve(d_curve_index);
    if (!c)
        return;
    const QString beforeSnap = beginGraphUndo();
    const bool wasNoLine = (c->style() == QwtPlotCurve::NoCurve);
    if (wasNoLine) {
        const bool hasSym = (c->symbol().style() != QwtSymbol::NoSymbol);
        convertMiniToolbarCurveType(d_graph, d_curve_index,
                                    hasSym ? Graph::LineSymbols : Graph::Line, false);
        c = d_graph->curve(d_curve_index);
        if (!c)
            return;
        c->setStyle(QwtPlotCurve::Lines);
    }
    QPen pen = c->pen();
    if (pen.style() == Qt::NoPen)
        pen.setStyle(Qt::SolidLine);
    if (wasNoLine && !pen.color().isValid())
        pen.setColor(c->symbol().pen().color().isValid() ? c->symbol().pen().color()
                                                         : QColor(Qt::black));
    const double curW = wasNoLine ? 1.0 : effectivePenWidthF(pen, 1.0);
    const double nextW = qBound(0.5, std::round((curW + 0.5) * 10.0) / 10.0, 20.0);
    pen.setWidthF(nextW);
    c->setPen(pen);
    d_graph->replot();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Change Line Width"), beforeSnap, kMergeMiniWidth);
    if (isVisible()) {
        rebuildCurrentButtons();
        adjustSize();
        reclampToAvailableBounds();
    }
}

void GraphMiniToolbar::onCurvePickSymbolSize()
{
    if (!d_graph || d_curve_index < 0 || d_curve_index >= d_graph->curves())
        return;
    QwtPlotCurve *c = d_graph->curve(d_curve_index);
    if (!c)
        return;

    const bool hasLine = (c->style() != QwtPlotCurve::NoCurve);
    const bool hasSym = (c->symbol().style() != QwtSymbol::NoSymbol);
    const int curSz = hasSym ? qMax(1, c->symbol().size().width()) : 0;

    QMenu menu;
    if (hasLine) {
        QAction *offAct = menu.addAction(tr("None (No Symbol)"));
        offAct->setData(0);
        offAct->setCheckable(true);
        offAct->setChecked(!hasSym);
        menu.addSeparator();
    }
    const int presets[] = { 4, 5, 6, 7, 8, 10, 12, 16 };
    for (int sz : presets) {
        QAction *act = menu.addAction(QStringLiteral("%1 pt").arg(sz));
        act->setData(sz);
        act->setCheckable(true);
        if (hasSym && curSz == sz)
            act->setChecked(true);
    }

    const int origIdx = d_curve_index;
    const long origKey = d_graph->curveKey(origIdx);
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> safeG(d_graph);
    QAction *picked = execNonOverlappingMenu(menu, qobject_cast<QWidget *>(sender()));
    if (!self)
        return;
    d_in_modal_dialog = false;
    if (!picked || !safeG || d_graph != safeG || d_target != TargetCurve
        || d_curve_index != origIdx || origIdx < 0 || origIdx >= safeG->curves()
        || safeG->curveKey(origIdx) != origKey) {
        return;
    }

    c = safeG->curve(origIdx);
    if (!c)
        return;

    const int nextSz = picked->data().toInt();
    if (nextSz <= 0) {
        if (c->style() != QwtPlotCurve::NoCurve)
            applyCurveLineSymbolMode(0); // Line only
        return;
    }

    const QString beforeSnap = beginGraphUndo();
    QwtSymbol sym = c->symbol();
    const bool wasNoSym = (sym.style() == QwtSymbol::NoSymbol);
    if (wasNoSym) {
        const SavedSymbolState st = d_saved_symbol_states.value(origKey);
        const QColor col = c->pen().color().isValid() ? c->pen().color() : QColor(Qt::black);
        sym.setStyle(st.style != (int)QwtSymbol::NoSymbol
                             ? static_cast<QwtSymbol::Style>(st.style)
                             : QwtSymbol::Ellipse);
        QPen sp(col);
        sp.setWidthF(qMax(0.5, st.penWidth));
        sym.setPen(sp);
        if (st.hollowWhite)
            sym.setBrush(QBrush(Qt::white));
        else if (st.noFill)
            sym.setBrush(Qt::NoBrush);
        else
            sym.setBrush(QBrush(col));
    }
    const int clampedSz = qBound(PlotStyleLimits::kSymbolSizeMin, nextSz,
                                 PlotStyleLimits::kSymbolSizeMax);
    sym.setSize(QSize(clampedSz, clampedSz));
    c->setSymbol(sym);
    if (wasNoSym) {
        const bool lineNow = (c->style() != QwtPlotCurve::NoCurve);
        convertMiniToolbarCurveType(safeG, d_curve_index,
                                    lineNow ? Graph::LineSymbols : Graph::Scatter, false);
        if (QwtPlotCurve *after = safeG->curve(d_curve_index))
            after->setSymbol(sym);
    }
    safeG->replot();
    safeG->notifyChanges();
    commitGraphUndo(tr("Change Symbol Size"), beforeSnap, kMergeMiniSymSize);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onCurveSymbolSizeDec()
{
    if (!d_graph || d_curve_index < 0 || d_curve_index >= d_graph->curves())
        return;
    QwtPlotCurve *c = d_graph->curve(d_curve_index);
    if (!c || c->symbol().style() == QwtSymbol::NoSymbol)
        return;
    const QString beforeSnap = beginGraphUndo();
    QwtSymbol sym = c->symbol();
    const int sz = qMax(3, sym.size().width() - 2);
    sym.setSize(QSize(sz, sz));
    c->setSymbol(sym);
    d_graph->replot();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Change Symbol Size"), beforeSnap, kMergeMiniSymSize);
    if (isVisible()) {
        rebuildCurrentButtons();
        adjustSize();
        reclampToAvailableBounds();
    }
}

void GraphMiniToolbar::onCurveSymbolSizeInc()
{
    if (!d_graph || d_curve_index < 0 || d_curve_index >= d_graph->curves())
        return;
    QwtPlotCurve *c = d_graph->curve(d_curve_index);
    if (!c)
        return;
    const QString beforeSnap = beginGraphUndo();
    QwtSymbol sym = c->symbol();
    const bool wasNoSym = (sym.style() == QwtSymbol::NoSymbol);
    if (wasNoSym) {
        const long key = d_graph->curveKey(d_curve_index);
        const SavedSymbolState st = d_saved_symbol_states.value(key);
        const QColor col = c->pen().color().isValid() ? c->pen().color() : QColor(Qt::black);
        sym.setStyle(st.style != (int)QwtSymbol::NoSymbol
                             ? static_cast<QwtSymbol::Style>(st.style)
                             : QwtSymbol::Ellipse);
        QPen sp(col);
        sp.setWidthF(qMax(0.5, st.penWidth));
        sym.setPen(sp);
        if (st.hollowWhite)
            sym.setBrush(QBrush(Qt::white));
        else if (st.noFill)
            sym.setBrush(Qt::NoBrush);
        else
            sym.setBrush(QBrush(col));
    }
    const int baseSz = wasNoSym ? 5 : sym.size().width();
    const int sz = qBound(5, baseSz + 2, PlotStyleLimits::kSymbolSizeMax);
    sym.setSize(QSize(sz, sz));
    c->setSymbol(sym);
    if (wasNoSym) {
        const bool hasLine = (c->style() != QwtPlotCurve::NoCurve);
        convertMiniToolbarCurveType(d_graph, d_curve_index,
                                    hasLine ? Graph::LineSymbols : Graph::Scatter, false);
        if (QwtPlotCurve *after = d_graph->curve(d_curve_index))
            after->setSymbol(sym);
    }
    d_graph->replot();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Change Symbol Size"), beforeSnap, kMergeMiniSymSize);
    if (isVisible()) {
        rebuildCurrentButtons();
        adjustSize();
        reclampToAvailableBounds();
    }
}

void GraphMiniToolbar::applyCurveLineSymbolMode(int mode)
{
    if (!d_graph || d_curve_index < 0 || d_curve_index >= d_graph->curves())
        return;
    QwtPlotCurve *c = d_graph->curve(d_curve_index);
    if (!c)
        return;

    const QString beforeSnap = beginGraphUndo();
    const long key = d_graph->curveKey(d_curve_index);

    const QPen origPen = c->pen();
    const QwtSymbol origSym = c->symbol();
    const int origXAxis = c->xAxis();
    const int origYAxis = c->yAxis();

    QColor col = (c->style() != QwtPlotCurve::NoCurve) ? origPen.color() : origSym.pen().color();
    if (!col.isValid())
        col = QColor(Qt::black);

    SavedSymbolState st = d_saved_symbol_states.value(key);
    if (origSym.style() != QwtSymbol::NoSymbol) {
        st.style = (int)origSym.style();
        st.size = qMax(5, origSym.size().width());
        st.penWidth = qMax(0.5, effectivePenWidthF(origSym.pen(), 1.0));
        st.hollowWhite = Graph::isSymbolWhiteHollow(origSym);
        st.noFill = (!st.hollowWhite && origSym.brush().style() == Qt::NoBrush);
        d_saved_symbol_states.insert(key, st);
    } else if (st.style == (int)QwtSymbol::NoSymbol) {
        st.style = (int)QwtSymbol::Ellipse;
        st.size = 7;
        st.penWidth = 1.0;
    }

    if (ApplicationWindow *app = findAppWindow(d_graph)) {
        if (MultiLayer *ml = d_graph->multiLayerParent())
            app->invalidateModelessGraphDialogs(ml);
    }
    int ebBefore = 0;
    if (DataCurve *dc = dynamic_cast<DataCurve *>(c)) {
        const int oldType = d_graph->curveType(d_curve_index);
        if (oldType == Graph::VerticalBars || oldType == Graph::HorizontalBars) {
            for (DataCurve *eb : dc->errorBarsList()) {
                const int ebi = d_graph->curveIndex(eb);
                if (ebi >= 0 && ebi < d_curve_index)
                    ++ebBefore;
            }
        }
    }

    if (mode == 0) { // Line
        d_graph->setCurveType(d_curve_index, Graph::Line, true);
        d_curve_index = qBound(0, d_curve_index - ebBefore, qMax(0, d_graph->curves() - 1));
        c = d_graph->curve(d_curve_index);
        if (c) {
            c->setAxis(origXAxis, origYAxis);
            c->setStyle(QwtPlotCurve::Lines);
            QPen pen = origPen;
            pen.setColor(col);
            if (pen.style() == Qt::NoPen)
                pen.setStyle(Qt::SolidLine);
            if (pen.width() <= 0)
                pen.setWidth(2);
            c->setPen(pen);
            QwtSymbol sym = origSym;
            sym.setStyle(QwtSymbol::NoSymbol);
            c->setSymbol(sym);
        }
    } else if (mode == 1 || mode == 2) { // Scatter or Line + Symbol
        d_graph->setCurveType(d_curve_index, mode == 1 ? Graph::Scatter : Graph::LineSymbols, true);
        d_curve_index = qBound(0, d_curve_index - ebBefore, qMax(0, d_graph->curves() - 1));
        c = d_graph->curve(d_curve_index);
        if (c) {
            c->setAxis(origXAxis, origYAxis);
            if (mode == 1) {
                c->setStyle(QwtPlotCurve::NoCurve);
            } else {
                c->setStyle(QwtPlotCurve::Lines);
                QPen pen = origPen;
                pen.setColor(col);
                if (pen.style() == Qt::NoPen)
                    pen.setStyle(Qt::SolidLine);
                if (pen.width() <= 0)
                    pen.setWidth(2);
                c->setPen(pen);
            }
            QwtSymbol sym;
            sym.setStyle(static_cast<QwtSymbol::Style>(st.style));
            sym.setSize(QSize(st.size, st.size));
            QPen sp(col);
            sp.setWidthF(qMax(0.5, st.penWidth));
            sym.setPen(sp);
            if (st.hollowWhite)
                sym.setBrush(QBrush(Qt::white));
            else if (st.noFill)
                sym.setBrush(Qt::NoBrush);
            else
                sym.setBrush(QBrush(col));
            c->setSymbol(sym);
        }
    }

    d_graph->replot();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Change Plot Style"), beforeSnap);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onCurveStyleLine()
{
    applyCurveLineSymbolMode(0);
}

void GraphMiniToolbar::onCurveStyleScatter()
{
    applyCurveLineSymbolMode(1);
}

void GraphMiniToolbar::onCurveStyleLineSymbol()
{
    applyCurveLineSymbolMode(2);
}

void GraphMiniToolbar::onCurveToggleHollowSymbol()
{
    if (!d_graph || d_curve_index < 0 || d_curve_index >= d_graph->curves())
        return;
    QwtPlotCurve *c = d_graph->curve(d_curve_index);
    if (!c)
        return;

    const QString beforeSnap = beginGraphUndo();
    if (c->symbol().style() == QwtSymbol::NoSymbol) {
        const long key = d_graph->curveKey(d_curve_index);
        SavedSymbolState st = d_saved_symbol_states.value(key);
        const QColor col = c->pen().color().isValid() ? c->pen().color() : QColor(Qt::black);
        QPen sp(col);
        sp.setWidthF(qMax(0.5, st.penWidth));
        QwtSymbol sym(st.style != (int)QwtSymbol::NoSymbol
                              ? static_cast<QwtSymbol::Style>(st.style)
                              : QwtSymbol::Ellipse,
                      QBrush(Qt::white), sp,
                      QSize(qMax(7, st.size), qMax(7, st.size)));
        const bool hasLineNow = (c->style() != QwtPlotCurve::NoCurve);
        c->setSymbol(sym);
        if (hasLineNow)
            convertMiniToolbarCurveType(d_graph, d_curve_index, Graph::LineSymbols, false);
        c = d_graph->curve(d_curve_index);
        if (c)
            c->setSymbol(sym);
        d_graph->replot();
        d_graph->notifyChanges();
    } else {
        const bool nextHollow = !Graph::isSymbolWhiteHollow(c->symbol());
        d_graph->setCurveSymbolHollow(d_curve_index, nextHollow);
        d_graph->replot();
    }
    const long key = d_graph->curveKey(d_curve_index);
    if (QwtPlotCurve *after = d_graph->curve(d_curve_index)) {
        SavedSymbolState st = d_saved_symbol_states.value(key);
        st.style = (int)after->symbol().style();
        st.size = qMax(5, after->symbol().size().width());
        st.penWidth = qMax(0.5, effectivePenWidthF(after->symbol().pen(), 1.0));
        st.hollowWhite = Graph::isSymbolWhiteHollow(after->symbol());
        st.noFill = false;
        d_saved_symbol_states.insert(key, st);
    }
    commitGraphUndo(tr("Toggle Hollow Symbol"), beforeSnap);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onCurveToggleRightY()
{
    if (!d_graph || d_curve_index < 0 || d_curve_index >= d_graph->curves())
        return;
    QwtPlotCurve *c = d_graph->curve(d_curve_index);
    if (!c)
        return;

    const int targetY = (c->yAxis() == QwtPlot::yRight) ? QwtPlot::yLeft : QwtPlot::yRight;
    if (d_graph->refuseCurveOnColorBarAxis(targetY)) {
        rebuildCurrentButtons();
        return;
    }
    const QString beforeSnap = beginGraphUndo();
    c->setYAxis(targetY);
    if ( auto *dc = dynamic_cast<DataCurve *>(c) ) {
        for (DataCurve *ec : dc->errorBarsList()) {
            if (ec)
                ec->setYAxis(targetY);
        }
    }
    if (targetY == QwtPlot::yRight) {
        d_graph->enableAxis(QwtPlot::yRight, true);
        d_graph->setAxisBackboneVisible(QwtPlot::yRight, true);
        d_graph->setTickLabelsOnAxis(QwtPlot::yRight, true);
    }
    d_graph->setAutoScaleAxis(targetY);
    d_graph->refreshAutoAxisTitlesFromColumns();
    if (targetY == QwtPlot::yRight)
        d_graph->trackRightAxisCurveColor();
    d_graph->replot();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Assign Curve Y Axis"), beforeSnap);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onCurveMatchRightYColor()
{
    if (!d_graph || d_curve_index < 0 || d_curve_index >= d_graph->curves())
        return;
    QwtPlotCurve *c = d_graph->curve(d_curve_index);
    if (!c)
        return;

    QColor col = (c->style() != QwtPlotCurve::NoCurve) ? c->pen().color() : c->symbol().pen().color();
    if (!col.isValid())
        col = QColor(Qt::black);

    const QString beforeSnap = beginGraphUndo();
    d_graph->syncAxisColorToCurve(QwtPlot::yRight, d_curve_index, true);
    commitGraphUndo(tr("Match Right-Y Axis Color"), beforeSnap);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onCurveToggleErrorBars()
{
    if (!d_graph || d_curve_index < 0 || d_curve_index >= d_graph->curves())
        return;
    d_curve_index = resolveMasterCurveIndex(d_graph, d_curve_index);
    QwtPlotCurve *c = (d_curve_index >= 0 && d_curve_index < d_graph->curves())
            ? d_graph->curve(d_curve_index)
            : nullptr;
    if (!c)
        return;

    MultiLayer *ml = d_graph->multiLayerParent();
    const QString before = ml ? ml->captureUndoSnapshot() : QString();
    bool changed = false;

    if (QwtErrorPlotCurve *errSelf = dynamic_cast<QwtErrorPlotCurve *>(c)) {
        errSelf->setVisible(!errSelf->isVisible());
        changed = true;
    } else if (DataCurve *dc = dynamic_cast<DataCurve *>(c)) {
        const QList<DataCurve *> errs = dc->errorBarsList();
        if (!errs.isEmpty()) {
            bool anyVisible = false;
            for (DataCurve *ec : errs) {
                if (ec && ec->isVisible()) {
                    anyVisible = true;
                    break;
                }
            }
            for (DataCurve *ec : errs) {
                if (ec) {
                    ec->setVisible(!anyVisible);
                    changed = true;
                }
            }
        } else {
            Table *tbl = dc->table();
            ApplicationWindow *app = findAppWindow(d_graph);
            if (!tbl || !tbl->d_future_table || dc->xColumnName().isEmpty()) {
                if (app && app->statusBar()) {
                    app->statusBar()->showMessage(
                            tr("This feature is not available for user defined function curves!"),
                            4000);
                }
                rebuildCurrentButtons();
                adjustSize();
                reclampToAvailableBounds();
                return;
            }

            const int colIdx = tbl->colIndex(dc->yColumnName());
            const int explicitYErrIdx = findExplicitYErrColumnForCurve(tbl, colIdx);
            if (explicitYErrIdx >= 0) {
                const QString errFull =
                        QString(tbl->name()) + QStringLiteral("_") + tbl->colLabel(explicitYErrIdx);
                changed = d_graph->addErrorBars(dc->xColumnName(), dc->title().text(), tbl, errFull,
                                                QwtErrorPlotCurve::Vertical);
            } else {
                // P0 (A3-1): Never silently mutate the source Table or invent fake constant-SD
                // error bars without user choice. Offer explicit Error Bars / Error Band dialogs.
                if (!app || ApplicationWindow::isNonInteractiveContext(d_graph)) {
                    if (app && app->statusBar()) {
                        app->statusBar()->showMessage(
                                tr("No adjacent Y-error column found. Open Add Error Bars... to "
                                   "choose an error column or percentage."),
                                5000);
                    }
                    rebuildCurrentButtons();
                    adjustSize();
                    reclampToAvailableBounds();
                    return;
                }

                QMenu menu;
                QAction *actBars = menu.addAction(
                        IconLoader::duotoneIcon(QStringLiteral("error-bars"), 16),
                        tr("Add Error Bars..."));
                QAction *actBand = menu.addAction(
                        IconLoader::duotoneIcon(QStringLiteral("error-bars"), 16),
                        tr("Add Error Band..."));

                QPointer<GraphMiniToolbar> self(this);
                QPointer<Graph> safeG(d_graph);
                QPointer<ApplicationWindow> safeApp(app);
                QAction *picked = execNonOverlappingMenu(menu, qobject_cast<QWidget *>(sender()));
                if (!self)
                    return;
                d_in_modal_dialog = false;

                if (picked && safeG && safeApp) {
                    cancelScheduledAndHide();
                    if (MultiLayer *targetMl = safeG->multiLayerParent()) {
                        targetMl->setActiveGraph(safeG.data());
                        safeApp->activateSubWindow(targetMl);
                    }
                    if (picked == actBars)
                        safeApp->addErrorBars();
                    else if (picked == actBand)
                        ExtraPlotTypes::showErrorBandDialog(safeApp.data());
                } else if (safeG && isVisible()) {
                    rebuildCurrentButtons();
                    adjustSize();
                    reclampToAvailableBounds();
                }
                return;
            }
        }
    }

    if (changed) {
        d_graph->updatePlot();
        d_graph->notifyChanges();
        if (ml)
            ml->pushUndoSnapshot(tr("Toggle Error Bars"), before);
    }
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onCurveErrorBarFormat()
{
    if (!d_graph || d_curve_index < 0 || d_curve_index >= d_graph->curves())
        return;
    ApplicationWindow *app = findAppWindow(d_graph);
    if (!app)
        return;
    QwtPlotCurve *c = d_graph->curve(d_curve_index);
    int errIdx = -1;
    if (dynamic_cast<QwtErrorPlotCurve *>(c)) {
        errIdx = d_curve_index;
    } else if (auto *dc = dynamic_cast<DataCurve *>(c)) {
        for (DataCurve *ec : dc->errorBarsList()) {
            const int idx = ec ? d_graph->curveIndex(ec) : -1;
            if (idx >= 0) {
                errIdx = idx;
                break;
            }
        }
    }
    if (errIdx < 0 || errIdx >= d_graph->curves())
        return;
    const int errKey = int(d_graph->curveKey(errIdx));
    QPointer<Graph> safeG(d_graph);
    QPointer<ApplicationWindow> safeApp(app);
    cancelScheduledAndHide();
    if (!safeG || !safeApp)
        return;
    if (MultiLayer *ml = safeG->multiLayerParent()) {
        ml->setActiveGraph(safeG.data());
        safeApp->activateSubWindow(ml);
    }
    safeApp->showPlotDialog(errKey);
}

void GraphMiniToolbar::onCurveClearMask()
{
    if (!d_graph || d_curve_index < 0 || d_curve_index >= d_graph->curves())
        return;
    if (DataCurve *dc = dynamic_cast<DataCurve *>(d_graph->curve(d_curve_index))) {
        if (d_graph->runWithColumnMaskUndo(tr("Clear Curve Masks"),
                                           QList<DataCurve *>() << dc,
                                           [&]() { dc->clearMasks(); })) {
            d_graph->updateStatReferenceLines();
            d_graph->replot();
            d_graph->notifyChanges();
        }
        rebuildCurrentButtons();
        adjustSize();
        reclampToAvailableBounds();
    }
}

void GraphMiniToolbar::onAxisAutoRange()
{
    // Deliberately discards un-submitted manual Min/Max/Step edits and resets to auto range.
    if (!d_graph || d_axis_id < 0 || d_axis_id >= QwtPlot::axisCnt)
        return;
    Plot *p = d_graph->plotWidget();
    if (!p)
        return;
    const int scaleAxisId = resolveScaleTargetAxis(d_graph, d_axis_id);
    const QString beforeSnap = beginGraphUndo();
    d_graph->setAxisUserLocked(scaleAxisId, false);
    d_graph->setAxisRangeUserFixed(scaleAxisId, false);
    d_graph->setAutoScaleAxis(scaleAxisId);
    p->syncMirrorAxisIfNeeded(scaleAxisId);
    d_graph->syncChildLinkedLayers();
    d_graph->replot();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Auto Range Axis"), beforeSnap);
    if (ApplicationWindow *app = findAppWindow(d_graph)) {
        if (GraphInspectorDock *dock = app->graphInspectorDock())
            dock->refreshAll(false);
    }
    if (isVisible()) {
        rebuildCurrentButtons();
        adjustSize();
        reclampToAvailableBounds();
    }
}

void GraphMiniToolbar::onAxisToggleLog()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph || d_axis_id < 0 || d_axis_id >= QwtPlot::axisCnt)
        return;
    Plot *p = d_graph->plotWidget();
    if (!p)
        return;

    const int scaleAxisId = resolveScaleTargetAxis(d_graph, d_axis_id);
    const QString beforeSnap = beginGraphUndo();
    const Graph::AxisBreakSpec brk = d_graph->axisBreak(scaleAxisId);
    const QwtScaleEngine *eng = p->axisScaleEngine(scaleAxisId);
    const bool inverted = eng && eng->testAttribute(QwtScaleEngine::Inverted);
    const bool currentlyLog = brk.enabled ? (brk.log10Before && brk.log10After)
                                          : Plot::isLog10ScaleEngine(eng);

    const QwtScaleDiv *div = p->axisScaleDiv(scaleAxisId);
    double lo = div ? qMin(div->lowerBound(), div->upperBound()) : 0.1;
    double hi = div ? qMax(div->lowerBound(), div->upperBound()) : 100.0;
    const int newType = currentlyLog ? 0 : 1;
    if (newType == 1) {
        if (hi <= 0.0) {
            lo = 0.1;
            hi = 100.0;
        } else if (lo <= 0.0) {
            lo = qMax(1e-6, hi * 1e-4);
        }
    }
    const int keepMajor = qMax(2, p->axisMaxMajor(scaleAxisId));
    const int keepMinor = (newType == 1) ? 8 : qMax(0, p->axisMaxMinor(scaleAxisId));
    d_graph->setScale(scaleAxisId, lo, hi, 0.0, keepMajor, keepMinor, newType, inverted);
    p->syncMirrorAxisIfNeeded(scaleAxisId);
    d_graph->syncChildLinkedLayers();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Toggle Axis Scale Type"), beforeSnap);
    if (ApplicationWindow *app = findAppWindow(d_graph)) {
        if (GraphInspectorDock *dock = app->graphInspectorDock())
            dock->refreshAll(false);
    }
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onAxisToggleReverse()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph || d_axis_id < 0 || d_axis_id >= QwtPlot::axisCnt)
        return;
    Plot *p = d_graph->plotWidget();
    if (!p)
        return;

    const int scaleAxisId = resolveScaleTargetAxis(d_graph, d_axis_id);
    const QString beforeSnap = beginGraphUndo();
    const Graph::AxisBreakSpec brk = d_graph->axisBreak(scaleAxisId);
    const QwtScaleEngine *eng = p->axisScaleEngine(scaleAxisId);
    const bool inverted = eng && eng->testAttribute(QwtScaleEngine::Inverted);
    const bool isLog = brk.enabled ? (brk.log10Before && brk.log10After)
                                   : Plot::isLog10ScaleEngine(eng);
    const QwtScaleDiv *div = p->axisScaleDiv(scaleAxisId);
    const double lo = div ? qMin(div->lowerBound(), div->upperBound()) : 0.0;
    const double hi = div ? qMax(div->lowerBound(), div->upperBound()) : 1.0;
    const double step = d_graph->axisStep(scaleAxisId);
    const int keepMajor = qMax(2, p->axisMaxMajor(scaleAxisId));
    const int keepMinor = qMax(0, p->axisMaxMinor(scaleAxisId));
    d_graph->setScale(scaleAxisId, lo, hi, step, keepMajor, keepMinor, isLog ? 1 : 0, !inverted);
    p->syncMirrorAxisIfNeeded(scaleAxisId);
    d_graph->syncChildLinkedLayers();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Reverse Axis"), beforeSnap);
    if (ApplicationWindow *app = findAppWindow(d_graph)) {
        if (GraphInspectorDock *dock = app->graphInspectorDock())
            dock->refreshAll(false);
    }
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::applyAxisFontStyle(bool toggleBold, bool toggleItalic, const QString &family)
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph || d_axis_id < 0 || d_axis_id >= QwtPlot::axisCnt || !d_graph->plotWidget())
        return;
    const QFont baseFont = d_graph->axisFont(d_axis_id);
    const bool nextBold = toggleBold ? !baseFont.bold() : baseFont.bold();
    const bool nextItalic = toggleItalic ? !baseFont.italic() : baseFont.italic();
    const QString nextFam = !family.trimmed().isEmpty()
            ? family.trimmed()
            : (baseFont.family().trimmed().isEmpty() ? QStringLiteral("Arial") : baseFont.family());

    const bool all4 = axisFontAppliesToAllAxes();
    const QVector<int> axes = all4
            ? QVector<int>{ QwtPlot::yLeft, QwtPlot::yRight, QwtPlot::xBottom, QwtPlot::xTop }
            : QVector<int>{ d_axis_id };
    QVector<Graph *> layers{ d_graph.data() };
    if (all4) {
        if (MultiLayer *ml = d_graph->multiLayerParent()) {
            for (Graph *cand : ml->layersList()) {
                if (cand && cand->linkedParentLayer() == d_graph.data())
                    layers.append(cand);
            }
        }
    }

    const QString beforeSnap = beginGraphUndo();
    const LayerFrameKeeper keepFrames(d_graph.data());
    for (Graph *lg : layers) {
        for (int a : axes) {
            QFont f = lg->axisFont(a);
            f.setFamily(nextFam);
            f.setBold(nextBold);
            f.setItalic(nextItalic);
            lg->setAxisFont(a, f);
        }
        lg->replot();
    }
    keepFrames.restore();
    d_graph->notifyChanges();
    commitGraphUndo(!family.trimmed().isEmpty() ? tr("Change Font") : tr("Change Text Style"),
                    beforeSnap);
    if (auto *famBtn = findChild<QToolButton *>(QStringLiteral("MiniAxisFontFamilyBtn"))) {
        const QString scope = all4 ? tr("all 4 axes (Inspector: All 4 axes)")
                                   : tr("this axis only (Inspector: All 4 axes is off)");
        famBtn->setText(shortFontFamilyLabel(nextFam));
        famBtn->setToolTip(tr("Tick numbers font: %1 — %2").arg(nextFam, scope));
    }
    if (auto *boldBtn = findChild<QToolButton *>(QStringLiteral("MiniAxisTickBoldBtn"))) {
        QSignalBlocker sb(boldBtn);
        boldBtn->setChecked(nextBold);
    }
    if (auto *italicBtn = findChild<QToolButton *>(QStringLiteral("MiniAxisTickItalicBtn"))) {
        QSignalBlocker sb(italicBtn);
        italicBtn->setChecked(nextItalic);
    }
    if (ApplicationWindow *app = findAppWindow(d_graph)) {
        if (GraphInspectorDock *dock = app->graphInspectorDock())
            dock->refreshAll(false);
    }
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onAxisPickFontFamily()
{
    if (!flushDirtyInlineEdits() || !d_graph || d_target != TargetAxis)
        return;
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> graph(d_graph);
    const int axis = d_axis_id;
    const QString chosen = pickFontFamilyMenu(qobject_cast<QWidget *>(sender()),
                                              graph->axisFont(axis).family());
    if (!self || !graph || d_graph != graph || d_target != TargetAxis || d_axis_id != axis
        || chosen.isEmpty()) {
        return;
    }
    applyAxisFontStyle(false, false, chosen);
}

void GraphMiniToolbar::onAxisToggleTickBold()
{
    applyAxisFontStyle(true, false, QString());
}

void GraphMiniToolbar::onAxisToggleTickItalic()
{
    applyAxisFontStyle(false, true, QString());
}

void GraphMiniToolbar::onAxisInlineScaleCommit()
{
    (void)tryCommitAxisInlineScale();
}

bool GraphMiniToolbar::tryCommitAxisInlineScale()
{
    if (d_committing_inline || !d_graph || d_target != TargetAxis
        || !d_axis_min_edit || !d_axis_max_edit) {
        return d_graph != nullptr;
    }
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> gGuard(d_graph);
    QPointer<MultiLayer> mlGuard(d_graph->multiLayerParent());
    if (mlGuard && mlGuard->isRestoringSnapshot())
        return true;
    Plot *p = gGuard->plotWidget();
    if (!p)
        return false;

    const int scaleAxisId = resolveScaleTargetAxis(gGuard.data(), d_axis_id);
    const QwtScaleDiv *div = p->axisScaleDiv(scaleAxisId);
    if (!div)
        return true;
    const QwtScaleEngine *eng = p->axisScaleEngine(scaleAxisId);
    const ScaleDraw *sd = dynamic_cast<const ScaleDraw *>(p->axisScaleDraw(scaleAxisId));
    const double divFactor = (sd && std::fabs(sd->divideByFactor()) > 1e-15)
            ? sd->divideByFactor()
            : 1.0;
    const double absDivFactor = std::fabs(divFactor);
    const Graph::AxisBreakSpec brk = gGuard->axisBreak(scaleAxisId);
    const bool isLog = brk.enabled ? (brk.log10Before && brk.log10After)
                                   : Plot::isLog10ScaleEngine(eng);

    const double curStart = div->lowerBound();
    const double curEnd = div->upperBound();
    const double curStep = gGuard->axisStep(scaleAxisId);

    const QString minText = d_axis_min_edit->text().trimmed();
    const QString maxText = d_axis_max_edit->text().trimmed();
    const bool stepEnabled = d_axis_step_edit && d_axis_step_edit->isEnabled();
    const QString stepText = stepEnabled ? d_axis_step_edit->text().trimmed() : QString();

    const bool minEdited = (minText != d_axis_min_edit->property("_syncedText").toString().trimmed());
    const bool maxEdited = (maxText != d_axis_max_edit->property("_syncedText").toString().trimmed());
    const bool stepEdited = stepEnabled
            && (stepText != d_axis_step_edit->property("_syncedText").toString().trimmed());
    if (!minEdited && !maxEdited && !stepEdited) {
        setInlineEditInvalid(d_axis_min_edit, false, tr("Axis Minimum"));
        setInlineEditInvalid(d_axis_max_edit, false, tr("Axis Maximum"));
        if (stepEnabled)
            setInlineEditInvalid(d_axis_step_edit, false, tr("Tick Interval"));
        return true;
    }

    auto parseLocaleDouble = [](const QString &s, bool *okOut) -> double {
        bool ok = false;
        double val = QLocale::c().toDouble(s, &ok);
        if (!ok)
            val = QLocale().toDouble(s, &ok);
        if (okOut)
            *okOut = ok;
        return val;
    };

    const QString invalidTip = tr("Invalid axis scale value");
    bool hasError = false;
    bool minValid = true;
    bool maxValid = true;
    double rawStart = curStart;
    double rawEnd = curEnd;
    double rawStep = curStep;

    if (minEdited) {
        bool ok = false;
        const double vMin = parseLocaleDouble(minText, &ok);
        const double scaled = vMin * divFactor;
        if (!ok || !std::isfinite(vMin) || !std::isfinite(scaled)) {
            setInlineEditInvalid(d_axis_min_edit, true, invalidTip);
            minValid = false;
            hasError = true;
        } else {
            rawStart = scaled;
            setInlineEditInvalid(d_axis_min_edit, false, tr("Axis Minimum"));
        }
    } else {
        setInlineEditInvalid(d_axis_min_edit, false, tr("Axis Minimum"));
    }

    if (maxEdited) {
        bool ok = false;
        const double vMax = parseLocaleDouble(maxText, &ok);
        const double scaled = vMax * divFactor;
        if (!ok || !std::isfinite(vMax) || !std::isfinite(scaled)) {
            setInlineEditInvalid(d_axis_max_edit, true, invalidTip);
            maxValid = false;
            hasError = true;
        } else {
            rawEnd = scaled;
            setInlineEditInvalid(d_axis_max_edit, false, tr("Axis Maximum"));
        }
    } else {
        setInlineEditInvalid(d_axis_max_edit, false, tr("Axis Maximum"));
    }

    if (stepEdited) {
        if (stepText.isEmpty()) {
            rawStep = 0.0;
            setInlineEditInvalid(d_axis_step_edit, false, tr("Tick Interval"));
        } else {
            bool ok = false;
            const double vStep = parseLocaleDouble(stepText, &ok);
            const double scaledStep = vStep * absDivFactor;
            if (!ok || !std::isfinite(vStep) || !std::isfinite(scaledStep) || vStep < 0.0) {
                setInlineEditInvalid(d_axis_step_edit, true, invalidTip);
                hasError = true;
            } else {
                rawStep = scaledStep;
                setInlineEditInvalid(d_axis_step_edit, false, tr("Tick Interval"));
            }
        }
    } else if (stepEnabled) {
        setInlineEditInvalid(d_axis_step_edit, false, tr("Tick Interval"));
    }

    if (minValid && maxValid) {
        const double minSpan = std::max(1e-300, 1e-15 * std::max(std::fabs(rawStart), std::fabs(rawEnd)));
        if (std::fabs(rawEnd - rawStart) <= minSpan) {
            setInlineEditInvalid(d_axis_min_edit, true, invalidTip);
            setInlineEditInvalid(d_axis_max_edit, true, invalidTip);
            hasError = true;
        }
        if (isLog) {
            if (rawStart <= 0.0) {
                setInlineEditInvalid(d_axis_min_edit, true, invalidTip);
                hasError = true;
            }
            if (rawEnd <= 0.0) {
                setInlineEditInvalid(d_axis_max_edit, true, invalidTip);
                hasError = true;
            }
        }
    }

    if (hasError)
        return false;

    const double scaleMag = std::max(std::fabs(curStart), std::fabs(curEnd));
    const double rangeTol = (scaleMag > 0.0) ? (1e-12 * scaleMag) : 1e-300;
    const double stepMag = std::max(std::fabs(curStep), std::fabs(rawStep));
    const double stepTol = (stepMag > 0.0) ? (1e-12 * stepMag) : 1e-300;
    const bool changed = (std::fabs(rawStart - curStart) > rangeTol)
            || (std::fabs(rawEnd - curEnd) > rangeTol)
            || (std::fabs(rawStep - curStep) > stepTol);
    if (!changed) {
        d_axis_min_edit->setProperty("_syncedText", minText);
        d_axis_max_edit->setProperty("_syncedText", maxText);
        if (stepEnabled)
            d_axis_step_edit->setProperty("_syncedText", stepText);
        return true;
    }

    struct CommitGuard {
        QPointer<GraphMiniToolbar> toolbar;
        explicit CommitGuard(GraphMiniToolbar *tb) : toolbar(tb)
        {
            if (toolbar)
                toolbar->d_committing_inline = true;
        }
        ~CommitGuard()
        {
            if (toolbar)
                toolbar->d_committing_inline = false;
        }
    } guard(this);

    const bool keepInverted = (rawStart > rawEnd);
    const double rawLo = qMin(rawStart, rawEnd);
    const double rawHi = qMax(rawStart, rawEnd);
    const int keepMajor = qMax(2, p->axisMaxMajor(scaleAxisId));
    const int keepMinor = qMax(0, p->axisMaxMinor(scaleAxisId));

    const QString beforeSnap = beginGraphUndo();
    gGuard->setScale(scaleAxisId, rawLo, rawHi, rawStep, keepMajor, keepMinor,
                     isLog ? 1 : 0, keepInverted);
    gGuard->setAxisRangeUserFixed(scaleAxisId, true);
    p->syncMirrorAxisIfNeeded(scaleAxisId);
    gGuard->syncChildLinkedLayers();
    gGuard->replot();
    gGuard->notifyChanges();
    commitGraphUndo(tr("Modify Axis Scale"), beforeSnap);
    if (!self || !gGuard)
        return false;
    Plot *afterPlot = gGuard->plotWidget();
    if (!afterPlot)
        return false;

    if (d_axis_min_edit)
        d_axis_min_edit->setProperty("_syncedText", minText);
    if (d_axis_max_edit)
        d_axis_max_edit->setProperty("_syncedText", maxText);
    if (d_axis_step_edit && stepEnabled) {
        const double appliedStep = gGuard->axisStep(scaleAxisId);
        const QString appliedStepText = (std::isfinite(appliedStep) && appliedStep > 0.0)
                ? QString::number(appliedStep / absDivFactor, 'g', 6)
                : QString();
        if (d_axis_step_edit->text() != appliedStepText)
            d_axis_step_edit->setText(appliedStepText);
        d_axis_step_edit->setProperty("_syncedText", appliedStepText);
        if (!isLog) {
            if (const QwtScaleDiv *afterDiv = afterPlot->axisScaleDiv(scaleAxisId)) {
                const QwtValueList majTicks = afterDiv->ticks(QwtScaleDiv::MajorTick);
                const double autoDelta = (majTicks.size() >= 2)
                        ? std::fabs(majTicks.at(1) - majTicks.at(0))
                        : std::fabs(afterDiv->upperBound() - afterDiv->lowerBound()) / 5.0;
                if (std::isfinite(autoDelta) && autoDelta > 0.0) {
                    d_axis_step_edit->setPlaceholderText(
                            tr("Auto (%1)").arg(QString::number(autoDelta / absDivFactor, 'g', 4)));
                }
            }
        }
    }
    if (ApplicationWindow *app = findAppWindow(gGuard)) {
        if (GraphInspectorDock *dock = app->graphInspectorDock())
            dock->refreshAll(false);
    }
    return self && gGuard;
}

void GraphMiniToolbar::onAxisToggleTicksInOut()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph || d_axis_id < 0 || d_axis_id >= QwtPlot::axisCnt)
        return;
    Plot *p = d_graph->plotWidget();
    if (!p)
        return;

    const QString beforeSnap = beginGraphUndo();
    QList<int> maj = p->getMajorTicksType();
    int cur = (d_axis_id < maj.size()) ? maj.at(d_axis_id) : (int)ScaleDraw::Out;
    const bool curIn = (cur == (int)ScaleDraw::In || cur == (int)ScaleDraw::Both);
    int next = curIn ? (int)ScaleDraw::Out : (int)ScaleDraw::In;
    p->setMajorTicksType(d_axis_id, next);
    p->setMinorTicksType(d_axis_id, next);
    d_graph->replot();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Toggle Tick Direction"), beforeSnap);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onAxisToggleOppositeLine()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph || d_axis_id < 0 || d_axis_id >= QwtPlot::axisCnt)
        return;
    const QString beforeSnap = beginGraphUndo();
    int oppAxis = QwtPlot::xTop;
    if (d_axis_id == QwtPlot::xTop)
        oppAxis = QwtPlot::xBottom;
    else if (d_axis_id == QwtPlot::yLeft)
        oppAxis = QwtPlot::yRight;
    else if (d_axis_id == QwtPlot::yRight)
        oppAxis = QwtPlot::yLeft;

    d_graph->setAxisBackboneVisible(oppAxis, !d_graph->isAxisBackboneVisible(oppAxis));
    commitGraphUndo(tr("Toggle Opposite Axis Line"), beforeSnap);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onAxisToggleZeroYLine()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph)
        return;
    GraphInspectorDock::toggleZeroReferenceLine(d_graph, 0);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onAxisToggleZeroXLine()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph)
        return;
    GraphInspectorDock::toggleZeroReferenceLine(d_graph, 1);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onAxisAddMeanLine()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph)
        return;
    const QString beforeSnap = beginGraphUndo();
    Graph::ReferenceLineSpec spec;
    spec.orientation =
            (d_axis_id == QwtPlot::yLeft || d_axis_id == QwtPlot::yRight) ? 0 : 1;
    spec.statMode = QStringLiteral("Mean");
    spec.color = QColor(30, 102, 184);
    spec.style = Qt::DashLine;
    spec.width = 1.5;
    d_graph->addReferenceLine(spec);
    d_graph->replot();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Add Mean Reference Line"), beforeSnap);
    if (ApplicationWindow *app = findAppWindow(d_graph)) {
        if (GraphInspectorDock *dock = app->graphInspectorDock())
            dock->refreshAll();
    }
}

void GraphMiniToolbar::onAxisAddRefLineDialog()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph)
        return;
    const int orient =
            (d_axis_id == QwtPlot::yLeft || d_axis_id == QwtPlot::yRight) ? 0 : 1;
    hide();
    GraphInspectorDock::addReferenceLineInteractive(d_graph, orient);
}

void GraphMiniToolbar::onAxisToggleGrid()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph || !d_graph->grid())
        return;
    const QString beforeSnap = beginGraphUndo();
    Grid *gr = d_graph->grid();
    const bool isX = (d_axis_id == QwtPlot::xBottom || d_axis_id == QwtPlot::xTop);
    const bool next = isX ? !gr->xEnabled() : !gr->yEnabled();
    if (isX)
        gr->enableX(next);
    else
        gr->enableY(next);
    d_graph->replot();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Toggle Axis Grid"), beforeSnap);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onAxisOpenBreakDialog()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph)
        return;
    ApplicationWindow *app = findAppWindow(d_graph);
    if (!app || ApplicationWindow::isNonInteractiveContext(app))
        return;
    QPointer<Graph> safeG(d_graph);
    QPointer<ApplicationWindow> safeApp(app);
    const int axisId = d_axis_id;
    cancelScheduledAndHide();
    if (!safeG || !safeApp)
        return;
    MultiLayer *ml = safeG->multiLayerParent();
    if (ml) {
        ml->setActiveGraph(safeG.data());
        safeApp->activateSubWindow(ml);
    }
    auto &ad = safeApp->addChild<AxesDialog>();
    ad.setAttribute(Qt::WA_DeleteOnClose, true);
    connect(&ad, &QDialog::finished, &ad, &QObject::deleteLater);
    if (ml)
        ad.setProperty("targetMultiLayerPtr", QVariant::fromValue(static_cast<QObject *>(ml)));
    ad.setGraph(safeG.data());
    if (QTabWidget *tw = ad.findChild<QTabWidget *>()) {
        for (int ti = 0; ti < tw->count(); ++ti) {
            if (tw->tabText(ti).contains(QLatin1String("Break"), Qt::CaseInsensitive)
                || ti == tw->count() - 1) {
                tw->setCurrentIndex(ti);
                if (tw->tabText(ti).contains(QLatin1String("Break"), Qt::CaseInsensitive))
                    break;
            }
        }
    }
    ad.setCurrentQwtAxis(qBound(0, axisId, QwtPlot::axisCnt - 1));
    ad.exec();
}

double GraphMiniToolbar::currentFontPt(FontPart part) const
{
    if (!d_graph)
        return 12.0;
    switch (part) {
    case FontPart::AxisTicks:
        return PlotStyleLimits::effectiveFontPointSizeF(d_graph->axisFont(d_axis_id), 12.0);
    case FontPart::AxisTitle:
        return PlotStyleLimits::effectiveFontPointSizeF(d_graph->axisTitleFont(d_axis_id), 14.0);
    case FontPart::Legend:
        return d_legend ? PlotStyleLimits::effectiveFontPointSizeF(d_legend->font(), 12.0) : 12.0;
    case FontPart::GraphTitle:
        return d_graph->plotWidget()
                ? PlotStyleLimits::effectiveFontPointSizeF(d_graph->plotWidget()->title().font(),
                                                           14.0)
                : 14.0;
    }
    return 12.0;
}

void GraphMiniToolbar::applyAxisFontSize(bool title, double deltaPt, double absolutePt)
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph || d_axis_id < 0 || d_axis_id >= QwtPlot::axisCnt || !d_graph->plotWidget())
        return;
    const double base = currentFontPt(title ? FontPart::AxisTitle : FontPart::AxisTicks);
    const double target = qBound(PlotStyleLimits::kFontSizeMin,
                                 absolutePt > 0.0 ? absolutePt
                                                  : std::round((base + deltaPt) * 10.0) / 10.0,
                                 PlotStyleLimits::kFontSizeMax);
    const bool all4 = axisFontAppliesToAllAxes();
    QVector<int> axes;
    if (all4)
        axes = { QwtPlot::yLeft, QwtPlot::yRight, QwtPlot::xBottom, QwtPlot::xTop };
    else
        axes = { d_axis_id };
    // Like the Inspector: with all four axes, the twin-axis layers linked to this one follow.
    QVector<Graph *> layers{ d_graph.data() };
    if (all4) {
        if (MultiLayer *ml = d_graph->multiLayerParent()) {
            for (Graph *cand : ml->layersList()) {
                if (cand && cand->linkedParentLayer() == d_graph.data())
                    layers.append(cand);
            }
        }
    }

    const QString beforeSnap = beginGraphUndo();
    // Only the text changes size: the plot frame keeps its size and place.
    const LayerFrameKeeper keepFrames(d_graph.data());
    for (Graph *lg : layers) {
        for (int a : axes) {
            QFont f = title ? lg->axisTitleFont(a) : lg->axisFont(a);
            if (f.family().trimmed().isEmpty())
                f.setFamily(QStringLiteral("Arial"));
            f.setPointSizeF(target);
            if (title)
                lg->setAxisTitleFont(a, f);
            else
                lg->setAxisFont(a, f);
        }
        lg->replot();
    }
    keepFrames.restore();
    d_graph->notifyChanges();
    commitGraphUndo(title ? tr("Axis Title Font Size") : tr("Tick Number Font Size"), beforeSnap,
                    title ? kMergeMiniTitleFont : kMergeMiniFont);
    if (isVisible()) {
        rebuildCurrentButtons();
        adjustSize();
        reclampToAvailableBounds();
    }
}

void GraphMiniToolbar::onAxisFontDec()
{
    applyAxisFontSize(false, -1.0);
}

void GraphMiniToolbar::onAxisFontInc()
{
    applyAxisFontSize(false, 1.0);
}

void GraphMiniToolbar::onAxisPickFontSize()
{
    pickFontSize(FontPart::AxisTicks);
}

void GraphMiniToolbar::onAxisTitleFontDec()
{
    applyAxisFontSize(true, -1.0);
}

void GraphMiniToolbar::onAxisTitleFontInc()
{
    applyAxisFontSize(true, 1.0);
}

void GraphMiniToolbar::onAxisPickTitleFontSize()
{
    pickFontSize(FontPart::AxisTitle);
}

void GraphMiniToolbar::applyGraphTitleFontSize(double deltaPt, double absolutePt)
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph || !d_graph->plotWidget())
        return;
    QFont f = d_graph->plotWidget()->title().font();
    if (f.family().trimmed().isEmpty())
        f = QFont(QStringLiteral("Arial"), 14, QFont::Bold, false);
    const double base = currentFontPt(FontPart::GraphTitle);
    const double target = qBound(PlotStyleLimits::kFontSizeMin,
                                 absolutePt > 0.0 ? absolutePt
                                                  : std::round((base + deltaPt) * 10.0) / 10.0,
                                 PlotStyleLimits::kFontSizeMax);
    const QString beforeSnap = beginGraphUndo();
    const LayerFrameKeeper keepFrames(d_graph.data());
    f.setPointSizeF(target);
    d_graph->setTitleFont(f);
    d_graph->replot();
    keepFrames.restore();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Graph Title Font Size"), beforeSnap, kMergeMiniGraphTitleFont);
    if (isVisible()) {
        rebuildCurrentButtons();
        adjustSize();
        reclampToAvailableBounds();
    }
}

void GraphMiniToolbar::onTitleFontDec()
{
    if (d_target == TargetAxisTitle)
        applyAxisFontSize(true, -1.0);
    else if (d_target == TargetGraphTitle)
        applyGraphTitleFontSize(-1.0);
}

void GraphMiniToolbar::onTitleFontInc()
{
    if (d_target == TargetAxisTitle)
        applyAxisFontSize(true, 1.0);
    else if (d_target == TargetGraphTitle)
        applyGraphTitleFontSize(1.0);
}

void GraphMiniToolbar::onTitlePickFontSize()
{
    if (d_target == TargetAxisTitle)
        pickFontSize(FontPart::AxisTitle);
    else if (d_target == TargetGraphTitle)
        pickFontSize(FontPart::GraphTitle);
}

void GraphMiniToolbar::onTitlePickTextColor()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph || !d_graph->plotWidget()
        || (d_target != TargetAxisTitle && d_target != TargetGraphTitle))
        return;
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> graph(d_graph);
    const TargetType target = d_target;
    const int axis = d_axis_id;
    const QColor current = (target == TargetAxisTitle) ? graph->axisTitleColor(axis)
                                                       : graph->plotWidget()->title().color();
    const QColor chosen = pickColorWithPalettePopup(qobject_cast<QWidget *>(sender()), current,
                                                    tr("Select Text Color"));
    if (!self || !graph || d_graph != graph || d_target != target
        || (target == TargetAxisTitle && d_axis_id != axis) || !chosen.isValid()
        || chosen == current)
        return;
    const QString before = beginGraphUndo();
    if (target == TargetAxisTitle) {
        graph->setAxisColorManual(axis, true);
        graph->setAxisTitleColor(axis, chosen);
    } else
        graph->setTitleColor(chosen);
    graph->replot();
    graph->notifyChanges();
    commitGraphUndo(tr("Change Text Color"), before);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::applyTitleFontStyle(bool toggleBold, bool toggleItalic, const QString &family)
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph || !d_graph->plotWidget()
        || (d_target != TargetAxisTitle && d_target != TargetGraphTitle)) {
        return;
    }
    Plot *p = d_graph->plotWidget();
    const bool axisTitle = (d_target == TargetAxisTitle);
    const QFont baseFont = axisTitle ? d_graph->axisTitleFont(d_axis_id) : p->title().font();
    const bool nextBold = toggleBold ? !baseFont.bold() : baseFont.bold();
    const bool nextItalic = toggleItalic ? !baseFont.italic() : baseFont.italic();
    const QString nextFam = !family.trimmed().isEmpty()
            ? family.trimmed()
            : (baseFont.family().trimmed().isEmpty() ? QStringLiteral("Arial") : baseFont.family());

    const bool all4 = axisTitle && axisFontAppliesToAllAxes();
    const QString scope = all4 ? tr(" (all 4 axes)") : QString();
    const QString beforeSnap = beginGraphUndo();
    const LayerFrameKeeper keepFrames(d_graph.data());
    if (axisTitle) {
        const QVector<int> axes = all4
                ? QVector<int>{ QwtPlot::yLeft, QwtPlot::yRight, QwtPlot::xBottom, QwtPlot::xTop }
                : QVector<int>{ d_axis_id };
        QVector<Graph *> layers{ d_graph.data() };
        if (all4) {
            if (MultiLayer *ml = d_graph->multiLayerParent()) {
                for (Graph *cand : ml->layersList()) {
                    if (cand && cand->linkedParentLayer() == d_graph.data())
                        layers.append(cand);
                }
            }
        }
        for (Graph *lg : layers) {
            for (int a : axes) {
                QFont f = lg->axisTitleFont(a);
                f.setFamily(nextFam);
                f.setBold(nextBold);
                f.setItalic(nextItalic);
                lg->setAxisTitleFont(a, f);
            }
            lg->replot();
        }
    } else {
        QFont f = p->title().font();
        f.setFamily(nextFam);
        f.setBold(nextBold);
        f.setItalic(nextItalic);
        d_graph->setTitleFont(f);
        d_graph->replot();
    }
    keepFrames.restore();
    d_graph->notifyChanges();
    commitGraphUndo(!family.trimmed().isEmpty() ? tr("Change Font") : tr("Change Text Style"),
                    beforeSnap);
    if (auto *famBtn = findChild<QToolButton *>(QStringLiteral("MiniTitleFontFamilyBtn"))) {
        famBtn->setText(shortFontFamilyLabel(nextFam));
        famBtn->setToolTip(tr("Select Font Family") + QStringLiteral(": %1%2").arg(nextFam, scope));
    }
    if (auto *boldBtn = findChild<QToolButton *>(QStringLiteral("MiniTitleBoldBtn"))) {
        QSignalBlocker sb(boldBtn);
        boldBtn->setChecked(nextBold);
    }
    if (auto *italicBtn = findChild<QToolButton *>(QStringLiteral("MiniTitleItalicBtn"))) {
        QSignalBlocker sb(italicBtn);
        italicBtn->setChecked(nextItalic);
    }
    if (ApplicationWindow *app = findAppWindow(d_graph)) {
        if (GraphInspectorDock *dock = app->graphInspectorDock())
            dock->refreshAll(false);
    }
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onTitlePickFontFamily()
{
    if (!flushDirtyInlineEdits() || !d_graph || !d_graph->plotWidget()
        || (d_target != TargetAxisTitle && d_target != TargetGraphTitle)) {
        return;
    }
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> graph(d_graph);
    const TargetType target = d_target;
    const int axis = d_axis_id;
    const QString curFam = (target == TargetAxisTitle)
            ? graph->axisTitleFont(axis).family()
            : graph->plotWidget()->title().font().family();
    const QString chosen = pickFontFamilyMenu(qobject_cast<QWidget *>(sender()), curFam);
    if (!self || !graph || d_graph != graph || d_target != target || chosen.isEmpty())
        return;
    if (target == TargetAxisTitle && d_axis_id != axis)
        return;
    applyTitleFontStyle(false, false, chosen);
}

void GraphMiniToolbar::onTitleToggleBold()
{
    applyTitleFontStyle(true, false, QString());
}

void GraphMiniToolbar::onTitleToggleItalic()
{
    applyTitleFontStyle(false, true, QString());
}

void GraphMiniToolbar::onTitleInsertGreek()
{
    if (!d_graph || !d_title_inline_edit
        || (d_target != TargetAxisTitle && d_target != TargetGraphTitle)) {
        return;
    }
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> gGuard(d_graph);
    QPointer<QLineEdit> editGuard(d_title_inline_edit);
    const TargetType target = d_target;
    const int axis = d_axis_id;
    const QString sym = pickGreekSymbolMenu(qobject_cast<QWidget *>(sender()));
    if (sym.isEmpty() || !self || !editGuard || !gGuard || d_graph != gGuard
        || d_target != target || (target == TargetAxisTitle && d_axis_id != axis)) {
        return;
    }
    editGuard->insert(sym);
    onTitleInlineTextCommit();
}

void GraphMiniToolbar::onTitleInlineTextCommit()
{
    if (d_committing_inline || !d_graph || !d_title_inline_edit)
        return;
    if (d_target != TargetAxisTitle && d_target != TargetGraphTitle)
        return;
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> gGuard(d_graph);
    QPointer<MultiLayer> mlGuard(d_graph->multiLayerParent());
    if (mlGuard && mlGuard->isRestoringSnapshot())
        return;
    Plot *p = gGuard->plotWidget();
    if (!p)
        return;

    const QString rawEdited = d_title_inline_edit->text();
    const QString synced = d_title_inline_edit->property("_syncedText").toString();
    if (rawEdited == synced)
        return;

    struct CommitGuard {
        QPointer<GraphMiniToolbar> toolbar;
        explicit CommitGuard(GraphMiniToolbar *tb) : toolbar(tb)
        {
            if (toolbar)
                toolbar->d_committing_inline = true;
        }
        ~CommitGuard()
        {
            if (toolbar)
                toolbar->d_committing_inline = false;
        }
    } guard(this);

    const QString normalized = CanvasInlineTextEditor::normalizeTypedRichText(rawEdited);
    const QString beforeSnap = beginGraphUndo();
    const LayerFrameKeeper keepFrames(gGuard.data());
    if (d_target == TargetAxisTitle) {
        gGuard->setAxisTitleAuto(d_axis_id, false);
        gGuard->setAxisTitle(d_axis_id, normalized);
    } else {
        QwtText t = p->title();
        QFont tf = t.font();
        if (tf.family().trimmed().isEmpty())
            tf = QFont(QStringLiteral("Arial"), 14, QFont::Bold, false);
        t.setFont(tf);
        t.setText(normalized);
        p->setTitle(t);
        emit gGuard->modifiedGraph();
    }
    gGuard->replot();
    keepFrames.restore();
    gGuard->notifyChanges();
    commitGraphUndo(tr("Edit Text"), beforeSnap);
    if (!self || !gGuard)
        return;

    if (d_title_inline_edit)
        d_title_inline_edit->setProperty("_syncedText", rawEdited);
    if (ApplicationWindow *app = findAppWindow(gGuard)) {
        if (GraphInspectorDock *dock = app->graphInspectorDock())
            dock->refreshAll(false);
    }
}

void GraphMiniToolbar::onTitleSubscript()
{
    if (d_title_inline_edit
        && (d_title_inline_edit->hasFocus() || d_title_inline_edit->hasSelectedText())) {
        CanvasInlineTextEditor::toggleTagInField(d_title_inline_edit, QStringLiteral("<sub>"),
                                                 QStringLiteral("</sub>"));
        onTitleInlineTextCommit();
        return;
    }
    openInlineEditorForTarget(QStringLiteral("<sub>"));
}

void GraphMiniToolbar::onTitleSuperscript()
{
    if (d_title_inline_edit
        && (d_title_inline_edit->hasFocus() || d_title_inline_edit->hasSelectedText())) {
        CanvasInlineTextEditor::toggleTagInField(d_title_inline_edit, QStringLiteral("<sup>"),
                                                 QStringLiteral("</sup>"));
        onTitleInlineTextCommit();
        return;
    }
    openInlineEditorForTarget(QStringLiteral("<sup>"));
}

void GraphMiniToolbar::onTitleEditInline()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph)
        return;
    openInlineEditorForTarget(QString());
}

void GraphMiniToolbar::openInlineEditorForTarget(const QString &emphasizeTag)
{
    if (!flushDirtyInlineEdits() || !d_graph || !d_graph->plotWidget())
        return;
    QPointer<Graph> g(d_graph);
    Plot *p = g->plotWidget();
    CanvasInlineTextEditor *ed = nullptr;
    if (d_target == TargetAxisTitle) {
        const int axis = d_axis_id;
        QwtScaleWidget *sw = p->axisWidget(axis);
        QRect r = (sw && g->scalePicker) ? g->scalePicker->titleRect(sw) : QRect();
        if (sw && (!r.isValid() || r.isEmpty()))
            r = sw->rect();
        const QRect globalRect = sw ? QRect(sw->mapToGlobal(r.topLeft()), r.size())
                                    : QRect(mapToGlobal(QPoint(0, 0)), size());
        cancelScheduledAndHide();
        ed = g ? CanvasInlineTextEditor::openForAxisTitle(g.data(), axis, globalRect) : nullptr;
    } else if (d_target == TargetGraphTitle) {
        QWidget *lbl = p->titleLabel();
        const QRect globalRect = lbl ? QRect(lbl->mapToGlobal(QPoint(0, 0)), lbl->size())
                                     : QRect(mapToGlobal(QPoint(0, 0)), size());
        cancelScheduledAndHide();
        ed = g ? CanvasInlineTextEditor::openForPlotTitle(g.data(), globalRect) : nullptr;
    } else if (d_target == TargetLegend && isLegendValid() && p->canvas()) {
        long markerKey = -1;
        for (int k : p->markerKeys()) {
            if (p->marker(k) == d_legend) {
                markerKey = k;
                break;
            }
        }
        if (markerKey < 0)
            return;
        const bool isMainLegend = (d_legend == g->legend());
        const int line = isMainLegend ? qMax(0, resolvedLegendEditLineIndex()) : -1;
        const QRect legRect = d_legend->rect();
        const QRect globalRect(p->canvas()->mapToGlobal(legRect.topLeft()), legRect.size());
        cancelScheduledAndHide();
        ed = g ? CanvasInlineTextEditor::openForLegendOrText(g.data(), markerKey, line,
                                                             globalRect)
               : nullptr;
    }
    if (ed && !emphasizeTag.isEmpty())
        ed->emphasizeFormatButton(emphasizeTag);
}

void GraphMiniToolbar::stepCurve(int step)
{
    if (!d_graph || d_target != TargetCurve)
        return;
    // Start from the curve this bar shows, then step as the [ ] keys do.
    const int idx = resolveMasterCurveIndex(d_graph, d_curve_index);
    if (idx >= 0
        && (d_graph->currentSelection().kind != Graph::GraphSelection::Curve
            || d_graph->currentSelection().primaryId != idx))
        d_graph->setCurrentSelection({ Graph::GraphSelection::Curve, idx, -1 });
    if (!d_graph->cycleSelectableCurve(step))
        return;
    const int next = d_graph->currentSelection().primaryId;
    if (next < 0 || next >= d_graph->curves())
        return;
    d_curve_index = next;
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onCurvePrev()
{
    stepCurve(-1);
}

void GraphMiniToolbar::onCurveNext()
{
    stepCurve(+1);
}

void GraphMiniToolbar::onAxisPickTextColor()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph || d_target != TargetAxis)
        return;
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> graph(d_graph);
    const int axis = d_axis_id;
    const QColor chosen = pickColorWithPalettePopup(qobject_cast<QWidget *>(sender()),
            graph->axisNumbersColor(axis), tr("Select Text Color"));
    if (!self || !graph || d_graph != graph || d_target != TargetAxis || d_axis_id != axis
        || !chosen.isValid())
        return;
    if (graph->axisNumbersColor(axis) == chosen && graph->axisTitleColor(axis) == chosen)
        return;
    QStringList colors = graph->axesNumColors();
    if (axis < 0 || axis >= colors.size())
        return;
    const QString before = beginGraphUndo();
    colors[axis] = chosen.name();
    graph->setAxisColorManual(axis, true);
    graph->setAxesNumColors(colors);
    graph->setAxisTitleColor(axis, chosen);
    graph->replot();
    graph->notifyChanges();
    commitGraphUndo(tr("Change Text Color"), before);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onLegendPickFontSize()
{
    pickFontSize(FontPart::Legend);
}

void GraphMiniToolbar::pickFontSize(FontPart part)
{
    if (!flushDirtyInlineEdits() || !d_graph || !d_graph->plotWidget())
        return;
    const bool legendPart = (part == FontPart::Legend);
    const bool axisPart = (part == FontPart::AxisTicks || part == FontPart::AxisTitle);
    if (legendPart ? !isLegendValid()
                   : (axisPart ? (d_target != TargetAxis && d_target != TargetAxisTitle)
                               : d_target != TargetGraphTitle))
        return;
    // Headless / RPC sessions must not block on a modal input dialog.
    if (ApplicationWindow::isNonInteractiveContext(d_graph))
        return;
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> graph(d_graph);
    const TargetType target = d_target;
    const int axisId = d_axis_id;
    Legend *legend = d_legend;
    int markerKey = -1;
    if (legendPart) {
        for (int key : graph->plotWidget()->markerKeys()) {
            if (graph->plotWidget()->marker(key) == legend) {
                markerKey = key;
                break;
            }
        }
    }
    // The dialog shows one decimal. Sizes scaled by Graph::scaleFonts (e.g. 13.2857 pt) must
    // stay as they are when OK is pressed without editing: compare the entered value with the
    // value the dialog showed.
    const double shown = std::round(currentFontPt(part) * 10.0) / 10.0;
    QString label;
    switch (part) {
    case FontPart::AxisTicks:
        label = tr("Tick numbers (pt)");
        break;
    case FontPart::AxisTitle:
        label = tr("Axis title (pt)");
        break;
    case FontPart::Legend:
    case FontPart::GraphTitle:
        label = tr("Text size (pt)");
        break;
    }
    if (axisPart && axisFontAppliesToAllAxes())
        label += tr(" - all 4 axes");
    bool accepted = false;
    d_in_modal_dialog = true;
    // Parentless: the graph or toolbar may be destroyed while the nested event loop runs.
    const double value = QInputDialog::getDouble(nullptr, tr("Enter font size"), label, shown,
                                                 PlotStyleLimits::kFontSizeMin,
                                                 PlotStyleLimits::kFontSizeMax, 1, &accepted);
    if (!self)
        return;
    d_in_modal_dialog = false;
    if (!accepted || !graph || d_graph != graph || !graph->plotWidget() || d_target != target)
        return;
    if (axisPart && d_axis_id != axisId)
        return;
    if (legendPart
        && (d_legend != legend || markerKey < 0
            || graph->plotWidget()->marker(markerKey) != legend))
        return;
    if (std::round(value * 10.0) == std::round(shown * 10.0))
        return;
    switch (part) {
    case FontPart::AxisTicks:
        applyAxisFontSize(false, 0.0, value);
        return;
    case FontPart::AxisTitle:
        applyAxisFontSize(true, 0.0, value);
        return;
    case FontPart::GraphTitle:
        applyGraphTitleFontSize(0.0, value);
        return;
    case FontPart::Legend:
        break;
    }
    QFont font = legend->font();
    if (font.family().isEmpty())
        font.setFamily(QStringLiteral("Arial"));
    const QString before = beginGraphUndo();
    font.setPointSizeF(value);
    legend->setFont(font);
    graph->replot();
    graph->notifyChanges();
    commitGraphUndo(tr("Adjust Legend Font Size"), before, kMergeMiniFont);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onCanvasToggleBoxFrame()
{
    if (!d_graph)
        return;
    const QString beforeSnap = beginGraphUndo();
    const bool boxOn = d_graph->isAxisBackboneVisible(QwtPlot::xTop)
            && d_graph->isAxisBackboneVisible(QwtPlot::yRight);
    d_graph->applyFramePreset(boxOn ? Graph::FrameOpenL : Graph::FrameBoxInwardTicks);
    commitGraphUndo(tr("Toggle Box Frame"), beforeSnap);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onCanvasSetBoxInward()
{
    if (!d_graph)
        return;
    const QString beforeSnap = beginGraphUndo();
    d_graph->applyFramePreset(Graph::FrameBoxInwardTicks);
    commitGraphUndo(tr("Box Inward Frame"), beforeSnap);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onCanvasSetOpenL()
{
    if (!d_graph)
        return;
    const QString beforeSnap = beginGraphUndo();
    d_graph->applyFramePreset(Graph::FrameOpenL);
    commitGraphUndo(tr("Open-L Frame"), beforeSnap);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onCanvasToggleMajorGrid()
{
    if (!d_graph)
        return;
    Grid *grd = d_graph->grid();
    if (!grd)
        return;
    const QString beforeSnap = beginGraphUndo();
    const bool enable = !(grd->xEnabled() && grd->yEnabled());
    grd->enableX(enable);
    grd->enableY(enable);
    d_graph->replot();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Toggle Major Grid"), beforeSnap);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onCanvasRescaleAll()
{
    if (!d_graph)
        return;
    const QString beforeSnap = beginGraphUndo();
    for (int ax = 0; ax < QwtPlot::axisCnt; ++ax)
        d_graph->setAxisUserLocked(ax, false);
    d_graph->setAutoScale();
    d_graph->replot();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Rescale Axes"), beforeSnap);
}

void GraphMiniToolbar::onCanvasAspectSquare()
{
    if (!d_graph)
        return;
    if (MultiLayer *ml = d_graph->multiLayerParent()) {
        const QString beforeSnap = ml->captureUndoSnapshot();
        ml->applySquareCanvasFrame70Percent();
        ml->pushUndoSnapshot(tr("Square Frame (70%)"), beforeSnap);
    }
}

void GraphMiniToolbar::onCanvasFitPageToLayers()
{
    if (!d_graph)
        return;
    if (MultiLayer *ml = d_graph->multiLayerParent()) {
        const QString beforeSnap = ml->captureUndoSnapshot();
        ml->fitPageToLayers();
        ml->pushUndoSnapshot(tr("Fit Page to Layers"), beforeSnap);
    }
}

void GraphMiniToolbar::onCanvasAddCurves()
{
    if (!d_graph)
        return;
    ApplicationWindow *app = findAppWindow(d_graph);
    if (!app)
        return;
    QPointer<Graph> safeG(d_graph);
    QPointer<ApplicationWindow> safeApp(app);
    cancelScheduledAndHide();
    if (!safeG || !safeApp)
        return;
    if (MultiLayer *ml = safeG->multiLayerParent()) {
        ml->setActiveGraph(safeG.data());
        safeApp->activateSubWindow(ml);
    }
    safeApp->showCurvesDialog();
}

void GraphMiniToolbar::onCanvasNewLegend()
{
    if (!d_graph)
        return;
    ApplicationWindow *app = findAppWindow(d_graph);
    QPointer<Graph> safeG(d_graph);
    QPointer<ApplicationWindow> safeApp(app);
    cancelScheduledAndHide();
    if (!safeG)
        return;
    if (safeApp) {
        if (MultiLayer *ml = safeG->multiLayerParent()) {
            ml->setActiveGraph(safeG.data());
            safeApp->activateSubWindow(ml);
        }
        if (QAction *legAct = safeApp->findChild<QAction *>(QStringLiteral("actionNewLegend"))) {
            legAct->trigger();
            return;
        }
    }
    safeG->newLegend();
}

void GraphMiniToolbar::onCanvasAddText()
{
    if (!d_graph)
        return;
    ApplicationWindow *app = findAppWindow(d_graph);
    QPointer<Graph> safeG(d_graph);
    QPointer<ApplicationWindow> safeApp(app);
    cancelScheduledAndHide();
    if (!safeG || !safeApp)
        return;
    if (MultiLayer *ml = safeG->multiLayerParent()) {
        ml->setActiveGraph(safeG.data());
        safeApp->activateSubWindow(ml);
    }
    if (QAction *txtAct = safeApp->findChild<QAction *>(QStringLiteral("actionAddText")))
        txtAct->trigger();
}

void GraphMiniToolbar::onFrameLineWidthDec()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph || !d_graph->plotWidget())
        return;
    const int cur = qMax(1, d_graph->plotWidget()->axesLinewidth());
    const int next = qBound(1, cur - 1, int(PlotStyleLimits::kAxisLineWidthMax));
    if (next == cur)
        return;
    const QString beforeSnap = beginGraphUndo();
    d_graph->setAxesLinewidth(next);
    d_graph->replot();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Change Frame Line Width"), beforeSnap);
    if (isVisible()) {
        rebuildCurrentButtons();
        adjustSize();
        reclampToAvailableBounds();
    }
}

void GraphMiniToolbar::onFrameLineWidthInc()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph || !d_graph->plotWidget())
        return;
    const int cur = qMax(1, d_graph->plotWidget()->axesLinewidth());
    const int next = qBound(1, cur + 1, int(PlotStyleLimits::kAxisLineWidthMax));
    if (next == cur)
        return;
    const QString beforeSnap = beginGraphUndo();
    d_graph->setAxesLinewidth(next);
    d_graph->replot();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Change Frame Line Width"), beforeSnap);
    if (isVisible()) {
        rebuildCurrentButtons();
        adjustSize();
        reclampToAvailableBounds();
    }
}

void GraphMiniToolbar::onFramePickLineWidth()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph || !d_graph->plotWidget() || ApplicationWindow::isNonInteractiveContext(d_graph))
        return;
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> graph(d_graph);
    const int cur = qMax(1, graph->plotWidget()->axesLinewidth());
    bool accepted = false;
    d_in_modal_dialog = true;
    const int next = QInputDialog::getInt(nullptr, tr("Frame / Axis Line Width"),
                                          tr("Frame / Axis line width (px):"), cur, 1,
                                          int(PlotStyleLimits::kAxisLineWidthMax), 1, &accepted);
    if (!self)
        return;
    d_in_modal_dialog = false;
    if (!accepted || !graph || d_graph != graph || !graph->plotWidget() || next == cur)
        return;
    const QString beforeSnap = beginGraphUndo();
    graph->setAxesLinewidth(next);
    graph->replot();
    graph->notifyChanges();
    commitGraphUndo(tr("Change Frame Line Width"), beforeSnap);
    if (isVisible()) {
        rebuildCurrentButtons();
        adjustSize();
        reclampToAvailableBounds();
    }
}

void GraphMiniToolbar::onLegendAutoPlace()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph || !isLegendValid())
        return;
    const QString beforeSnap = beginGraphUndo();
    d_graph->placeLegendAnchor(Graph::LegendAutoAvoidData);
    d_legend = d_graph->legend();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Place Legend in Empty Space"), beforeSnap);
}

void GraphMiniToolbar::onLegendPickTextColor()
{
    if (!flushDirtyInlineEdits() || !d_graph || !isLegendValid() || d_target != TargetLegend)
        return;
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> gGuard(d_graph);
    Legend *leg = d_legend;
    int markerKey = -1;
    if (Plot *plt = gGuard->plotWidget()) {
        for (int key : plt->markerKeys()) {
            if (plt->marker(key) == leg) {
                markerKey = key;
                break;
            }
        }
    }
    const QColor initial = leg->textColor().isValid() ? leg->textColor() : QColor(Qt::black);
    const QColor chosen = pickColorWithPalettePopup(
            qobject_cast<QWidget *>(sender()), initial, tr("Select Text Color"));
    if (!chosen.isValid() || !self || !gGuard || d_graph != gGuard || d_target != TargetLegend
        || d_legend != leg || !isLegendValid()
        || (markerKey >= 0
            && (!gGuard->plotWidget() || gGuard->plotWidget()->marker(markerKey) != leg))) {
        return;
    }

    const QString beforeSnap = beginGraphUndo();
    leg->setTextColor(chosen);
    gGuard->replot();
    gGuard->notifyChanges();
    commitGraphUndo(tr("Change Text Color"), beforeSnap);
    if (!self || !gGuard)
        return;
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onLegendToggleFrame()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph || !isLegendValid())
        return;
    const QString beforeSnap = beginGraphUndo();
    int next = (d_legend->frameStyle() == Legend::None) ? Legend::Line : Legend::None;
    d_legend->setFrameStyle(next);
    QColor bg = d_legend->backgroundColor();
    if (!bg.isValid())
        bg = QColor(Qt::white);
    if (next == Legend::None) {
        bg.setAlpha(0);
        d_legend->setBackgroundColor(bg);
    } else if (bg.alpha() == 0) {
        bg.setAlpha(255);
        d_legend->setBackgroundColor(bg);
    }
    d_graph->replot();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Toggle Legend Frame"), beforeSnap);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onLegendToggleTransparent()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph || !isLegendValid())
        return;
    const QString beforeSnap = beginGraphUndo();
    QColor bg = d_legend->backgroundColor();
    if (!bg.isValid())
        bg = QColor(Qt::white);
    bg.setAlpha(bg.alpha() == 0 ? 255 : 0);
    d_legend->setBackgroundColor(bg);
    d_graph->replot();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Toggle Legend Background"), beforeSnap);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

// C16: the toggle works line by line on the label part of each legend line, i.e. after the
// curve-symbol tokens (\c{n}, \l(n), \p{n}). Wrapping the whole multi-line text put the
// opening tag in front of "\c{1}", where it had no effect, and left stray tags behind.
// Rules per line: if the label already ends with the closing tag the last tagged part is
// unwrapped (only when every non-empty label is tagged, so one press toggles all lines
// consistently); otherwise a trailing number ("x2", "10^-3") or the second character of a
// two-character symbol ("Hv") is wrapped, else the whole label is.
QString GraphMiniToolbar::toggleMarkupPerLine(const QString &text, const QString &openTag,
                                              const QString &closeTag)
{
    static const QRegularExpression reTokens(
            QStringLiteral("^(\\s*(?:\\\\[cp]\\{[^}]*\\}|\\\\l\\([^)]*\\))\\s*)*"));
    static const QRegularExpression reDigits(QStringLiteral("^(.+\\S)([+-]?[0-9]+)$"));
    static const QRegularExpression reTwoCharSym(QStringLiteral("^([^\\s<>])([A-Za-z])$"));

    if (text.trimmed().isEmpty())
        return QStringLiteral("x") + openTag + QStringLiteral("2") + closeTag;

    QStringList lines = text.split(QLatin1Char('\n'));
    QVector<int> labelStart(lines.size(), 0);
    bool anyLabel = false;
    bool allTagged = true;
    for (int i = 0; i < lines.size(); ++i) {
        const QRegularExpressionMatch m = reTokens.match(lines.at(i));
        labelStart[i] = m.hasMatch() ? m.capturedLength(0) : 0;
        QString label = lines.at(i).mid(labelStart[i]);
        if (label.endsWith(QLatin1Char('\r')))
            label.chop(1);
        if (label.trimmed().isEmpty())
            continue;
        anyLabel = true;
        if (!label.trimmed().endsWith(closeTag))
            allTagged = false;
    }
    if (!anyLabel)
        return text;

    for (int i = 0; i < lines.size(); ++i) {
        QString line = lines.at(i);
        QString cr;
        if (line.endsWith(QLatin1Char('\r'))) {
            cr = QStringLiteral("\r");
            line.chop(1);
        }
        const QString prefix = line.left(labelStart[i]);
        QString label = line.mid(labelStart[i]);
        if (label.trimmed().isEmpty())
            continue;
        // Keep trailing spaces outside the markup.
        int end = label.size();
        while (end > 0 && label.at(end - 1).isSpace())
            --end;
        const QString tail = label.mid(end);
        label.truncate(end);

        if (allTagged) {
            const int openPos = label.lastIndexOf(openTag);
            if (openPos >= 0) {
                const int innerStart = openPos + openTag.length();
                const int innerLen = label.length() - closeTag.length() - innerStart;
                label = label.left(openPos) + label.mid(innerStart, qMax(0, innerLen));
            }
        } else if (!label.endsWith(closeTag)) {
            const QRegularExpressionMatch mDigits = reDigits.match(label);
            const QRegularExpressionMatch mSym = reTwoCharSym.match(label);
            if (mDigits.hasMatch() && !mDigits.captured(1).endsWith(QLatin1Char('>')))
                label = mDigits.captured(1) + openTag + mDigits.captured(2) + closeTag;
            else if (mSym.hasMatch())
                label = mSym.captured(1) + openTag + mSym.captured(2) + closeTag;
            else
                label = openTag + label + closeTag;
        }
        lines[i] = prefix + label + tail + cr;
    }
    return lines.join(QLatin1Char('\n'));
}

void GraphMiniToolbar::applyLegendFontStyle(bool toggleBold, bool toggleItalic, const QString &family)
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph || !isLegendValid() || d_target != TargetLegend)
        return;
    const QFont baseFont = d_legend->font();
    const bool nextBold = toggleBold ? !baseFont.bold() : baseFont.bold();
    const bool nextItalic = toggleItalic ? !baseFont.italic() : baseFont.italic();
    const QString nextFam = !family.trimmed().isEmpty()
            ? family.trimmed()
            : (baseFont.family().trimmed().isEmpty() ? QStringLiteral("Arial") : baseFont.family());

    QFont f = baseFont;
    f.setFamily(nextFam);
    f.setBold(nextBold);
    f.setItalic(nextItalic);

    const QString beforeSnap = beginGraphUndo();
    const LayerFrameKeeper keepFrames(d_graph.data());
    d_legend->setFont(f);
    d_graph->replot();
    keepFrames.restore();
    d_graph->notifyChanges();
    commitGraphUndo(!family.trimmed().isEmpty() ? tr("Change Font") : tr("Change Text Style"),
                    beforeSnap);

    if (auto *famBtn = findChild<QToolButton *>(QStringLiteral("MiniLegendFontFamilyBtn"))) {
        famBtn->setText(shortFontFamilyLabel(nextFam));
        famBtn->setToolTip(tr("Select Font Family") + QStringLiteral(": %1").arg(nextFam));
    }
    if (auto *boldBtn = findChild<QToolButton *>(QStringLiteral("MiniLegendBoldBtn"))) {
        QSignalBlocker sb(boldBtn);
        boldBtn->setChecked(nextBold);
    }
    if (auto *italicBtn = findChild<QToolButton *>(QStringLiteral("MiniLegendItalicBtn"))) {
        QSignalBlocker sb(italicBtn);
        italicBtn->setChecked(nextItalic);
    }
    if (ApplicationWindow *app = findAppWindow(d_graph)) {
        if (GraphInspectorDock *dock = app->graphInspectorDock())
            dock->refreshAll(false);
    }
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onLegendPickFontFamily()
{
    if (!flushDirtyInlineEdits() || !d_graph || !isLegendValid() || d_target != TargetLegend)
        return;
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> graph(d_graph);
    Legend *leg = d_legend;
    const QString chosen = pickFontFamilyMenu(qobject_cast<QWidget *>(sender()),
                                              d_legend->font().family());
    if (!self || !graph || d_graph != graph || d_target != TargetLegend || d_legend != leg
        || !isLegendValid() || chosen.isEmpty()) {
        return;
    }
    applyLegendFontStyle(false, false, chosen);
}

void GraphMiniToolbar::onLegendToggleBold()
{
    applyLegendFontStyle(true, false, QString());
}

void GraphMiniToolbar::onLegendToggleItalic()
{
    applyLegendFontStyle(false, true, QString());
}

void GraphMiniToolbar::onLegendInsertGreek()
{
    if (!d_graph || !isLegendValid() || d_target != TargetLegend || !d_legend_inline_edit)
        return;
    QPointer<GraphMiniToolbar> self(this);
    QPointer<QLineEdit> editGuard(d_legend_inline_edit);
    QPointer<Graph> gGuard(d_graph);
    Legend *leg = d_legend;
    const QString sym = pickGreekSymbolMenu(qobject_cast<QWidget *>(sender()));
    if (sym.isEmpty() || !self || !editGuard || !gGuard || d_graph != gGuard
        || d_target != TargetLegend || d_legend != leg || !isLegendValid()) {
        return;
    }
    editGuard->insert(sym);
    onLegendInlineTextCommit();
}

void GraphMiniToolbar::onLegendPickEditRow()
{
    if (!d_graph || !isLegendValid() || d_legend != d_graph->legend())
        return;
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph || !isLegendValid() || d_legend != d_graph->legend())
        return;

    const QStringList lines = splitLegendLinesPreservingEmptyMini(d_legend->text());
    if (lines.size() < 2 || ApplicationWindow::isNonInteractiveContext(d_graph))
        return;

    const int curIdx = resolvedLegendEditLineIndex();
    QMenu menu;
    for (int i = 0; i < lines.size(); ++i) {
        QString preview = readableLegendLinePreview(d_graph.data(), lines.at(i));
        if (preview.length() > 36)
            preview = preview.left(35) + QStringLiteral("\u2026");
        if (preview.isEmpty())
            preview = QStringLiteral("#%1").arg(i + 1);
        QAction *act = menu.addAction(tr("Line %1: %2").arg(i + 1).arg(preview));
        act->setData(i);
        act->setCheckable(true);
        if (i == curIdx)
            act->setChecked(true);
    }

    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> safeG(d_graph);
    Legend *leg = d_legend;
    QAction *picked = execNonOverlappingMenu(menu, qobject_cast<QWidget *>(sender()));
    if (!self)
        return;
    d_in_modal_dialog = false;
    if (!picked || !safeG || d_graph != safeG || d_legend != leg || !isLegendValid())
        return;
    d_legend_line_index = picked->data().toInt();
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onLegendInlineTextCommit()
{
    if (d_committing_inline || !d_graph || !isLegendValid() || d_target != TargetLegend
        || !d_legend_inline_edit) {
        return;
    }
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> gGuard(d_graph);
    QPointer<MultiLayer> mlGuard(d_graph->multiLayerParent());
    if (mlGuard && mlGuard->isRestoringSnapshot())
        return;

    const QString rawEdited = d_legend_inline_edit->text();
    const QString synced = d_legend_inline_edit->property("_syncedText").toString();
    if (rawEdited == synced)
        return;

    struct CommitGuard {
        QPointer<GraphMiniToolbar> toolbar;
        explicit CommitGuard(GraphMiniToolbar *tb) : toolbar(tb)
        {
            if (toolbar)
                toolbar->d_committing_inline = true;
        }
        ~CommitGuard()
        {
            if (toolbar)
                toolbar->d_committing_inline = false;
        }
    } guard(this);

    const QString beforeSnap = beginGraphUndo();
    const LayerFrameKeeper keepFrames(gGuard.data());
    const bool isMainLegend = (d_legend == gGuard->legend());
    if (isMainLegend) {
        QStringList lines = splitLegendLinesPreservingEmptyMini(d_legend->text());
        const int idx = qBound(0, resolvedLegendEditLineIndex(), qMax(0, lines.size() - 1));
        const QString normalizedLabel = CanvasInlineTextEditor::normalizeTypedRichText(rawEdited);
        lines[idx] = d_legend_inline_prefix + normalizedLabel;
        d_legend->setText(lines.join(QLatin1Char('\n')));
        static const QRegularExpression reCurveIdx(
                QStringLiteral("\\\\(?:l\\((\\d+)\\)|[cp]\\{(\\d+)\\})"));
        const QRegularExpressionMatch cm = reCurveIdx.match(d_legend_inline_prefix);
        if (cm.hasMatch()) {
            const int oneBased = !cm.captured(1).isEmpty() ? cm.captured(1).toInt()
                                                           : cm.captured(2).toInt();
            const QVariant origKeyVar = d_legend_inline_edit
                    ? d_legend_inline_edit->property("_origCurveKey")
                    : QVariant();
            if (oneBased >= 1 && oneBased <= gGuard->curves() && origKeyVar.isValid()
                && gGuard->curveKey(oneBased - 1) == static_cast<long>(origKeyVar.toLongLong())) {
                gGuard->setCurveCustomLabel(oneBased - 1, normalizedLabel);
            }
        }
    } else {
        QString toNormalize = rawEdited;
        if (d_legend_inline_multiline)
            toNormalize.replace(QStringLiteral("\\n"), QStringLiteral("\n"));
        const QString normalizedText = CanvasInlineTextEditor::normalizeTypedRichText(toNormalize);
        d_legend->setText(normalizedText);
    }
    gGuard->replot();
    keepFrames.restore();
    gGuard->notifyChanges();
    commitGraphUndo(tr("Edit Text"), beforeSnap);
    if (!self || !gGuard)
        return;

    if (d_legend_inline_edit)
        d_legend_inline_edit->setProperty("_syncedText", rawEdited);
    if (ApplicationWindow *app = findAppWindow(gGuard)) {
        if (GraphInspectorDock *dock = app->graphInspectorDock())
            dock->refreshAll(false);
    }
}

void GraphMiniToolbar::onLegendToggleSubscript()
{
    if (d_legend_inline_edit
        && (d_legend_inline_edit->hasFocus() || d_legend_inline_edit->hasSelectedText())) {
        CanvasInlineTextEditor::toggleTagInField(d_legend_inline_edit, QStringLiteral("<sub>"),
                                                 QStringLiteral("</sub>"));
        onLegendInlineTextCommit();
        return;
    }
    openInlineEditorForTarget(QStringLiteral("<sub>"));
}

void GraphMiniToolbar::onLegendToggleSuperscript()
{
    if (d_legend_inline_edit
        && (d_legend_inline_edit->hasFocus() || d_legend_inline_edit->hasSelectedText())) {
        CanvasInlineTextEditor::toggleTagInField(d_legend_inline_edit, QStringLiteral("<sup>"),
                                                 QStringLiteral("</sup>"));
        onLegendInlineTextCommit();
        return;
    }
    openInlineEditorForTarget(QStringLiteral("<sup>"));
}

void GraphMiniToolbar::onLegendEditInline()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph || !isLegendValid())
        return;
    Plot *p = d_graph->plotWidget();
    if (!p || !p->canvas())
        return;

    long markerKey = -1;
    for (int k : p->markerKeys()) {
        if (p->marker(k) == d_legend) {
            markerKey = k;
            break;
        }
    }
    if (markerKey < 0)
        return;

    const bool isMainLegend = (d_legend == d_graph->legend());
    const QRect legRect = d_legend->rect();
    const QRect anchorGlobal(p->canvas()->mapToGlobal(legRect.topLeft()), legRect.size());

    if (!isMainLegend) {
        QPointer<Graph> safeG(d_graph);
        cancelScheduledAndHide();
        if (safeG)
            CanvasInlineTextEditor::openForLegendOrText(safeG.data(), markerKey, -1, anchorGlobal);
        return;
    }

    const QStringList lines = d_legend->text().split(QLatin1Char('\n'));
    QVector<int> nonEmptyIndices;
    for (int i = 0; i < lines.size(); ++i) {
        if (!lines.at(i).trimmed().isEmpty())
            nonEmptyIndices.append(i);
    }

    int chosenLine = nonEmptyIndices.isEmpty() ? 0 : nonEmptyIndices.first();
    if (nonEmptyIndices.size() > 1 && !ApplicationWindow::isNonInteractiveContext(d_graph)) {
        QMenu menu;
        for (int idx : nonEmptyIndices) {
            QString preview = readableLegendLinePreview(d_graph.data(), lines.at(idx));
            if (preview.length() > 36)
                preview = preview.left(35) + QStringLiteral("\u2026");
            if (preview.isEmpty())
                preview = QStringLiteral("#%1").arg(idx + 1);
            QAction *act = menu.addAction(tr("Line %1: %2").arg(idx + 1).arg(preview));
            act->setData(idx);
        }
        QPointer<GraphMiniToolbar> self(this);
        QPointer<Graph> safeG(d_graph);
        QAction *picked = execNonOverlappingMenu(menu, qobject_cast<QWidget *>(sender()));
        if (!self)
            return;
        d_in_modal_dialog = false;
        if (!picked || !safeG)
            return;
        chosenLine = picked->data().toInt();
    }

    QPointer<Graph> safeG(d_graph);
    cancelScheduledAndHide();
    if (safeG)
        CanvasInlineTextEditor::openForLegendOrText(safeG.data(), markerKey, chosenLine,
                                                    anchorGlobal);
}

void GraphMiniToolbar::adjustLegendFont(int deltaPt)
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph || !isLegendValid())
        return;
    const QString beforeSnap = beginGraphUndo();
    QFont f = d_legend->font();
    if (f.family().isEmpty())
        f.setFamily(QStringLiteral("Arial"));
    const double pt = (f.pointSizeF() > 0.0)
            ? f.pointSizeF()
            : (f.pointSize() > 0 ? double(f.pointSize()) : 12.0);
    f.setPointSizeF(qBound(PlotStyleLimits::kFontSizeMin,
                           std::round((pt + double(deltaPt)) * 10.0) / 10.0,
                           PlotStyleLimits::kFontSizeMax));
    d_legend->setFont(f);
    d_graph->replot();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Adjust Legend Font Size"), beforeSnap, kMergeMiniFont);
    if (isVisible()) {
        rebuildCurrentButtons();
        adjustSize();
        reclampToAvailableBounds();
    }
}

void GraphMiniToolbar::onLegendFontDec()
{
    adjustLegendFont(-1);
}

void GraphMiniToolbar::onLegendFontInc()
{
    adjustLegendFont(1);
}

void GraphMiniToolbar::onLegendReconstruct()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph)
        return;
    QPointer<Graph> safeG(d_graph);
    const bool hasCustomEdits = isLegendValid()
            && d_legend->text().trimmed() != safeG->legendText().trimmed();
    if (hasCustomEdits && !ApplicationWindow::isNonInteractiveContext(safeG)) {
        QPointer<GraphMiniToolbar> self(this);
        QWidget *dlgParent = safeG ? safeG->window() : nullptr;
        if (dlgParent == safeG.data())
            dlgParent = nullptr;
        d_in_modal_dialog = true;
        const QMessageBox::StandardButton ans = SafeModal::question(
                dlgParent, tr("Reconstruct Legend"),
                tr("Reset the legend to the default curve names? Manual edits to legend labels "
                   "will be overwritten."),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (!self)
            return;
        d_in_modal_dialog = false;
        if (ans != QMessageBox::Yes || !safeG || d_graph != safeG)
            return;
    }
    const QString beforeSnap = beginGraphUndo();
    safeG->reconstructLegend();
    d_legend = safeG->legend();
    commitGraphUndo(tr("Reconstruct Legend"), beforeSnap);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onLegendCycleColumns()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph || !isLegendValid())
        return;
    const QString beforeSnap = beginGraphUndo();
    const int cur = d_legend->numColumns();
    int next = 1;
    if (cur <= 1)
        next = qBound(2, d_graph ? qMax(2, d_graph->curves()) : 2, 4);
    else if (cur >= 3 && d_graph && d_graph->curves() > 2)
        next = 2;
    else
        next = 1;
    d_legend->setNumColumns(next);
    d_graph->replot();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Change Legend Columns"), beforeSnap);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onFormatPainter()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph)
        return;
    FormatPainter *painter = FormatPainter::instance();
    if (!painter)
        return;
    Graph::GraphSelection sel;
    switch (d_target) {
    case TargetCurve:
        sel = { Graph::GraphSelection::Curve, d_curve_index, -1 };
        break;
    case TargetAxis:
        sel = { Graph::GraphSelection::Axis, d_axis_id, -1 };
        break;
    case TargetAxisTitle:
        sel = { Graph::GraphSelection::AxisTitle, d_axis_id, -1 };
        break;
    case TargetGraphTitle:
        sel = { Graph::GraphSelection::PlotTitle, -1, -1 };
        break;
    case TargetLegend:
        if (d_graph && isLegendValid() && d_graph->plotWidget()) {
            for (int k : d_graph->plotWidget()->markerKeys()) {
                if (d_graph->plotWidget()->marker(k) == d_legend) {
                    sel = { d_graph->legend() == d_legend ? Graph::GraphSelection::LegendBox
                                                          : Graph::GraphSelection::TextAnnotation,
                            k, -1 };
                    break;
                }
            }
        }
        break;
    case TargetCanvas:
        sel = { Graph::GraphSelection::Layer, -1, -1 };
        break;
    case TargetArrow:
        sel = { Graph::GraphSelection::ArrowAnnotation, int(d_arrow_key), -1 };
        break;
    case TargetReferenceLine:
        sel = { Graph::GraphSelection::ReferenceLine, d_ref_line_index, -1 };
        break;
    }
    // The bar stays: a second press soon after (double-click) keeps the painter on; the next
    // click outside the bar hides it and pastes the format.
    painter->toggle(d_graph.data(), sel);
    if (auto *btn = qobject_cast<QToolButton *>(sender())) {
        QSignalBlocker blocker(btn);
        btn->setChecked(painter->isArmed());
    }
}

void GraphMiniToolbar::onOpenDetails()
{
    if (!flushDirtyInlineEdits() || !d_graph)
        return;
    if (!d_graph)
        return;
    ApplicationWindow *app = findAppWindow(d_graph);
    if (!app || ApplicationWindow::isNonInteractiveContext(app))
        return;

    QPointer<Graph> safeG(d_graph);
    QPointer<ApplicationWindow> safeApp(app);
    const TargetType target = d_target;
    const int axisId = d_axis_id;
    const int curveIdx = d_curve_index;
    Legend *leg = d_legend;
    const long arrowKey = d_arrow_key;
    const int refIdx = d_ref_line_index;
    long markerKey = -1;
    if (target == TargetLegend && leg && safeG->plotWidget()) {
        for (int k : safeG->plotWidget()->markerKeys()) {
            if (safeG->plotWidget()->marker(k) == leg) {
                markerKey = k;
                break;
            }
        }
    }

    cancelScheduledAndHide();
    if (!safeG || !safeApp)
        return;

    MultiLayer *ml = safeG->multiLayerParent();
    if (ml) {
        ml->setActiveGraph(safeG.data());
        safeApp->activateSubWindow(ml);
    }

    switch (target) {
    case TargetCanvas:
        safeApp->showAxisPageFromAxisDialog(QwtScaleDraw::BottomScale);
        break;
    case TargetGraphTitle:
        emit safeG->viewTitleDialog();
        break;
    case TargetAxisTitle:
        safeApp->showAxisTitleDetailsDialog(safeG.data(), axisId);
        break;
    case TargetAxis: {
        int axisPos = QwtScaleDraw::BottomScale;
        switch (axisId) {
        case QwtPlot::yLeft:
            axisPos = QwtScaleDraw::LeftScale;
            break;
        case QwtPlot::yRight:
            axisPos = QwtScaleDraw::RightScale;
            break;
        case QwtPlot::xTop:
            axisPos = QwtScaleDraw::TopScale;
            break;
        case QwtPlot::xBottom:
        default:
            axisPos = QwtScaleDraw::BottomScale;
            break;
        }
        safeApp->showAxisPageFromAxisDialog(axisPos);
        break;
    }
    case TargetCurve: {
        const int resolved = resolveMasterCurveIndex(safeG.data(), curveIdx);
        const int key = (resolved >= 0 && resolved < safeG->curves())
                ? int(safeG->curveKey(resolved))
                : -1;
        safeApp->showPlotDialog(key);
        break;
    }
    case TargetLegend:
        if (markerKey >= 0) {
            safeG->setSelectedMarker(markerKey);
            if (leg && leg == safeG->legend() && safeApp->graphInspectorDock()) {
                GraphInspectorDock *dock = safeApp->graphInspectorDock();
                dock->setCollapsedRail(false);
                dock->show();
                dock->raise();
                dock->switchToInspectorPage(GraphInspectorDock::PageTabLegend);
                dock->syncInspectorFromSelection();
            } else {
                safeApp->showTextDialog();
            }
        }
        break;
    case TargetArrow:
        if (arrowKey >= 0) {
            safeG->setSelectedMarker(arrowKey);
            safeApp->showLineDialog();
        }
        break;
    case TargetReferenceLine:
        if (refIdx >= 0 && refIdx < safeG->referenceLines().size()) {
            safeG->setCurrentSelection({ Graph::GraphSelection::ReferenceLine, refIdx, -1 });
            if (GraphInspectorDock *dock = safeApp->graphInspectorDock()) {
                dock->setCollapsedRail(false);
                dock->show();
                dock->raise();
                dock->switchToInspectorPage(GraphInspectorDock::PageTabLegend);
                dock->syncInspectorFromSelection();
            }
        }
        break;
    }
}

void GraphMiniToolbar::onCurveOpenPointTable()
{
    if (!d_graph || d_curve_index < 0 || d_curve_index >= d_graph->curves())
        return;
    ApplicationWindow *app = findAppWindow(d_graph);
    if (!app)
        return;
    DataCurve *dc = dynamic_cast<DataCurve *>(d_graph->curve(d_curve_index));
    const int tblRow = (dc && d_curve_point_index >= 0) ? dc->tableRow(d_curve_point_index) : -1;
    QPointer<Graph> safeG(d_graph);
    const int ci = d_curve_index;
    cancelScheduledAndHide();
    if (!safeG)
        return;
    if (QAction *actWs = app->findChild<QAction *>(QStringLiteral("actionShowCurveWorksheet")))
        actWs->setProperty("_targetRow", tblRow);
    app->showCurveWorksheet(safeG.data(), ci);
}

void GraphMiniToolbar::onCurveToggleMaskPoint()
{
    if (!d_graph || d_curve_index < 0 || d_curve_index >= d_graph->curves()
        || d_curve_point_index < 0)
        return;
    DataCurve *dc = dynamic_cast<DataCurve *>(d_graph->curve(d_curve_index));
    if (!dc || d_curve_point_index >= dc->dataSize())
        return;
    const int pt = d_curve_point_index;
    const bool masked = dc->isPointMasked(pt);
    if (d_graph->runWithColumnMaskUndo(masked ? tr("Unmask Point") : tr("Mask Point"),
                                       QList<DataCurve *>() << dc,
                                       [&]() { dc->maskPoint(pt, !masked); })) {
        d_graph->updateStatReferenceLines();
        d_graph->replot();
        d_graph->notifyChanges();
        if (ApplicationWindow *app = findAppWindow(d_graph)) {
            if (GraphInspectorDock *dock = app->graphInspectorDock())
                dock->syncInspectorFromSelection();
        }
    }
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onArrowPickColor()
{
    if (!d_graph)
        return;
    ArrowMarker *arr = d_graph->arrow(d_arrow_key);
    if (!arr)
        return;
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> safeG(d_graph);
    const long key = d_arrow_key;
    const QColor picked = pickColorWithPalettePopup(
            qobject_cast<QWidget *>(sender()), arr->color(), tr("Select Color"));
    if (!self || !picked.isValid() || !safeG || d_graph != safeG || d_target != TargetArrow
        || d_arrow_key != key) {
        return;
    }
    arr = safeG->arrow(key);
    if (!arr || picked == arr->color())
        return;
    const QString beforeSnap = beginGraphUndo();
    arr->setColor(picked);
    safeG->replot();
    safeG->notifyChanges();
    commitGraphUndo(tr("Change Arrow Color"), beforeSnap);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onArrowPickWidth()
{
    if (!d_graph)
        return;
    ArrowMarker *arr = d_graph->arrow(d_arrow_key);
    if (!arr)
        return;
    QMenu menu;
    const double curW = arr->widthF();
    for (double w : { 0.5, 1.0, 1.5, 2.0, 3.0, 4.0, 6.0 }) {
        QAction *act = menu.addAction(QStringLiteral("%1 pt").arg(formatCompactPt(w)));
        act->setData(w);
        act->setCheckable(true);
        act->setChecked(qAbs(curW - w) < 0.06);
    }
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> graph(d_graph);
    const long key = d_arrow_key;
    QAction *picked = execNonOverlappingMenu(menu, qobject_cast<QWidget *>(sender()));
    if (!self)
        return;
    d_in_modal_dialog = false;
    if (!picked || !graph || d_graph != graph || d_target != TargetArrow || d_arrow_key != key)
        return;
    arr = graph->arrow(key);
    if (!arr)
        return;
    const QString beforeSnap = beginGraphUndo();
    arr->setWidthF(picked->data().toDouble());
    graph->replot();
    graph->notifyChanges();
    commitGraphUndo(tr("Change Arrow Width"), beforeSnap);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onArrowPickLineStyle()
{
    if (!d_graph)
        return;
    ArrowMarker *arr = d_graph->arrow(d_arrow_key);
    if (!arr)
        return;
    const Qt::PenStyle cur = arr->style();
    QMenu menu;
    const QStringList names = { tr("Solid"), tr("Dash"), tr("Dot"), tr("Dash dot") };
    const Qt::PenStyle styles[] = { Qt::SolidLine, Qt::DashLine, Qt::DotLine, Qt::DashDotLine };
    for (int i = 0; i < names.size(); ++i) {
        QAction *act = menu.addAction(names[i]);
        act->setData(int(styles[i]));
        act->setCheckable(true);
        act->setChecked(cur == styles[i]);
    }
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> graph(d_graph);
    const long key = d_arrow_key;
    QAction *picked = execNonOverlappingMenu(menu, qobject_cast<QWidget *>(sender()));
    if (!self)
        return;
    d_in_modal_dialog = false;
    if (!picked || !graph || d_graph != graph || d_target != TargetArrow || d_arrow_key != key)
        return;
    arr = graph->arrow(key);
    if (!arr)
        return;
    const QString beforeSnap = beginGraphUndo();
    arr->setStyle(static_cast<Qt::PenStyle>(picked->data().toInt()));
    graph->replot();
    graph->notifyChanges();
    commitGraphUndo(tr("Change Arrow Style"), beforeSnap);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onArrowToggleStartHead()
{
    if (!d_graph)
        return;
    ArrowMarker *arr = d_graph->arrow(d_arrow_key);
    if (!arr)
        return;
    const QString beforeSnap = beginGraphUndo();
    arr->drawStartArrow(!arr->hasStartArrow());
    d_graph->replot();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Toggle Start Arrowhead"), beforeSnap);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onArrowToggleEndHead()
{
    if (!d_graph)
        return;
    ArrowMarker *arr = d_graph->arrow(d_arrow_key);
    if (!arr)
        return;
    const QString beforeSnap = beginGraphUndo();
    arr->drawEndArrow(!arr->hasEndArrow());
    d_graph->replot();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Toggle End Arrowhead"), beforeSnap);
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onArrowDelete()
{
    if (!d_graph)
        return;
    ArrowMarker *arr = d_graph->arrow(d_arrow_key);
    if (!arr)
        return;
    QPointer<Graph> safeG(d_graph);
    const long key = d_arrow_key;
    const QString beforeSnap = beginGraphUndo();
    cancelScheduledAndHide();
    if (!safeG || !safeG->arrow(key))
        return;
    safeG->setSelectedMarker(key);
    safeG->removeMarker();
    safeG->setCurrentSelection({ Graph::GraphSelection::None, -1, -1 });
    if (MultiLayer *ml = safeG->multiLayerParent()) {
        if (!beforeSnap.isEmpty())
            ml->pushUndoSnapshot(tr("Delete Annotation"), beforeSnap);
    }
    if (ApplicationWindow *app = findAppWindow(safeG)) {
        if (GraphInspectorDock *dock = app->graphInspectorDock())
            dock->refreshAll();
    }
}

void GraphMiniToolbar::onRefLineToggleOrientation()
{
    if (!d_graph || d_ref_line_index < 0 || d_ref_line_index >= d_graph->referenceLines().size())
        return;
    const QString beforeSnap = beginGraphUndo();
    Graph::ReferenceLineSpec spec = d_graph->referenceLines().at(d_ref_line_index);
    spec.orientation = (spec.orientation == 0) ? 1 : 0;
    d_graph->updateReferenceLine(d_ref_line_index, spec);
    d_graph->replot();
    d_graph->notifyChanges();
    commitGraphUndo(tr("Edit Reference Line"), beforeSnap);
    if (ApplicationWindow *app = findAppWindow(d_graph)) {
        if (GraphInspectorDock *dock = app->graphInspectorDock())
            dock->syncInspectorFromSelection();
    }
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onRefLineEditValue()
{
    if (!d_graph || d_ref_line_index < 0 || d_ref_line_index >= d_graph->referenceLines().size())
        return;
    if (ApplicationWindow::isNonInteractiveContext(d_graph))
        return;
    const Graph::ReferenceLineSpec cur = d_graph->referenceLines().at(d_ref_line_index);
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> graph(d_graph);
    const int idx = d_ref_line_index;
    bool ok = false;
    d_in_modal_dialog = true;
    double nextVal = cur.value;
    const QString shown = QString::number(cur.value, 'g', 15);
    const QString typed = QInputDialog::getText(
            nullptr, tr("Edit Reference Line"),
            cur.orientation == 0 ? tr("Y value:") : tr("X value:"), QLineEdit::Normal, shown, &ok);
    QString error;
    if (ok && typed != shown && !evalAxisScalarExpr(typed, &nextVal, &error)) {
        ok = false;
        SafeModal::warning(nullptr, tr("Edit Reference Line"), error);
    }
    if (!self)
        return;
    d_in_modal_dialog = false;
    if (!ok || !graph || d_graph != graph || d_target != TargetReferenceLine
        || d_ref_line_index != idx || idx < 0 || idx >= graph->referenceLines().size())
        return;
    Graph::ReferenceLineSpec spec = graph->referenceLines().at(idx);
    spec.statMode.clear();
    spec.value = nextVal;
    const QString beforeSnap = beginGraphUndo();
    graph->updateReferenceLine(idx, spec);
    graph->replot();
    graph->notifyChanges();
    commitGraphUndo(tr("Edit Reference Line"), beforeSnap);
    if (ApplicationWindow *app = findAppWindow(graph)) {
        if (GraphInspectorDock *dock = app->graphInspectorDock())
            dock->syncInspectorFromSelection();
    }
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onRefLinePickColor()
{
    if (!d_graph || d_ref_line_index < 0 || d_ref_line_index >= d_graph->referenceLines().size())
        return;
    Graph::ReferenceLineSpec spec = d_graph->referenceLines().at(d_ref_line_index);
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> safeG(d_graph);
    const int idx = d_ref_line_index;
    const QColor picked = pickColorWithPalettePopup(
            qobject_cast<QWidget *>(sender()), spec.color, tr("Select Color"));
    if (!self || !picked.isValid() || !safeG || d_graph != safeG
        || d_target != TargetReferenceLine || d_ref_line_index != idx || idx < 0
        || idx >= safeG->referenceLines().size()) {
        return;
    }
    spec = safeG->referenceLines().at(idx);
    if (picked == spec.color)
        return;
    const QString beforeSnap = beginGraphUndo();
    spec.color = picked;
    safeG->updateReferenceLine(idx, spec);
    safeG->replot();
    safeG->notifyChanges();
    commitGraphUndo(tr("Edit Reference Line"), beforeSnap);
    if (ApplicationWindow *app = findAppWindow(safeG)) {
        if (GraphInspectorDock *dock = app->graphInspectorDock())
            dock->syncInspectorFromSelection();
    }
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onRefLinePickLineStyle()
{
    if (!d_graph || d_ref_line_index < 0 || d_ref_line_index >= d_graph->referenceLines().size())
        return;
    const Qt::PenStyle cur = d_graph->referenceLines().at(d_ref_line_index).style;
    QMenu menu;
    const QStringList names = { tr("Solid"), tr("Dash"), tr("Dot"), tr("Dash dot") };
    const Qt::PenStyle styles[] = { Qt::SolidLine, Qt::DashLine, Qt::DotLine, Qt::DashDotLine };
    for (int i = 0; i < names.size(); ++i) {
        QAction *act = menu.addAction(names[i]);
        act->setData(int(styles[i]));
        act->setCheckable(true);
        act->setChecked(cur == styles[i]);
    }
    QPointer<GraphMiniToolbar> self(this);
    QPointer<Graph> graph(d_graph);
    const int idx = d_ref_line_index;
    QAction *picked = execNonOverlappingMenu(menu, qobject_cast<QWidget *>(sender()));
    if (!self)
        return;
    d_in_modal_dialog = false;
    if (!picked || !graph || d_graph != graph || d_target != TargetReferenceLine
        || d_ref_line_index != idx || idx < 0 || idx >= graph->referenceLines().size())
        return;
    Graph::ReferenceLineSpec spec = graph->referenceLines().at(idx);
    spec.style = static_cast<Qt::PenStyle>(picked->data().toInt());
    const QString beforeSnap = beginGraphUndo();
    graph->updateReferenceLine(idx, spec);
    graph->replot();
    graph->notifyChanges();
    commitGraphUndo(tr("Edit Reference Line"), beforeSnap);
    if (ApplicationWindow *app = findAppWindow(graph)) {
        if (GraphInspectorDock *dock = app->graphInspectorDock())
            dock->syncInspectorFromSelection();
    }
    rebuildCurrentButtons();
    adjustSize();
    reclampToAvailableBounds();
}

void GraphMiniToolbar::onRefLineDelete()
{
    if (!d_graph || d_ref_line_index < 0 || d_ref_line_index >= d_graph->referenceLines().size())
        return;
    QPointer<Graph> safeG(d_graph);
    const int idx = d_ref_line_index;
    const QString beforeSnap = beginGraphUndo();
    cancelScheduledAndHide();
    if (!safeG || idx < 0 || idx >= safeG->referenceLines().size())
        return;
    safeG->removeReferenceLine(idx);
    safeG->setCurrentSelection({ Graph::GraphSelection::None, -1, -1 });
    safeG->replot();
    safeG->notifyChanges();
    if (MultiLayer *ml = safeG->multiLayerParent()) {
        if (!beforeSnap.isEmpty())
            ml->pushUndoSnapshot(tr("Delete Reference Line"), beforeSnap);
    }
    if (ApplicationWindow *app = findAppWindow(safeG)) {
        if (GraphInspectorDock *dock = app->graphInspectorDock())
            dock->refreshAll();
    }
}
