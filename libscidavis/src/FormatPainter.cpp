/***************************************************************************
    File                 : FormatPainter.cpp
    Project              : ToriGraph / SciDAVis
    Description          : Format painter (Office-style "copy format and paste it by clicking")
 ***************************************************************************/
#include "FormatPainter.h"

#include "ApplicationWindow.h"
#include "ArrowMarker.h"
#include "CurveStyleOps.h"
#include "GraphInspectorDock.h"
#include "GraphMiniToolbar.h"
#include "IconLoader.h"
#include "ImageMarker.h"
#include "Legend.h"
#include "MultiLayer.h"
#include "Plot.h"
#include "PlotCurve.h"
#include "QwtErrorPlotCurve.h"

#include <QApplication>
#include <QCursor>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QPolygonF>
#include <QStatusBar>
#include <QTimer>

#include <qwt_plot_canvas.h>
#include <qwt_text.h>

namespace {

QCursor formatPainterCursor()
{
    const qreal dpr = qApp ? qApp->devicePixelRatio() : 1.0;
    QPixmap pm(QSize(32, 32) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPolygonF arrow;
    arrow << QPointF(1.0, 1.0) << QPointF(1.0, 15.0) << QPointF(4.6, 11.6) << QPointF(7.2, 17.0)
          << QPointF(9.4, 16.0) << QPointF(6.8, 10.6) << QPointF(11.4, 10.6);
    p.setPen(QPen(Qt::black, 1.0));
    p.setBrush(Qt::white);
    p.drawPolygon(arrow);
    const QPixmap brush = IconLoader::duotonePixmap(QStringLiteral("format-copy"), 18, dpr);
    if (!brush.isNull())
        p.drawPixmap(QRectF(12.0, 12.0, 18.0, 18.0), brush, QRectF(brush.rect()));
    p.end();
    return QCursor(pm, 1, 1);
}

Graph *graphAncestor(QObject *o)
{
    if (!o || !o->isWidgetType())
        return nullptr;
    for (QWidget *w = static_cast<QWidget *>(o); w; w = w->parentWidget()) {
        if (Graph *g = qobject_cast<Graph *>(w))
            return g;
    }
    return nullptr;
}

ApplicationWindow *appOf(QWidget *from)
{
    for (QWidget *w = from; w; w = w->parentWidget()) {
        if (auto *app = qobject_cast<ApplicationWindow *>(w))
            return app;
    }
    if (qApp) {
        for (QWidget *tw : QApplication::topLevelWidgets()) {
            if (auto *app = qobject_cast<ApplicationWindow *>(tw))
                return app;
        }
    }
    return nullptr;
}

double pointSizeOf(const QFont &f)
{
    return f.pointSizeF() > 0.0 ? f.pointSizeF() : double(f.pointSize());
}

Legend *textMarker(Graph *g, int key)
{
    if (!g || !g->plotWidget() || key < 0)
        return nullptr;
    return dynamic_cast<Legend *>(g->plotWidget()->marker(key));
}

ArrowMarker *arrowMarker(Graph *g, int key)
{
    if (!g || !g->plotWidget())
        return nullptr;
    if (key >= 0)
        return dynamic_cast<ArrowMarker *>(g->plotWidget()->marker(key));
    return dynamic_cast<ArrowMarker *>(g->selectedMarkerPtr());
}

ImageMarker *imageMarkerForSel(Graph *g, int key)
{
    if (!g || !g->plotWidget())
        return nullptr;
    if (key >= 0)
        return dynamic_cast<ImageMarker *>(g->plotWidget()->marker(key));
    return dynamic_cast<ImageMarker *>(g->selectedMarkerPtr());
}

bool validAxis(int a)
{
    return a >= 0 && a < QwtPlot::axisCnt;
}

//! The curve whose format a selection means (error bars mean their data curve).
int formatCurveIndex(Graph *g, const Graph::GraphSelection &sel)
{
    if (!g || sel.primaryId < 0 || sel.primaryId >= g->curves())
        return -1;
    if (g->curveType(sel.primaryId) == Graph::ErrorBars) {
        auto *er = dynamic_cast<QwtErrorPlotCurve *>(g->curve(sel.primaryId));
        DataCurve *master = er ? er->masterCurve() : nullptr;
        return master ? g->curveIndex(master) : -1;
    }
    return sel.primaryId;
}

} // namespace

FormatPainter::FormatPainter(QObject *parent) : QObject(parent)
{
    setObjectName(QStringLiteral("toriFormatPainter"));
}

FormatPainter *FormatPainter::instance()
{
    static QPointer<FormatPainter> s_painter;
    if (!s_painter && qApp)
        s_painter = new FormatPainter(qApp);
    return s_painter.data();
}

FormatPainter::Kind FormatPainter::kindOf(const Graph::GraphSelection &sel)
{
    switch (sel.kind) {
    case Graph::GraphSelection::Curve:
    case Graph::GraphSelection::ErrorBars:
        return Kind::Curve;
    case Graph::GraphSelection::LegendBox:
    case Graph::GraphSelection::TextAnnotation:
    case Graph::GraphSelection::PlotTitle:
    case Graph::GraphSelection::AxisTitle:
    case Graph::GraphSelection::Axis:
        return Kind::Text;
    case Graph::GraphSelection::ArrowAnnotation:
        return Kind::Arrow;
    case Graph::GraphSelection::ImageAnnotation:
        return Kind::Image;
    case Graph::GraphSelection::None:
    case Graph::GraphSelection::Page:
    case Graph::GraphSelection::Layer:
        return Kind::Layer;
    default:
        return Kind::None;
    }
}

void FormatPainter::toggle(Graph *g, const Graph::GraphSelection &sel)
{
    if (d_armed) {
        // The second press of a double-click keeps the mode on; a later press ends it.
        if (!d_sticky && !d_clicked_since_arm && d_armed_at.isValid()
            && d_armed_at.elapsed() <= QApplication::doubleClickInterval()) {
            d_sticky = true;
            QString kindMsg;
            switch (d_kind) {
            case Kind::Curve:
                kindMsg = tr("Format Painter stays on (Curve): click each target curve, press Esc to finish.");
                break;
            case Kind::Text:
                kindMsg = tr("Format Painter stays on (Text): click each target text, axis, or legend, press Esc to finish.");
                break;
            case Kind::Arrow:
                kindMsg = tr("Format Painter stays on (Arrow): click each target line or arrow, press Esc to finish.");
                break;
            case Kind::Image:
                kindMsg = tr("Format Painter stays on (Image): click each target image, press Esc to finish.");
                break;
            case Kind::Layer:
                kindMsg = tr("Format Painter stays on (Graph): click each target graph, press Esc to finish.");
                break;
            case Kind::None:
                kindMsg = tr("Format Painter stays on: click each target, press Esc to finish.");
                break;
            }
            showStatus(g, kindMsg);
            emit armedChanged(true);
            return;
        }
        cancel();
        return;
    }
    if (!pickUp(g, sel)) {
        showStatus(g, tr("Select a curve, graph, text, arrow, or image first to copy its format."));
        emit armedChanged(false);
        return;
    }
    arm(false);
}

bool FormatPainter::pickUp(Graph *g, const Graph::GraphSelection &sel)
{
    if (!g || !g->plotWidget())
        return false;
    const Kind k = kindOf(sel);
    bool ok = false;
    switch (k) {
    case Kind::Curve: {
        CurveFormat f;
        ok = takeCurve(g, formatCurveIndex(g, sel), f);
        if (ok)
            d_curve = f;
        break;
    }
    case Kind::Text: {
        TextFormat f;
        ok = takeText(g, sel, f);
        if (ok)
            d_text = f;
        break;
    }
    case Kind::Arrow: {
        ArrowFormat f;
        ok = takeArrow(g, sel, f);
        if (ok)
            d_arrow = f;
        break;
    }
    case Kind::Image: {
        ImageFormat f;
        ok = takeImage(g, sel, f);
        if (ok)
            d_image = f;
        break;
    }
    case Kind::Layer: {
        LayerFormat f;
        takeLayer(g, f);
        d_layer = f;
        ok = true;
        break;
    }
    case Kind::None:
        break;
    }
    if (ok)
        d_kind = k;
    return ok;
}

bool FormatPainter::applyTo(Graph *g, const Graph::GraphSelection &sel)
{
    if (!g || !g->plotWidget() || d_kind == Kind::None)
        return false;
    int curveIndex = -1;
    if (d_kind == Kind::Curve) {
        if (kindOf(sel) != Kind::Curve)
            return false;
        curveIndex = formatCurveIndex(g, sel);
        QwtPlotCurve *c = curveIndex >= 0 ? g->curve(curveIndex) : nullptr;
        if (!c || c->rtti() == QwtPlotItem::Rtti_PlotSpectrogram)
            return false;
    } else if (d_kind == Kind::Text) {
        if (kindOf(sel) != Kind::Text)
            return false;
    } else if (d_kind == Kind::Arrow) {
        if (kindOf(sel) != Kind::Arrow)
            return false;
    } else if (d_kind == Kind::Image) {
        if (kindOf(sel) != Kind::Image)
            return false;
    }

    MultiLayer *ml = g->multiLayerParent();
    const QString before =
            (ml && !ml->isRestoringSnapshot()) ? ml->captureUndoSnapshot() : QString();
    // Only the format changes: the plot frame keeps its size and place even when the text
    // sizes change.
    const LayerFrameKeeper keepFrame(g);
    bool ok = false;
    switch (d_kind) {
    case Kind::Curve:
        ok = putCurve(g, curveIndex, d_curve);
        break;
    case Kind::Text:
        ok = putText(g, sel, d_text);
        break;
    case Kind::Arrow:
        ok = putArrow(g, sel, d_arrow);
        break;
    case Kind::Image:
        ok = putImage(g, sel, d_image);
        break;
    case Kind::Layer:
        putLayer(g, d_layer);
        ok = true;
        break;
    case Kind::None:
        break;
    }
    if (!ok)
        return false;
    g->replot();
    keepFrame.restore();
    if (d_kind == Kind::Layer) {
        putLegendPosition(g, d_layer);
        g->replot();
    }
    g->notifyChanges();
    if (ml && !before.isEmpty())
        ml->pushUndoSnapshot(tr("Paste Format"), before);
    if (ml)
        emit ml->modifiedPlot();
    if (ApplicationWindow *app = appOf(g)) {
        if (GraphInspectorDock *insp = app->graphInspectorDock()) {
            if (ml && insp->targetMultiLayer() == ml)
                insp->setTargetMultiLayer(ml, true);
        }
        emit app->modified();
    }
    emit applied(g);
    return true;
}

void FormatPainter::arm(bool sticky)
{
    if (d_kind == Kind::None || !qApp)
        return;
    const bool wasArmed = d_armed;
    d_armed = true;
    d_sticky = sticky;
    d_armed_at.start();
    d_clicked_since_arm = false;
    d_press_graph.clear();
    if (!wasArmed) {
        qApp->installEventFilter(this);
        if (!d_cursor_set) {
            QApplication::setOverrideCursor(formatPainterCursor());
            d_cursor_set = true;
        }
    }
    QString statusMsg;
    switch (d_kind) {
    case Kind::Curve:
        statusMsg = tr("Curve format copied — click a target curve to paste (Esc to cancel).");
        break;
    case Kind::Text:
        statusMsg = tr("Text format copied — click a target text, axis, or legend to paste (Esc to cancel).");
        break;
    case Kind::Arrow:
        statusMsg = tr("Arrow format copied — click a target line or arrow to paste (Esc to cancel).");
        break;
    case Kind::Image:
        statusMsg = tr("Image format copied — click a target image to paste (Esc to cancel).");
        break;
    case Kind::Layer:
        statusMsg = tr("Graph format copied — click a target graph to paste (Esc to cancel).");
        break;
    case Kind::None:
        statusMsg = tr("Click the target to paste the format (Esc to cancel).");
        break;
    }
    showStatus(nullptr, statusMsg);
    emit armedChanged(true);
}

void FormatPainter::cancel()
{
    if (!d_armed)
        return;
    d_armed = false;
    d_sticky = false;
    d_press_graph.clear();
    if (qApp)
        qApp->removeEventFilter(this);
    if (d_cursor_set) {
        QApplication::restoreOverrideCursor();
        d_cursor_set = false;
    }
    emit armedChanged(false);
}

bool FormatPainter::eventFilter(QObject *watched, QEvent *event)
{
    if (!d_armed || !event)
        return QObject::eventFilter(watched, event);
    switch (event->type()) {
    case QEvent::ShortcutOverride: {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (ke->key() == Qt::Key_Escape && ke->modifiers() == Qt::NoModifier) {
            ke->accept(); // Esc comes as a key press (to end the mode), not as a shortcut
            return true;
        }
        break;
    }
    case QEvent::KeyPress: {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (ke->key() == Qt::Key_Escape) {
            cancel();
            showStatus(graphAncestor(watched), tr("Format Painter cancelled."));
            return true;
        }
        break;
    }
    case QEvent::MouseButtonPress: {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton) {
            if (Graph *g = graphAncestor(watched))
                d_press_graph = g;
        }
        break;
    }
    case QEvent::MouseButtonRelease: {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton && d_press_graph) {
            // The pickers set the selection on press / release; read it once they are done.
            QPointer<Graph> g = d_press_graph;
            d_press_graph.clear();
            QTimer::singleShot(0, this, [this, g]() { finishClick(g.data()); });
        }
        break;
    }
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}

