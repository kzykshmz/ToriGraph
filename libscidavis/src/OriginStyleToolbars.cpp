/***************************************************************************
    File                 : OriginStyleToolbars.cpp
    Project              : ToriGraph
    Description          : 6 OriginPro 2021-compatible toolbars
                           (Standard, Column, Format, Tools, 2D Graphs, Graph)
                           with live selection sync, Undo support, and Style Presets
 ***************************************************************************/

#include "OriginStyleUiManager.h"
#include "OriginStyleSideRail.h"

#include "ApplicationWindow.h"
#include "future/table/AsciiTableImportFilter.h"
#include "ArrowMarker.h"
#include "CanvasInlineTextEditor.h"
#include "ColorHistory.h"
#include "CurveStyleOps.h"
#include "Graph.h"
#include "GraphInspectorDock.h"
#include "GraphMiniToolbar.h"
#include "I18nJapanese.h"
#include "IconLoader.h"
#include "Legend.h"
#include "MenuDisposal.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "MyWidget.h"
#include "Plot.h"
#include "PlotCurve.h"
#include "PlotStyleLimits.h"
#include "QwtErrorPlotCurve.h"
#include "Table.h"
#include "future/core/column/Column.h"
#include "future/matrix/future_Matrix.h"
#include "future/table/future_Table.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QVBoxLayout>
#include <QPlainTextEdit>
#include <QSet>
#include <QSignalBlocker>
#include <QStyleOptionToolButton>
#include <QTableView>
#include <QToolBar>
#include <QToolButton>
#include <QUndoCommand>
#include <QUndoStack>

#include <qwt_plot.h>
#include <qwt_plot_curve.h>
#include <qwt_symbol.h>
#include <qwt_text.h>

#include <algorithm>
#include <cmath>
#include <mutex>

namespace {

static QString formatOriginDisabledTip(const QString &baseTip, bool enabled,
                                      const QString &disabledReason)
{
    if (enabled || disabledReason.trimmed().isEmpty())
        return baseTip;
    return QStringLiteral("%1 — %2").arg(baseTip, disabledReason);
}

void registerOriginToolbarTranslations()
{
    static std::once_flag s_once;
    std::call_once(s_once, []() {
        auto reg = [](const char *src, const char *ja) {
            ToriGraphFullJapaneseTranslator::registerContextTranslation(
                    QStringLiteral("OriginStyleUiManager"), QString::fromUtf8(src),
                    QString::fromUtf8(ja));
        };
        reg("Standard", "標準");
        reg("Column", "列");
        reg("Format", "書式");
        reg("ToriGraph", "ToriGraph");
        reg("Tools", "ツール");
        reg("2D Graphs", "2Dグラフ");
        reg("Graph", "グラフ");
        reg("Import...", "インポート...");
        reg("Import ASCII / CSV...", "ASCII / CSV インポート...");
        reg("Import Excel (.xlsx)...", "Excel (.xlsx) インポート...");
        reg("Import Origin Project (.opj/.opju)...", "Origin プロジェクト (.opj/.opju) インポート...");
        reg("Switch UI", "UI 切替");
        reg("UI", "UI");
        reg("Switch to ToriGraph UI (Ribbon)", "ToriGraph UI (リボン) に切替");
        reg("Switch to ToriGraph Ribbon UI?\n\nYou can return to GUI 1.0.0 anytime from View -> UI Style.",
            "ToriGraph リボン UI に切り替えますか？\n\n「表示」→「UIスタイル」からいつでも GUI 1.0.0 に戻せます。");
        reg("Subwindow Workspace (MDI)", "サブウィンドウ表示 (MDI)");
        reg("ISIJ Style", "ISIJ様式");
        reg("Slide Style", "スライド様式");
        reg("Add Column", "列を追加");
        reg("Set Column Values / Formula...", "列値の設定...");
        reg("Sort Ascending", "昇順ソート");
        reg("Sort Descending", "降順ソート");
        reg("Descriptive Statistics", "基本統計量");
        reg("Font Family", "フォント");
        reg("Font Size", "フォントサイズ");
        reg("Bold", "太字");
        reg("Italic", "斜体");
        reg("Underline", "下線");
        reg("Subscript", "下付き");
        reg("Superscript", "上付き");
        reg("Greek & Symbol", "ギリシャ文字・記号");
        reg("Line / Stroke Color", "線色 / 文字色");
        reg("Fill Color", "塗りつぶし色");
        reg("Line Width", "線幅");
        reg("Line Style", "線種");
        reg("Symbol Shape", "シンボル形状");
        reg("Symbol Size", "シンボルサイズ");
        reg("ISIJ 85mm", "ISIJ 85mm");
        reg("28pt Slide", "28pt スライド");
        reg("85mm", "85mm");
        reg("28pt", "28pt");
        reg("ISIJ 85mm Preset", "ISIJ 85mm 様式適用");
        reg("28pt Slide Preset", "28pt スライド様式適用");
        reg("Apply ISIJ International 85mm Journal Preset", "ISIJ International 85mm 論文体裁を適用");
        reg("Apply 28pt Presentation Slide Preset", "28pt プレゼン用スライド体裁を適用");
        reg("Hollow (White)", "中抜き (白)");
        reg("No Fill", "塗りつぶしなし");
        reg("More Colors...", "その他の色...");
        reg("Solid", "実線");
        reg("Dash", "破線");
        reg("Dot", "点線");
        reg("DashDot", "一点鎖線");
        reg("DashDotDot", "二点鎖線");
        reg("None", "なし");
        reg("Circle", "円");
        reg("Square", "四角形");
        reg("Up Triangle", "上三角");
        reg("Down Triangle", "下三角");
        reg("Diamond", "ひし形");
        reg("Star", "星");
        reg("Cross", "バツ");
        reg("Rescale All", "再スケール");
        reg("Mask Region (ROI)", "領域マスク (ROI)");
        reg("Unmask Region (ROI)", "領域マスク解除 (ROI)");
        reg("Object Manager", "オブジェクトマネージャ");
        reg("Arrange Side by Side", "左右に並べて表示");
        reg("Arrange Data and Graph Windows Side by Side",
            "データ表とグラフを左右に並べて表示");
    });
}

QIcon makeSideBySideToolbarIcon(int logicalSize = 26)
{
    QIcon icon;
    for (int dpr : { 1, 2 }) {
        QPixmap pm(logicalSize * dpr, logicalSize * dpr);
        pm.setDevicePixelRatio(dpr);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        const qreal s = logicalSize;
        const QRectF leftWin(2.5, 4.5, s * 0.40 - 1.5, s - 9.0);
        const QRectF rightWin(s * 0.40 + 3.0, 4.5, s * 0.60 - 5.5, s - 9.0);
        p.setPen(QPen(QColor(0x33, 0x41, 0x55), 1.3));
        p.setBrush(QColor(0xF8, 0xFA, 0xFC));
        p.drawRoundedRect(leftWin, 2.0, 2.0);
        p.drawRoundedRect(rightWin, 2.0, 2.0);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0x64, 0x74, 0x8B));
        p.drawRect(QRectF(leftWin.left() + 0.7, leftWin.top() + 0.7,
                          leftWin.width() - 1.4, 3.2));
        p.setBrush(QColor(0x02, 0x84, 0xC7));
        p.drawRect(QRectF(rightWin.left() + 0.7, rightWin.top() + 0.7,
                          rightWin.width() - 1.4, 3.2));
        p.setPen(QPen(QColor(0x94, 0xA3, 0xB8), 0.9));
        p.drawLine(QPointF(leftWin.left() + 2.0, leftWin.top() + 8.0),
                   QPointF(leftWin.right() - 2.0, leftWin.top() + 8.0));
        p.drawLine(QPointF(leftWin.left() + 2.0, leftWin.top() + 12.0),
                   QPointF(leftWin.right() - 2.0, leftWin.top() + 12.0));
        p.setPen(QPen(QColor(0x02, 0x84, 0xC7), 1.25));
        const qreal rx = rightWin.left() + 2.2;
        const qreal rw = rightWin.width() - 4.4;
        const qreal ry = rightWin.bottom() - 2.6;
        const qreal rh = rightWin.height() - 8.2;
        const QPointF p0(rx, ry - rh * 0.15);
        const QPointF p1(rx + rw * 0.35, ry - rh * 0.65);
        const QPointF p2(rx + rw * 0.65, ry - rh * 0.35);
        const QPointF p3(rx + rw, ry - rh * 0.90);
        p.drawLine(p0, p1);
        p.drawLine(p1, p2);
        p.drawLine(p2, p3);
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

QIcon makeColorSwatchIcon(const QColor &c, int size = 18)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, false);
    if (c.isValid() && c.alpha() > 0) {
        p.fillRect(1, 1, size - 2, size - 2, c);
    } else {
        p.fillRect(1, 1, size - 2, size - 2, Qt::white);
        p.setPen(QColor(0xDC, 0x26, 0x26));
        p.drawLine(2, size - 3, size - 3, 2);
    }
    p.setPen(QColor(0x64, 0x74, 0x8B));
    p.drawRect(0, 0, size - 1, size - 1);
    return QIcon(pm);
}

QIcon makeHollowSymbolSwatchIcon(int size = 18)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(Qt::white);
    p.setPen(QPen(QColor(0x1E, 0x29, 0x3B), 1.5));
    p.drawEllipse(QRectF(2.5, 2.5, size - 5.0, size - 5.0));
    return QIcon(pm);
}

QIcon makeLineWidthIcon(double pt)
{
    QPixmap pm(28, 18);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPen pen(QColor(0x1E, 0x29, 0x3B), qBound(0.8, pt * 1.1, 6.0));
    pen.setCapStyle(Qt::FlatCap);
    p.setPen(pen);
    p.drawLine(QPointF(2, 9), QPointF(26, 9));
    return QIcon(pm);
}

QIcon makeLineStyleIcon(Qt::PenStyle style)
{
    QPixmap pm(32, 18);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    if (style == Qt::NoPen) {
        p.setPen(QColor(0x94, 0xA3, 0xB8));
        p.drawLine(4, 3, 28, 15);
        p.drawLine(4, 15, 28, 3);
    } else {
        QPen pen(QColor(0x1E, 0x29, 0x3B), 1.6, style);
        p.setPen(pen);
        p.drawLine(2, 9, 30, 9);
    }
    return QIcon(pm);
}

class OriginSplitArrowPainter : public QObject
{
public:
    explicit OriginSplitArrowPainter(QObject *parent = nullptr) : QObject(parent) { }

    static OriginSplitArrowPainter *instance()
    {
        static QPointer<OriginSplitArrowPainter> s_inst;
        if (!s_inst)
            s_inst = new OriginSplitArrowPainter(QCoreApplication::instance());
        return s_inst.data();
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (!event || event->type() != QEvent::Paint)
            return false;
        auto *tb = qobject_cast<QToolButton *>(watched);
        if (!tb || tb->popupMode() != QToolButton::MenuButtonPopup
            || tb->width() < 12 || tb->height() < 8 || d_painting.contains(tb)) {
            return false;
        }

        d_painting.insert(tb);
        QCoreApplication::sendEvent(tb, event);
        d_painting.remove(tb);

        QStyleOptionToolButton opt;
        opt.initFrom(tb);
        opt.features = QStyleOptionToolButton::MenuButtonPopup;
        opt.subControls = QStyle::SC_All;
        QRect menuR = tb->style()->subControlRect(QStyle::CC_ToolButton, &opt,
                                                  QStyle::SC_ToolButtonMenu, tb);
        if (!menuR.isValid() || menuR.width() < 6 || menuR.height() < 6)
            menuR = QRect(tb->width() - 11, 1, 10, qMax(6, tb->height() - 2));

        QPainter painter(tb);
        if (!painter.isActive())
            return true;
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QColor col = tb->isEnabled() ? QColor(0x33, 0x41, 0x55) : QColor(0x94, 0xA3, 0xB8);
        painter.setPen(Qt::NoPen);
        painter.setBrush(col);
        const qreal cx = QRectF(menuR).center().x();
        const qreal cy = QRectF(menuR).center().y();
        const QPointF pts[3] = {
            QPointF(cx - 2.5, cy - 1.5),
            QPointF(cx + 2.5, cy - 1.5),
            QPointF(cx, cy + 1.5)
        };
        painter.drawPolygon(pts, 3);
        return true;
    }

private:
    QSet<const QWidget *> d_painting;
};

int resolvedTargetCurveIndex(Graph *g)
{
    if (!g || g->curves() <= 0)
        return -1;
    const Graph::GraphSelection sel = g->currentSelection();
    if (sel.kind == Graph::GraphSelection::Curve && sel.primaryId >= 0
        && sel.primaryId < g->curves()) {
        return sel.primaryId;
    }
    if (sel.kind == Graph::GraphSelection::ErrorBars && sel.primaryId >= 0
        && sel.primaryId < g->curves()) {
        if (auto *err = dynamic_cast<QwtErrorPlotCurve *>(g->curve(sel.primaryId))) {
            if (DataCurve *mc = err->masterCurve()) {
                for (int i = 0; i < g->curves(); ++i) {
                    if (g->curve(i) == mc)
                        return i;
                }
            }
        }
        return sel.primaryId;
    }
    const int selIdx = g->selectedCurveIndex();
    if (selIdx >= 0 && selIdx < g->curves())
        return selIdx;
    return 0;
}

void setAxisTitleColorById(Graph *g, int axisId, const QColor &c)
{
    if (!g)
        return;
    g->setAxisColorManual(axisId, true);
    switch (axisId) {
    case QwtPlot::xBottom:
        g->setXAxisTitleColor(c);
        break;
    case QwtPlot::yLeft:
        g->setYAxisTitleColor(c);
        break;
    case QwtPlot::yRight:
        g->setRightAxisTitleColor(c);
        break;
    case QwtPlot::xTop:
        g->setTopAxisTitleColor(c);
        break;
    default:
        break;
    }
}

void setAxisLineAndTickColorById(Graph *g, int axisId, const QColor &c)
{
    if (!g || axisId < 0 || axisId >= 4)
        return;
    g->setAxisColorManual(axisId, true);
    QStringList axisCols = g->axesColors();
    while (axisCols.size() < 4)
        axisCols.append(QStringLiteral("#000000"));
    axisCols[axisId] = c.name();
    g->setAxesColors(axisCols);

    QStringList numCols = g->axesNumColors();
    while (numCols.size() < 4)
        numCols.append(QStringLiteral("#000000"));
    numCols[axisId] = c.name();
    g->setAxesNumColors(numCols);
}

QFont tableDisplayFont(Table *tbl)
{
    if (!tbl)
        return QFont();
    if (QTableView *tv = tbl->findChild<QTableView *>())
        return tv->font();
    return tbl->font();
}

QColor tableDisplayTextColor(Table *tbl)
{
    if (!tbl)
        return QColor(Qt::black);
    if (tbl->d_future_table) {
        const QVariant v = tbl->d_future_table->property("_tg_text_color");
        if (v.canConvert<QColor>() && v.value<QColor>().isValid())
            return v.value<QColor>();
    }
    if (QTableView *tv = tbl->findChild<QTableView *>())
        return tv->palette().color(QPalette::Text);
    return QColor(Qt::black);
}

QColor tableDisplayBgColor(Table *tbl)
{
    if (!tbl)
        return QColor(Qt::white);
    if (tbl->d_future_table) {
        const QVariant v = tbl->d_future_table->property("_tg_bg_color");
        if (v.canConvert<QColor>() && v.value<QColor>().isValid())
            return v.value<QColor>();
    }
    return QColor(Qt::white);
}

class TableFormatUndoCmd : public QUndoCommand
{
public:
    enum Kind { Font, TextColor, BgColor };
    TableFormatUndoCmd(Table *tbl, Kind kind, const QVariant &oldVal, const QVariant &newVal,
                       const QString &text)
        : QUndoCommand(text), d_tbl(tbl), d_kind(kind), d_old(oldVal), d_new(newVal)
    {
    }
    void undo() override { apply(d_old); }
    void redo() override { apply(d_new); }

private:
    void apply(const QVariant &v)
    {
        if (!d_tbl)
            return;
        if (d_kind == Font)
            d_tbl->setTextFont(v.value<QFont>());
        else if (d_kind == TextColor)
            d_tbl->setTextColor(v.value<QColor>());
        else if (d_kind == BgColor)
            d_tbl->setBackgroundColor(v.value<QColor>());
        d_tbl->notifyChanges();
    }

    QPointer<Table> d_tbl;
    Kind d_kind;
    QVariant d_old;
    QVariant d_new;
};

bool isInlineFormatTextField(QWidget *fw, int *subRowOut = nullptr)
{
    if (!fw)
        return false;
    if (CanvasInlineTextEditor::activeEditor())
        return true;
    if (fw->objectName() == QLatin1String("TableSubHeaderInlineEditor")) {
        if (subRowOut)
            *subRowOut = fw->property("_tg_subrow").toInt();
        return true;
    }
    return false;
}

} // namespace

namespace {

QString cleanActionLabelForToolbarTip(const QAction *act, const QString &fallback)
{
    if (!act)
        return fallback;
    QString raw = act->text();
    if (raw.isEmpty())
        raw = act->toolTip();
    if (raw.isEmpty())
        raw = fallback;
    // Strip Japanese-style mnemonic suffix "(&X)" (and "(X)" if single-char mnemonic)
    static const QRegularExpression jaMnemRe(QStringLiteral("\\(&[A-Za-z0-9]\\)"));
    raw.remove(jaMnemRe);
    QString out;
    out.reserve(raw.size());
    for (int i = 0; i < raw.size(); ++i) {
        const QChar ch = raw.at(i);
        if (ch == QLatin1Char('&')) {
            if (i + 1 < raw.size() && raw.at(i + 1) == QLatin1Char('&')) {
                out.append(QLatin1Char('&'));
                ++i;
            }
            continue;
        }
        out.append(ch);
    }
    out = out.trimmed();
    return out.isEmpty() ? fallback : out;
}

} // namespace

void OriginStyleUiManager::buildOriginToolbars()
{
    if (!d_app)
        return;
    registerOriginToolbarTranslations();

    auto makeToolbar = [this](const QString &objName, const QString &title,
                              Qt::ToolBarArea area) -> QToolBar * {
        QToolBar *tb = new QToolBar(title, d_app);
        tb->setObjectName(objName);
        tb->setAccessibleName(title);
        tb->setProperty("originStyleToolbar", true);
        tb->setIconSize(QSize(26, 26));
        tb->setMovable(true);
        tb->setFloatable(true);
        d_app->addToolBar(area, tb);
        connect(tb, &QToolBar::visibilityChanged, this, [this, tb](bool vis) {
            if (d_active && !d_programmatic_tb_vis)
                d_toolbar_user_visible.insert(tb, vis);
        });
        return tb;
    };

    auto addMirroredBtn = [this](QToolBar *tb, QAction *act, const QString &objName,
                                 const QString &iconId, const QString &fallbackTip) -> QToolButton * {
        if (!tb)
            return nullptr;
        const QSize iconSz = tb->iconSize().isValid() ? tb->iconSize() : QSize(26, 26);
        QToolButton *btn = new QToolButton(tb);
        btn->setObjectName(objName);
        btn->setAutoRaise(true);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setIconSize(iconSz);

        if (!iconId.isEmpty()) {
            btn->setIcon(IconLoader::duotoneIcon(iconId, iconSz.width(), false));
            // Keeps upgradeAllWindowIcons() from guessing another icon from the tooltip.
            btn->setProperty("_tg_duotone_id", iconId);
        } else if (act && !act->icon().isNull()) {
            btn->setIcon(act->icon());
        }

        if (act) {
            btn->setCheckable(act->isCheckable());
            btn->setChecked(act->isChecked());
            btn->setEnabled(act->isEnabled());
            QString tip = cleanActionLabelForToolbarTip(act, fallbackTip);
            if (!act->shortcut().isEmpty())
                tip += QStringLiteral(" (%1)").arg(act->shortcut().toString(QKeySequence::NativeText));
            btn->setToolTip(tip);
            btn->setAccessibleName(cleanActionLabelForToolbarTip(act, fallbackTip));
            connect(btn, &QToolButton::clicked, act, [act]() {
                if (act->isEnabled())
                    act->trigger();
            });
            connect(act, &QAction::changed, this, [this]() {
                if (d_active)
                    syncMirroredButtons();
            });
        } else {
            btn->setEnabled(false);
            btn->setToolTip(fallbackTip);
            btn->setAccessibleName(fallbackTip);
        }

        d_mirrored_buttons.append({ btn, act, iconId, fallbackTip });
        tb->addWidget(btn);
        return btn;
    };

    auto addDirectBtn = [](QToolBar *tb, const QString &objName, const QString &iconId,
                           const QString &tip, const std::function<void()> &onClick,
                           bool checkable = false) -> QToolButton * {
        const QSize iconSz = (tb && tb->iconSize().isValid()) ? tb->iconSize() : QSize(26, 26);
        QToolButton *btn = new QToolButton(tb);
        btn->setObjectName(objName);
        btn->setAccessibleName(tip);
        btn->setToolTip(tip);
        btn->setAutoRaise(true);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setIconSize(iconSz);
        btn->setCheckable(checkable);
        if (!iconId.isEmpty()) {
            btn->setIcon(IconLoader::duotoneIcon(iconId, iconSz.width(), false));
            btn->setProperty("_tg_duotone_id", iconId);
        }
        if (onClick)
            QObject::connect(btn, &QToolButton::clicked, btn, [onClick]() { onClick(); });
        tb->addWidget(btn);
        return btn;
    };

    // -------------------------------------------------------------------------
    // 1. Standard Toolbar (Top Row 1)
    // -------------------------------------------------------------------------
    d_tb_standard =
            makeToolbar(QStringLiteral("OriginToolbar_Standard"), tr("Standard"), Qt::TopToolBarArea);
    addMirroredBtn(d_tb_standard, d_app->actionNewProject, QStringLiteral("OriginTbStd_NewProjectBtn"),
                   QString(), tr("New Project"));
    addMirroredBtn(d_tb_standard, d_app->actionNewTable, QStringLiteral("OriginTbStd_NewTableBtn"),
                   QString(), tr("New Worksheet"));
    addMirroredBtn(d_tb_standard, d_app->actionNewGraph, QStringLiteral("OriginTbStd_NewGraphBtn"),
                   QString(), tr("New Graph"));
    addMirroredBtn(d_tb_standard, d_app->actionNewMatrix, QStringLiteral("OriginTbStd_NewMatrixBtn"),
                   QString(), tr("New Matrix"));
    addMirroredBtn(d_tb_standard, d_app->actionOpen, QStringLiteral("OriginTbStd_OpenBtn"), QString(),
                   tr("Open Project"));

    d_std_import_btn = new QToolButton(d_tb_standard);
    d_std_import_btn->setObjectName(QStringLiteral("OriginTbStd_ImportBtn"));
    d_std_import_btn->setAccessibleName(tr("Import..."));
    d_std_import_btn->setToolTip(tr("Import..."));
    d_std_import_btn->setAutoRaise(true);
    d_std_import_btn->setFocusPolicy(Qt::NoFocus);
    d_std_import_btn->setIconSize(QSize(26, 26));
    d_std_import_btn->setPopupMode(QToolButton::MenuButtonPopup);
    if (d_app->actionLoad && !d_app->actionLoad->icon().isNull())
        d_std_import_btn->setIcon(d_app->actionLoad->icon());
    else
        d_std_import_btn->setIcon(IconLoader::duotoneIcon(QStringLiteral("import"), 26, false));

    d_std_import_menu = new QMenu(d_std_import_btn);
    d_std_import_menu->setObjectName(QStringLiteral("OriginTbStd_ImportMenu"));
    if (d_app->actionLoad) {
        QAction *impCsv = d_std_import_menu->addAction(tr("Import ASCII / CSV..."));
        impCsv->setObjectName(QStringLiteral("OriginTbStd_ImportCsvAct"));
        connect(impCsv, &QAction::triggered, d_app->actionLoad, &QAction::trigger);
        connect(d_std_import_btn, &QToolButton::clicked, d_app->actionLoad, &QAction::trigger);
    }
    if (QAction *actExcel = d_app->findChild<QAction *>(QStringLiteral("actionImportExcel"))) {
        QAction *impXlsx = d_std_import_menu->addAction(tr("Import Excel (.xlsx)..."));
        impXlsx->setObjectName(QStringLiteral("OriginTbStd_ImportExcelAct"));
        connect(impXlsx, &QAction::triggered, actExcel, &QAction::trigger);
    }
    if (d_act_import_opj) {
        QAction *impOpj = d_std_import_menu->addAction(tr("Import Origin Project (.opj/.opju)..."));
        impOpj->setObjectName(QStringLiteral("OriginTbStd_ImportOpjAct"));
        connect(impOpj, &QAction::triggered, d_act_import_opj, &QAction::trigger);
    }
    d_std_import_btn->setMenu(d_std_import_menu);
    d_std_import_btn->installEventFilter(OriginSplitArrowPainter::instance());
    d_tb_standard->addWidget(d_std_import_btn);

    addMirroredBtn(d_tb_standard, d_app->actionSaveProject, QStringLiteral("OriginTbStd_SaveBtn"),
                   QString(), tr("Save Project"));
    addMirroredBtn(d_tb_standard, d_app->actionPrint, QStringLiteral("OriginTbStd_PrintBtn"),
                   QString(), tr("Print"));
    d_tb_standard->addSeparator();

    addMirroredBtn(d_tb_standard, d_app->actionCutSelection, QStringLiteral("OriginTbStd_CutBtn"),
                   QString(), tr("Cut"));
    addMirroredBtn(d_tb_standard, d_app->actionCopySelection, QStringLiteral("OriginTbStd_CopyBtn"),
                   QString(), tr("Copy"));
    addMirroredBtn(d_tb_standard, d_app->actionPasteSelection, QStringLiteral("OriginTbStd_PasteBtn"),
                   QString(), tr("Paste"));
    addMirroredBtn(d_tb_standard, d_app->actionUndo, QStringLiteral("OriginTbStd_UndoBtn"), QString(),
                   tr("Undo"));
    addMirroredBtn(d_tb_standard, d_app->actionRedo, QStringLiteral("OriginTbStd_RedoBtn"), QString(),
                   tr("Redo"));
    d_tb_standard->addSeparator();

    addMirroredBtn(d_tb_standard, d_app->actionShowExplorer,
                   QStringLiteral("OriginTbStd_ExplorerBtn"), QString(), tr("Project Explorer"));
    addMirroredBtn(d_tb_standard, d_app->actionShowLog, QStringLiteral("OriginTbStd_LogBtn"),
                   QString(), tr("Results Log"));
    addMirroredBtn(d_tb_standard, d_app->actionToggleGraphInspector,
                   QStringLiteral("OriginTbStd_ObjectManagerBtn"),
                   QStringLiteral("object-manager"), tr("Object Manager"));
    addMirroredBtn(d_tb_standard, d_app->actionCopyWindow, QStringLiteral("OriginTbStd_DuplicateBtn"),
                   QString(), tr("Duplicate Window"));
    addMirroredBtn(d_tb_standard, d_app->actionWorkspaceLayoutTabbed,
                   QStringLiteral("OriginTbStd_TabbedViewBtn"), QString(), tr("Tabbed Workspace"));
    addMirroredBtn(d_tb_standard, d_app->actionWorkspaceLayoutMdi,
                   QStringLiteral("OriginTbStd_MdiViewBtn"), QString(),
                   tr("Subwindow Workspace (MDI)"));
    d_btn_std_side_by_side = new QToolButton(d_tb_standard);
    d_btn_std_side_by_side->setObjectName(QStringLiteral("OriginTbStd_TileSideBySideBtn"));
    d_btn_std_side_by_side->setAccessibleName(tr("Arrange Side by Side"));
    d_btn_std_side_by_side->setToolTip(tr("Arrange Data and Graph Windows Side by Side"));
    d_btn_std_side_by_side->setAutoRaise(true);
    d_btn_std_side_by_side->setFocusPolicy(Qt::NoFocus);
    d_btn_std_side_by_side->setIconSize(QSize(26, 26));
    d_btn_std_side_by_side->setIcon(makeSideBySideToolbarIcon(26));
    connect(d_btn_std_side_by_side, &QToolButton::clicked, this, [this]() {
        if (d_app)
            d_app->tileWindowsSideBySide();
    });
    d_tb_standard->addWidget(d_btn_std_side_by_side);

    // -------------------------------------------------------------------------
    // 2. Column Toolbar (Top Row 1, right of Standard)
    // -------------------------------------------------------------------------
    d_tb_column =
            makeToolbar(QStringLiteral("OriginToolbar_Column"), tr("Column"), Qt::TopToolBarArea);
    d_col_btn_x = addDirectBtn(
            d_tb_column, QStringLiteral("OriginTbCol_SetXBtn"), QStringLiteral("col-role-x"),
            tr("Set as X"), [this]() { applyColumnRoleToActiveTable(int(SciDAVis::X)); });
    d_col_btn_y = addDirectBtn(
            d_tb_column, QStringLiteral("OriginTbCol_SetYBtn"), QStringLiteral("col-role-y"),
            tr("Set as Y"), [this]() { applyColumnRoleToActiveTable(int(SciDAVis::Y)); });
    d_col_btn_z = addDirectBtn(
            d_tb_column, QStringLiteral("OriginTbCol_SetZBtn"), QStringLiteral("col-role-z"),
            tr("Set as Z"), [this]() { applyColumnRoleToActiveTable(int(SciDAVis::Z)); });
    d_col_btn_yerr = addDirectBtn(
            d_tb_column, QStringLiteral("OriginTbCol_SetYErrBtn"), QStringLiteral("col-role-yerr"),
            tr("Set as Y Error"), [this]() { applyColumnRoleToActiveTable(int(SciDAVis::yErr)); });
    d_col_btn_xerr = addDirectBtn(
            d_tb_column, QStringLiteral("OriginTbCol_SetXErrBtn"), QStringLiteral("col-role-xerr"),
            tr("Set as X Error"), [this]() { applyColumnRoleToActiveTable(int(SciDAVis::xErr)); });
    d_col_btn_label = addDirectBtn(
            d_tb_column, QStringLiteral("OriginTbCol_SetLabelBtn"), QStringLiteral("col-role-label"),
            tr("Set as Label"), [this]() { applyColumnRoleToActiveTable(-100); });
    d_col_btn_none = addDirectBtn(
            d_tb_column, QStringLiteral("OriginTbCol_SetNoneBtn"), QStringLiteral("col-role-none"),
            tr("Disregard / None"),
            [this]() { applyColumnRoleToActiveTable(int(SciDAVis::noDesignation)); });
    d_tb_column->addSeparator();

    d_col_btn_add = addDirectBtn(
            d_tb_column, QStringLiteral("OriginTbCol_AddColBtn"), QStringLiteral("col-add"),
            tr("Add Column"), [this]() {
                if (!d_app)
                    return;
                if (Table *tbl = qobject_cast<Table *>(d_app->activeWindow()))
                    tbl->addColByUser();
            });
    d_col_btn_formula = addDirectBtn(
            d_tb_column, QStringLiteral("OriginTbCol_FormulaBtn"), QStringLiteral("col-formula"),
            tr("Set Column Values / Formula..."), [this]() {
                if (!d_app)
                    return;
                if (Table *tbl = qobject_cast<Table *>(d_app->activeWindow())) {
                    const int col = qMax(0, tbl->firstSelectedColumn(false));
                    tbl->showColumnPropertiesDialog(col);
                } else if (Matrix *mat = qobject_cast<Matrix *>(d_app->activeWindow())) {
                    if (mat->d_future_matrix)
                        mat->d_future_matrix->editFormula();
                }
            });
    d_col_btn_sort_asc = addDirectBtn(
            d_tb_column, QStringLiteral("OriginTbCol_SortAscBtn"), QStringLiteral("sort-asc"),
            tr("Sort Ascending"), [this]() { sortActiveTableColumns(true); });
    d_col_btn_sort_desc = addDirectBtn(
            d_tb_column, QStringLiteral("OriginTbCol_SortDescBtn"), QStringLiteral("sort-desc"),
            tr("Sort Descending"), [this]() { sortActiveTableColumns(false); });
    d_col_btn_stats = addMirroredBtn(d_tb_column, d_app->actionShowColStatistics,
                                     QStringLiteral("OriginTbCol_StatsBtn"), QString(),
                                     tr("Descriptive Statistics"));

    // -------------------------------------------------------------------------
    // Top Row Break before Format Toolbar!
    // -------------------------------------------------------------------------
    d_app->addToolBarBreak(Qt::TopToolBarArea);

    // -------------------------------------------------------------------------
    // 3. Format Toolbar (Top Row 2)
    // -------------------------------------------------------------------------
    d_tb_format =
            makeToolbar(QStringLiteral("OriginToolbar_Format"), tr("Format"), Qt::TopToolBarArea);

    d_fmt_font_combo = new QComboBox(d_tb_format);
    d_fmt_font_combo->setObjectName(QStringLiteral("OriginTbFmt_FontCombo"));
    d_fmt_font_combo->setAccessibleName(tr("Font Family"));
    d_fmt_font_combo->setToolTip(tr("Font Family"));
    d_fmt_font_combo->setMinimumWidth(118);
    d_fmt_font_combo->setMaximumWidth(124);
    populateFontCombo();
    connect(d_fmt_font_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int idx) {
                if (d_syncing_format || !d_fmt_font_combo || idx < 0)
                    return;
                applyFormatFontFamily(d_fmt_font_combo->itemText(idx));
            });
    d_tb_format->addWidget(d_fmt_font_combo);

    d_fmt_size_combo = new QComboBox(d_tb_format);
    d_fmt_size_combo->setObjectName(QStringLiteral("OriginTbFmt_SizeCombo"));
    d_fmt_size_combo->setAccessibleName(tr("Font Size"));
    d_fmt_size_combo->setToolTip(tr("Font Size"));
    d_fmt_size_combo->setEditable(true);
    d_fmt_size_combo->setInsertPolicy(QComboBox::NoInsert);
    const QFontMetrics sizeFm(d_fmt_size_combo->font());
    const int sizeW = qMax(68, sizeFm.horizontalAdvance(QStringLiteral("10.5")) + 38);
    d_fmt_size_combo->setMinimumWidth(sizeW);
    d_fmt_size_combo->setMaximumWidth(sizeW + 6);
    for (int pt : { 8, 9, 10, 11, 12, 14, 16, 18, 20, 22, 24, 28, 32, 36 })
        d_fmt_size_combo->addItem(QString::number(pt), double(pt));
    connect(d_fmt_size_combo, QOverload<int>::of(&QComboBox::activated), this, [this](int idx) {
        if (d_syncing_format || !d_fmt_size_combo || idx < 0)
            return;
        bool ok = false;
        const double pt = d_fmt_size_combo->itemText(idx).toDouble(&ok);
        if (ok)
            applyFormatFontSize(pt);
    });
    if (d_fmt_size_combo->lineEdit()) {
        connect(d_fmt_size_combo->lineEdit(), &QLineEdit::editingFinished, this, [this]() {
            if (d_syncing_format || !d_fmt_size_combo)
                return;
            double pt = 0.0;
            if (AsciiTableImportFilter::parseCellNumber(d_fmt_size_combo->currentText().trimmed(), pt))
                applyFormatFontSize(pt);
        });
    }
    d_tb_format->addWidget(d_fmt_size_combo);

    d_fmt_bold_btn = addDirectBtn(
            d_tb_format, QStringLiteral("OriginTbFmt_BoldBtn"), QStringLiteral("fmt-bold"),
            tr("Bold"), [this]() { applyFormatTextFlag(0); }, true);
    d_fmt_italic_btn = addDirectBtn(
            d_tb_format, QStringLiteral("OriginTbFmt_ItalicBtn"), QStringLiteral("fmt-italic"),
            tr("Italic"), [this]() { applyFormatTextFlag(1); }, true);
    d_fmt_underline_btn = addDirectBtn(
            d_tb_format, QStringLiteral("OriginTbFmt_UnderlineBtn"),
            QStringLiteral("fmt-underline"), tr("Underline"), [this]() { applyFormatTextFlag(2); },
            true);
    d_fmt_sub_btn = addDirectBtn(
            d_tb_format, QStringLiteral("OriginTbFmt_SubBtn"), QStringLiteral("fmt-sub"),
            tr("Subscript"), [this]() { applyFormatSubSup(false); }, false);
    d_fmt_sup_btn = addDirectBtn(
            d_tb_format, QStringLiteral("OriginTbFmt_SupBtn"), QStringLiteral("fmt-sup"),
            tr("Superscript"), [this]() { applyFormatSubSup(true); }, false);

    d_fmt_greek_btn = new QToolButton(d_tb_format);
    d_fmt_greek_btn->setObjectName(QStringLiteral("OriginTbFmt_GreekBtn"));
    d_fmt_greek_btn->setAccessibleName(tr("Greek & Symbol"));
    d_fmt_greek_btn->setToolTip(tr("Greek & Symbol"));
    d_fmt_greek_btn->setAutoRaise(true);
    d_fmt_greek_btn->setFocusPolicy(Qt::NoFocus);
    d_fmt_greek_btn->setIconSize(QSize(26, 26));
    d_fmt_greek_btn->setIcon(IconLoader::duotoneIcon(QStringLiteral("fmt-greek"), 26, false));
    d_fmt_greek_btn->setPopupMode(QToolButton::InstantPopup);
    d_fmt_greek_menu = new QMenu(d_fmt_greek_btn);
    d_fmt_greek_menu->setObjectName(QStringLiteral("OriginTbFmt_GreekMenu"));
    populateGreekMenu();
    d_fmt_greek_btn->setMenu(d_fmt_greek_menu);
    d_tb_format->addWidget(d_fmt_greek_btn);

    d_tb_format->addSeparator();

    d_fmt_line_color_btn = new QToolButton(d_tb_format);
    d_fmt_line_color_btn->setObjectName(QStringLiteral("OriginTbFmt_LineColorBtn"));
    d_fmt_line_color_btn->setAccessibleName(tr("Line / Stroke Color"));
    d_fmt_line_color_btn->setToolTip(tr("Line / Stroke Color"));
    d_fmt_line_color_btn->setAutoRaise(true);
    d_fmt_line_color_btn->setFocusPolicy(Qt::NoFocus);
    d_fmt_line_color_btn->setIconSize(QSize(26, 26));
    d_fmt_line_color_btn->setPopupMode(QToolButton::MenuButtonPopup);
    d_fmt_line_color_menu = new QMenu(d_fmt_line_color_btn);
    d_fmt_line_color_menu->setObjectName(QStringLiteral("OriginTbFmt_LineColorMenu"));
    populateColorMenu(d_fmt_line_color_menu, false);
    connect(d_fmt_line_color_menu, &QMenu::aboutToShow, this,
            [this]() { populateColorMenu(d_fmt_line_color_menu, false); });
    d_fmt_line_color_btn->setMenu(d_fmt_line_color_menu);
    d_fmt_line_color_btn->installEventFilter(OriginSplitArrowPainter::instance());
    updateColorSwatchButtonIcon(d_fmt_line_color_btn, QStringLiteral("fmt-line-color"),
                                d_last_line_color);
    connect(d_fmt_line_color_btn, &QToolButton::clicked, this,
            [this]() { applyFormatLineColor(d_last_line_color); });
    d_tb_format->addWidget(d_fmt_line_color_btn);

    d_fmt_fill_color_btn = new QToolButton(d_tb_format);
    d_fmt_fill_color_btn->setObjectName(QStringLiteral("OriginTbFmt_FillColorBtn"));
    d_fmt_fill_color_btn->setAccessibleName(tr("Fill Color"));
    d_fmt_fill_color_btn->setToolTip(tr("Fill Color"));
    d_fmt_fill_color_btn->setAutoRaise(true);
    d_fmt_fill_color_btn->setFocusPolicy(Qt::NoFocus);
    d_fmt_fill_color_btn->setIconSize(QSize(26, 26));
    d_fmt_fill_color_btn->setPopupMode(QToolButton::MenuButtonPopup);
    d_fmt_fill_color_menu = new QMenu(d_fmt_fill_color_btn);
    d_fmt_fill_color_menu->setObjectName(QStringLiteral("OriginTbFmt_FillColorMenu"));
    populateColorMenu(d_fmt_fill_color_menu, true);
    connect(d_fmt_fill_color_menu, &QMenu::aboutToShow, this,
            [this]() { populateColorMenu(d_fmt_fill_color_menu, true); });
    d_fmt_fill_color_btn->setMenu(d_fmt_fill_color_menu);
    d_fmt_fill_color_btn->installEventFilter(OriginSplitArrowPainter::instance());
    updateColorSwatchButtonIcon(d_fmt_fill_color_btn, QStringLiteral("fmt-fill-color"),
                                d_last_fill_color);
    connect(d_fmt_fill_color_btn, &QToolButton::clicked, this,
            [this]() { applyFormatFillColor(d_last_fill_color, false, false); });
    d_tb_format->addWidget(d_fmt_fill_color_btn);

    d_fmt_line_width_combo = new QComboBox(d_tb_format);
    d_fmt_line_width_combo->setObjectName(QStringLiteral("OriginTbFmt_LineWidthCombo"));
    d_fmt_line_width_combo->setAccessibleName(tr("Line Width"));
    d_fmt_line_width_combo->setToolTip(tr("Line Width"));
    d_fmt_line_width_combo->setEditable(true);
    d_fmt_line_width_combo->setInsertPolicy(QComboBox::NoInsert);
    d_fmt_line_width_combo->setIconSize(QSize(18, 18));
    const QFontMetrics lwFm(d_fmt_line_width_combo->font());
    const int lwW = qMax(88, lwFm.horizontalAdvance(QStringLiteral("88.8")) + 18 + 42);
    d_fmt_line_width_combo->setMinimumWidth(lwW);
    d_fmt_line_width_combo->setMaximumWidth(lwW + 8);
    for (double w : { 0.5, 0.75, 1.0, 1.5, 2.0, 2.5, 3.0, 4.0, 5.0, 6.0 }) {
        d_fmt_line_width_combo->addItem(makeLineWidthIcon(w),
                                        QStringLiteral("%1").arg(w), w);
    }
    connect(d_fmt_line_width_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int idx) {
                if (d_syncing_format || !d_fmt_line_width_combo || idx < 0)
                    return;
                bool ok = false;
                double w = d_fmt_line_width_combo->itemData(idx).toDouble(&ok);
                if (!ok || w <= 0.0)
                    w = d_fmt_line_width_combo->itemText(idx).trimmed().toDouble(&ok);
                if (ok && w > 0.0)
                    applyFormatLineWidth(w);
            });
    if (d_fmt_line_width_combo->lineEdit()) {
        connect(d_fmt_line_width_combo->lineEdit(), &QLineEdit::editingFinished, this, [this]() {
            if (d_syncing_format || !d_fmt_line_width_combo)
                return;
            double w = 0.0;
            if (AsciiTableImportFilter::parseCellNumber(d_fmt_line_width_combo->currentText().trimmed(), w)
                && w > 0.0)
                applyFormatLineWidth(w);
        });
    }
    d_tb_format->addWidget(d_fmt_line_width_combo);

    d_fmt_line_style_combo = new QComboBox(d_tb_format);
    d_fmt_line_style_combo->setObjectName(QStringLiteral("OriginTbFmt_LineStyleCombo"));
    d_fmt_line_style_combo->setAccessibleName(tr("Line Style"));
    d_fmt_line_style_combo->setToolTip(tr("Line Style"));
    d_fmt_line_style_combo->setIconSize(QSize(20, 18));
    d_fmt_line_style_combo->setMinimumWidth(106);
    d_fmt_line_style_combo->setMaximumWidth(112);
    const struct {
        Qt::PenStyle style;
        const char *label;
    } kLineStyles[] = {
        { Qt::SolidLine, "Solid" },
        { Qt::DashLine, "Dash" },
        { Qt::DotLine, "Dot" },
        { Qt::DashDotLine, "DashDot" },
        { Qt::DashDotDotLine, "DashDotDot" },
        { Qt::NoPen, "None" },
    };
    for (const auto &it : kLineStyles) {
        d_fmt_line_style_combo->addItem(makeLineStyleIcon(it.style), tr(it.label), int(it.style));
    }
    connect(d_fmt_line_style_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int idx) {
                if (d_syncing_format || !d_fmt_line_style_combo || idx < 0)
                    return;
                applyFormatLineStyle(d_fmt_line_style_combo->itemData(idx).toInt());
            });
    d_tb_format->addWidget(d_fmt_line_style_combo);

    d_tb_format->addSeparator();

    d_fmt_sym_shape_combo = new QComboBox(d_tb_format);
    d_fmt_sym_shape_combo->setObjectName(QStringLiteral("OriginTbFmt_SymbolShapeCombo"));
    d_fmt_sym_shape_combo->setAccessibleName(tr("Symbol Shape"));
    d_fmt_sym_shape_combo->setToolTip(tr("Symbol Shape"));
    d_fmt_sym_shape_combo->setMinimumWidth(98);
    d_fmt_sym_shape_combo->setMaximumWidth(106);
    const struct {
        QwtSymbol::Style sym;
        const char *label;
    } kSymShapes[] = {
        { QwtSymbol::NoSymbol, "None" },
        { QwtSymbol::Ellipse, "Circle" },
        { QwtSymbol::Rect, "Square" },
        { QwtSymbol::UTriangle, "Up Triangle" },
        { QwtSymbol::DTriangle, "Down Triangle" },
        { QwtSymbol::Diamond, "Diamond" },
        { QwtSymbol::Star1, "Star" },
        { QwtSymbol::XCross, "Cross" },
    };
    for (const auto &it : kSymShapes) {
        d_fmt_sym_shape_combo->addItem(tr(it.label), int(it.sym));
    }
    connect(d_fmt_sym_shape_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int idx) {
                if (d_syncing_format || !d_fmt_sym_shape_combo || idx < 0)
                    return;
                applyFormatSymbolShape(d_fmt_sym_shape_combo->itemData(idx).toInt());
            });
    d_tb_format->addWidget(d_fmt_sym_shape_combo);

    d_fmt_sym_size_combo = new QComboBox(d_tb_format);
    d_fmt_sym_size_combo->setObjectName(QStringLiteral("OriginTbFmt_SymbolSizeCombo"));
    d_fmt_sym_size_combo->setAccessibleName(tr("Symbol Size"));
    d_fmt_sym_size_combo->setToolTip(tr("Symbol Size"));
    d_fmt_sym_size_combo->setEditable(true);
    d_fmt_sym_size_combo->setInsertPolicy(QComboBox::NoInsert);
    const QFontMetrics symSzFm(d_fmt_sym_size_combo->font());
    const int symSzW = qMax(68, symSzFm.horizontalAdvance(QStringLiteral("888")) + 38);
    d_fmt_sym_size_combo->setMinimumWidth(symSzW);
    d_fmt_sym_size_combo->setMaximumWidth(symSzW + 8);
    for (int sz : { 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 20 }) {
        d_fmt_sym_size_combo->addItem(QString::number(sz), sz);
    }
    connect(d_fmt_sym_size_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int idx) {
                if (d_syncing_format || !d_fmt_sym_size_combo || idx < 0)
                    return;
                bool ok = false;
                int sz = d_fmt_sym_size_combo->itemData(idx).toInt(&ok);
                if (!ok || sz <= 0)
                    sz = d_fmt_sym_size_combo->itemText(idx).trimmed().toInt(&ok);
                if (ok && sz > 0)
                    applyFormatSymbolSize(sz);
            });
    if (d_fmt_sym_size_combo->lineEdit()) {
        connect(d_fmt_sym_size_combo->lineEdit(), &QLineEdit::editingFinished, this, [this]() {
            if (d_syncing_format || !d_fmt_sym_size_combo)
                return;
            bool ok = false;
            const int sz = d_fmt_sym_size_combo->currentText().trimmed().toInt(&ok);
            if (ok && sz > 0)
                applyFormatSymbolSize(sz);
        });
    }
    d_tb_format->addWidget(d_fmt_sym_size_combo);

    d_tb_format->addSeparator();

    addMirroredBtn(d_tb_format, d_app->actionFormatPainter,
                   QStringLiteral("OriginTbFmt_FormatPainterBtn"), QString(), tr("Format Painter"));
    addMirroredBtn(d_tb_format, d_app->actionCopyGraphFormat,
                   QStringLiteral("OriginTbFmt_CopyFormatBtn"), QString(), tr("Copy Format"));
    addMirroredBtn(d_tb_format, d_app->actionPasteGraphFormat,
                   QStringLiteral("OriginTbFmt_PasteFormatBtn"), QString(), tr("Paste Format"));

    // -------------------------------------------------------------------------
    // 3b. ToriGraph Toolbar (optional extras: ISIJ / Slide / Ribbon switch; hidden by default in Origin mode)
    // -------------------------------------------------------------------------
    d_tb_torigraph =
            makeToolbar(QStringLiteral("OriginToolbar_ToriGraph"), tr("ToriGraph"), Qt::TopToolBarArea);

    d_fmt_preset_isij_btn = new QToolButton(d_tb_torigraph);
    d_fmt_preset_isij_btn->setObjectName(QStringLiteral("OriginTbFmt_PresetIsijBtn"));
    d_fmt_preset_isij_btn->setAccessibleName(tr("ISIJ 85mm Preset (85mm, 11/10/9pt, 600 DPI)"));
    d_fmt_preset_isij_btn->setToolTip(tr("ISIJ 85mm Preset (85mm, 11/10/9pt, 600 DPI)"));
    d_fmt_preset_isij_btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    d_fmt_preset_isij_btn->setIconSize(QSize(26, 26));
    d_fmt_preset_isij_btn->setIcon(IconLoader::duotoneIcon(QStringLiteral("preset-isij"), 26, false));
    d_fmt_preset_isij_btn->setText(tr("ISIJ Style"));
    d_fmt_preset_isij_btn->setAutoRaise(true);
    d_fmt_preset_isij_btn->setFocusPolicy(Qt::NoFocus);
    connect(d_fmt_preset_isij_btn, &QToolButton::clicked, this, [this]() {
        if (d_app && d_app->actionStyleISIJ)
            d_app->actionStyleISIJ->trigger();
        else if (d_app)
            d_app->applyStyleISIJJournal();
    });
    d_tb_torigraph->addWidget(d_fmt_preset_isij_btn);

    d_fmt_preset_slide_btn = new QToolButton(d_tb_torigraph);
    d_fmt_preset_slide_btn->setObjectName(QStringLiteral("OriginTbFmt_PresetSlideBtn"));
    d_fmt_preset_slide_btn->setAccessibleName(tr("Lab Slide Preset (18pt @ 140%, 83.3mm)"));
    d_fmt_preset_slide_btn->setToolTip(tr("Lab Slide Preset (18pt @ 140%, 83.3mm)"));
    d_fmt_preset_slide_btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    d_fmt_preset_slide_btn->setIconSize(QSize(26, 26));
    d_fmt_preset_slide_btn->setIcon(IconLoader::duotoneIcon(QStringLiteral("preset-slide"), 26, false));
    d_fmt_preset_slide_btn->setText(tr("Slide Style"));
    d_fmt_preset_slide_btn->setAutoRaise(true);
    d_fmt_preset_slide_btn->setFocusPolicy(Qt::NoFocus);
    connect(d_fmt_preset_slide_btn, &QToolButton::clicked, this, [this]() {
        if (d_app && d_app->actionStyleSlide)
            d_app->actionStyleSlide->trigger();
        else if (d_app)
            d_app->applyStylePresentationSlide();
    });
    d_tb_torigraph->addWidget(d_fmt_preset_slide_btn);

    d_tb_torigraph->addSeparator();

    d_std_switch_ui_btn = new QToolButton(d_tb_torigraph);
    d_std_switch_ui_btn->setObjectName(QStringLiteral("OriginTbStd_SwitchUiBtn"));
    d_std_switch_ui_btn->setAccessibleName(tr("Switch to ToriGraph UI (Ribbon)"));
    d_std_switch_ui_btn->setToolTip(tr("Switch to ToriGraph UI (Ribbon)"));
    d_std_switch_ui_btn->setAutoRaise(true);
    d_std_switch_ui_btn->setFocusPolicy(Qt::NoFocus);
    d_std_switch_ui_btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    d_std_switch_ui_btn->setIconSize(QSize(26, 26));
    d_std_switch_ui_btn->setIcon(IconLoader::duotoneIcon(QStringLiteral("torigraph-ui-style"), 26, false));
    d_std_switch_ui_btn->setText(tr("Ribbon"));
    connect(d_std_switch_ui_btn, &QToolButton::clicked, this, [this]() {
        if (!d_app)
            return;
        QPointer<OriginStyleUiManager> self(this);
        QPointer<ApplicationWindow> appGuard(d_app);
        if (!ApplicationWindow::isNonInteractiveContext(appGuard.data())) {
            struct DialogGuard {
                QPointer<QMessageBox> ptr;
                ~DialogGuard() { delete ptr.data(); }
            } msgGuard{ QPointer<QMessageBox>(new QMessageBox(
                    QMessageBox::Question, tr("Switch UI"),
                    tr("Switch to ToriGraph Ribbon UI?\n\nYou can return to GUI 1.0.0 anytime from View -> UI Style."),
                    QMessageBox::Yes | QMessageBox::No, appGuard.data())) };
            msgGuard.ptr->setDefaultButton(QMessageBox::No);
            const int ans = msgGuard.ptr->exec();
            if (!self || !appGuard || !msgGuard.ptr || ans != QMessageBox::Yes)
                return;
        }
        if (self && appGuard && appGuard->actionUiStyleToriGraph)
            appGuard->actionUiStyleToriGraph->trigger();
    });
    d_tb_torigraph->addWidget(d_std_switch_ui_btn);

    // -------------------------------------------------------------------------
    // 4. Tools Toolbar (Dockable & floatable Left toolbar, A-14)
    // -------------------------------------------------------------------------
    d_tb_tools = makeToolbar(QStringLiteral("OriginToolbar_Tools"), tr("Tools"),
                             Qt::LeftToolBarArea);
    d_tb_tools->setOrientation(Qt::Vertical);
    d_tb_tools->setMovable(true);
    d_tb_tools->setFloatable(true);
    addMirroredBtn(d_tb_tools, d_app->btnPointer, QStringLiteral("OriginTbTools_PointerBtn"),
                   QString(), tr("Pointer"));

    auto makeToolsFlyout = [this](const QString &btnObjName, const QString &menuObjName,
                                  QAction *defaultAct, const QString &fallbackIconId,
                                  const QString &fallbackTip, const QList<QAction *> &choices,
                                  QMenu **outMenu) -> QToolButton * {
        const QSize iconSz = d_tb_tools ? d_tb_tools->iconSize() : QSize(26, 26);
        QToolButton *btn = new QToolButton(d_tb_tools);
        btn->setObjectName(btnObjName);
        btn->setAutoRaise(true);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setIconSize(iconSz);
        btn->setPopupMode(QToolButton::MenuButtonPopup);
        if (defaultAct && !defaultAct->icon().isNull())
            btn->setIcon(defaultAct->icon());
        else if (!fallbackIconId.isEmpty())
            btn->setIcon(IconLoader::duotoneIcon(fallbackIconId, iconSz.width(), false));
        btn->setCheckable(defaultAct ? defaultAct->isCheckable() : false);
        btn->setChecked(defaultAct ? defaultAct->isChecked() : false);

        QMenu *menu = new QMenu(btn);
        menu->setObjectName(menuObjName);
        for (QAction *a : choices) {
            if (a)
                menu->addAction(a);
        }
        btn->setMenu(menu);
        btn->installEventFilter(OriginSplitArrowPainter::instance());
        if (outMenu)
            *outMenu = menu;

        const int bindingIdx = d_mirrored_buttons.size();
        d_mirrored_buttons.append({ btn, defaultAct, QString(), fallbackTip });

        connect(btn, &QToolButton::clicked, this, [this, bindingIdx]() {
            if (bindingIdx < 0 || bindingIdx >= d_mirrored_buttons.size())
                return;
            if (QAction *cur = d_mirrored_buttons.at(bindingIdx).act) {
                if (cur->isEnabled())
                    cur->trigger();
            }
        });
        connect(menu, &QMenu::triggered, this, [this, bindingIdx](QAction *chosen) {
            if (!chosen || bindingIdx < 0 || bindingIdx >= d_mirrored_buttons.size())
                return;
            d_mirrored_buttons[bindingIdx].act = chosen;
            d_mirrored_buttons[bindingIdx].fallbackTip =
                    cleanActionLabelForToolbarTip(chosen, d_mirrored_buttons[bindingIdx].fallbackTip);
            syncMirroredButtons();
        });
        for (QAction *a : choices) {
            if (!a)
                continue;
            connect(a, &QAction::changed, this, [this]() {
                if (d_active)
                    syncMirroredButtons();
            });
        }
        d_tb_tools->addWidget(btn);
        return btn;
    };

    // A-17: Reader flyout (Screen Reader / Data Reader / Vertical Cursor), immediately followed
    // by Data Selector flyout (Data Selector / Region Data / Mask ROI / Unmask ROI).
    d_tools_reader_btn = makeToolsFlyout(
            QStringLiteral("OriginTbTools_ScreenReaderBtn"),
            QStringLiteral("OriginTbTools_ReaderMenu"), d_app->btnPicker,
            QStringLiteral("screen-reader"), tr("Screen Reader"),
            { d_app->btnPicker, d_app->btnCursor, d_app->actionGadgetVerticalCursor },
            &d_tools_reader_menu);

    d_tools_selector_btn = makeToolsFlyout(
            QStringLiteral("OriginTbTools_DataSelectorBtn"),
            QStringLiteral("OriginTbTools_SelectorMenu"), d_app->btnSelect,
            QStringLiteral("gadget-delta"), tr("Data Selector"),
            { d_app->btnSelect, d_app->actionGadgetRegionStats, d_app->actionMaskRegionROI,
              d_app->actionUnmaskRegionROI },
            &d_tools_selector_menu);

    addMirroredBtn(d_tb_tools, d_app->btnZoomIn, QStringLiteral("OriginTbTools_ZoomInBtn"),
                   QString(), tr("Zoom In"));
    addMirroredBtn(d_tb_tools, d_app->btnZoomOut, QStringLiteral("OriginTbTools_ZoomOutBtn"),
                   QString(), tr("Zoom Out"));
    addMirroredBtn(d_tb_tools, d_app->actionUnzoom, QStringLiteral("OriginTbTools_RescaleAllBtn"),
                   QStringLiteral("rescale-all"), tr("Rescale All"));
    d_tb_tools->addSeparator();

    addMirroredBtn(d_tb_tools, d_app->actionAddText, QStringLiteral("OriginTbTools_TextBtn"),
                   QString(), tr("Text Tool"));
    addMirroredBtn(d_tb_tools, d_app->btnArrow, QStringLiteral("OriginTbTools_ArrowBtn"),
                   QStringLiteral("arrow-draw"), tr("Arrow Tool"));
    addMirroredBtn(d_tb_tools, d_app->btnLine, QStringLiteral("OriginTbTools_LineBtn"),
                   QStringLiteral("line-draw"), tr("Line Tool"));
    d_tb_tools->addSeparator();

    addMirroredBtn(d_tb_tools, d_app->btnMaskPoints, QStringLiteral("OriginTbTools_MaskPtsBtn"),
                   QString(), tr("Mask Points"));
    addMirroredBtn(d_tb_tools, d_app->btnUnmaskPoints,
                   QStringLiteral("OriginTbTools_UnmaskPtsBtn"), QString(), tr("Unmask Points"));

    // -------------------------------------------------------------------------
    // 5. 2D Graphs Toolbar (Bottom)
    // -------------------------------------------------------------------------
    d_tb_2dgraphs = makeToolbar(QStringLiteral("OriginToolbar_2DGraphs"), tr("2D Graphs"),
                                Qt::BottomToolBarArea);
    addMirroredBtn(d_tb_2dgraphs, d_app->actionPlotL, QStringLiteral("OriginTb2D_LineBtn"),
                   QString(), tr("Line Plot"));
    addMirroredBtn(d_tb_2dgraphs, d_app->actionPlotP, QStringLiteral("OriginTb2D_ScatterBtn"),
                   QString(), tr("Scatter Plot"));
    addMirroredBtn(d_tb_2dgraphs, d_app->actionPlotLP, QStringLiteral("OriginTb2D_LineSymbolBtn"),
                   QString(), tr("Line + Symbol Plot"));
    addMirroredBtn(d_tb_2dgraphs, d_app->actionPlotVerticalDropLines,
                   QStringLiteral("OriginTb2D_DropLineBtn"), QString(), tr("Vertical Drop Lines"));
    addMirroredBtn(d_tb_2dgraphs, d_app->actionPlotSpline, QStringLiteral("OriginTb2D_SplineBtn"),
                   QString(), tr("Spline"));
    addMirroredBtn(d_tb_2dgraphs, d_app->actionPlotVertSteps, QStringLiteral("OriginTb2D_StepBtn"),
                   QString(), tr("Step Plot"));
    d_tb_2dgraphs->addSeparator();

    addMirroredBtn(d_tb_2dgraphs, d_app->actionPlotVerticalBars,
                   QStringLiteral("OriginTb2D_ColumnBtn"), QString(), tr("Column / Bar"));
    addMirroredBtn(d_tb_2dgraphs, d_app->actionPlotHorizontalBars,
                   QStringLiteral("OriginTb2D_BarBtn"), QString(), tr("Horizontal Bar"));
    addMirroredBtn(d_tb_2dgraphs, d_app->actionPlotStackedBars,
                   QStringLiteral("OriginTb2D_StackedBarBtn"), QString(), tr("Stacked Bar"));
    addMirroredBtn(d_tb_2dgraphs, d_app->actionPlotArea, QStringLiteral("OriginTb2D_AreaBtn"),
                   QString(), tr("Area Plot"));
    addMirroredBtn(d_tb_2dgraphs, d_app->actionPlotHistogram,
                   QStringLiteral("OriginTb2D_HistogramBtn"), QString(), tr("Histogram"));
    addMirroredBtn(d_tb_2dgraphs, d_app->actionBoxPlot, QStringLiteral("OriginTb2D_BoxBtn"),
                   QString(), tr("Box Chart"));
    addMirroredBtn(d_tb_2dgraphs, d_app->actionPlotViolin, QStringLiteral("OriginTb2D_ViolinBtn"),
                   QString(), tr("Violin Plot"));
    d_tb_2dgraphs->addSeparator();

    addMirroredBtn(d_tb_2dgraphs, d_app->actionPlotDoubleY,
                   QStringLiteral("OriginTb2D_DoubleYBtn"), QString(), tr("Double-Y Plot"));
    addMirroredBtn(d_tb_2dgraphs, d_app->actionPlotYOffsetStack,
                   QStringLiteral("OriginTb2D_StackOffsetBtn"), QString(),
                   tr("Stack Lines by Y Offset"));
    addMirroredBtn(d_tb_2dgraphs, d_app->actionPlot2VerticalLayers,
                   QStringLiteral("OriginTb2D_Panel2VBtn"), QStringLiteral("plot-panel-2v"),
                   tr("2-Panel Vertical"));
    addMirroredBtn(d_tb_2dgraphs, d_app->actionPlot2HorizontalLayers,
                   QStringLiteral("OriginTb2D_Panel2HBtn"), QStringLiteral("plot-panel-2h"),
                   tr("2-Panel Horizontal"));
    addMirroredBtn(d_tb_2dgraphs, d_app->actionPlot4Layers,
                   QStringLiteral("OriginTb2D_Panel4Btn"), QStringLiteral("plot-panel-4"),
                   tr("4-Panel Plot"));
    addMirroredBtn(d_tb_2dgraphs, d_app->actionPlotStackedLayers,
                   QStringLiteral("OriginTb2D_StackPanelBtn"), QStringLiteral("layer-arrange"),
                   tr("Multi-Panel Stack"));
    d_tb_2dgraphs->addSeparator();

    addMirroredBtn(d_tb_2dgraphs, d_app->actionPlotPie, QStringLiteral("OriginTb2D_PieBtn"),
                   QString(), tr("Pie Chart"));
    addMirroredBtn(d_tb_2dgraphs, d_app->actionPlotPolarData,
                   QStringLiteral("OriginTb2D_PolarBtn"), QString(), tr("Polar Plot"));
    addMirroredBtn(d_tb_2dgraphs, d_app->actionPlotTernary,
                   QStringLiteral("OriginTb2D_TernaryBtn"), QString(), tr("Ternary Plot"));
    addMirroredBtn(d_tb_2dgraphs, d_app->actionColorMap, QStringLiteral("OriginTb2D_HeatmapBtn"),
                   QString(), tr("Contour / Heatmap"));

    // -------------------------------------------------------------------------
    // 6. Graph Toolbar (Dockable & floatable Right toolbar, A-14)
    // -------------------------------------------------------------------------
    d_tb_graph = makeToolbar(QStringLiteral("OriginToolbar_Graph"), tr("Graph"),
                             Qt::RightToolBarArea);
    d_tb_graph->setOrientation(Qt::Vertical);
    d_tb_graph->setMovable(true);
    d_tb_graph->setFloatable(true);
    addMirroredBtn(d_tb_graph, d_app->actionAddLayer, QStringLiteral("OriginTbGraph_AddLayerBtn"),
                   QString(), tr("Add Layer"));
    addMirroredBtn(d_tb_graph, d_app->actionAddLinkedLayer,
                   QStringLiteral("OriginTbGraph_LinkedLayerBtn"), QStringLiteral("layer-linked"),
                   tr("Add Linked Top-Right Layer"));
    addMirroredBtn(d_tb_graph, d_app->actionAddInsetLayer,
                   QStringLiteral("OriginTbGraph_InsetLayerBtn"), QString(), tr("Add Inset Layer"));
    addMirroredBtn(d_tb_graph, d_app->actionAutomaticLayout,
                   QStringLiteral("OriginTbGraph_AutoLayoutBtn"), QString(), tr("Automatic Layout"));
    d_tb_graph->addSeparator();

    addMirroredBtn(d_tb_graph, d_app->actionNewLegend, QStringLiteral("OriginTbGraph_LegendBtn"),
                   QString(), tr("New Legend"));
    addMirroredBtn(d_tb_graph, d_app->actionShowCurvesDialog,
                   QStringLiteral("OriginTbGraph_AddCurvesBtn"), QStringLiteral("plot-line-symbol"),
                   tr("Add/Remove Curves"));
    addMirroredBtn(d_tb_graph, d_app->actionUnzoom, QStringLiteral("OriginTbGraph_RescaleBtn"),
                   QStringLiteral("rescale-all"), tr("Rescale to Show All"));
    addMirroredBtn(d_tb_graph, d_app->actionFitPageToLayers,
                   QStringLiteral("OriginTbGraph_FitPageBtn"), QStringLiteral("fit-page-layers"),
                   tr("Fit Page to Layers"));
    addMirroredBtn(d_tb_graph, d_app->actionFitLayersToPage,
                   QStringLiteral("OriginTbGraph_FitLayersBtn"), QStringLiteral("fit-layers-page"),
                   tr("Fit Layers to Page"));
    d_tb_graph->addSeparator();

    addMirroredBtn(d_tb_graph, d_app->actionShowFitDialog, QStringLiteral("OriginTbGraph_FitBtn"),
                   QString(), tr("Curve Fitting..."));
    addMirroredBtn(d_tb_graph, d_app->actionMergeGraphs, QStringLiteral("OriginTbGraph_MergeBtn"),
                   QString(), tr("Merge Graph Windows"));
    if (QAction *aPptx = d_app->findChild<QAction *>(QStringLiteral("actionSendToPowerPoint"))) {
        addMirroredBtn(d_tb_graph, aPptx, QStringLiteral("OriginTbGraph_SendPptxBtn"),
                       QStringLiteral("export-pptx"), tr("Send to PowerPoint"));
    }
    addMirroredBtn(d_tb_graph, d_app->actionCopyGraphOle,
                   QStringLiteral("OriginTbGraph_CopyOleBtn"), QString(),
                   tr("Copy Graph for PowerPoint (OLE)"));
    addMirroredBtn(d_tb_graph, d_app->actionExportGraph, QStringLiteral("OriginTbGraph_ExportBtn"),
                   QString(), tr("Export Graph"));

    // -------------------------------------------------------------------------
    // 7. Object Edit Toolbar (A-35: Align, Distribute, Same Size, Z-Order)
    // -------------------------------------------------------------------------
    d_app->addToolBarBreak(Qt::BottomToolBarArea);
    d_tb_object_edit = makeToolbar(QStringLiteral("OriginToolbar_ObjectEdit"), tr("Object Edit"),
                                   Qt::BottomToolBarArea);
    auto makeObjEditIcon = [](int kind) -> QIcon {
        QPixmap pm(26, 26);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, false);
        const QColor ink(QStringLiteral("#334155"));
        const QColor accent(QStringLiteral("#2563EB"));
        p.setPen(Qt::NoPen);
        switch (kind) {
        case 0: // Align Left
            p.fillRect(3, 3, 3, 20, accent);
            p.fillRect(8, 5, 14, 6, ink);
            p.fillRect(8, 15, 9, 6, ink);
            break;
        case 1: // Align Right
            p.fillRect(20, 3, 3, 20, accent);
            p.fillRect(4, 5, 14, 6, ink);
            p.fillRect(9, 15, 9, 6, ink);
            break;
        case 2: // Align Top
            p.fillRect(3, 3, 20, 3, accent);
            p.fillRect(5, 8, 6, 14, ink);
            p.fillRect(15, 8, 6, 9, ink);
            break;
        case 3: // Align Bottom
            p.fillRect(3, 20, 20, 3, accent);
            p.fillRect(5, 4, 6, 14, ink);
            p.fillRect(15, 9, 6, 9, ink);
            break;
        case 4: // Align HCenter
            p.fillRect(12, 2, 2, 22, accent);
            p.fillRect(4, 5, 18, 6, ink);
            p.fillRect(8, 15, 10, 6, ink);
            break;
        case 5: // Align VCenter
            p.fillRect(2, 12, 22, 2, accent);
            p.fillRect(5, 4, 6, 18, ink);
            p.fillRect(15, 8, 6, 10, ink);
            break;
        case 6: // Distribute Horiz
            p.fillRect(3, 3, 2, 20, accent);
            p.fillRect(21, 3, 2, 20, accent);
            p.fillRect(9, 6, 8, 14, ink);
            break;
        case 7: // Distribute Vert
            p.fillRect(3, 3, 20, 2, accent);
            p.fillRect(3, 21, 20, 2, accent);
            p.fillRect(6, 9, 14, 8, ink);
            break;
        case 8: // Same Width
            p.fillRect(4, 5, 18, 6, ink);
            p.fillRect(4, 15, 18, 6, accent);
            break;
        case 9: // Same Height
            p.fillRect(5, 4, 6, 18, ink);
            p.fillRect(15, 4, 6, 18, accent);
            break;
        case 10: // Same Size
            p.fillRect(3, 3, 10, 10, ink);
            p.fillRect(13, 13, 10, 10, accent);
            break;
        case 11: // Bring to Front
            p.fillRect(3, 3, 11, 11, ink);
            p.fillRect(11, 11, 12, 12, accent);
            break;
        case 12: // Send to Back
        default:
            p.fillRect(11, 11, 12, 12, accent);
            p.fillRect(3, 3, 11, 11, ink);
            break;
        }
        return QIcon(pm);
    };
    struct ObjEditSpec {
        const char *objName;
        const char *label;
        const char *slotName;
        int iconKind;
        bool sepAfter;
    };
    static const ObjEditSpec kObjEditSpecs[] = {
        { "OriginTbObj_AlignLeftBtn", "Align Left", SLOT(alignObjectsLeft()), 0, false },
        { "OriginTbObj_AlignRightBtn", "Align Right", SLOT(alignObjectsRight()), 1, false },
        { "OriginTbObj_AlignTopBtn", "Align Top", SLOT(alignObjectsTop()), 2, false },
        { "OriginTbObj_AlignBottomBtn", "Align Bottom", SLOT(alignObjectsBottom()), 3, false },
        { "OriginTbObj_AlignHCenterBtn", "Align Horizontal Center",
          SLOT(alignObjectsHCenter()), 4, false },
        { "OriginTbObj_AlignVCenterBtn", "Align Vertical Center",
          SLOT(alignObjectsVCenter()), 5, true },
        { "OriginTbObj_DistHorizBtn", "Distribute Horizontally",
          SLOT(distributeObjectsHorizontally()), 6, false },
        { "OriginTbObj_DistVertBtn", "Distribute Vertically",
          SLOT(distributeObjectsVertically()), 7, true },
        { "OriginTbObj_SameWidthBtn", "Same Width", SLOT(makeObjectsSameWidth()), 8, false },
        { "OriginTbObj_SameHeightBtn", "Same Height", SLOT(makeObjectsSameHeight()), 9, false },
        { "OriginTbObj_SameSizeBtn", "Same Size", SLOT(makeObjectsSameSize()), 10, true },
        { "OriginTbObj_BringFrontBtn", "Bring to Front", SLOT(bringSelectedObjectToFront()), 11,
          false },
        { "OriginTbObj_SendBackBtn", "Send to Back", SLOT(sendSelectedObjectToBack()), 12, false }
    };
    for (const ObjEditSpec &sp : kObjEditSpecs) {
        const QString tip = tr(sp.label);
        QToolButton *b = addDirectBtn(d_tb_object_edit, QString::fromLatin1(sp.objName),
                                      QString(), tip, std::function<void()>());
        b->setProperty("originObjEditLabel", QString::fromLatin1(sp.label));
        b->setIcon(makeObjEditIcon(sp.iconKind));
        connect(b, SIGNAL(clicked()), d_app.data(), sp.slotName);
        if (sp.sepAfter)
            d_tb_object_edit->addSeparator();
    }
}