void FormatPainter::finishClick(Graph *g)
{
    if (!d_armed || !g)
        return;
    d_clicked_since_arm = true;
    if (applyTo(g, g->currentSelection())) {
        // The click also asked for the mini toolbar of the target: the paste was the answer.
        if (GraphMiniToolbar::isMiniToolbarEnabled()) {
            if (GraphMiniToolbar *bar = GraphMiniToolbar::instance())
                bar->cancelScheduledAndHide();
        }
        showStatus(g, tr("Pasted the format."));
        if (!d_sticky)
            cancel();
        return;
    }
    QString what;
    switch (d_kind) {
    case Kind::Curve:
        what = tr("Click a curve to paste the format (Esc to cancel).");
        break;
    case Kind::Text:
        what = tr("Click a legend, text, title or tick numbers to paste the format (Esc to "
                  "cancel).");
        break;
    case Kind::Arrow:
        what = tr("Click a line or arrow to paste the format (Esc to cancel).");
        break;
    case Kind::Image:
        what = tr("Click an image to paste the format (Esc to cancel).");
        break;
    default:
        what = tr("Click the target to paste the format (Esc to cancel).");
        break;
    }
    showStatus(g, what);
}

void FormatPainter::showStatus(Graph *g, const QString &message) const
{
    ApplicationWindow *app = appOf(g);
    if (app && app->statusBar())
        app->statusBar()->showMessage(message, 5000);
}