void OriginStyleUiManager::populateFontCombo()
{
    if (!d_fmt_font_combo)
        return;
    const QSignalBlocker blocker(d_fmt_font_combo);
    d_fmt_font_combo->clear();

    QFontDatabase fdb;
    const QStringList allFamilies = fdb.families();

    // Curated common scientific / publication fonts first (omitting missing Helvetica)
    const QStringList preferred = {
        QStringLiteral("Arial"),       QStringLiteral("Times New Roman"),
        QStringLiteral("Calibri"),     QStringLiteral("Segoe UI"),
        QStringLiteral("Yu Gothic UI"), QStringLiteral("Meiryo UI"),
        QStringLiteral("MS Gothic"),   QStringLiteral("Courier New"),
        QStringLiteral("Consolas"),    QStringLiteral("Helvetica"),
    };

    QStringList added;
    for (const QString &fam : preferred) {
        if (allFamilies.contains(fam, Qt::CaseInsensitive)) {
            d_fmt_font_combo->addItem(fam);
            added.append(fam.toLower());
        }
    }
    if (!added.isEmpty() && allFamilies.size() > added.size())
        d_fmt_font_combo->insertSeparator(d_fmt_font_combo->count());

    for (const QString &fam : allFamilies) {
        if (fam == QLatin1String("Helvetica") && !allFamilies.contains(fam, Qt::CaseInsensitive))
            continue;
        if (!added.contains(fam.toLower()))
            d_fmt_font_combo->addItem(fam);
    }

    const int arialIdx = d_fmt_font_combo->findText(QStringLiteral("Arial"), Qt::MatchFixedString);
    if (arialIdx >= 0)
        d_fmt_font_combo->setCurrentIndex(arialIdx);
}

void OriginStyleUiManager::populateGreekMenu()
{
    if (!d_fmt_greek_menu)
        return;
    d_fmt_greek_menu->clear();
    const QStringList symbols = {
        QStringLiteral("α"), QStringLiteral("β"), QStringLiteral("γ"), QStringLiteral("δ"),
        QStringLiteral("ε"), QStringLiteral("θ"), QStringLiteral("λ"), QStringLiteral("μ"),
        QStringLiteral("π"), QStringLiteral("ρ"), QStringLiteral("σ"), QStringLiteral("τ"),
        QStringLiteral("φ"), QStringLiteral("ω"), QStringLiteral("Δ"), QStringLiteral("Σ"),
        QStringLiteral("Ω"), QStringLiteral("±"), QStringLiteral("×"), QStringLiteral("°"),
        QStringLiteral("⁻¹"), QStringLiteral("²"), QStringLiteral("Å")
    };
    for (const QString &sym : symbols) {
        QAction *a = d_fmt_greek_menu->addAction(sym);
        connect(a, &QAction::triggered, this, [this, sym]() { insertFormatGreekSymbol(sym); });
    }
}

void OriginStyleUiManager::populateColorMenu(QMenu *menu, bool isFillColor)
{
    if (!menu)
        return;
    MenuDisposal::clearWithSubmenusDeferred(menu);

    if (isFillColor) {
        QAction *hollowAct = menu->addAction(makeHollowSymbolSwatchIcon(), tr("Hollow (White)"));
        connect(hollowAct, &QAction::triggered, this,
                [this]() { applyFormatFillColor(Qt::white, false, true); });

        QAction *noneAct = menu->addAction(makeColorSwatchIcon(Qt::transparent), tr("No Fill"));
        connect(noneAct, &QAction::triggered, this,
                [this]() { applyFormatFillColor(Qt::transparent, true, false); });
        menu->addSeparator();
    }

    const QList<QColor> recent = ColorHistory::recent(6);
    if (!recent.isEmpty()) {
        for (const QColor &c : recent) {
            QAction *a = menu->addAction(makeColorSwatchIcon(c), c.name().toUpper());
            connect(a, &QAction::triggered, this, [this, c, isFillColor]() {
                if (isFillColor)
                    applyFormatFillColor(c, false, false);
                else
                    applyFormatLineColor(c);
            });
        }
        menu->addSeparator();
    }

    const QList<QColor> defaults = ColorHistory::originDefaultColors();
    for (const QColor &c : defaults) {
        QAction *a = menu->addAction(makeColorSwatchIcon(c), c.name().toUpper());
        connect(a, &QAction::triggered, this, [this, c, isFillColor]() {
            if (isFillColor)
                applyFormatFillColor(c, false, false);
            else
                applyFormatLineColor(c);
        });
    }

    menu->addSeparator();
    QAction *customAct = menu->addAction(tr("More Colors..."));
    connect(customAct, &QAction::triggered, this, [this, isFillColor]() {
        if (!d_app || ApplicationWindow::isNonInteractiveContext(d_app))
            return;
        QPointer<OriginStyleUiManager> self(this);
        QPointer<ApplicationWindow> appGuard(d_app);
        const QColor seed = isFillColor ? d_last_fill_color : d_last_line_color;
        struct DialogGuard {
            QPointer<QColorDialog> ptr;
            ~DialogGuard() { delete ptr.data(); }
        } dlgGuard{ QPointer<QColorDialog>(new QColorDialog(seed, appGuard.data())) };
        dlgGuard.ptr->setWindowTitle(tr("Select Color"));
        if (dlgGuard.ptr->exec() != QDialog::Accepted || !self || !appGuard || !dlgGuard.ptr)
            return;
        const QColor picked = dlgGuard.ptr->selectedColor();
        if (!picked.isValid())
            return;
        if (isFillColor)
            self->applyFormatFillColor(picked, false, false);
        else
            self->applyFormatLineColor(picked);
    });
}