// ---------------------------------------------------------------------------------------
// Text: font family, size and weight (bold), and colour
// ---------------------------------------------------------------------------------------
bool FormatPainter::takeText(Graph *g, const Graph::GraphSelection &sel, TextFormat &out)
{
    QFont f;
    QColor c;
    switch (sel.kind) {
    case Graph::GraphSelection::LegendBox:
    case Graph::GraphSelection::TextAnnotation: {
        Legend *leg = textMarker(g, sel.primaryId);
        if (!leg)
            return false;
        f = leg->font();
        c = leg->textColor();
        break;
    }
    case Graph::GraphSelection::PlotTitle: {
        const QwtText t = g->plotWidget()->title();
        f = t.font();
        c = t.color();
        break;
    }
    case Graph::GraphSelection::AxisTitle:
        if (!validAxis(sel.primaryId))
            return false;
        f = g->axisTitleFont(sel.primaryId);
        c = g->axisTitleColor(sel.primaryId);
        break;
    case Graph::GraphSelection::Axis:
        if (!validAxis(sel.primaryId))
            return false;
        f = g->axisFont(sel.primaryId);
        c = QColor(g->axesNumColors().value(sel.primaryId));
        break;
    default:
        return false;
    }
    out.family = f.family().trimmed().isEmpty() ? QStringLiteral("Arial") : f.family();
    out.pointSize = pointSizeOf(f);
    out.weight = f.weight();
    out.italic = f.italic();
    out.underline = f.underline();
    out.color = c.isValid() ? c : QColor(Qt::black);
    return true;
}