void OriginStyleUiManager::updateColorSwatchButtonIcon(QToolButton *btn, const QString &semanticId,
                                                       const QColor &color)
{
    if (!btn)
        return;
    const int iconPx = (btn->iconSize().width() > 0) ? btn->iconSize().width() : 26;
    const QIcon base = IconLoader::duotoneIcon(semanticId, iconPx, false);
    QPixmap pm = base.pixmap(QSize(iconPx, iconPx));
    if (pm.isNull()) {
        pm = QPixmap(iconPx, iconPx);
        pm.fill(Qt::transparent);
    }
    QPainter p(&pm);
    const QColor bar = color.isValid() ? color : QColor(Qt::black);
    p.fillRect(1, iconPx - 5, iconPx - 2, 4, bar);
    p.setPen(QColor(0x64, 0x74, 0x8B));
    p.drawRect(1, iconPx - 5, iconPx - 3, 3);
    btn->setIcon(QIcon(pm));
}

void OriginStyleUiManager::syncMirroredButtons()
{
    MyWidget *w = d_bound_window ? d_bound_window.data()
                                 : (d_app ? d_app->activeWindow() : nullptr);
    syncMirroredButtonsForWindow(w);
}

void OriginStyleUiManager::syncMirroredButtonsForWindow(MyWidget *w)
{
    const WindowKind kind = classifyWindow(w);
    const bool isTbl = (kind == WindowKind::Table);
    const bool isGraph2D = (kind == WindowKind::Graph2D);
    const bool isMatrix = (kind == WindowKind::Matrix);
    const bool canPlot2D = (isTbl || isMatrix);
    Table *tbl = isTbl ? qobject_cast<Table *>(w) : nullptr;
    const bool hasColTarget = (tbl && tbl->numCols() > 0);

    for (const MirroredButtonBinding &b : d_mirrored_buttons) {
        if (!b.btn || !b.act)
            continue;
        bool allowedInContext = true;
        QString disabledReason;
        QWidget *parentTb = b.btn->parentWidget();
        if (parentTb == d_tb_column && b.btn == d_col_btn_stats) {
            allowedInContext = hasColTarget;
            if (!allowedInContext)
                disabledReason = tr("Disabled: activate a Worksheet with columns");
        } else if (parentTb == d_tb_2dgraphs) {
            allowedInContext = canPlot2D;
            if (!allowedInContext)
                disabledReason = tr("Disabled: activate a Worksheet or Matrix");
        } else if (parentTb == d_tb_graph || parentTb == d_tb_object_edit) {
            allowedInContext = isGraph2D;
            if (!allowedInContext)
                disabledReason = tr("Disabled: activate a 2D Graph");
        } else if (parentTb == d_tb_tools) {
            // Keep Pointer enabled in all windows; graph-only tools require a 2D graph.
            allowedInContext = (d_app && b.act == d_app->btnPointer) || isGraph2D;
            if (!allowedInContext)
                disabledReason = tr("Disabled: activate a 2D Graph");
        } else if (parentTb == d_tb_format && d_app
                   && (b.act == d_app->actionFormatPainter
                       || b.act == d_app->actionCopyGraphFormat
                       || b.act == d_app->actionPasteGraphFormat)) {
            allowedInContext = isGraph2D;
            if (!allowedInContext)
                disabledReason = tr("Disabled: activate a 2D Graph");
        }

        const bool effEnabled = allowedInContext && b.act->isEnabled();
        if (allowedInContext && !b.act->isEnabled())
            disabledReason = tr("Disabled: unavailable for the current window or selection");
        b.btn->setEnabled(effEnabled);
        b.btn->setCheckable(b.act->isCheckable());
        if (b.act->isCheckable())
            b.btn->setChecked(b.act->isChecked());
        if (b.iconId.isEmpty() && !b.act->icon().isNull())
            b.btn->setIcon(b.act->icon());
        QString tip = cleanActionLabelForToolbarTip(b.act, b.fallbackTip);
        if (!b.act->shortcut().isEmpty())
            tip += QStringLiteral(" (%1)").arg(b.act->shortcut().toString(QKeySequence::NativeText));
        b.btn->setToolTip(formatOriginDisabledTip(tip, effEnabled, disabledReason));
        b.btn->setAccessibleName(cleanActionLabelForToolbarTip(b.act, b.fallbackTip));
    }

    auto appendDirectShortcutTip = [](QToolButton *b, QAction *act, const QString &base,
                                      const QString &disabledReason) {
        if (!b)
            return;
        QString tip = base;
        if (act && !act->shortcut().isEmpty())
            tip += QStringLiteral(" (%1)").arg(act->shortcut().toString(QKeySequence::NativeText));
        b->setToolTip(formatOriginDisabledTip(tip, b->isEnabled(), disabledReason));
        b->setAccessibleName(base);
    };
    appendDirectShortcutTip(d_col_btn_add, d_act_add_column, tr("Add Column"),
                            tr("Disabled: activate a Worksheet"));
    updateFormulaButtonState(kind, hasColTarget);
}

void OriginStyleUiManager::updateFormulaButtonState(WindowKind kind, bool hasColTarget)
{
    if (!d_col_btn_formula)
        return;
    const bool isMatrix = (kind == WindowKind::Matrix);
    const bool enabled = hasColTarget || isMatrix;
    const QString baseTip = isMatrix ? tr("Set Matrix Values / Formula...")
                                     : tr("Set Column Values / Formula...");
    QString fullTip = baseTip;
    QAction *scAct = isMatrix ? d_act_mat_formula.data() : d_act_col_props;
    if (scAct && !scAct->shortcut().isEmpty()) {
        fullTip += QStringLiteral(" (%1)")
                           .arg(scAct->shortcut().toString(QKeySequence::NativeText));
    } else if (enabled) {
        fullTip += QStringLiteral(" (Ctrl+Q)");
    }
    d_col_btn_formula->setEnabled(enabled);
    d_col_btn_formula->setAccessibleName(baseTip);
    d_col_btn_formula->setToolTip(
            formatOriginDisabledTip(fullTip, enabled, tr("Disabled: activate a Worksheet or Matrix")));
}

void OriginStyleUiManager::updateResponsiveToolbarBreaks()
{
    if (!d_active || !d_app || !d_tb_column)
        return;
    const int availW = d_app->width();
    const bool bothTop = d_tb_standard && d_tb_standard->isVisible() && d_tb_column->isVisible()
            && d_app->toolBarArea(d_tb_standard) == Qt::TopToolBarArea
            && d_app->toolBarArea(d_tb_column) == Qt::TopToolBarArea;
    if (bothTop) {
        for (QToolBar *tb : { d_tb_standard, d_tb_column }) {
            tb->ensurePolished();
            for (QWidget *cw : tb->findChildren<QWidget *>()) {
                if (cw)
                    cw->ensurePolished();
            }
            if (tb->layout())
                tb->layout()->invalidate();
        }
    }
    const int stdLayW = (d_tb_standard && d_tb_standard->layout())
            ? d_tb_standard->layout()->sizeHint().width()
            : (d_tb_standard ? d_tb_standard->sizeHint().width() : 0);
    const int colLayW = d_tb_column->layout()
            ? d_tb_column->layout()->sizeHint().width()
            : d_tb_column->sizeHint().width();
    const bool needBreak = bothTop && (availW < 980 || (stdLayW + colLayW + 64 > availW));
    const int targetMinW = (bothTop && !needBreak && stdLayW > 0) ? (stdLayW + 8) : 0;
    const bool minWChanged = (d_tb_standard && d_tb_standard->minimumWidth() != targetMinW);
    if (d_tb_standard && minWChanged) {
        d_tb_standard->setMinimumWidth(targetMinW);
        d_tb_standard->updateGeometry();
    }
    const bool curBreak = d_app->toolBarBreak(d_tb_column);
    auto isExtBtnStuck = [](QToolBar *tb, int layW) -> bool {
        if (!tb || !tb->isVisible() || tb->width() < layW)
            return false;
        QToolButton *eb = tb->findChild<QToolButton *>(QStringLiteral("qt_toolbar_ext_button"));
        return eb && eb->isVisible();
    };
    const bool extStuck = isExtBtnStuck(d_tb_standard, stdLayW) || isExtBtnStuck(d_tb_column, colLayW);
    if (needBreak == d_narrow_col_tb_break && needBreak == curBreak && !minWChanged && !extStuck)
        return;
    d_narrow_col_tb_break = needBreak;
    if (needBreak && !curBreak)
        d_app->insertToolBarBreak(d_tb_column);
    else if (!needBreak && curBreak)
        d_app->removeToolBarBreak(d_tb_column);
    if (d_app->layout()) {
        d_app->layout()->invalidate();
        d_app->layout()->activate();
    }
    for (QToolBar *tb : { d_tb_standard, d_tb_column }) {
        if (tb && tb->isVisible() && tb->layout()) {
            const int layW = tb->layout()->sizeHint().width();
            QToolButton *eb =
                    tb->findChild<QToolButton *>(QStringLiteral("qt_toolbar_ext_button"));
            // Qt5 QToolBar hide/restore transitions can leave both WA_WState_Visible and
            // WA_WState_Hidden set on qt_toolbar_ext_button, causing hide() to short-circuit.
            if (eb && eb->isVisible() && tb->width() >= layW) {
                if (eb->isHidden())
                    eb->setAttribute(Qt::WA_WState_Hidden, false);
                eb->hide();
            }
            tb->layout()->invalidate();
            tb->layout()->setGeometry(tb->rect());
            tb->updateGeometry();
        }
    }
}

void OriginStyleUiManager::updateToolbarsForWindow(MyWidget *w)
{
    if (!d_app || !d_active)
        return;

    // Scale Origin toolbar icon size (~1.3x of 20px -> 26x26 px) across all Origin toolbars.
    for (QToolBar *tb : { d_tb_standard, d_tb_column, d_tb_format, d_tb_torigraph,
                          d_tb_tools, d_tb_2dgraphs, d_tb_graph, d_tb_object_edit }) {
        if (tb && tb->iconSize() != QSize(26, 26)) {
            tb->setIconSize(QSize(26, 26));
            if (tb->layout())
                tb->layout()->invalidate();
            tb->updateGeometry();
        }
    }

    const WindowKind kind = classifyWindow(w);
    const bool isTbl = (kind == WindowKind::Table);
    const bool isGraph2D = (kind == WindowKind::Graph2D);

    Table *tbl = isTbl ? qobject_cast<Table *>(w) : nullptr;
    const bool hasColTarget = (tbl && tbl->numCols() > 0);
    const QString colDisabledReason = tr("Disabled: activate a Worksheet with columns");
    auto updateColTip = [&](QToolButton *b, const QString &baseTip, bool en) {
        if (!b)
            return;
        b->setEnabled(en);
        b->setToolTip(formatOriginDisabledTip(baseTip, en, colDisabledReason));
    };
    updateColTip(d_col_btn_x, tr("Set as X"), hasColTarget);
    updateColTip(d_col_btn_y, tr("Set as Y"), hasColTarget);
    updateColTip(d_col_btn_z, tr("Set as Z"), hasColTarget);
    updateColTip(d_col_btn_yerr, tr("Set as Y Error"), hasColTarget);
    updateColTip(d_col_btn_xerr, tr("Set as X Error"), hasColTarget);
    updateColTip(d_col_btn_label, tr("Set as Label"), hasColTarget);
    updateColTip(d_col_btn_none, tr("Disregard / None"), hasColTarget);
    updateFormulaButtonState(kind, hasColTarget);
    updateColTip(d_col_btn_sort_asc, tr("Sort Ascending"), hasColTarget);
    updateColTip(d_col_btn_sort_desc, tr("Sort Descending"), hasColTarget);
    updateResponsiveToolbarBreaks();

    if (d_col_btn_add) {
        d_col_btn_add->setEnabled(tbl != nullptr);
        d_col_btn_add->setToolTip(formatOriginDisabledTip(tr("Add Column"), tbl != nullptr,
                                                          tr("Disabled: activate a Worksheet")));
    }
    if (d_tb_object_edit) {
        const QString gDisabledReason = tr("Disabled: activate a 2D Graph");
        for (QToolButton *b : d_tb_object_edit->findChildren<QToolButton *>()) {
            if (!b)
                continue;
            b->setEnabled(isGraph2D);
            const QString base = b->accessibleName().isEmpty() ? b->text() : b->accessibleName();
            if (!base.isEmpty())
                b->setToolTip(formatOriginDisabledTip(base, isGraph2D, gDisabledReason));
        }
    }
    if (d_tools_reader_btn) {
        d_tools_reader_btn->setEnabled(isGraph2D);
        d_tools_reader_btn->setToolTip(formatOriginDisabledTip(
                cleanActionLabelForToolbarTip(d_app->btnPicker, tr("Screen Reader")), isGraph2D,
                tr("Disabled: activate a 2D Graph")));
    }
    if (d_tools_selector_btn) {
        d_tools_selector_btn->setEnabled(isGraph2D);
        d_tools_selector_btn->setToolTip(formatOriginDisabledTip(
                cleanActionLabelForToolbarTip(d_app->btnSelect, tr("Data Selector")), isGraph2D,
                tr("Disabled: activate a 2D Graph")));
    }
    if (d_fmt_preset_isij_btn) {
        d_fmt_preset_isij_btn->setToolTip(formatOriginDisabledTip(
                tr("ISIJ 85mm Preset (85mm, 11/10/9pt, 600 DPI)"), isGraph2D,
                tr("Disabled: activate a 2D Graph")));
    }
    if (d_fmt_preset_slide_btn) {
        d_fmt_preset_slide_btn->setToolTip(formatOriginDisabledTip(
                tr("Lab Slide Preset (18pt @ 140%, 83.3mm)"), isGraph2D,
                tr("Disabled: activate a 2D Graph")));
    }

    syncMirroredButtonsForWindow(w);
    syncFormatToolbarFromSelection();
}

void OriginStyleUiManager::retranslateOriginToolbars()
{
    auto retranslateToolbar = [](QToolBar *tb, const QString &title) {
        if (!tb)
            return;
        tb->setWindowTitle(title);
        tb->setAccessibleName(title);
    };
    retranslateToolbar(d_tb_standard, tr("Standard"));
    retranslateToolbar(d_tb_column, tr("Column"));
    retranslateToolbar(d_tb_format, tr("Format"));
    retranslateToolbar(d_tb_tools, tr("Tools"));
    retranslateToolbar(d_tb_2dgraphs, tr("2D Graphs"));
    retranslateToolbar(d_tb_graph, tr("Graph"));
    if (d_tb_object_edit) {
        retranslateToolbar(d_tb_object_edit, tr("Object Edit"));
        for (QToolButton *b : d_tb_object_edit->findChildren<QToolButton *>()) {
            if (!b)
                continue;
            const QByteArray raw = b->property("originObjEditLabel").toString().toLatin1();
            if (!raw.isEmpty()) {
                const QString lbl = tr(raw.constData());
                b->setToolTip(lbl);
                b->setAccessibleName(lbl);
            }
        }
    }
    retranslateToolbar(d_tb_torigraph, tr("ToriGraph"));
    if (d_std_switch_ui_btn) {
        d_std_switch_ui_btn->setText(tr("Ribbon"));
        d_std_switch_ui_btn->setAccessibleName(tr("Switch to ToriGraph UI (Ribbon)"));
        d_std_switch_ui_btn->setToolTip(tr("Switch to ToriGraph UI (Ribbon)"));
    }
    if (d_btn_std_side_by_side) {
        d_btn_std_side_by_side->setAccessibleName(tr("Arrange Side by Side"));
        d_btn_std_side_by_side->setToolTip(tr("Arrange Data and Graph Windows Side by Side"));
    }
    if (d_std_import_btn) {
        const QString importTip = tr("Import...");
        d_std_import_btn->setToolTip(importTip);
        d_std_import_btn->setAccessibleName(importTip);
    }
    if (d_std_import_menu) {
        for (QAction *act : d_std_import_menu->actions()) {
            if (!act)
                continue;
            const QString on = act->objectName();
            if (on == QLatin1String("OriginTbStd_ImportCsvAct"))
                act->setText(tr("Import ASCII / CSV..."));
            else if (on == QLatin1String("OriginTbStd_ImportExcelAct"))
                act->setText(tr("Import Excel (.xlsx)..."));
            else if (on == QLatin1String("OriginTbStd_ImportOpjAct"))
                act->setText(tr("Import Origin Project (.opj/.opju)..."));
        }
    }
    auto retranslateBtn = [](QToolButton *b, const QString &tip) {
        if (!b)
            return;
        b->setToolTip(tip);
        b->setAccessibleName(tip);
    };
    retranslateBtn(d_col_btn_x, tr("Set as X"));
    retranslateBtn(d_col_btn_y, tr("Set as Y"));
    retranslateBtn(d_col_btn_z, tr("Set as Z"));
    retranslateBtn(d_col_btn_yerr, tr("Set as Y Error"));
    retranslateBtn(d_col_btn_xerr, tr("Set as X Error"));
    retranslateBtn(d_col_btn_label, tr("Set as Label"));
    retranslateBtn(d_col_btn_none, tr("Disregard / None"));
    retranslateBtn(d_col_btn_add, tr("Add Column"));
    retranslateBtn(d_col_btn_formula, tr("Set Column Values / Formula..."));
    retranslateBtn(d_col_btn_sort_asc, tr("Sort Ascending"));
    retranslateBtn(d_col_btn_sort_desc, tr("Sort Descending"));

    if (d_fmt_font_combo) {
        d_fmt_font_combo->setToolTip(tr("Font Family"));
        d_fmt_font_combo->setAccessibleName(tr("Font Family"));
    }
    if (d_fmt_size_combo) {
        d_fmt_size_combo->setToolTip(tr("Font Size"));
        d_fmt_size_combo->setAccessibleName(tr("Font Size"));
    }
    retranslateBtn(d_fmt_bold_btn, tr("Bold"));
    retranslateBtn(d_fmt_italic_btn, tr("Italic"));
    retranslateBtn(d_fmt_underline_btn, tr("Underline"));
    retranslateBtn(d_fmt_sub_btn, tr("Subscript"));
    retranslateBtn(d_fmt_sup_btn, tr("Superscript"));
    retranslateBtn(d_fmt_greek_btn, tr("Greek & Symbol"));
    retranslateBtn(d_fmt_line_color_btn, tr("Line / Stroke Color"));
    retranslateBtn(d_fmt_fill_color_btn, tr("Fill Color"));
    if (d_fmt_line_width_combo) {
        d_fmt_line_width_combo->setToolTip(tr("Line Width"));
        d_fmt_line_width_combo->setAccessibleName(tr("Line Width"));
    }
    if (d_fmt_line_style_combo) {
        const QSignalBlocker blocker(d_fmt_line_style_combo);
        const int curIdx = d_fmt_line_style_combo->currentIndex();
        static const char *const kLineStyleLabels[] = {
            "Solid", "Dash", "Dot", "DashDot", "DashDotDot", "None"
        };
        for (int i = 0; i < d_fmt_line_style_combo->count() && i < 6; ++i)
            d_fmt_line_style_combo->setItemText(i, tr(kLineStyleLabels[i]));
        if (curIdx >= 0)
            d_fmt_line_style_combo->setCurrentIndex(curIdx);
        d_fmt_line_style_combo->setToolTip(tr("Line Style"));
        d_fmt_line_style_combo->setAccessibleName(tr("Line Style"));
    }
    if (d_fmt_sym_shape_combo) {
        const QSignalBlocker blocker(d_fmt_sym_shape_combo);
        const int curIdx = d_fmt_sym_shape_combo->currentIndex();
        static const char *const kSymShapeLabels[] = {
            "None", "Circle", "Square", "Up Triangle", "Down Triangle", "Diamond", "Star", "Cross"
        };
        for (int i = 0; i < d_fmt_sym_shape_combo->count() && i < 8; ++i)
            d_fmt_sym_shape_combo->setItemText(i, tr(kSymShapeLabels[i]));
        if (curIdx >= 0)
            d_fmt_sym_shape_combo->setCurrentIndex(curIdx);
        d_fmt_sym_shape_combo->setToolTip(tr("Symbol Shape"));
        d_fmt_sym_shape_combo->setAccessibleName(tr("Symbol Shape"));
    }
    if (d_fmt_sym_size_combo) {
        d_fmt_sym_size_combo->setToolTip(tr("Symbol Size"));
        d_fmt_sym_size_combo->setAccessibleName(tr("Symbol Size"));
    }
    if (d_fmt_preset_isij_btn) {
        d_fmt_preset_isij_btn->setText(tr("ISIJ Style"));
        d_fmt_preset_isij_btn->setAccessibleName(tr("ISIJ 85mm Preset (85mm, 11/10/9pt, 600 DPI)"));
        d_fmt_preset_isij_btn->setToolTip(tr("ISIJ 85mm Preset (85mm, 11/10/9pt, 600 DPI)"));
    }
    if (d_fmt_preset_slide_btn) {
        d_fmt_preset_slide_btn->setText(tr("Slide Style"));
        d_fmt_preset_slide_btn->setAccessibleName(tr("Lab Slide Preset (18pt @ 140%, 83.3mm)"));
        d_fmt_preset_slide_btn->setToolTip(tr("Lab Slide Preset (18pt @ 140%, 83.3mm)"));
    }

    // B-44: Refresh icons & accessible names across mirrored and special toolbar buttons
    for (const MirroredButtonBinding &b : d_mirrored_buttons) {
        if (!b.btn)
            continue;
        const int px = b.btn->iconSize().width() > 0 ? b.btn->iconSize().width() : 26;
        if (!b.iconId.isEmpty())
            b.btn->setIcon(IconLoader::duotoneIcon(b.iconId, px, false));
        else if (b.act && !b.act->icon().isNull())
            b.btn->setIcon(b.act->icon());
    }
    if (d_fmt_line_color_menu)
        populateColorMenu(d_fmt_line_color_menu, false);
    if (d_fmt_fill_color_menu)
        populateColorMenu(d_fmt_fill_color_menu, true);
    if (d_tools_reader_btn) {
        const QString readerTip =
                cleanActionLabelForToolbarTip(d_app ? d_app->btnPicker : nullptr, tr("Screen Reader"));
        d_tools_reader_btn->setAccessibleName(readerTip);
        d_tools_reader_btn->setToolTip(readerTip);
    }
    if (d_tools_selector_btn) {
        const QString selTip =
                cleanActionLabelForToolbarTip(d_app ? d_app->btnSelect : nullptr, tr("Data Selector"));
        d_tools_selector_btn->setAccessibleName(selTip);
        d_tools_selector_btn->setToolTip(selTip);
    }
    MyWidget *syncWin =
            d_bound_window ? d_bound_window.data() : (d_app ? d_app->activeWindow() : nullptr);
    syncMirroredButtonsForWindow(syncWin);
    for (QToolBar *tb : originToolBars()) {
        if (tb) {
            tb->ensurePolished();
            if (tb->layout()) {
                tb->layout()->invalidate();
                tb->layout()->activate();
            }
            tb->updateGeometry();
        }
    }
    updateToolbarsForWindow(syncWin);
    syncFormatToolbarFromSelection();
    updateResponsiveToolbarBreaks();
    if (d_app && d_app->layout()) {
        d_app->layout()->invalidate();
        d_app->layout()->activate();
    }
    for (QToolBar *tb : originToolBars()) {
        if (tb && tb->isVisible() && tb->layout()) {
            tb->layout()->invalidate();
            tb->layout()->activate();
        }
    }
}

void OriginStyleUiManager::resetOriginToolbarsToDefaults()
{
    if (!d_app)
        return;
    d_programmatic_tb_vis = true;
    for (QToolBar *tb : originToolBars()) {
        if (!tb)
            continue;
        const bool showDef = (tb != d_tb_torigraph);
        d_toolbar_user_visible.insert(tb, showDef);
        if (d_active)
            tb->setVisible(showDef);
    }
    d_programmatic_tb_vis = false;
}

void OriginStyleUiManager::showCustomizeToolbarsDialog()
{
    if (!d_app || ApplicationWindow::isNonInteractiveContext(d_app))
        return;

    QPointer<OriginStyleUiManager> self(this);
    QPointer<ApplicationWindow> appGuard(d_app);
    struct DialogGuard {
        QPointer<QDialog> ptr;
        ~DialogGuard() { delete ptr.data(); }
    } dlgGuard{ QPointer<QDialog>(new QDialog(appGuard.data())) };
    QDialog *dlg = dlgGuard.ptr.data();
    dlg->setObjectName(QStringLiteral("OriginCustomizeToolbarsDialog"));
    dlg->setWindowTitle(tr("Customize Toolbars"));
    dlg->setMinimumWidth(340);

    QVBoxLayout *vbox = new QVBoxLayout(dlg);
    QLabel *hdr = new QLabel(tr("Select toolbars to display in GUI 1.0.0:"), dlg);
    vbox->addWidget(hdr);

    QPointer<QListWidget> list = new QListWidget(dlg);
    list->setObjectName(QStringLiteral("OriginCustomizeToolbars_List"));
    QList<QPointer<QToolBar>> tbs;
    const QList<QToolBar *> rawTbs = originToolBars();
    tbs.reserve(rawTbs.size());
    for (QToolBar *tb : rawTbs) {
        if (!tb)
            continue;
        tbs.append(QPointer<QToolBar>(tb));
        QListWidgetItem *item = new QListWidgetItem(tb->windowTitle(), list);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(tb->isVisible() ? Qt::Checked : Qt::Unchecked);
        item->setData(Qt::UserRole, tb->objectName());
    }
    vbox->addWidget(list);

    QHBoxLayout *btnRow = new QHBoxLayout();
    QPushButton *resetBtn = new QPushButton(tr("&Reset to Defaults"), dlg);
    resetBtn->setObjectName(QStringLiteral("OriginCustomizeToolbars_ResetBtn"));
    btnRow->addWidget(resetBtn);
    btnRow->addStretch();

    QDialogButtonBox *bb =
            new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dlg);
    btnRow->addWidget(bb);
    vbox->addLayout(btnRow);

    connect(resetBtn, &QPushButton::clicked, dlg, [self, list, tbs]() {
        if (!self)
            return;
        self->resetOriginToolbarsToDefaults();
        if (!list)
            return;
        for (int i = 0; i < list->count() && i < tbs.size(); ++i) {
            if (QToolBar *tb = tbs.at(i).data()) {
                if (QListWidgetItem *item = list->item(i))
                    item->setCheckState(tb->isVisible() ? Qt::Checked : Qt::Unchecked);
            }
        }
    });
    connect(bb, &QDialogButtonBox::accepted, dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, dlg, &QDialog::reject);

    if (dlg->exec() == QDialog::Accepted && self && appGuard && dlgGuard.ptr && list) {
        self->d_programmatic_tb_vis = true;
        for (int i = 0; i < list->count() && i < tbs.size(); ++i) {
            QToolBar *tb = tbs.at(i).data();
            QListWidgetItem *item = list->item(i);
            if (tb && item) {
                const bool vis = (item->checkState() == Qt::Checked);
                self->d_toolbar_user_visible.insert(tb, vis);
                if (self->d_active)
                    tb->setVisible(vis);
            }
        }
        if (self)
            self->d_programmatic_tb_vis = false;
    }
}

void OriginStyleUiManager::applyColumnRoleToActiveTable(int roleCode)
{
    if (!d_app)
        return;
    Table *tbl = qobject_cast<Table *>(d_app->activeWindow());
    if (!tbl || !tbl->d_future_table || tbl->numCols() <= 0)
        return;

    QList<int> colIndices;
    const QStringList selNames = tbl->selectedColumns();
    for (const QString &name : selNames) {
        const int idx = tbl->colIndex(name);
        if (idx >= 0 && !colIndices.contains(idx))
            colIndices.append(idx);
    }
    if (colIndices.isEmpty()) {
        const int firstSel = tbl->firstSelectedColumn(false);
        if (firstSel >= 0 && firstSel < tbl->numCols())
            colIndices.append(firstSel);
        else {
            d_app->showUxHint(tr("Select a column in worksheet %1 first.").arg(tbl->name()));
            return;
        }
    }

    tbl->d_future_table->beginMacro(
            tr("%1: set column plot designation").arg(tbl->name()));
    for (int ci : colIndices) {
        if (ci < 0 || ci >= tbl->numCols())
            continue;
        Column *c = tbl->column(ci);
        if (!c)
            continue;
        if (roleCode == -100) {
            c->setLabelRole(true);
            // the texts left in empty numeric cells become the cell text, with Undo (R2A-01)
            if (c->columnMode() != SciDAVis::ColumnMode::Text)
                future::Table::convertColumnToTextKeepingMixed(c);
            c->setPlotDesignation(SciDAVis::noDesignation);
        } else {
            c->setLabelRole(false);
            c->setPlotDesignation(static_cast<SciDAVis::PlotDesignation>(roleCode));
        }
    }
    tbl->d_future_table->endMacro();
    tbl->notifyChanges();
}

void OriginStyleUiManager::sortActiveTableColumns(bool ascending)
{
    if (!d_app)
        return;
    Table *tbl = qobject_cast<Table *>(d_app->activeWindow());
    if (!tbl || !tbl->d_future_table || tbl->numCols() <= 0)
        return;

    QList<Column *> cols;
    const QStringList selNames = tbl->selectedColumns();
    for (const QString &name : selNames) {
        const int idx = tbl->colIndex(name);
        if (idx >= 0) {
            if (Column *c = tbl->column(idx))
                cols.append(c);
        }
    }
    if (cols.isEmpty()) {
        const int firstSel = tbl->firstSelectedColumn(false);
        if (firstSel >= 0 && firstSel < tbl->numCols()) {
            if (Column *c = tbl->column(firstSel))
                cols.append(c);
        }
    }
    if (cols.isEmpty()) {
        d_app->showUxHint(tr("Select a column in worksheet %1 first.").arg(tbl->name()));
        return;
    }

    Column *leading = cols.first();
    tbl->d_future_table->sortColumns(leading, cols, ascending);
    tbl->notifyChanges();
}