bool FormatPainter::putText(Graph *g, const Graph::GraphSelection &sel, const TextFormat &fmt)
{
    auto merged = [&fmt](QFont f) {
        f.setFamily(fmt.family);
        if (fmt.pointSize > 0.0)
            f.setPointSizeF(fmt.pointSize);
        f.setWeight(fmt.weight);
        f.setItalic(fmt.italic);
        f.setUnderline(fmt.underline);
        return f;
    };
    switch (sel.kind) {
    case Graph::GraphSelection::LegendBox:
    case Graph::GraphSelection::TextAnnotation: {
        Legend *leg = textMarker(g, sel.primaryId);
        if (!leg)
            return false;
        leg->setFont(merged(leg->font()));
        leg->setTextColor(fmt.color);
        return true;
    }
    case Graph::GraphSelection::PlotTitle:
        g->setTitleFont(merged(g->plotWidget()->title().font()));
        g->setTitleColor(fmt.color);
        return true;
    case Graph::GraphSelection::AxisTitle:
        if (!validAxis(sel.primaryId))
            return false;
        g->setAxisTitleFont(sel.primaryId, merged(g->axisTitleFont(sel.primaryId)));
        g->setAxisColorManual(sel.primaryId, true);
        g->setAxisTitleColor(sel.primaryId, fmt.color);
        return true;
    case Graph::GraphSelection::Axis: {
        if (!validAxis(sel.primaryId))
            return false;
        g->setAxisFont(sel.primaryId, merged(g->axisFont(sel.primaryId)));
        QStringList colors = g->axesNumColors();
        if (colors.size() == QwtPlot::axisCnt) {
            colors[sel.primaryId] = fmt.color.name(QColor::HexArgb);
            g->setAxisColorManual(sel.primaryId, true);
            g->setAxesNumColors(colors);
        }
        return true;
    }
    default:
        return false;
    }
}

// ---------------------------------------------------------------------------------------
// Arrow: color, width, line style, cap/join, start/end arrowheads, length, angle, fill
// ---------------------------------------------------------------------------------------
bool FormatPainter::takeArrow(Graph *g, const Graph::GraphSelection &sel, ArrowFormat &out)
{
    ArrowMarker *arrow = arrowMarker(g, sel.primaryId);
    if (!arrow)
        return false;
    out.color = arrow->color();
    out.widthF = arrow->widthF();
    out.style = arrow->style();
    out.dashPattern = arrow->linePen().dashPattern();
    out.capStyle = arrow->capStyle();
    out.joinStyle = arrow->joinStyle();
    out.startArrow = arrow->hasStartArrow();
    out.endArrow = arrow->hasEndArrow();
    out.headLength = arrow->headLength();
    out.headAngle = arrow->headAngle();
    out.fillHead = arrow->filledArrowHead();
    return true;
}

bool FormatPainter::putArrow(Graph *g, const Graph::GraphSelection &sel, const ArrowFormat &fmt)
{
    ArrowMarker *arrow = arrowMarker(g, sel.primaryId);
    if (!arrow)
        return false;
    arrow->setColor(fmt.color);
    arrow->setWidthF(fmt.widthF);
    arrow->setStyle(fmt.style);
    if (fmt.style == Qt::CustomDashLine) {
        QPen pen = arrow->linePen();
        pen.setDashPattern(fmt.dashPattern);
        arrow->setLinePen(pen);
    }
    arrow->setCapStyle(fmt.capStyle);
    arrow->setJoinStyle(fmt.joinStyle);
    arrow->drawStartArrow(fmt.startArrow);
    arrow->drawEndArrow(fmt.endArrow);
    arrow->setHeadLength(fmt.headLength);
    arrow->setHeadAngle(fmt.headAngle);
    arrow->fillArrowHead(fmt.fillHead);
    return true;
}