void OriginStyleUiManager::syncFormatToolbarFromSelection()
{
    if (!d_built || !d_app || d_syncing_format)
        return;
    d_syncing_format = true;

    const QSignalBlocker bFont(d_fmt_font_combo);
    const QSignalBlocker bSize(d_fmt_size_combo);
    const QSignalBlocker bWidth(d_fmt_line_width_combo);
    const QSignalBlocker bLStyle(d_fmt_line_style_combo);
    const QSignalBlocker bSymShape(d_fmt_sym_shape_combo);
    const QSignalBlocker bSymSize(d_fmt_sym_size_combo);
    const QSignalBlocker bBold(d_fmt_bold_btn);
    const QSignalBlocker bItalic(d_fmt_italic_btn);
    const QSignalBlocker bUnder(d_fmt_underline_btn);

    MyWidget *w = d_app->activeWindow();
    MultiLayer *ml = qobject_cast<MultiLayer *>(w);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    Table *tbl = qobject_cast<Table *>(w);

    bool enableFont = false;
    bool enableSubSup = false;
    bool enableGreek = false;
    bool enableLine = false;
    bool enableLineStyle = false;
    bool enableFill = false;
    bool enableSymbol = false;

    QFont currentFont;
    bool hasFont = false;
    QColor lineColor = d_last_line_color;
    QColor fillColor = d_last_fill_color;
    double lineWidth = -1.0;
    int lineStyleInt = -1;
    int symShapeInt = -1;
    int symSizePx = -1;

    if (tbl) {
        enableFont = true;
        int subRow = -1;
        QWidget *fw = QApplication::focusWidget();
        enableSubSup = isInlineFormatTextField(fw, &subRow) && subRow != 3;
        enableGreek = (qobject_cast<QLineEdit *>(fw) != nullptr
                       || qobject_cast<QPlainTextEdit *>(fw) != nullptr);
        enableLine = true;
        enableFill = true;
        currentFont = tableDisplayFont(tbl);
        hasFont = true;
        lineColor = tableDisplayTextColor(tbl);
        fillColor = tableDisplayBgColor(tbl);
    } else if (g) {
        bool enableSubSupGreek = false;
        const Graph::GraphSelection sel = g->currentSelection();
        switch (sel.kind) {
        case Graph::GraphSelection::PlotTitle:
            enableFont = true;
            enableSubSupGreek = true;
            enableLine = true;
            if (g->plotWidget()) {
                currentFont = g->plotWidget()->title().font();
                lineColor = g->plotWidget()->title().color();
                hasFont = true;
            }
            break;
        case Graph::GraphSelection::AxisTitle: {
            enableFont = true;
            enableSubSupGreek = true;
            enableLine = true;
            const int ax = (sel.primaryId >= 0 && sel.primaryId < 4) ? sel.primaryId
                                                                     : QwtPlot::xBottom;
            currentFont = g->axisTitleFont(ax);
            lineColor = g->axisTitleColor(ax);
            hasFont = true;
            break;
        }
        case Graph::GraphSelection::Axis: {
            enableFont = true;
            enableLine = true;
            enableLineStyle = false;
            const int ax = (sel.primaryId >= 0 && sel.primaryId < 4) ? sel.primaryId
                                                                     : QwtPlot::xBottom;
            currentFont = g->axisFont(ax);
            lineColor = g->axisColor(ax);
            lineWidth = g->plotWidget() ? g->plotWidget()->axesLinewidth() : 1;
            hasFont = true;
            break;
        }
        case Graph::GraphSelection::LegendBox:
        case Graph::GraphSelection::TextAnnotation: {
            enableFont = true;
            enableSubSupGreek = true;
            enableLine = true;
            enableFill = true;
            Legend *leg = (sel.kind == Graph::GraphSelection::LegendBox)
                    ? g->legend()
                    : g->textMarker(sel.primaryId);
            if (leg) {
                currentFont = leg->font();
                lineColor = leg->textColor();
                fillColor = leg->backgroundColor();
                hasFont = true;
            }
            break;
        }
        case Graph::GraphSelection::ArrowAnnotation:
            enableLine = true;
            enableLineStyle = true;
            if (ArrowMarker *arr = g->arrow(sel.primaryId)) {
                lineColor = arr->color();
                lineWidth = arr->widthF();
                lineStyleInt = int(arr->style());
            }
            break;
        case Graph::GraphSelection::ReferenceLine:
            enableLine = true;
            enableLineStyle = true;
            if (sel.primaryId >= 0 && sel.primaryId < g->referenceLines().size()) {
                const Graph::ReferenceLineSpec spec = g->referenceLines().at(sel.primaryId);
                lineColor = spec.color;
                lineWidth = spec.width;
                lineStyleInt = int(spec.style);
            }
            break;
        case Graph::GraphSelection::Curve:
        case Graph::GraphSelection::ErrorBars: {
            const int ci = resolvedTargetCurveIndex(g);
            if (ci >= 0 && ci < g->curves()) {
                enableLine = true;
                enableLineStyle = true;
                enableFill = true;
                enableSymbol = true;
                if (QwtPlotCurve *cv = g->curve(ci)) {
                    lineColor = (cv->style() != QwtPlotCurve::NoCurve)
                            ? cv->pen().color()
                            : cv->symbol().pen().color();
                    if (!lineColor.isValid())
                        lineColor = cv->pen().color();
                    lineWidth = cv->pen().widthF();
                    lineStyleInt = int(cv->pen().style());
                    const QwtSymbol &sym = cv->symbol();
                    symShapeInt = int(sym.style());
                    symSizePx = sym.size().width();
                    if (sym.style() != QwtSymbol::NoSymbol)
                        fillColor = sym.brush().color();
                    else if (cv->brush().style() != Qt::NoBrush)
                        fillColor = cv->brush().color();
                }
            }
            break;
        }
        default: {
            // Layer / Page / None: target the graph frame/axis backbone and canvas background.
            enableLine = true;
            enableLineStyle = false;
            enableFill = true;
            enableSymbol = false;
            currentFont = g->axisTitleFont(QwtPlot::xBottom);
            hasFont = true;
            lineWidth = g->plotWidget() ? g->plotWidget()->axesLinewidth() : 1;
            lineColor = g->axisColor(QwtPlot::xBottom);
            fillColor = g->plotWidget() ? g->plotWidget()->canvasBackground() : QColor(Qt::white);
            break;
        }
        }
        enableSubSup = enableSubSupGreek;
        enableGreek = enableSubSupGreek;
    }

    const bool hasAnyWindow = (ml != nullptr || tbl != nullptr);
    if (d_fmt_font_combo)
        d_fmt_font_combo->setEnabled(hasAnyWindow && enableFont);
    if (d_fmt_size_combo)
        d_fmt_size_combo->setEnabled(hasAnyWindow && enableFont);
    for (QToolButton *b : { d_fmt_bold_btn, d_fmt_italic_btn, d_fmt_underline_btn }) {
        if (b)
            b->setEnabled(hasAnyWindow && enableFont);
    }
    for (QToolButton *b : { d_fmt_sub_btn, d_fmt_sup_btn }) {
        if (b)
            b->setEnabled(hasAnyWindow && enableSubSup);
    }
    if (d_fmt_greek_btn)
        d_fmt_greek_btn->setEnabled(hasAnyWindow && enableGreek);
    if (d_fmt_line_color_btn) {
        d_fmt_line_color_btn->setEnabled(hasAnyWindow && enableLine);
        QString lineTip = tr("Line / Stroke Color");
        if (tbl) {
            lineTip = tr("Cell Text Color");
        } else if (g) {
            switch (g->currentSelection().kind) {
            case Graph::GraphSelection::AxisTitle:
            case Graph::GraphSelection::PlotTitle:
            case Graph::GraphSelection::LegendBox:
            case Graph::GraphSelection::TextAnnotation:
                lineTip = tr("Text Color");
                break;
            case Graph::GraphSelection::Axis:
                lineTip = tr("Axis Line Color");
                break;
            case Graph::GraphSelection::Curve:
            case Graph::GraphSelection::ErrorBars:
                lineTip = tr("Curve / Symbol Edge Color");
                break;
            case Graph::GraphSelection::ArrowAnnotation:
            case Graph::GraphSelection::ReferenceLine:
                lineTip = tr("Line / Arrow Color");
                break;
            default:
                lineTip = tr("Axis / Frame Color (All 4 Axes)");
                break;
            }
        }
        d_fmt_line_color_btn->setToolTip(lineTip);
    }
    if (d_fmt_fill_color_btn) {
        d_fmt_fill_color_btn->setEnabled(hasAnyWindow && enableFill);
        QString fillTip = tr("Fill Color");
        if (tbl) {
            fillTip = tr("Table Background Color");
        } else if (g) {
            switch (g->currentSelection().kind) {
            case Graph::GraphSelection::LegendBox:
            case Graph::GraphSelection::TextAnnotation:
                fillTip = tr("Legend / Text Background Color");
                break;
            case Graph::GraphSelection::Curve:
            case Graph::GraphSelection::ErrorBars:
                fillTip = tr("Curve / Symbol Fill Color");
                break;
            default:
                fillTip = tr("Canvas Background Color");
                break;
            }
        }
        d_fmt_fill_color_btn->setToolTip(fillTip);
    }
    if (d_fmt_line_width_combo)
        d_fmt_line_width_combo->setEnabled(ml != nullptr && enableLine);
    if (d_fmt_line_style_combo)
        d_fmt_line_style_combo->setEnabled(ml != nullptr && enableLineStyle);
    if (d_fmt_sym_shape_combo)
        d_fmt_sym_shape_combo->setEnabled(ml != nullptr && enableSymbol);
    if (d_fmt_sym_size_combo)
        d_fmt_sym_size_combo->setEnabled(ml != nullptr && enableSymbol);
    if (d_fmt_preset_isij_btn)
        d_fmt_preset_isij_btn->setEnabled(ml != nullptr);
    if (d_fmt_preset_slide_btn)
        d_fmt_preset_slide_btn->setEnabled(ml != nullptr);

    if (hasFont) {
        if (d_fmt_font_combo) {
            int fIdx = d_fmt_font_combo->findText(currentFont.family(), Qt::MatchFixedString);
            if (fIdx < 0) {
                d_fmt_font_combo->addItem(currentFont.family());
                fIdx = d_fmt_font_combo->count() - 1;
            }
            d_fmt_font_combo->setCurrentIndex(fIdx);
        }
        if (d_fmt_size_combo) {
            const double pt = PlotStyleLimits::effectiveFontPointSizeF(currentFont, 12.0);
            const QString ptTxt = (std::abs(pt - std::round(pt)) < 0.05)
                    ? QString::number(qRound(pt))
                    : QString::number(pt, 'g', 3);
            const int sIdx = d_fmt_size_combo->findText(ptTxt);
            if (sIdx >= 0) {
                d_fmt_size_combo->setCurrentIndex(sIdx);
            } else {
                d_fmt_size_combo->setEditText(ptTxt);
            }
            if (QLineEdit *le = d_fmt_size_combo->lineEdit())
                le->setCursorPosition(0);
        }
        if (d_fmt_bold_btn)
            d_fmt_bold_btn->setChecked(currentFont.bold());
        if (d_fmt_italic_btn)
            d_fmt_italic_btn->setChecked(currentFont.italic());
        if (d_fmt_underline_btn)
            d_fmt_underline_btn->setChecked(currentFont.underline());
    }

    if (lineColor.isValid()) {
        d_last_line_color = lineColor;
        updateColorSwatchButtonIcon(d_fmt_line_color_btn, QStringLiteral("fmt-line-color"),
                                    lineColor);
    }
    if (fillColor.isValid()) {
        d_last_fill_color = fillColor;
        updateColorSwatchButtonIcon(d_fmt_fill_color_btn, QStringLiteral("fmt-fill-color"),
                                    fillColor);
    }

    if (d_fmt_line_width_combo && lineWidth > 0.0) {
        const QSignalBlocker lwBlock(d_fmt_line_width_combo);
        int exactIdx = -1;
        for (int i = 0; i < d_fmt_line_width_combo->count(); ++i) {
            if (std::abs(d_fmt_line_width_combo->itemData(i).toDouble() - lineWidth) < 1e-4) {
                exactIdx = i;
                break;
            }
        }
        if (exactIdx >= 0) {
            d_fmt_line_width_combo->setCurrentIndex(exactIdx);
        } else {
            const QString lwTxt = (std::abs(lineWidth - std::round(lineWidth)) < 0.01)
                    ? QString::number(qRound(lineWidth))
                    : QString::number(lineWidth, 'g', 4);
            d_fmt_line_width_combo->setCurrentIndex(-1);
            d_fmt_line_width_combo->setEditText(lwTxt);
        }
        if (QLineEdit *le = d_fmt_line_width_combo->lineEdit())
            le->setCursorPosition(0);
    }
    if (d_fmt_line_style_combo && lineStyleInt >= 0) {
        const int idx = d_fmt_line_style_combo->findData(lineStyleInt);
        if (idx >= 0)
            d_fmt_line_style_combo->setCurrentIndex(idx);
    }
    if (d_fmt_sym_shape_combo && symShapeInt >= 0) {
        const int idx = d_fmt_sym_shape_combo->findData(symShapeInt);
        if (idx >= 0)
            d_fmt_sym_shape_combo->setCurrentIndex(idx);
    }
    if (d_fmt_sym_size_combo && symSizePx > 0) {
        const QSignalBlocker szBlock(d_fmt_sym_size_combo);
        const int exactIdx = d_fmt_sym_size_combo->findData(symSizePx);
        if (exactIdx >= 0) {
            d_fmt_sym_size_combo->setCurrentIndex(exactIdx);
        } else {
            d_fmt_sym_size_combo->setCurrentIndex(-1);
            d_fmt_sym_size_combo->setEditText(QString::number(symSizePx));
        }
        if (QLineEdit *le = d_fmt_sym_size_combo->lineEdit())
            le->setCursorPosition(0);
    }

    d_syncing_format = false;
}

namespace {

template <typename Fn>
void runGraphFormatEdit(ApplicationWindow *app, MultiLayer *ml, Graph *g, const QString &undoLabel,
                        bool keepLayerFrame, Fn &&fn)
{
    if (!app || !ml || !g)
        return;
    const QString before = ml->captureUndoSnapshot();
    LayerFrameKeeper keeper(keepLayerFrame ? g : nullptr);
    const bool changed = fn();
    if (!changed)
        return;
    if (keepLayerFrame)
        keeper.restore();
    g->replot();
    g->notifyChanges();
    ml->pushUndoSnapshot(undoLabel, before);
    app->modifiedProject();
    if (app->graphInspectorDock())
        app->graphInspectorDock()->syncInspectorFromSelection(false);
}

bool applyFontMutationToGraphSelection(Graph *g, const std::function<void(QFont &)> &mutator)
{
    if (!g)
        return false;
    const Graph::GraphSelection sel = g->currentSelection();
    switch (sel.kind) {
    case Graph::GraphSelection::PlotTitle:
        if (g->plotWidget()) {
            QFont f = g->plotWidget()->title().font();
            mutator(f);
            g->setTitleFont(f);
            return true;
        }
        return false;
    case Graph::GraphSelection::AxisTitle: {
        const int ax = (sel.primaryId >= 0 && sel.primaryId < 4) ? sel.primaryId : QwtPlot::xBottom;
        QFont f = g->axisTitleFont(ax);
        mutator(f);
        g->setAxisTitleFont(ax, f);
        return true;
    }
    case Graph::GraphSelection::Axis: {
        const int ax = (sel.primaryId >= 0 && sel.primaryId < 4) ? sel.primaryId : QwtPlot::xBottom;
        QFont f = g->axisFont(ax);
        mutator(f);
        g->setAxisFont(ax, f);
        return true;
    }
    case Graph::GraphSelection::LegendBox:
        if (Legend *leg = g->legend()) {
            QFont f = leg->font();
            mutator(f);
            leg->setFont(f);
            return true;
        }
        return false;
    case Graph::GraphSelection::TextAnnotation:
        if (Legend *txt = g->textMarker(sel.primaryId)) {
            QFont f = txt->font();
            mutator(f);
            txt->setFont(f);
            return true;
        }
        return false;
    default:
        return false;
    }
}

} // namespace

void OriginStyleUiManager::applyFormatFontFamily(const QString &family)
{
    if (!d_app || family.isEmpty())
        return;
    MyWidget *w = d_app->activeWindow();
    if (Table *tbl = qobject_cast<Table *>(w)) {
        const QFont oldF = tableDisplayFont(tbl);
        QFont f = oldF;
        f.setFamily(family);
        if (tbl->d_future_table && tbl->d_future_table->undoStack()) {
            tbl->d_future_table->undoStack()->push(new TableFormatUndoCmd(
                    tbl, TableFormatUndoCmd::Font, oldF, f, tr("Change Font Family")));
        } else {
            tbl->setTextFont(f);
            tbl->notifyChanges();
        }
        syncFormatToolbarFromSelection();
        return;
    }
    MultiLayer *ml = qobject_cast<MultiLayer *>(w);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    if (!ml || !g)
        return;
    runGraphFormatEdit(d_app, ml, g, tr("Change Font Family"), true, [&]() {
        return applyFontMutationToGraphSelection(g, [&](QFont &f) { f.setFamily(family); });
    });
    syncFormatToolbarFromSelection();
}

void OriginStyleUiManager::applyFormatFontSize(double pt)
{
    if (!d_app)
        return;
    const double clamped = qBound(PlotStyleLimits::kFontSizeMin, pt, PlotStyleLimits::kFontSizeMax);
    MyWidget *w = d_app->activeWindow();
    if (Table *tbl = qobject_cast<Table *>(w)) {
        const QFont oldF = tableDisplayFont(tbl);
        QFont f = oldF;
        f.setPointSizeF(clamped);
        if (tbl->d_future_table && tbl->d_future_table->undoStack()) {
            tbl->d_future_table->undoStack()->push(new TableFormatUndoCmd(
                    tbl, TableFormatUndoCmd::Font, oldF, f, tr("Change Font Size")));
        } else {
            tbl->setTextFont(f);
            tbl->notifyChanges();
        }
        syncFormatToolbarFromSelection();
        return;
    }
    MultiLayer *ml = qobject_cast<MultiLayer *>(w);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    if (!ml || !g)
        return;
    runGraphFormatEdit(d_app, ml, g, tr("Change Font Size"), true, [&]() {
        return applyFontMutationToGraphSelection(g, [&](QFont &f) { f.setPointSizeF(clamped); });
    });
    syncFormatToolbarFromSelection();
}

void OriginStyleUiManager::applyFormatTextFlag(int flagKind)
{
    if (!d_app)
        return;

    const QString openTag = (flagKind == 0) ? QStringLiteral("<b>")
                          : (flagKind == 1) ? QStringLiteral("<i>")
                                            : QStringLiteral("<u>");
    const QString closeTag = (flagKind == 0) ? QStringLiteral("</b>")
                           : (flagKind == 1) ? QStringLiteral("</i>")
                                             : QStringLiteral("</u>");

    int subRow = -1;
    QWidget *fw = QApplication::focusWidget();
    if (isInlineFormatTextField(fw, &subRow)) {
        if (subRow == 3) // Formula F(x)= must not receive HTML formatting tags
            return;
        if (QLineEdit *le = qobject_cast<QLineEdit *>(fw)) {
            CanvasInlineTextEditor::toggleTagInField(le, openTag, closeTag);
            return;
        }
        if (QPlainTextEdit *te = qobject_cast<QPlainTextEdit *>(fw)) {
            CanvasInlineTextEditor::toggleTagInField(te, openTag, closeTag);
            return;
        }
    }

    const QString undoLabel = (flagKind == 0) ? tr("Toggle Bold")
                            : (flagKind == 1) ? tr("Toggle Italic")
                                              : tr("Toggle Underline");
    MyWidget *w = d_app->activeWindow();
    if (Table *tbl = qobject_cast<Table *>(w)) {
        const QFont oldF = tableDisplayFont(tbl);
        QFont f = oldF;
        if (flagKind == 0)
            f.setBold(!f.bold());
        else if (flagKind == 1)
            f.setItalic(!f.italic());
        else
            f.setUnderline(!f.underline());
        if (tbl->d_future_table && tbl->d_future_table->undoStack()) {
            tbl->d_future_table->undoStack()->push(new TableFormatUndoCmd(
                    tbl, TableFormatUndoCmd::Font, oldF, f, undoLabel));
        } else {
            tbl->setTextFont(f);
            tbl->notifyChanges();
        }
        syncFormatToolbarFromSelection();
        return;
    }

    MultiLayer *ml = qobject_cast<MultiLayer *>(w);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    if (!ml || !g)
        return;
    runGraphFormatEdit(d_app, ml, g, undoLabel, true, [&]() {
        const bool targetOn = (flagKind == 0 && d_fmt_bold_btn)       ? d_fmt_bold_btn->isChecked()
                            : (flagKind == 1 && d_fmt_italic_btn)     ? d_fmt_italic_btn->isChecked()
                            : (flagKind == 2 && d_fmt_underline_btn)  ? d_fmt_underline_btn->isChecked()
                                                                      : true;
        return applyFontMutationToGraphSelection(g, [&](QFont &f) {
            if (flagKind == 0)
                f.setBold(targetOn);
            else if (flagKind == 1)
                f.setItalic(targetOn);
            else
                f.setUnderline(targetOn);
        });
    });
    syncFormatToolbarFromSelection();
}