// ---------------------------------------------------------------------------------------
// Image: display size
// ---------------------------------------------------------------------------------------
bool FormatPainter::takeImage(Graph *g, const Graph::GraphSelection &sel, ImageFormat &out)
{
    ImageMarker *img = imageMarkerForSel(g, sel.primaryId);
    if (!img)
        return false;
    out.size = img->size();
    return out.size.isValid() && !out.size.isEmpty();
}

bool FormatPainter::putImage(Graph *g, const Graph::GraphSelection &sel, const ImageFormat &fmt)
{
    ImageMarker *img = imageMarkerForSel(g, sel.primaryId);
    if (!img || !fmt.size.isValid() || fmt.size.isEmpty())
        return false;
    img->setSize(fmt.size);
    return true;
}

// ---------------------------------------------------------------------------------------
// Curve: colour, line width and style, symbol shape / size / fill, error bar colour
// ---------------------------------------------------------------------------------------
bool FormatPainter::takeCurve(Graph *g, int index, CurveFormat &out)
{
    QwtPlotCurve *c = (g && index >= 0 && index < g->curves()) ? g->curve(index) : nullptr;
    if (!c || c->rtti() == QwtPlotItem::Rtti_PlotSpectrogram
        || g->curveType(index) == Graph::ErrorBars)
        return false;
    out.pen = c->pen();
    out.symbol = c->symbol();
    out.hollow = Graph::isSymbolWhiteHollow(out.symbol);
    out.hasErrorColor = false;
    for (int i = 0; i < g->curves(); ++i) {
        auto *er = dynamic_cast<QwtErrorPlotCurve *>(g->curve(i));
        if (er && er->masterCurve() && er->masterCurve() == c) {
            out.hasErrorColor = true;
            out.errorColor = er->color();
            break;
        }
    }
    return true;
}

bool FormatPainter::putCurve(Graph *g, int index, const CurveFormat &f)
{
    QwtPlotCurve *c = (g && index >= 0 && index < g->curves()) ? g->curve(index) : nullptr;
    if (!c)
        return false;
    g->setCurvePen(index, f.pen);
    g->setCurveSymbol(index, f.symbol);
    if (f.hollow)
        g->setCurveSymbolHollow(index, true);
    // A line-only format pasted on a scatter curve would leave nothing drawn (no line, no
    // symbol): draw the copied line instead (item 4).
    CurveStyleOps::ensureCurveVisible(g, index, f.symbol.style() == QwtSymbol::NoSymbol, true);
    if (f.hasErrorColor) {
        for (int i = 0; i < g->curves(); ++i) {
            auto *er = dynamic_cast<QwtErrorPlotCurve *>(g->curve(i));
            if (er && er->masterCurve() && er->masterCurve() == c)
                er->setColor(f.errorColor);
        }
    }
    return true;
}

// ---------------------------------------------------------------------------------------
// Graph (layer): axis title and tick number fonts and colours, tick length and direction,
// frame lines, legend format and place, background. Not the axis ranges nor the data.
// ---------------------------------------------------------------------------------------
void FormatPainter::takeLayer(Graph *g, LayerFormat &out)
{
    Plot *p = g->plotWidget();
    for (int a = 0; a < QwtPlot::axisCnt; ++a) {
        out.axisTitleFont[a] = g->axisTitleFont(a);
        out.axisTitleColor[a] = g->axisTitleColor(a);
        out.tickFont[a] = g->axisFont(a);
        out.backbone[a] = g->isAxisBackboneVisible(a);
        out.axisColorFixed[a] = p->axisEnabled(a) && !g->isAxisColorAuto(a);
    }
    out.tickColors = g->axesNumColors();
    out.majorTicksType = p->getMajorTicksType();
    out.minorTicksType = p->getMinorTicksType();
    out.majorTickLength = g->majorTickLength();
    out.minorTickLength = g->minorTickLength();
    out.framed = g->framed();
    out.frameWidth = g->canvasFrameWidth();
    out.frameColor = g->canvasFrameColor();
    out.axesLineWidth = p->axesLinewidth();
    out.ticksLineWidth = p->hasOwnTicksLinewidth() ? p->ticksLinewidth() : 0;
    out.axesColors = g->axesColors();
    out.canvasBackground = p->canvasBackground();
    out.background = p->paletteBackgroundColor();
    out.hasLegend = false;
    out.hasLegendPos = false;
    if (Legend *leg = g->legend()) {
        out.hasLegend = true;
        out.legendFont = leg->font();
        out.legendTextColor = leg->textColor();
        out.legendBackground = leg->backgroundColor();
        out.legendFrameStyle = leg->frameStyle();
        out.legendAnchor = p->property("_toriLegendAnchor");
        if (p->canvas()) {
            const QRect cr = p->canvas()->contentsRect();
            if (cr.width() > 4 && cr.height() > 4) {
                const QPoint tl = leg->rect().topLeft();
                out.hasLegendPos = true;
                out.legendX = double(tl.x() - cr.left()) / double(cr.width());
                out.legendY = double(tl.y() - cr.top()) / double(cr.height());
            }
        }
    }
}

void FormatPainter::putLayer(Graph *g, const LayerFormat &f)
{
    const bool linkedOverlay = g->linkedParentLayer() != nullptr;
    for (int a = 0; a < QwtPlot::axisCnt; ++a) {
        // An axis that follows its curve would be painted in the curve's colour again.
        if (f.axisColorFixed[a] && g->isAxisColorAuto(a))
            g->setAxisColorManual(a, true);
        g->setAxisTitleFont(a, f.axisTitleFont[a]);
        if (f.axisTitleColor[a].isValid())
            g->setAxisTitleColor(a, f.axisTitleColor[a]);
        g->setAxisFont(a, f.tickFont[a]);
    }
    if (f.tickColors.size() == QwtPlot::axisCnt)
        g->setAxesNumColors(f.tickColors);
    if (f.majorTicksType.size() == QwtPlot::axisCnt)
        g->setMajorTicksType(f.majorTicksType);
    if (f.minorTicksType.size() == QwtPlot::axisCnt)
        g->setMinorTicksType(f.minorTicksType);
    g->setTicksLength(f.minorTickLength, f.majorTickLength);
    g->setAxesLinewidth(f.axesLineWidth);
    g->setTicksLinewidth(f.ticksLineWidth);
    if (f.axesColors.size() == QwtPlot::axisCnt)
        g->setAxesColors(f.axesColors);
    if (!linkedOverlay) {
        for (int a = 0; a < QwtPlot::axisCnt; ++a)
            g->setAxisBackboneVisible(a, f.backbone[a]);
        g->drawCanvasFrame(f.framed, f.frameWidth, f.frameColor);
        if (f.canvasBackground.isValid())
            g->setCanvasBackground(f.canvasBackground);
        if (f.background.isValid())
            g->setBackgroundColor(f.background);
    }
    if (f.hasLegend) {
        if (Legend *leg = g->legend()) {
            leg->setFont(f.legendFont);
            leg->setTextColor(f.legendTextColor);
            leg->setBackgroundColor(f.legendBackground);
            leg->setFrameStyle(f.legendFrameStyle);
        }
    }
}

void FormatPainter::putLegendPosition(Graph *g, const LayerFormat &f)
{
    Legend *leg = g->legend();
    Plot *p = g->plotWidget();
    if (!f.hasLegend || !f.hasLegendPos || !leg || !p || !p->canvas())
        return;
    const QRect cr = p->canvas()->contentsRect();
    if (cr.width() <= 4 || cr.height() <= 4)
        return;
    leg->setOrigin(QPoint(cr.left() + qRound(f.legendX * double(cr.width())),
                          cr.top() + qRound(f.legendY * double(cr.height()))));
    p->setProperty("_toriLegendAnchor", f.legendAnchor);
}