void OriginStyleUiManager::applyFormatSubSup(bool isSup)
{
    if (!d_app)
        return;
    const QString openTag = isSup ? QStringLiteral("<sup>") : QStringLiteral("<sub>");
    const QString closeTag = isSup ? QStringLiteral("</sup>") : QStringLiteral("</sub>");

    int subRow = -1;
    QWidget *fw = QApplication::focusWidget();
    if (isInlineFormatTextField(fw, &subRow)) {
        if (subRow == 3)
            return; // Never inject HTML tags into F(x)= formulas
        if (QLineEdit *le = qobject_cast<QLineEdit *>(fw)) {
            CanvasInlineTextEditor::toggleTagInField(le, openTag, closeTag);
            return;
        }
        if (QPlainTextEdit *te = qobject_cast<QPlainTextEdit *>(fw)) {
            CanvasInlineTextEditor::toggleTagInField(te, openTag, closeTag);
            return;
        }
    }

    MultiLayer *ml = qobject_cast<MultiLayer *>(d_app->activeWindow());
    Graph *g = ml ? ml->activeGraph() : nullptr;
    if (!ml || !g)
        return;

    const Graph::GraphSelection sel = g->currentSelection();
    runGraphFormatEdit(
            d_app, ml, g, isSup ? tr("Toggle Superscript") : tr("Toggle Subscript"), true, [&]() {
                if (sel.kind == Graph::GraphSelection::PlotTitle && g->plotWidget()) {
                    const QString t = g->plotWidget()->title().text();
                    g->setTitle(GraphMiniToolbar::toggleMarkupPerLine(t, openTag, closeTag));
                    return true;
                }
                if (sel.kind == Graph::GraphSelection::AxisTitle) {
                    const int ax = (sel.primaryId >= 0 && sel.primaryId < 4) ? sel.primaryId
                                                                             : QwtPlot::xBottom;
                    const QString t = g->axisTitle(ax);
                    g->setAxisTitle(ax, GraphMiniToolbar::toggleMarkupPerLine(t, openTag, closeTag));
                    return true;
                }
                if (sel.kind == Graph::GraphSelection::LegendBox && g->legend()) {
                    const QString t = g->legend()->text();
                    g->legend()->setText(
                            GraphMiniToolbar::toggleMarkupPerLine(t, openTag, closeTag));
                    return true;
                }
                if (sel.kind == Graph::GraphSelection::TextAnnotation) {
                    if (Legend *txt = g->textMarker(sel.primaryId)) {
                        txt->setText(GraphMiniToolbar::toggleMarkupPerLine(txt->text(), openTag,
                                                                           closeTag));
                        return true;
                    }
                }
                return false;
            });
}

void OriginStyleUiManager::insertFormatGreekSymbol(const QString &sym)
{
    if (!d_app || sym.isEmpty())
        return;
    if (QLineEdit *le = qobject_cast<QLineEdit *>(QApplication::focusWidget())) {
        le->insert(sym);
        return;
    }
    if (QPlainTextEdit *te = qobject_cast<QPlainTextEdit *>(QApplication::focusWidget())) {
        te->insertPlainText(sym);
        return;
    }

    MultiLayer *ml = qobject_cast<MultiLayer *>(d_app->activeWindow());
    Graph *g = ml ? ml->activeGraph() : nullptr;
    if (!ml || !g)
        return;

    const Graph::GraphSelection sel = g->currentSelection();
    runGraphFormatEdit(d_app, ml, g, tr("Insert Symbol"), true, [&]() {
        if (sel.kind == Graph::GraphSelection::PlotTitle && g->plotWidget()) {
            g->setTitle(g->plotWidget()->title().text() + sym);
            return true;
        }
        if (sel.kind == Graph::GraphSelection::AxisTitle) {
            const int ax =
                    (sel.primaryId >= 0 && sel.primaryId < 4) ? sel.primaryId : QwtPlot::xBottom;
            g->setAxisTitle(ax, g->axisTitle(ax) + sym);
            return true;
        }
        if (sel.kind == Graph::GraphSelection::LegendBox && g->legend()) {
            g->legend()->setText(g->legend()->text() + sym);
            return true;
        }
        if (sel.kind == Graph::GraphSelection::TextAnnotation) {
            if (Legend *txt = g->textMarker(sel.primaryId)) {
                txt->setText(txt->text() + sym);
                return true;
            }
        }
        return false;
    });
}

void OriginStyleUiManager::applyFormatLineColor(const QColor &color)
{
    if (!d_app || !color.isValid())
        return;
    d_last_line_color = color;
    ColorHistory::add(color);
    updateColorSwatchButtonIcon(d_fmt_line_color_btn, QStringLiteral("fmt-line-color"), color);
    populateColorMenu(d_fmt_line_color_menu, false);

    MyWidget *w = d_app->activeWindow();
    if (Table *tbl = qobject_cast<Table *>(w)) {
        const QColor oldC = tableDisplayTextColor(tbl);
        if (tbl->d_future_table && tbl->d_future_table->undoStack()) {
            tbl->d_future_table->undoStack()->push(new TableFormatUndoCmd(
                    tbl, TableFormatUndoCmd::TextColor, oldC, color, tr("Change Color")));
        } else {
            tbl->setTextColor(color);
            tbl->notifyChanges();
        }
        syncFormatToolbarFromSelection();
        return;
    }

    MultiLayer *ml = qobject_cast<MultiLayer *>(w);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    if (!ml || !g)
        return;

    const Graph::GraphSelection sel = g->currentSelection();
    runGraphFormatEdit(d_app, ml, g, tr("Change Color"), false, [&]() {
        switch (sel.kind) {
        case Graph::GraphSelection::PlotTitle:
            g->setTitleColor(color);
            return true;
        case Graph::GraphSelection::AxisTitle: {
            const int ax =
                    (sel.primaryId >= 0 && sel.primaryId < 4) ? sel.primaryId : QwtPlot::xBottom;
            setAxisTitleColorById(g, ax, color);
            return true;
        }
        case Graph::GraphSelection::Axis: {
            const int ax =
                    (sel.primaryId >= 0 && sel.primaryId < 4) ? sel.primaryId : QwtPlot::xBottom;
            setAxisLineAndTickColorById(g, ax, color);
            return true;
        }
        case Graph::GraphSelection::LegendBox:
            if (Legend *leg = g->legend()) {
                leg->setTextColor(color);
                return true;
            }
            return false;
        case Graph::GraphSelection::TextAnnotation:
            if (Legend *txt = g->textMarker(sel.primaryId)) {
                txt->setTextColor(color);
                return true;
            }
            return false;
        case Graph::GraphSelection::ArrowAnnotation:
            if (ArrowMarker *arr = g->arrow(sel.primaryId)) {
                arr->setColor(color);
                return true;
            }
            return false;
        case Graph::GraphSelection::ReferenceLine:
            if (sel.primaryId >= 0 && sel.primaryId < g->referenceLines().size()) {
                Graph::ReferenceLineSpec spec = g->referenceLines().at(sel.primaryId);
                spec.color = color;
                g->updateReferenceLine(sel.primaryId, spec);
                return true;
            }
            return false;
        case Graph::GraphSelection::ErrorBars:
            if (auto *err = dynamic_cast<QwtErrorPlotCurve *>(g->curve(sel.primaryId))) {
                err->setColor(color);
                return true;
            }
            return false;
        case Graph::GraphSelection::Curve: {
            const int ci = resolvedTargetCurveIndex(g);
            if (ci >= 0 && ci < g->curves()) {
                if (QwtPlotCurve *cv = g->curve(ci)) {
                    CurveStyleOps::applySeriesColor(cv, color, true);
                    return true;
                }
            }
            return false;
        }
        default:
            for (int ax = 0; ax < 4; ++ax)
                setAxisLineAndTickColorById(g, ax, color);
            return true;
        }
    });
    syncFormatToolbarFromSelection();
}

void OriginStyleUiManager::applyFormatFillColor(const QColor &color, bool noBrush, bool hollowWhite)
{
    if (!d_app)
        return;
    const QColor storedColor = hollowWhite ? QColor(Qt::white) : color;
    if (storedColor.isValid()) {
        d_last_fill_color = storedColor;
        if (!noBrush && !hollowWhite)
            ColorHistory::add(storedColor);
    }
    updateColorSwatchButtonIcon(d_fmt_fill_color_btn, QStringLiteral("fmt-fill-color"),
                                noBrush ? QColor(Qt::transparent) : d_last_fill_color);
    populateColorMenu(d_fmt_fill_color_menu, true);

    MyWidget *w = d_app->activeWindow();
    if (Table *tbl = qobject_cast<Table *>(w)) {
        const QColor oldBg = tableDisplayBgColor(tbl);
        const QColor nextBg = (noBrush || hollowWhite || !color.isValid()) ? QColor(Qt::white)
                                                                           : color;
        if (tbl->d_future_table && tbl->d_future_table->undoStack()) {
            tbl->d_future_table->undoStack()->push(new TableFormatUndoCmd(
                    tbl, TableFormatUndoCmd::BgColor, oldBg, nextBg, tr("Change Fill Color")));
        } else {
            tbl->setBackgroundColor(nextBg);
            tbl->notifyChanges();
        }
        syncFormatToolbarFromSelection();
        return;
    }

    MultiLayer *ml = qobject_cast<MultiLayer *>(w);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    if (!ml || !g)
        return;

    const Graph::GraphSelection sel = g->currentSelection();
    runGraphFormatEdit(d_app, ml, g, tr("Change Fill Color"), false, [&]() {
        if (sel.kind == Graph::GraphSelection::LegendBox && g->legend()) {
            g->legend()->setBackgroundColor(noBrush ? QColor(Qt::transparent) : d_last_fill_color);
            return true;
        }
        if (sel.kind == Graph::GraphSelection::TextAnnotation) {
            if (Legend *txt = g->textMarker(sel.primaryId)) {
                txt->setBackgroundColor(noBrush ? QColor(Qt::transparent) : d_last_fill_color);
                return true;
            }
            return false;
        }
        if (sel.kind != Graph::GraphSelection::Curve
            && sel.kind != Graph::GraphSelection::ErrorBars) {
            g->setCanvasBackground(noBrush ? QColor(Qt::transparent) : d_last_fill_color);
            return true;
        }
        const int ci = resolvedTargetCurveIndex(g);
        if (ci < 0 || ci >= g->curves())
            return false;
        QwtPlotCurve *cv = g->curve(ci);
        if (!cv)
            return false;

        if (hollowWhite) {
            g->setCurveSymbolHollow(ci, true);
            return true;
        }
        if (cv->symbol().style() != QwtSymbol::NoSymbol) {
            g->setCurveSymbolHollow(ci, false);
            QwtSymbol sym = cv->symbol();
            sym.setBrush(noBrush ? QBrush(Qt::NoBrush) : QBrush(d_last_fill_color));
            g->setCurveSymbol(ci, sym);
        }
        const int ct = g->curveType(ci);
        if (ct == Graph::Area || ct == Graph::VerticalBars || ct == Graph::HorizontalBars
            || ct == Graph::Histogram || ct == Graph::Box) {
            QBrush br = cv->brush();
            if (noBrush) {
                cv->setBrush(QBrush(Qt::NoBrush));
            } else {
                const Qt::BrushStyle st =
                        (br.style() == Qt::NoBrush) ? Qt::SolidPattern : br.style();
                cv->setBrush(QBrush(d_last_fill_color, st));
            }
        }
        return true;
    });
    syncFormatToolbarFromSelection();
}

void OriginStyleUiManager::applyFormatLineWidth(double widthPt)
{
    if (!d_app || widthPt <= 0.0)
        return;
    MultiLayer *ml = qobject_cast<MultiLayer *>(d_app->activeWindow());
    Graph *g = ml ? ml->activeGraph() : nullptr;
    if (!ml || !g)
        return;

    const Graph::GraphSelection sel = g->currentSelection();
    runGraphFormatEdit(d_app, ml, g, tr("Change Line Width"), false, [&]() {
        if (sel.kind == Graph::GraphSelection::Axis || sel.kind == Graph::GraphSelection::Layer
            || sel.kind == Graph::GraphSelection::Page || sel.kind == Graph::GraphSelection::None) {
            g->setAxesLinewidth(qMax(1, qRound(widthPt)));
            return true;
        }
        if (sel.kind == Graph::GraphSelection::ArrowAnnotation) {
            if (ArrowMarker *arr = g->arrow(sel.primaryId)) {
                arr->setWidthF(widthPt);
                return true;
            }
            return false;
        }
        if (sel.kind == Graph::GraphSelection::ReferenceLine) {
            if (sel.primaryId >= 0 && sel.primaryId < g->referenceLines().size()) {
                Graph::ReferenceLineSpec spec = g->referenceLines().at(sel.primaryId);
                spec.width = widthPt;
                g->updateReferenceLine(sel.primaryId, spec);
                return true;
            }
            return false;
        }
        if (sel.kind == Graph::GraphSelection::ErrorBars) {
            if (auto *err = dynamic_cast<QwtErrorPlotCurve *>(g->curve(sel.primaryId))) {
                err->setWidth(qMax(1, qRound(widthPt)));
                return true;
            }
            return false;
        }
        const int ci = resolvedTargetCurveIndex(g);
        if (ci >= 0 && ci < g->curves()) {
            if (QwtPlotCurve *cv = g->curve(ci)) {
                CurveStyleOps::ensureCurveVisible(g, ci, true, true);
                QPen p = cv->pen();
                p.setWidthF(widthPt);
                cv->setPen(p);
                return true;
            }
        }
        return false;
    });
    syncFormatToolbarFromSelection();
}

void OriginStyleUiManager::applyFormatLineStyle(int penStyleInt)
{
    if (!d_app)
        return;
    MultiLayer *ml = qobject_cast<MultiLayer *>(d_app->activeWindow());
    Graph *g = ml ? ml->activeGraph() : nullptr;
    if (!ml || !g)
        return;

    const Qt::PenStyle nextStyle = static_cast<Qt::PenStyle>(penStyleInt);
    const Graph::GraphSelection sel = g->currentSelection();
    runGraphFormatEdit(d_app, ml, g, tr("Change Line Style"), false, [&]() {
        if (sel.kind == Graph::GraphSelection::ArrowAnnotation) {
            if (ArrowMarker *arr = g->arrow(sel.primaryId)) {
                arr->setStyle(nextStyle);
                return true;
            }
            return false;
        }
        if (sel.kind == Graph::GraphSelection::ReferenceLine) {
            if (sel.primaryId >= 0 && sel.primaryId < g->referenceLines().size()) {
                Graph::ReferenceLineSpec spec = g->referenceLines().at(sel.primaryId);
                spec.style = nextStyle;
                g->updateReferenceLine(sel.primaryId, spec);
                return true;
            }
            return false;
        }
        if (sel.kind != Graph::GraphSelection::Curve
            && sel.kind != Graph::GraphSelection::ErrorBars) {
            return false;
        }
        const int ci = resolvedTargetCurveIndex(g);
        if (ci < 0 || ci >= g->curves())
            return false;
        QwtPlotCurve *cv = g->curve(ci);
        if (!cv)
            return false;

        if (nextStyle == Qt::NoPen) {
            if (cv->symbol().style() == QwtSymbol::NoSymbol) {
                QwtSymbol sym = cv->symbol();
                sym.setStyle(QwtSymbol::Ellipse);
                sym.setSize(QSize(7, 7));
                sym.setPen(QPen(cv->pen().color(), 1.2));
                sym.setBrush(QBrush(cv->pen().color()));
                g->setCurveSymbol(ci, sym);
            }
            const int resolvedCi =
                    CurveStyleOps::convertCurveTypeKeepingStyle(g, ci, Graph::Scatter, false);
            if (resolvedCi < 0 || resolvedCi >= g->curves())
                return false;
            cv = g->curve(resolvedCi);
            if (!cv)
                return false;
            QPen p = cv->pen();
            p.setStyle(Qt::NoPen);
            cv->setPen(p);
            return true;
        }

        CurveStyleOps::ensureCurveVisible(g, ci, true, true);
        QPen p = cv->pen();
        p.setStyle(nextStyle);
        if (p.widthF() <= 0.0)
            p.setWidthF(1.5);
        cv->setPen(p);
        return true;
    });
    syncFormatToolbarFromSelection();
}

void OriginStyleUiManager::applyFormatSymbolShape(int symStyleInt)
{
    if (!d_app)
        return;
    MultiLayer *ml = qobject_cast<MultiLayer *>(d_app->activeWindow());
    Graph *g = ml ? ml->activeGraph() : nullptr;
    if (!ml || !g)
        return;

    const QwtSymbol::Style nextSym = static_cast<QwtSymbol::Style>(symStyleInt);
    runGraphFormatEdit(d_app, ml, g, tr("Change Symbol Shape"), false, [&]() {
        const int ci = resolvedTargetCurveIndex(g);
        if (ci < 0 || ci >= g->curves())
            return false;
        QwtPlotCurve *cv = g->curve(ci);
        if (!cv)
            return false;

        if (nextSym == QwtSymbol::NoSymbol) {
            CurveStyleOps::ensureCurveVisible(g, ci, true, true);
            QwtSymbol sym = cv->symbol();
            sym.setStyle(QwtSymbol::NoSymbol);
            g->setCurveSymbol(ci, sym);
            if (g->curveType(ci) == Graph::LineSymbols || g->curveType(ci) == Graph::Scatter)
                CurveStyleOps::convertCurveTypeKeepingStyle(g, ci, Graph::Line, false);
            return true;
        }

        if (g->curveType(ci) == Graph::Line)
            CurveStyleOps::convertCurveTypeKeepingStyle(g, ci, Graph::LineSymbols, false);

        QwtSymbol sym = cv->symbol();
        const QColor sc = cv->pen().color().isValid() ? cv->pen().color() : QColor(Qt::black);
        const bool wasHollow = Graph::isSymbolWhiteHollow(sym);
        sym.setStyle(nextSym);
        if (sym.size().width() <= 0)
            sym.setSize(QSize(7, 7));
        if (sym.pen().style() == Qt::NoPen)
            sym.setPen(QPen(sc, 1.2));
        if (!wasHollow && sym.brush().style() == Qt::NoBrush)
            sym.setBrush(QBrush(sc));
        g->setCurveSymbol(ci, sym);
        return true;
    });
    syncFormatToolbarFromSelection();
}

void OriginStyleUiManager::applyFormatSymbolSize(int symSizePx)
{
    if (!d_app || symSizePx <= 0)
        return;
    MultiLayer *ml = qobject_cast<MultiLayer *>(d_app->activeWindow());
    Graph *g = ml ? ml->activeGraph() : nullptr;
    if (!ml || !g)
        return;

    runGraphFormatEdit(d_app, ml, g, tr("Change Symbol Size"), false, [&]() {
        const int ci = resolvedTargetCurveIndex(g);
        if (ci < 0 || ci >= g->curves())
            return false;
        QwtPlotCurve *cv = g->curve(ci);
        if (!cv)
            return false;

        QwtSymbol sym = cv->symbol();
        if (sym.style() == QwtSymbol::NoSymbol) {
            if (g->curveType(ci) == Graph::Line)
                CurveStyleOps::convertCurveTypeKeepingStyle(g, ci, Graph::LineSymbols, false);
            sym = cv->symbol();
            if (sym.style() == QwtSymbol::NoSymbol)
                sym.setStyle(QwtSymbol::Ellipse);
        }
        sym.setSize(QSize(symSizePx, symSizePx));
        g->setCurveSymbol(ci, sym);
        return true;
    });
    syncFormatToolbarFromSelection();
}
