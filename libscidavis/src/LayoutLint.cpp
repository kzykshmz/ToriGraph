/***************************************************************************
    File                 : LayoutLint.cpp
    Project              : ToriGraph
    Description          : Checks a graph page for text that leaves the page, is cut off
                           or overlaps other text, tells the user, and adjusts the margins
 ***************************************************************************/
#include "LayoutLint.h"

#include "ApplicationWindow.h"
#include "Graph.h"
#include "Legend.h"
#include "MultiLayer.h"
#include "Plot.h"

#include <qwt_plot_canvas.h>
#include <qwt_plot_layout.h>
#include <qwt_scale_div.h>
#include <qwt_scale_draw.h>
#include <qwt_scale_widget.h>
#include <qwt_text.h>
#include <qwt_text_label.h>

#include <QAction>
#include <QCoreApplication>
#include <QEvent>
#include <QFontMetrics>
#include <QHash>
#include <QMenu>
#include <QPainter>
#include <QRegion>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QStatusBar>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextFrameFormat>
#include <QTextLayout>
#include <QTextOption>
#include <QTimer>
#include <QToolButton>
#include <QUndoStack>

#include <algorithm>
#include <climits>
#include <cmath>

namespace LayoutLint {

namespace {

QString tl(const char *text)
{
    return QCoreApplication::translate("LayoutLint", text);
}

//! Offset of \a w's origin in the coordinates of its ancestor \a page.
QPoint originIn(const QWidget *w, const QWidget *page)
{
    QPoint off;
    for (const QWidget *cur = w; cur && cur != page; cur = cur->parentWidget())
        off += cur->pos();
    return off;
}

QRect widgetRectIn(const QWidget *w, const QWidget *page)
{
    return w ? QRect(originIn(w, page), w->size()) : QRect();
}

QString shortText(const QString &raw)
{
    QString s = raw;
    s.replace(QLatin1Char('\n'), QLatin1Char(' '));
    s = s.simplified();
    if (s.size() > 40)
        s = s.left(38) + QStringLiteral("...");
    return s;
}

//! Length along the reading direction and thickness of \a text drawn with \a font in a room of
//! \a avail px along the reading direction (word wrap as QwtText draws it).
QSize textExtent(const QwtText &text, const QFont &font, int avail, bool stripDocMargin = true)
{
    const QFont used = text.usedFont(font);
    const int flags = text.renderFlags();
    const QString s = text.text();
    if (!Plot::hasRichText(s)) {
        const QFontMetrics fm(used);
        if ((flags & Qt::TextWordWrap) && avail > 0) {
            QTextOption opt;
            opt.setWrapMode(QTextOption::WordWrap);
            opt.setAlignment(static_cast<Qt::Alignment>(flags));
            qreal maxW = 0.0;
            qreal totalH = 0.0;
            const qreal minLineH = qMax(1, fm.height());
            const qreal lineGap = qMax<qreal>(0.0, fm.lineSpacing() - minLineH);
            const QStringList paras = s.split(QLatin1Char('\n'));
            int lineCount = 0;
            for (const QString &para : paras) {
                if (para.isEmpty()) {
                    if (lineCount > 0)
                        totalH += lineGap;
                    totalH += minLineH;
                    ++lineCount;
                    continue;
                }
                QTextLayout layout(para, used);
                layout.setTextOption(opt);
                layout.beginLayout();
                while (true) {
                    QTextLine line = layout.createLine();
                    if (!line.isValid())
                        break;
                    line.setLineWidth(avail);
                    if (lineCount > 0)
                        totalH += lineGap;
                    line.setPosition(QPointF(0.0, totalH));
                    const qreal lw = qMax(line.naturalTextWidth(), line.naturalTextRect().width());
                    maxW = qMax(maxW, lw);
                    totalH += qMax<qreal>(line.height(), minLineH);
                    ++lineCount;
                }
                layout.endLayout();
            }
            const QRect br = fm.boundingRect(QRect(0, 0, avail, 100000), flags, s);
            const int wPx = qMax(br.width(), qMax(1, int(std::ceil(maxW))));
            const int hPx = qMax(br.height(), qMax(1, int(std::ceil(totalH))));
            return QSize(wPx, hPx);
        }
        return fm.boundingRect(QRect(0, 0, 100000, 100000), flags & ~Qt::TextWordWrap, s).size();
    }
    QSize sz;
    if ((flags & Qt::TextWordWrap) && avail > 0) {
        QTextDocument doc;
        doc.setUndoRedoEnabled(false);
        doc.setDefaultFont(used);
        doc.setHtml(Plot::richTextHtml(s));
        (void)doc.documentLayout();
        QTextOption opt = doc.defaultTextOption();
        opt.setWrapMode(QTextOption::WordWrap);
        opt.setAlignment(static_cast<Qt::Alignment>(flags));
        doc.setDefaultTextOption(opt);
        if (QTextFrame *root = doc.rootFrame()) {
            QTextFrameFormat rf = root->frameFormat();
            rf.setBorder(0);
            rf.setMargin(0);
            rf.setPadding(0);
            rf.setBottomMargin(0);
            rf.setLeftMargin(0);
            root->setFrameFormat(rf);
        }
        doc.setTextWidth(avail);
        const int wPx = qMax(1, int(std::ceil(doc.idealWidth())));
        const int hPx = qMax(text.heightForWidth(avail, font),
                             qMax(1, int(std::ceil(doc.size().height()))));
        sz = QSize(wPx, hPx);
    } else {
        sz = text.textSize(font);
    }
    if (!stripDocMargin)
        return sz;
    // QwtRichTextEngine wraps HTML in a QTextDocument whose default 4 px documentMargin is
    // blank whitespace on all four sides (mirrors the TickLabel adjustment below).
    const int insetX = 2 * qMin(4, qMax(0, (sz.width() - 4) / 2));
    const int insetY = 2 * qMin(4, qMax(0, (sz.height() - 4) / 2));
    return QSize(sz.width() - insetX, sz.height() - insetY);
}

} // namespace

QSize measureWrappedTextExtent(const QwtText &text, const QFont &font, int avail,
                               bool stripDocMargin)
{
    return textExtent(text, font, avail, stripDocMargin);
}

namespace {

//! x of a run of \a len px placed in [0, room) by the horizontal flags.
int alignedStart(int flags, int room, int len)
{
    if (flags & Qt::AlignLeft)
        return 0;
    if (flags & Qt::AlignRight)
        return room - len;
    return (room - len) / 2;
}

//! The box of the axis title as QwtScaleWidget::draw / Plot's shifted-title overlay draw it,
//! in the coordinates of the scale widget (shift included).
QRect axisTitleLocalRect(const Plot *plot, const QwtScaleWidget *sw, bool *shifted)
{
    *shifted = false;
    const QwtText title = sw->title();
    if (title.text().trimmed().isEmpty() || !sw->scaleDraw())
        return QRect();
    QRect r = sw->rect();
    if (sw->scaleDraw()->orientation() == Qt::Horizontal) {
        r.setLeft(r.left() + sw->startBorderDist());
        r.setWidth(r.width() - sw->endBorderDist());
    } else {
        r.setTop(r.top() + sw->startBorderDist());
        r.setHeight(r.height() - sw->endBorderDist());
    }
    int colorBarW = 0;
    if (sw->isColorBarEnabled() && sw->colorBarInterval().isValid())
        colorBarW = sw->colorBarWidth() + sw->spacing();
    const int titleOffset = sw->margin() + sw->spacing() + colorBarW
            + sw->scaleDraw()->extent(QPen(Qt::black, sw->penWidth()), sw->font());
    QRect tr = r;
    const QwtScaleDraw::Alignment align = sw->alignment();
    switch (align) {
    case QwtScaleDraw::LeftScale:
        tr.setRight(r.right() - titleOffset);
        break;
    case QwtScaleDraw::RightScale:
        tr.setLeft(r.left() + titleOffset);
        break;
    case QwtScaleDraw::BottomScale:
        tr.setTop(r.top() + titleOffset);
        break;
    case QwtScaleDraw::TopScale:
    default:
        tr.setBottom(r.bottom() - titleOffset);
        break;
    }

    const int flags = title.renderFlags();
    QRect box;
    if (align == QwtScaleDraw::LeftScale || align == QwtScaleDraw::RightScale) {
        // drawn rotated by -90 / +90 degrees in a room of tr.height() x tr.width()
        const int room = tr.height();
        const QSize ext = textExtent(title, sw->font(), room, false);
        const int x0 = alignedStart(flags, room, ext.width());
        if (align == QwtScaleDraw::LeftScale) {
            const int bottom = tr.top() + tr.height() - 1;
            box = QRect(tr.left(), bottom - x0 - ext.width() + 1, ext.height(), ext.width());
        } else {
            const int right = tr.left() + tr.width() - 1;
            box = QRect(right - ext.height() + 1, tr.top() + x0, ext.height(), ext.width());
        }
    } else {
        const int room = tr.width();
        const QSize ext = textExtent(title, sw->font(), room, false);
        const int x0 = tr.left() + alignedStart(flags, room, ext.width());
        if (align == QwtScaleDraw::BottomScale)
            box = QRect(x0, tr.top() + tr.height() - ext.height(), ext.width(), ext.height());
        else
            box = QRect(x0, tr.top(), ext.width(), ext.height());
    }

    const QPointF shift = sw->property("_toriAxisTitleShift").toPointF();
    if (std::hypot(shift.x(), shift.y()) > 1e-4) {
        *shifted = true;
        const double zoom = qMax(0.05, plot->displayFontScale());
        box.translate(qRound(shift.x() * zoom), qRound(shift.y() * zoom));
    }
    return box;
}

QRect graphTitleLocalRect(const QwtTextLabel *label)
{
    const QwtText t = label->text();
    if (t.text().trimmed().isEmpty())
        return QRect();
    const QRect tr = label->textRect();
    if (tr.isEmpty())
        return QRect();
    QSize ext = textExtent(t, label->font(), tr.width());
    if (t.heightForWidth(tr.width(), label->font()) <= tr.height()
        && ext.height() > tr.height() && ext.height() <= tr.height() + 2) {
        ext.setHeight(tr.height());
    }
    const int flags = t.renderFlags();
    const int x = tr.left() + alignedStart(flags, tr.width(), ext.width());
    int y = tr.top() + (tr.height() - ext.height()) / 2;
    if (flags & Qt::AlignTop)
        y = tr.top();
    else if (flags & Qt::AlignBottom)
        y = tr.top() + tr.height() - ext.height();
    return QRect(QPoint(x, y), ext);
}

bool isOuterText(ElementKind k)
{
    return k == ElementKind::AxisTitle || k == ElementKind::TickLabel
            || k == ElementKind::GraphTitle || k == ElementKind::PanelLabel;
}

bool isFloatingText(ElementKind k)
{
    return k == ElementKind::Legend || k == ElementKind::Annotation;
}

double pageWidthMm(MultiLayer *ml)
{
    const double w = ml->pageWidthPhysical();
    switch (ml->pageUnit()) {
    case MultiLayer::UnitMm:
        return w;
    case MultiLayer::UnitCm:
        return w * 10.0;
    case MultiLayer::UnitInch:
        return w * 25.4;
    case MultiLayer::UnitPx:
    default:
        return 0.0;
    }
}

QRect pageRectOf(MultiLayer *ml)
{
    QWidget *page = ml->canvasWidget();
    const bool physical = ml->pageUnit() != MultiLayer::UnitPx || ml->pageViewMode();
    if (physical && page && !page->rect().isEmpty())
        return page->rect();
    // A pixel page exports the layers with the page margins around them (as
    // computeExportPageMetrics does).
    QRect lr;
    for (Graph *g : ml->layersList()) {
        if (g && g->plotWidget() && !g->isHidden())
            lr = lr.united(QRect(g->pos(), g->plotWidget()->size()));
    }
    if (lr.isEmpty())
        return page ? page->rect() : QRect();
    lr.adjust(-ml->leftMargin(), -ml->topMargin(), ml->rightMargin(), ml->bottomMargin());
    if (ml->panelLabelsEnabled())
        lr = lr.united(ml->panelLabelsBoundingRect());
    return lr;
}

QString elementLabel(const TextElement &e, bool english)
{
    return english ? elementNameEnglish(e.kind) : elementName(e.kind);
}

QString describeImpl(const Problem &p, bool withLayer, bool english)
{
    auto t = [english](const char *s) { return english ? QString::fromLatin1(s) : tl(s); };
    const QString a = elementLabel(p.element, english);
    const QString b = elementLabel(p.other, english);
    QString s;
    switch (p.kind) {
    case ProblemKind::OutsidePage:
        s = t("%1 extends beyond the page").arg(a);
        break;
    case ProblemKind::Clipped:
        s = p.element.longTitle ? t("%1 is longer than its axis").arg(a)
                                : t("%1 is cut off").arg(a);
        break;
    case ProblemKind::Overlap:
        s = (p.element.kind == p.other.kind) ? t("%1 overlap each other").arg(a)
                                             : t("%1 overlaps %2").arg(a, b);
        break;
    case ProblemKind::LegendOverlapsOuterText:
        s = t("%1 overlaps %2 outside the plot frame").arg(a, b);
        break;
    }
    if (withLayer && p.element.layer > 0)
        s = t("Layer %1: %2").arg(p.element.layer).arg(s);
    return s;
}

} // namespace

QString elementNameEnglish(ElementKind kind)
{
    switch (kind) {
    case ElementKind::AxisTitle:
        return QStringLiteral("Axis title");
    case ElementKind::TickLabel:
        return QStringLiteral("Tick labels");
    case ElementKind::Legend:
        return QStringLiteral("Legend");
    case ElementKind::Annotation:
        return QStringLiteral("Annotation");
    case ElementKind::GraphTitle:
        return QStringLiteral("Graph title");
    case ElementKind::PanelLabel:
        return QStringLiteral("Panel label");
    }
    return QString();
}

QString elementName(ElementKind kind)
{
    switch (kind) {
    case ElementKind::AxisTitle:
        return tl("Axis title");
    case ElementKind::TickLabel:
        return tl("Tick labels");
    case ElementKind::Legend:
        return tl("Legend");
    case ElementKind::Annotation:
        return tl("Annotation");
    case ElementKind::GraphTitle:
        return tl("Graph title");
    case ElementKind::PanelLabel:
        return tl("Panel label");
    }
    return QString();
}

QString elementId(ElementKind kind)
{
    switch (kind) {
    case ElementKind::AxisTitle:
        return QStringLiteral("axis_title");
    case ElementKind::TickLabel:
        return QStringLiteral("tick_labels");
    case ElementKind::Legend:
        return QStringLiteral("legend");
    case ElementKind::Annotation:
        return QStringLiteral("annotation");
    case ElementKind::GraphTitle:
        return QStringLiteral("graph_title");
    case ElementKind::PanelLabel:
        return QStringLiteral("panel_label");
    }
    return QString();
}

QString problemId(ProblemKind kind)
{
    switch (kind) {
    case ProblemKind::OutsidePage:
        return QStringLiteral("outside_page");
    case ProblemKind::Clipped:
        return QStringLiteral("clipped");
    case ProblemKind::Overlap:
        return QStringLiteral("overlap");
    case ProblemKind::LegendOverlapsOuterText:
        return QStringLiteral("legend_overlap");
    }
    return QString();
}

QString Problem::describe(bool withLayer) const
{
    return describeImpl(*this, withLayer, false);
}

QString Problem::describeEnglish(bool withLayer) const
{
    return describeImpl(*this, withLayer, true);
}

int Report::count(ProblemKind kind) const
{
    int n = 0;
    for (const Problem &p : problems)
        n += (p.kind == kind) ? 1 : 0;
    return n;
}

QString Report::signature() const
{
    QStringList keys;
    for (const Problem &p : problems) {
        keys << QStringLiteral("%1:%2:%3:%4:%5:%6:%7")
                        .arg(problemId(p.kind), elementId(p.element.kind))
                        .arg(p.element.layer)
                        .arg(p.element.axis)
                        .arg(elementId(p.other.kind))
                        .arg(p.other.layer)
                        .arg(p.other.axis);
    }
    keys.sort();
    return keys.join(QLatin1Char('|'));
}

QStringList Report::logLines() const
{
    QStringList out;
    const double k = pxPerMm > 0.0 ? 1.0 / pxPerMm : 1.0;
    const QString unit = pxPerMm > 0.0 ? QStringLiteral("mm") : QStringLiteral("px");
    auto rectStr = [k](const QRect &r) {
        return QStringLiteral("(%1, %2, %3 x %4)")
                .arg(r.x() * k, 0, 'f', 1)
                .arg(r.y() * k, 0, 'f', 1)
                .arg(r.width() * k, 0, 'f', 1)
                .arg(r.height() * k, 0, 'f', 1);
    };
    for (const Problem &p : problems) {
        QString line = QStringLiteral("%1 [%2] \"%3\" %4 %5")
                               .arg(p.describeEnglish(true), problemId(p.kind), p.element.text,
                                    rectStr(p.element.rect), unit);
        if (p.kind == ProblemKind::Overlap || p.kind == ProblemKind::LegendOverlapsOuterText)
            line += QStringLiteral(" with layer %1 \"%2\"").arg(p.other.layer).arg(p.other.text);
        if (p.kind == ProblemKind::OutsidePage) {
            line += QStringLiteral(" page %1").arg(rectStr(page));
        } else if (p.kind == ProblemKind::Clipped) {
            line += QStringLiteral(" visible %1").arg(rectStr(p.element.clip));
        }
        out << line;
    }
    return out;
}

QVector<TextElement> collectElements(MultiLayer *ml, QRect *pageOut)
{
    QVector<TextElement> out;
    if (!ml)
        return out;
    QWidget *page = ml->canvasWidget();
    const QList<Graph *> layers = ml->layersList();
    for (Graph *g : layers) {
        if (!g || !g->plotWidget() || g->isHidden())
            continue;
        Plot *plot = g->plotWidget();
        plot->updateLayout();
        // A window that has not been shown yet keeps its resize events pending, and a scale
        // widget lays its scale out (position and length of the scale, hence where the tick
        // labels go) only in its resize event. Deliver it so the boxes match what is drawn.
        for (int a = 0; a < QwtPlot::axisCnt; ++a) {
            QwtScaleWidget *sw = plot->axisWidget(a);
            if (!sw || !plot->axisEnabled(a))
                continue;
            QResizeEvent re(sw->size(), sw->size());
            QCoreApplication::sendEvent(sw, &re);
        }
    }
    const QRect pageRect = pageRectOf(ml);
    if (pageOut)
        *pageOut = pageRect;

    for (int li = 0; li < layers.size(); ++li) {
        Graph *g = layers.at(li);
        if (!g || g->isHidden() || !g->plotWidget())
            continue;
        Plot *plot = g->plotWidget();
        const int layerNo = li + 1;
        const QRect plotRect = widgetRectIn(plot, page).intersected(g->geometry());

        // axis titles and tick labels
        for (int a = 0; a < QwtPlot::axisCnt; ++a) {
            if (!plot->axisEnabled(a))
                continue;
            const QwtScaleWidget *sw = plot->axisWidget(a);
            if (!sw || sw->isHidden() || !sw->scaleDraw())
                continue;
            const QPoint swOrigin = originIn(sw, page);
            const QRect swRect(swOrigin, sw->size());

            bool shifted = false;
            const QRect titleLocal = axisTitleLocalRect(plot, sw, &shifted);
            if (titleLocal.isValid() && !titleLocal.isEmpty()) {
                TextElement e;
                e.kind = ElementKind::AxisTitle;
                e.layer = layerNo;
                e.axis = a;
                e.rect = titleLocal.translated(swOrigin);
                if (shifted) {
                    e.clip = plotRect;
                } else {
                    int hintStart = 0, hintEnd = 0;
                    sw->getBorderDistHint(hintStart, hintEnd);
                    const int effStart = qMax(sw->startBorderDist(), hintStart);
                    const int effEnd = qMax(sw->endBorderDist(), hintEnd);
                    QRect titleClip = swRect;
                    if (a == QwtPlot::xBottom || a == QwtPlot::xTop) {
                        titleClip.setLeft(swRect.left() + effStart);
                        titleClip.setRight(swRect.right() - effEnd);
                    } else {
                        titleClip.setTop(swRect.top() + effStart);
                        titleClip.setBottom(swRect.bottom() - effEnd);
                    }
                    e.clip = titleClip.intersected(plotRect);
                    const bool horiz = (a == QwtPlot::xBottom || a == QwtPlot::xTop);
                    e.longTitle = horiz ? e.rect.width() > e.clip.width()
                                    && e.rect.width() <= plotRect.width()
                                        : e.rect.height() > e.clip.height()
                                    && e.rect.height() <= plotRect.height();
                    if (e.longTitle) { // Plot moves it along the axis to keep it in the layer
                        if (horiz)
                            e.rect.moveLeft(qBound(plotRect.left(), e.rect.left(),
                                                   plotRect.right() + 1 - e.rect.width()));
                        else
                            e.rect.moveTop(qBound(plotRect.top(), e.rect.top(),
                                                  plotRect.bottom() + 1 - e.rect.height()));
                    }
                }
                e.text = shortText(sw->title().text());
                out.append(e);
            }

            const QwtScaleDraw *sd = sw->scaleDraw();
            if (!sd->hasComponent(QwtAbstractScaleDraw::Labels))
                continue;
            const QwtScaleDiv &div = sd->scaleDiv();
            const QwtValueList &ticks = div.ticks(QwtScaleDiv::MajorTick);
            for (double v : ticks) {
                if (!div.contains(v))
                    continue;
                const QwtText lbl = sd->label(v);
                if (lbl.isEmpty() || lbl.text().trimmed().isEmpty())
                    continue;
                QRect br = sd->boundingLabelRect(sw->font(), v);
                if (br.isEmpty())
                    continue;
                // QwtRichTextEngine wraps HTML tick labels (e.g. "10<sup>-3</sup>") in a
                // QTextDocument whose default 4 px documentMargin is blank whitespace on all sides.
                const bool isRichLbl = Qt::mightBeRichText(lbl.text());
                if (isRichLbl) {
                    const int maxInset = (std::abs(sd->labelRotation()) < 1e-3) ? 4 : 2;
                    const int insetX = qMin(maxInset, qMax(0, (br.width() - 4) / 2));
                    const int insetY = qMin(maxInset, qMax(0, (br.height() - 4) / 2));
                    br.adjust(insetX, insetY, -insetX, -insetY);
                }
                TextElement e;
                e.kind = ElementKind::TickLabel;
                e.layer = layerNo;
                e.axis = a;
                e.rect = br.translated(swOrigin);
                e.clip = swRect.intersected(plotRect);
                if (std::fmod(std::abs(sd->labelRotation()), 90.0) > 1e-3) {
                    const QSizeF s = QSizeF(lbl.textSize(sw->font())) - QSizeF(2.0, 2.0);
                    QTransform m;
                    m.translate(e.rect.x() + 0.5 * e.rect.width(),
                                e.rect.y() + 0.5 * e.rect.height());
                    m.rotate(sd->labelRotation());
                    e.turned = m.map(QPolygonF(
                            QRectF(-0.5 * s.width(), -0.5 * s.height(), s.width(), s.height())));
                }
                e.text = shortText(lbl.text());
                out.append(e);
            }
        }

        // graph title
        if (const QwtTextLabel *tlabel = plot->titleLabel()) {
            if (!tlabel->isHidden()) {
                const QRect local = graphTitleLocalRect(tlabel);
                if (local.isValid() && !local.isEmpty()) {
                    TextElement e;
                    e.kind = ElementKind::GraphTitle;
                    e.layer = layerNo;
                    const QRect lr = widgetRectIn(tlabel, page);
                    e.rect = local.translated(lr.topLeft());
                    e.clip = lr.intersected(plotRect);
                    e.text = shortText(tlabel->text().text());
                    out.append(e);
                }
            }
        }

        // legend and annotations (text markers, drawn in canvas coordinates)
        const QRect canvasRect = widgetRectIn(plot->canvas(), page);
        auto addMarker = [&](Legend *m, ElementKind kind, int key) {
            if (!m || !m->isVisible() || m->text().trimmed().isEmpty())
                return;
            QRect r = m->rect();
            if (r.width() <= 1 || r.height() <= 1)
                return;
            const bool intentionallyOutside = r.left() >= canvasRect.width() - 2
                    || r.top() >= canvasRect.height() - 2 || r.left() < -2 || r.top() < -2;
            if (kind == ElementKind::Legend && m->frameStyle() == Legend::None
                && m->numColumns() <= 1 && !intentionallyOutside) {
                // Frameless single-column Legend::rect() includes trailing right whitespace
                // (legendTextRightPad + left_margin + rightSafety >= 16 px) that Legend::draw
                // itself subtracts when clamping inside the canvas.
                const double zScale =
                        plot->displayFontScale() > 0.0 ? plot->displayFontScale() : 1.0;
                const int trailTrim = qMin(r.width() / 4, qRound(16.0 * zScale));
                r.setWidth(qMax(1, r.width() - trailTrim));
            }
            TextElement e;
            e.kind = kind;
            e.layer = layerNo;
            e.markerId = key;
            e.rect = r.translated(canvasRect.topLeft());
            e.clip = intentionallyOutside ? plotRect : canvasRect;
            e.text = shortText(m->text().section(QLatin1Char('\n'), 0, 0));
            out.append(e);
        };
        Legend *leg = g->legend();
        if (leg && g->isLegendVisible())
            addMarker(leg, ElementKind::Legend, -1);
        const QVector<int> keys = g->textMarkerKeys();
        for (int key : keys) {
            Legend *m = g->textMarker(key);
            if (m && m != leg)
                addMarker(m, ElementKind::Annotation, key);
        }
    }

    // panel labels, drawn on the page overlay
    if (ml->panelLabelsEnabled()) {
        const QVector<MultiLayer::PanelLabelBox> boxes = ml->panelLabelBoxes();
        const QRect pageWidgetRect = page ? page->rect() : pageRect;
        for (const MultiLayer::PanelLabelBox &b : boxes) {
            if (b.box.isEmpty())
                continue;
            TextElement e;
            e.kind = ElementKind::PanelLabel;
            e.layer = layers.indexOf(b.graph) + 1;
            e.rect = b.box;
            e.clip = pageWidgetRect;
            e.text = ml->panelLabelPattern();
            out.append(e);
        }
    }
    return out;
}

bool isLinkedLayerPair(MultiLayer *ml, const Problem &p)
{
    const QList<Graph *> layers = ml ? ml->layersList() : QList<Graph *>();
    const Graph *a = layers.value(p.element.layer - 1, nullptr);
    const Graph *b = layers.value(p.other.layer - 1, nullptr);
    return a && b && a != b && (a->linkedParentLayer() == b || b->linkedParentLayer() == a);
}

Report check(MultiLayer *ml)
{
    Report rep;
    if (!ml)
        return rep;
    rep.elements = collectElements(ml, &rep.page);
    QWidget *page = ml->canvasWidget();
    const double mmW = pageWidthMm(ml);
    if (mmW > 0.0 && page && page->width() > 0)
        rep.pxPerMm = double(page->width()) / mmW;
    else
        rep.pxPerMm = MultiLayer::screenPxPerMm() * qMax(0.25, ml->pageZoom());

    const QRect pageTol = rep.page.adjusted(-1, -1, 1, 1);
    QSet<QString> seen;
    // One problem per (kind, element group): the tick labels of one axis count as one element.
    auto groupKey = [](const TextElement &e) {
        return QStringLiteral("%1/%2/%3/%4")
                .arg(int(e.kind))
                .arg(e.layer)
                .arg(e.axis)
                .arg(e.kind == ElementKind::TickLabel ? QString()
                                                      : e.text + QString::number(e.markerId));
    };
    auto add = [&](ProblemKind kind, const TextElement &a, const TextElement &b,
                   const QRect &area) {
        QString key = problemId(kind) + QLatin1Char('#') + groupKey(a);
        if (kind == ProblemKind::Overlap || kind == ProblemKind::LegendOverlapsOuterText) {
            QString kb = groupKey(b);
            QString ka = groupKey(a);
            if (kb < ka)
                std::swap(ka, kb);
            key = problemId(kind) + QLatin1Char('#') + ka + QLatin1Char('#') + kb;
        }
        if (seen.contains(key))
            return;
        seen.insert(key);
        Problem p;
        p.kind = kind;
        p.element = a;
        p.other = b;
        p.area = area;
        rep.problems.append(p);
    };

    for (const TextElement &e : rep.elements) {
        const bool strictTitle =
                (e.kind == ElementKind::AxisTitle || e.kind == ElementKind::GraphTitle);
        const QRect outerBounds = strictTitle ? rep.page : pageTol;
        if (!outerBounds.contains(e.rect)) {
            const QRegion outside = QRegion(e.rect) - QRegion(rep.page);
            add(ProblemKind::OutsidePage, e, TextElement(), outside.boundingRect());
        }
        if (e.clip.isValid()) {
            const QRect clipBounds = strictTitle ? e.clip : e.clip.adjusted(-1, -1, 1, 1);
            QRegion cut = QRegion(e.rect) - QRegion(clipBounds);
            cut &= QRegion(rep.page);
            const QRect cb = cut.boundingRect();
            const int minCutPx = strictTitle ? 1 : 2;
            if (!cut.isEmpty() && cb.width() >= minCutPx && cb.height() >= minCutPx) {
                add(ProblemKind::Clipped, e, TextElement(), cb);
            } else if (e.kind == ElementKind::AxisTitle) {
                const QList<Graph *> &allL = ml->layersList();
                Graph *axG = (e.layer >= 1 && e.layer <= allL.size()) ? allL.at(e.layer - 1)
                                                                      : nullptr;
                Plot *axPlt = axG ? axG->plotWidget() : nullptr;
                const QRect axCr = (axPlt && axPlt->plotLayout())
                        ? axPlt->plotLayout()->canvasRect()
                        : QRect();
                const double z = qMax(0.25, ml->pageZoom());
                const bool squashedCanvas = axCr.isValid() && !axCr.isEmpty()
                        && (axCr.width() < qRound(75.0 * z) || axCr.height() < qRound(60.0 * z)
                            || double(axCr.width()) < 0.55 * double(axCr.height()));
                const int reqAxisClear = qMax(8, qRound(8.0 * z));
                const bool isHoriz = (e.axis == QwtPlot::xBottom || e.axis == QwtPlot::xTop);
                const bool tightAlong = isHoriz
                        ? (e.rect.left() < e.clip.left() + reqAxisClear
                           || e.rect.right() > e.clip.right() - reqAxisClear)
                        : (e.rect.top() < e.clip.top() + reqAxisClear
                           || e.rect.bottom() > e.clip.bottom() - reqAxisClear);
                if (squashedCanvas && tightAlong) {
                    QRect tightArea = e.rect.intersected(rep.page);
                    if (tightArea.isEmpty())
                        tightArea = e.rect;
                    add(ProblemKind::Clipped, e, TextElement(), tightArea);
                }
            }
        }
    }

    // Export unzooms zoomed physical pages (e.g. isij_85mm / lab_slide_83mm at 1.6x) to 1.0x
    // while keeping baseFrame fixed; non-scaling margins/spacings/CJK wrapping can push
    // GraphTitle above y=0 at 1.0x even when the zoomed rect is still inside the page.
    if (ml->pageZoom() > 1.0 + 1e-4 && (ml->pageUnit() != MultiLayer::UnitPx || ml->pageViewMode())
        && rep.page.isValid() && !rep.page.isEmpty()) {
        const double z = ml->pageZoom();
        const QList<Graph *> layers = ml->layersList();
        for (const TextElement &e : rep.elements) {
            if (e.kind != ElementKind::GraphTitle || e.layer < 1 || e.layer > layers.size())
                continue;
            Graph *g = layers.at(e.layer - 1);
            Plot *plt = g ? g->plotWidget() : nullptr;
            if (!g || !plt || !plt->plotLayout())
                continue;
            const QwtText title1x = plt->title();
            if (title1x.text().trimmed().isEmpty())
                continue;
            const QRect curFrame = MultiLayer::layerFrameRect(g);
            if (!curFrame.isValid() || curFrame.isEmpty())
                continue;
            const int frameTop1x = qRound(double(curFrame.y()) / z);
            const int frameW1x = qMax(20, qRound(double(curFrame.width()) / z));
            const int plotMargin1x = qMax(0, plt->margin());
            const QRect crNow = plt->plotLayout()->canvasRect();
            const int leftW1x = plt->axisEnabled(QwtPlot::yLeft)
                    ? qRound(double(qMax(0, crNow.left())) / z)
                    : 0;
            const int rightW1x = plt->axisEnabled(QwtPlot::yRight)
                    ? qRound(double(qMax(0, plt->width() - (crNow.left() + crNow.width()))) / z)
                    : 0;
            const bool bothY = plt->axisEnabled(QwtPlot::yLeft) == plt->axisEnabled(QwtPlot::yRight);
            const int titleW1x = qMax(
                    40, bothY ? (frameW1x + leftW1x + rightW1x - 2 * plotMargin1x) : frameW1x);
            const QFont tf1x = title1x.font();
            const int titleH1x = qMax(textExtent(title1x, tf1x, titleW1x, true).height(),
                                      title1x.heightForWidth(titleW1x, tf1x));

            int xTopH1x = 0;
            if (plt->axisEnabled(QwtPlot::xTop)) {
                if (const QwtScaleWidget *swTop = plt->axisWidget(QwtPlot::xTop)) {
                    int dim1x = swTop->margin();
                    if (swTop->scaleDraw()) {
                        dim1x += swTop->scaleDraw()->extent(
                                QPen(Qt::black, swTop->penWidth()), g->axisFont(QwtPlot::xTop));
                    }
                    const QwtText topTitle1x = plt->axisTitle(QwtPlot::xTop);
                    if (!topTitle1x.text().trimmed().isEmpty()) {
                        const QFont topTf1x = g->axisTitleFont(QwtPlot::xTop);
                        const int th = qMax(textExtent(topTitle1x, topTf1x, frameW1x, false).height(),
                                            topTitle1x.heightForWidth(frameW1x, topTf1x));
                        dim1x += swTop->spacing() + th;
                    }
                    if (swTop->isColorBarEnabled() && swTop->colorBarInterval().isValid())
                        dim1x += swTop->colorBarWidth() + swTop->spacing();
                    xTopH1x = qMax(dim1x, 8);
                }
            }

            int spacing1x = plt->plotLayout()->spacing();
            if (plt->property("_toriLinkedTopTitleSpacing").isValid()) {
                int childTop1x = 0;
                for (Graph *ch : layers) {
                    if (!ch || ch == g || ch->isHidden() || ch->linkedParentLayer() != g)
                        continue;
                    Plot *cPlot = ch->plotWidget();
                    if (!cPlot || !cPlot->axisEnabled(QwtPlot::xTop))
                        continue;
                    const QwtScaleWidget *cSw = cPlot->axisWidget(QwtPlot::xTop);
                    if (!cSw || cSw->isHidden())
                        continue;
                    int cd = cSw->margin();
                    if (cSw->scaleDraw()) {
                        cd += cSw->scaleDraw()->extent(QPen(Qt::black, cSw->penWidth()),
                                                       ch->axisFont(QwtPlot::xTop));
                    }
                    const QwtText ct = cPlot->axisTitle(QwtPlot::xTop);
                    if (!ct.text().trimmed().isEmpty()) {
                        const QFont ctf = ch->axisTitleFont(QwtPlot::xTop);
                        cd += cSw->spacing()
                                + qMax(textExtent(ct, ctf, frameW1x, false).height(),
                                       ct.heightForWidth(frameW1x, ctf));
                    }
                    childTop1x = qMax(childTop1x, cd);
                }
                if (childTop1x > 0)
                    spacing1x = qMax(5, childTop1x - xTopH1x + 12);
            }

            const int crTop1x = plotMargin1x + titleH1x + spacing1x + xTopH1x;
            const int titleTop1x = frameTop1x - crTop1x + plotMargin1x;
            if (titleTop1x < 0) {
                const int overZ = qMax(1, qRound(double(-titleTop1x) * z));
                QRect area(e.rect.x(), rep.page.top() - overZ, qMax(1, e.rect.width()), overZ);
                add(ProblemKind::OutsidePage, e, TextElement(), area);
            }
        }
    }

    const int n = rep.elements.size();
    QVector<QRect> visible(n);
    for (int i = 0; i < n; ++i) {
        const TextElement &e = rep.elements.at(i);
        QRect v = e.clip.isValid() ? e.rect.intersected(e.clip) : e.rect;
        visible[i] = v.adjusted(1, 1, -1, -1);
    }
    const QList<Graph *> checkLayers = ml->layersList();
    const double minHorizTickGapPx = 3.0 * qMax(0.25, ml->pageZoom());
    for (int i = 0; i < n; ++i) {
        const TextElement &a = rep.elements.at(i);
        for (int j = i + 1; j < n; ++j) {
            const TextElement &b = rep.elements.at(j);
            // the same text printed twice at the same place (twin-axis layers) is one text
            if (a.rect == b.rect && a.text == b.text)
                continue;
            // Same-axis horizontal tick labels must keep clear horizontal separation even when
            // they only touch or have a < 3 px gap (which visible[]'s 1 px inset would hide).
            if (a.kind == ElementKind::TickLabel && b.kind == ElementKind::TickLabel
                && a.layer == b.layer && a.axis == b.axis
                && (a.axis == QwtPlot::xBottom || a.axis == QwtPlot::xTop)
                && qMin(a.rect.bottom(), b.rect.bottom()) >= qMax(a.rect.top(), b.rect.top())) {
                bool unrotated = true;
                if (a.layer >= 1 && a.layer <= checkLayers.size()) {
                    if (Graph *lg = checkLayers.at(a.layer - 1))
                        unrotated = (lg->labelsRotation(a.axis) == 0);
                }
                if (unrotated) {
                    const TextElement &leftEl = (a.rect.left() <= b.rect.left()) ? a : b;
                    const TextElement &rightEl = (a.rect.left() <= b.rect.left()) ? b : a;
                    const int gapX =
                            rightEl.rect.left() - (leftEl.rect.left() + leftEl.rect.width());
                    if (double(gapX) < minHorizTickGapPx) {
                        QRect gapArea = a.rect.intersected(b.rect);
                        if (gapArea.isEmpty()) {
                            const int x0 = qMin(leftEl.rect.left() + leftEl.rect.width(),
                                                rightEl.rect.left());
                            const int y0 = qMin(leftEl.rect.top(), rightEl.rect.top());
                            const int y1 = qMax(leftEl.rect.top() + leftEl.rect.height(),
                                                rightEl.rect.top() + rightEl.rect.height());
                            gapArea = QRect(x0, y0, qMax(1, gapX), qMax(1, y1 - y0));
                        }
                        add(ProblemKind::Overlap, leftEl, rightEl, gapArea);
                        continue;
                    }
                }
            }
            if (visible[i].isEmpty() || visible[j].isEmpty())
                continue;
            const QRect inter = visible[i].intersected(visible[j]);
            if (inter.width() < 2 || inter.height() < 2)
                continue;
            if (!a.turned.isEmpty() || !b.turned.isEmpty()) {
                // the boxes around slanted labels overlap long before the labels do
                auto outline = [](const TextElement &e, const QRect &box) {
                    return e.turned.isEmpty() ? QPolygonF(QRectF(box)) : e.turned;
                };
                if (!outline(a, visible[i]).intersects(outline(b, visible[j])))
                    continue;
            }
            const bool aFloat = isFloatingText(a.kind);
            const bool bFloat = isFloatingText(b.kind);
            if (aFloat != bFloat && (isOuterText(a.kind) || isOuterText(b.kind))) {
                add(ProblemKind::LegendOverlapsOuterText, aFloat ? a : b, aFloat ? b : a, inter);
            } else {
                add(ProblemKind::Overlap, a, b, inter);
            }
        }
    }
    return rep;
}

// ---------------------------------------------------------------------------------------------
// Auto-adjust
// ---------------------------------------------------------------------------------------------

namespace {

//! A text centred on its panel along one direction: an axis title along its axis, the graph
//! title across the page. Its length stays when the frame shrinks while its centre moves with
//! the frame, so the room it needs beyond the frame grows as the frame shrinks.
struct CentredText
{
    int lo = 0; //!< start of the text along the direction (page px)
    int hi = 0; //!< end
};

struct PanelBox
{
    Graph *g = nullptr;
    QRect frame;
    //! The frame united with the text of the panel (and of its twin-axis layers) that keeps its
    //! extent next to the frame (tick labels, the thickness of the axis titles, legends ...),
    //! for the left / right (decoH) and the top / bottom (decoV) of the frame.
    QRect decoH;
    QRect decoV;
    QVector<CentredText> centredH; //!< text centred along the horizontal
    QVector<CentredText> centredV; //!< text centred along the vertical
};

struct Track
{
    //! A centred text of a member panel: its length before / after the panel centre, and the
    //! distance of the panel centre from the start / end of the track at frame scale 1.
    struct Centred
    {
        double before = 0.0;
        double after = 0.0;
        double fromLo = 0.0;
        double fromHi = 0.0;
    };
    QVector<int> members; //!< indexes into the panel list
    int lo = 0; //!< frame start (px, page)
    int len = 0; //!< frame extent
    int fixedLo = 0; //!< room the text of fixed extent needs before the frame
    int fixedHi = 0; //!< room the text of fixed extent needs after the frame
    QVector<Centred> centred;
    int decoLo = 0; //!< room the text needs before the frame at the chosen scale
    int decoHi = 0; //!< room the text needs after the frame at the chosen scale
    int pos = 0; //!< new frame start
    int newLen = 0;

    //! Room the text needs before the frames when they are scaled by \a s: the centre of a
    //! panel comes \a s times closer to the start of the track, a centred text keeps its length.
    double needLo(double s) const
    {
        double v = fixedLo;
        for (const Centred &c : centred)
            v = qMax(v, c.before - c.fromLo * s);
        return qMax(0.0, v);
    }
    double needHi(double s) const
    {
        double v = fixedHi;
        for (const Centred &c : centred)
            v = qMax(v, c.after - c.fromHi * s);
        return qMax(0.0, v);
    }
};

Graph *primaryOf(MultiLayer *ml, Graph *g)
{
    int guard = 0;
    while (g && g->linkedParentLayer() && guard++ < 16)
        g = g->linkedParentLayer();
    if (g && ml->isInsetLayer(g))
        return nullptr;
    return g;
}

//! True if \a e is centred on its panel along the horizontal (\a horizontal) or the vertical,
//! so that its length there does not follow the frame.
bool centredAlong(const TextElement &e, bool horizontal)
{
    if (e.kind == ElementKind::AxisTitle) {
        return horizontal ? (e.axis == QwtPlot::xBottom || e.axis == QwtPlot::xTop)
                          : (e.axis == QwtPlot::yLeft || e.axis == QwtPlot::yRight);
    }
    return horizontal && e.kind == ElementKind::GraphTitle;
}

QVector<PanelBox> collectPanels(MultiLayer *ml, const QVector<TextElement> &els)
{
    QVector<PanelBox> panels;
    const QList<Graph *> layers = ml->layersList();
    for (Graph *g : layers) {
        if (!g || g->isHidden() || g->linkedParentLayer() || ml->isInsetLayer(g))
            continue;
        const QRect fr = MultiLayer::layerFrameRect(g);
        if (!fr.isValid() || fr.isEmpty())
            continue;
        PanelBox b;
        b.g = g;
        b.frame = fr;
        b.decoH = fr;
        b.decoV = fr;
        panels.append(b);
    }
    for (const TextElement &e : els) {
        if (e.layer < 1 || e.layer > layers.size())
            continue;
        Graph *owner = primaryOf(ml, layers.at(e.layer - 1));
        if (!owner)
            continue;
        for (PanelBox &b : panels) {
            if (b.g != owner)
                continue;
            if (centredAlong(e, true))
                b.centredH.append({ e.rect.left(), e.rect.left() + e.rect.width() });
            else
                b.decoH = b.decoH.united(e.rect);
            if (centredAlong(e, false))
                b.centredV.append({ e.rect.top(), e.rect.top() + e.rect.height() });
            else
                b.decoV = b.decoV.united(e.rect);
            break;
        }
    }
    return panels;
}

//! Groups the panels into columns (\a horizontal) or rows: panels whose frames overlap along
//! the axis share a track.
QVector<Track> makeTracks(const QVector<PanelBox> &panels, bool horizontal)
{
    QVector<int> order(panels.size());
    for (int i = 0; i < order.size(); ++i)
        order[i] = i;
    auto lo = [&](int i) { return horizontal ? panels[i].frame.left() : panels[i].frame.top(); };
    auto hi = [&](int i) {
        return horizontal ? panels[i].frame.left() + panels[i].frame.width()
                          : panels[i].frame.top() + panels[i].frame.height();
    };
    std::sort(order.begin(), order.end(), [&](int a, int b) { return lo(a) < lo(b); });
    QVector<Track> tracks;
    int curHi = INT_MIN;
    for (int idx : order) {
        if (tracks.isEmpty() || lo(idx) >= curHi - 2) {
            Track t;
            t.lo = lo(idx);
            tracks.append(t);
            curHi = hi(idx);
        }
        tracks.last().members.append(idx);
        curHi = qMax(curHi, hi(idx));
    }
    for (Track &t : tracks) {
        int tLo = INT_MAX, tHi = INT_MIN, dLo = INT_MAX, dHi = INT_MIN;
        for (int idx : t.members) {
            const QRect &d = horizontal ? panels[idx].decoH : panels[idx].decoV;
            tLo = qMin(tLo, lo(idx));
            tHi = qMax(tHi, hi(idx));
            dLo = qMin(dLo, horizontal ? d.left() : d.top());
            dHi = qMax(dHi, horizontal ? d.left() + d.width() : d.top() + d.height());
        }
        t.lo = tLo;
        t.len = tHi - tLo;
        t.fixedLo = qMax(0, tLo - dLo);
        t.fixedHi = qMax(0, dHi - tHi);
        for (int idx : t.members) {
            const double centre = 0.5 * (lo(idx) + hi(idx));
            const QVector<CentredText> &texts =
                    horizontal ? panels[idx].centredH : panels[idx].centredV;
            for (const CentredText &c : texts) {
                Track::Centred tc;
                tc.before = centre - c.lo;
                tc.after = c.hi - centre;
                tc.fromLo = centre - tLo;
                tc.fromHi = tHi - centre;
                t.centred.append(tc);
            }
        }
    }
    return tracks;
}

//! The frames and the room their text needs along the page, at frame scale \a s. It never
//! shrinks when \a s grows: shrinking a frame brings a centred text no room, as the text only
//! moves with the frame's centre.
double totalExtent(const QVector<Track> &tracks, double s, int pad, int gap)
{
    double need = 2.0 * pad + double(gap) * qMax(0, int(tracks.size()) - 1);
    for (const Track &t : tracks)
        need += t.len * s + t.needLo(s) + t.needHi(s);
    return need;
}

//! A frame smaller than this share of the page (all frames of a row or column together) no
//! longer shows the data, so auto-adjust never shrinks the frames below it.
constexpr double kMinFrameShare = 0.35;

//! Smallest frame scale the tracks may get in \a avail px of page: the frames keep
//! kMinFrameShare of the page, and at least a fifth of their size.
double minScale(const QVector<Track> &tracks, int avail)
{
    long long lens = 0;
    for (const Track &t : tracks)
        lens += t.len;
    if (lens <= 0)
        return 1.0;
    return qBound(0.2, kMinFrameShare * avail / double(lens), 1.0);
}

//! Largest frame scale in [\a sMin, 1] at which the tracks and their text fit \a avail px of
//! page, or -1 when they do not fit even at \a sMin (the margins cannot fix that direction).
double fitScale(const QVector<Track> &tracks, int avail, int pad, int gap, double sMin)
{
    if (totalExtent(tracks, 1.0, pad, gap) <= avail)
        return 1.0;
    if (sMin >= 1.0 || totalExtent(tracks, sMin, pad, gap) > avail)
        return -1.0;
    double lo = sMin, hi = 1.0;
    for (int i = 0; i < 40; ++i) {
        const double mid = 0.5 * (lo + hi);
        if (totalExtent(tracks, mid, pad, gap) <= avail)
            lo = mid;
        else
            hi = mid;
    }
    return lo;
}

//! New length of a frame of \a len px at scale \a s (never rounded up, so the text still fits).
int scaledLength(int len, double s)
{
    return s >= 1.0 ? len : qMax(10, int(std::floor(len * s)));
}

//! New starts of the tracks for frame scale \a s: as close as possible to where they are,
//! with the text inside [pageLo + pad, pageHi - pad) and \a gap px between neighbours.
void placeTracks(QVector<Track> &tracks, double s, int pageLo, int pageHi, int pad, int gap)
{
    for (Track &t : tracks) {
        t.newLen = scaledLength(t.len, s);
        t.decoLo = int(std::ceil(t.needLo(s)));
        t.decoHi = int(std::ceil(t.needHi(s)));
        t.pos = t.lo + (t.len - t.newLen) / 2;
    }
    int minPos = pageLo + pad;
    for (Track &t : tracks) {
        t.pos = qMax(t.pos, minPos + t.decoLo);
        minPos = t.pos + t.newLen + t.decoHi + gap;
    }
    int maxEnd = pageHi - pad;
    for (int i = tracks.size() - 1; i >= 0; --i) {
        Track &t = tracks[i];
        t.pos = qMin(t.pos, maxEnd - t.decoHi - t.newLen);
        maxEnd = t.pos - t.decoLo - gap;
    }
}

//! Leaves the tracks where they are (a direction the margins cannot fix).
void keepTracks(QVector<Track> &tracks)
{
    for (Track &t : tracks) {
        t.pos = t.lo;
        t.newLen = t.len;
    }
}

//! Why the text cannot fit the page along the horizontal (\a horizontal) or the vertical however
//! the frames are moved or shrunk: one text longer than the page, or all the text together.
QString cannotFitReason(const QVector<TextElement> &els, int avail, int pad, bool horizontal)
{
    for (const TextElement &e : els) {
        const int len = horizontal ? e.rect.width() : e.rect.height();
        if (len > avail - 2 * pad) {
            return (horizontal ? tl("%1 is longer than the width of the page, so the margins "
                                    "cannot fix it. Make the text smaller.")
                               : tl("%1 is longer than the height of the page, so the margins "
                                    "cannot fix it. Make the text smaller."))
                    .arg(elementName(e.kind));
        }
    }
    return horizontal ? tl("The text needs more width than the page has, so the margins cannot "
                           "fix it. Make the text smaller or the page larger.")
                      : tl("The text needs more height than the page has, so the margins cannot "
                           "fix it. Make the text smaller or the page larger.");
}

//! Total area (px^2) of the text outside the page.
long long outsideArea(const Report &rep)
{
    long long a = 0;
    for (const Problem &p : rep.problems) {
        if (p.kind == ProblemKind::OutsidePage)
            a += (long long)p.area.width() * p.area.height();
    }
    return a;
}

//! Problems the frames can fix: text leaving the page, and text of different panels on top of
//! each other.
int layoutProblemCount(const Report &rep, MultiLayer *ml)
{
    const QList<Graph *> layers = ml->layersList();
    auto panelOf = [&](int layer) -> Graph * {
        return (layer >= 1 && layer <= layers.size()) ? primaryOf(ml, layers.at(layer - 1))
                                                      : nullptr;
    };
    int n = 0;
    for (const Problem &p : rep.problems) {
        if (p.kind == ProblemKind::OutsidePage)
            ++n;
        else if (p.kind == ProblemKind::LegendOverlapsOuterText)
            ++n;
        else if (p.kind != ProblemKind::Clipped
                 && panelOf(p.element.layer) != panelOf(p.other.layer))
            ++n;
    }
    return n;
}

ApplicationWindow *appOf(QObject *o)
{
    for (QObject *cur = o; cur; cur = cur->parent()) {
        if (ApplicationWindow *app = qobject_cast<ApplicationWindow *>(cur))
            return app;
    }
    if (QWidget *w = qobject_cast<QWidget *>(o))
        return qobject_cast<ApplicationWindow *>(w->window());
    return nullptr;
}

} // namespace

bool autoAdjustMargins(MultiLayer *ml, QString *message)
{
    if (message)
        message->clear();
    if (!ml || ml->layers() <= 0)
        return false;

    const Report before = check(ml);
    const int fixableBefore = layoutProblemCount(before, ml);
    if (fixableBefore == 0) {
        if (message) {
            *message = before.isClean() ? tl("No layout change was needed.")
                                        : tl("Moving the plot frames cannot fix this: %1.")
                                                  .arg(before.problems.first().describe(false));
        }
        return false;
    }

    const QString snap = ml->captureUndoSnapshot();
    const bool lockShape = ml->keepAspectRatio() || ml->hasFixedFrameSize();
    const int unzoomPad = (ml->pageZoom() > 1.0 + 1e-4) ? qRound((ml->pageZoom() - 1.0) * 10.0) : 0;
    const int pad = qMax(qMax(4, qRound(4.0 * qMax(0.25, ml->pageZoom()))) + unzoomPad,
                         qRound(0.5 * before.pxPerMm));
    const int gap = qMax(2, qRound(0.3 * before.pxPerMm));
    // the frames as they are, put back when the result is no better
    QVector<QPair<QPointer<Graph>, QRect>> original;
    for (const PanelBox &b : collectPanels(ml, before.elements))
        original.append(qMakePair(QPointer<Graph>(b.g), b.frame));
    bool changed = false;
    bool shrunk = false;
    QSize shrunkFrame;
    QString reason; //!< why the margins cannot fit the text, if they cannot

    // If a primary legend overlaps outer tick/title text, try auto-placing it inside the plot area first.
    QVector<QPair<QPointer<Graph>, QPoint>> savedLegendPos;
    const QList<Graph *> allLayers = ml->layersList();
    for (const Problem &p : before.problems) {
        if (p.kind != ProblemKind::LegendOverlapsOuterText)
            continue;
        const int li = p.element.layer - 1;
        if (li < 0 || li >= allLayers.size())
            continue;
        Graph *g = allLayers.at(li);
        Legend *leg = g ? g->legend() : nullptr;
        if (!leg || (g->plotWidget() && g->plotWidget()->property("_outsideRightMargin").toInt() > 0))
            continue;
        bool alreadySaved = false;
        for (const auto &sp : savedLegendPos) {
            if (sp.first == g) {
                alreadySaved = true;
                break;
            }
        }
        if (!alreadySaved)
            savedLegendPos.append(qMakePair(QPointer<Graph>(g), leg->rect().topLeft()));
    }
    if (!savedLegendPos.isEmpty()) {
        auto countLegOuter = [](const Report &r) {
            int c = 0;
            for (const Problem &pr : r.problems) {
                if (pr.kind == ProblemKind::LegendOverlapsOuterText)
                    ++c;
            }
            return c;
        };
        const int beforeLegCount = countLegOuter(before);
        for (const auto &sp : savedLegendPos) {
            if (sp.first) {
                sp.first->placeLegendAnchor(Graph::LegendAutoAvoidData);
                sp.first->replot();
            }
        }
        const int afterLegCount = countLegOuter(check(ml));
        if (afterLegCount < beforeLegCount) {
            changed = true;
        } else {
            for (const auto &sp : savedLegendPos) {
                if (sp.first && sp.first->legend()) {
                    sp.first->legend()->setOrigin(sp.second);
                    sp.first->replot();
                }
            }
        }
    }

    for (int iter = 0; iter < 4; ++iter) {
        QRect page;
        const QVector<TextElement> els = collectElements(ml, &page);
        QVector<PanelBox> panels = collectPanels(ml, els);
        if (panels.isEmpty() || page.isEmpty())
            break;
        QVector<Track> cols = makeTracks(panels, true);
        QVector<Track> rows = makeTracks(panels, false);
        const int pageL = page.left(), pageR = page.left() + page.width();
        const int pageT = page.top(), pageB = page.top() + page.height();
        double sx = fitScale(cols, page.width(), pad, gap, minScale(cols, page.width()));
        double sy = fitScale(rows, page.height(), pad, gap, minScale(rows, page.height()));
        const bool fitX = sx > 0.0, fitY = sy > 0.0;
        // a direction the frames cannot fit (a text longer than the page, or more text than
        // the page has room for) stays as it is: moving or shrinking would only make it worse
        if (!fitX && reason.isEmpty())
            reason = cannotFitReason(els, page.width(), pad, true);
        if (!fitY && reason.isEmpty())
            reason = cannotFitReason(els, page.height(), pad, false);
        if (lockShape)
            sx = sy = (fitX && fitY) ? qMin(sx, sy) : 1.0;
        if (fitX)
            placeTracks(cols, sx, pageL, pageR, pad, gap);
        else
            keepTracks(cols);
        if (fitY)
            placeTracks(rows, sy, pageT, pageB, pad, gap);
        else
            keepTracks(rows);
        if (!fitX)
            sx = 1.0;
        if (!fitY)
            sy = 1.0;

        QVector<QRect> target(panels.size());
        for (const Track &c : cols) {
            for (int idx : c.members) {
                const QRect &f = panels[idx].frame;
                target[idx].setLeft(c.pos + int(std::lround((f.left() - c.lo) * sx)));
                target[idx].setWidth(scaledLength(f.width(), sx));
            }
        }
        for (const Track &r : rows) {
            for (int idx : r.members) {
                const QRect &f = panels[idx].frame;
                target[idx].setTop(r.pos + int(std::lround((f.top() - r.lo) * sy)));
                target[idx].setHeight(scaledLength(f.height(), sy));
            }
        }
        bool moved = false;
        for (int i = 0; i < panels.size(); ++i) {
            if (target[i] == panels[i].frame)
                continue;
            moved = true;
            Graph *g = panels[i].g;
            MultiLayer::setLayerFrameRect(g, target[i]);
            g->syncChildLinkedLayers();
            g->replot();
        }
        if (sx < 1.0 - 1e-6 || sy < 1.0 - 1e-6) {
            shrunk = true;
            if (!panels.isEmpty())
                shrunkFrame = MultiLayer::layerFrameRect(panels.first().g).size();
        }
        if (!moved)
            break;
        changed = true;
        ml->syncChildOverlayAndInsetGeometries();
        extern void pruneCrowdedLinkedHorizontalTicks(MultiLayer *ml);
        pruneCrowdedLinkedHorizontalTicks(ml);
        if (layoutProblemCount(check(ml), ml) == 0)
            break;
    }

    Report after = changed ? check(ml) : before;
    if (changed) {
        // never leave the page worse than it was: fewer problems the frames can fix (or the
        // same ones with less text outside the page), and no new problem of any kind
        const int fixableAfter = layoutProblemCount(after, ml);
        const bool better = fixableAfter < fixableBefore
                || (fixableAfter == fixableBefore && outsideArea(after) < outsideArea(before));
        if (!better || after.problems.size() > before.problems.size()) {
            for (const auto &o : original) {
                if (!o.first)
                    continue;
                MultiLayer::setLayerFrameRect(o.first, o.second);
                o.first->syncChildLinkedLayers();
                o.first->replot();
            }
            ml->syncChildOverlayAndInsetGeometries();
            extern void pruneCrowdedLinkedHorizontalTicks(MultiLayer *ml);
            pruneCrowdedLinkedHorizontalTicks(ml);
            changed = false;
            shrunk = false;
            after = check(ml);
            if (reason.isEmpty())
                reason = tl("Moving the plot frames would not make it better, so the layout was "
                            "left as it was.");
        }
    }

    if (changed && shrunk && ml->hasFixedFrameSize() && shrunkFrame.isValid())
        ml->recordFrameSizeFromCanvasPx(shrunkFrame.width(), shrunkFrame.height());

    if (changed) {
        ml->pushUndoSnapshot(tl("Auto-adjust Margins"), snap);
        if (QWidget *cv = ml->canvasWidget())
            cv->update();
        emit ml->modifiedPlot();
    }
    if (message) {
        if (!changed)
            *message = reason.isEmpty() ? tl("The margins could not be adjusted.") : reason;
        else if (after.isClean())
            *message = tl("Margins adjusted: all text fits the page.");
        else if (reason.isEmpty())
            *message = tl("Margins adjusted, but %1 problem(s) remain.").arg(after.problems.size());
        else
            *message = tl("Margins adjusted, but %1 problem(s) remain.").arg(after.problems.size())
                    + QLatin1Char(' ') + reason;
    }
    return changed;
}

// ---------------------------------------------------------------------------------------------
// Developer overlay toggle
// ---------------------------------------------------------------------------------------------

namespace {

bool &overlayFlag()
{
    static bool on = qEnvironmentVariableIntValue("TORIGRAPH_LAYOUT_LINT_OVERLAY") == 1;
    return on;
}

QList<LayoutLintMonitor *> &monitors()
{
    static QList<LayoutLintMonitor *> list;
    return list;
}

} // namespace

bool overlayEnabled()
{
    return overlayFlag();
}

void setOverlayEnabled(bool on)
{
    if (overlayFlag() == on)
        return;
    overlayFlag() = on;
    for (LayoutLintMonitor *m : monitors()) {
        if (!m)
            continue;
        if (on)
            m->runNow();
        else
            m->updateOverlay();
    }
}

void addDeveloperMenuActions(QMenu *helpMenu, QObject *owner)
{
    if (!helpMenu)
        return;
    QMenu *dev = helpMenu->findChild<QMenu *>(QStringLiteral("DeveloperMenu"),
                                              Qt::FindDirectChildrenOnly);
    if (!dev) {
        dev = new QMenu(helpMenu);
        dev->setObjectName(QStringLiteral("DeveloperMenu"));
        dev->setTitle(tl("Developer"));
        helpMenu->addMenu(dev);
    }
    QAction *act = new QAction(tl("Show Layout Problems (Red Boxes)"), owner ? owner : dev);
    act->setObjectName(QStringLiteral("actionLayoutLintOverlay"));
    act->setCheckable(true);
    act->setChecked(overlayEnabled());
    QObject::connect(act, &QAction::toggled, act, [](bool on) { setOverlayEnabled(on); });
    QObject::connect(dev, &QMenu::aboutToShow, act, [act, helpMenu]() {
        retranslateDeveloperMenuActions(helpMenu);
        act->setChecked(overlayEnabled());
    });
    QObject::connect(helpMenu, &QMenu::aboutToShow, dev,
                     [dev]() { dev->setTitle(tl("Developer")); });
    dev->addAction(act);
}

void retranslateDeveloperMenuActions(QMenu *helpMenu)
{
    if (!helpMenu)
        return;
    QMenu *dev = helpMenu->findChild<QMenu *>(QStringLiteral("DeveloperMenu"),
                                              Qt::FindDirectChildrenOnly);
    if (!dev)
        return;
    dev->setTitle(tl("Developer"));
    // The toggle belongs to the owner passed to addDeveloperMenuActions, not to the menu.
    for (QAction *act : dev->actions()) {
        if (act && act->objectName() == QLatin1String("actionLayoutLintOverlay"))
            act->setText(tl("Show Layout Problems (Red Boxes)"));
    }
}

namespace {

int linkedTickRoundnessRank(double v, double span)
{
    if (!std::isfinite(v))
        return 100;
    if (std::fabs(v) <= 1e-12 * span)
        return 0;
    const double av = std::fabs(v);
    const double k = std::floor(std::log10(av) + 1e-12);
    const double p10 = std::pow(10.0, k);
    double m = av / p10;
    if (m >= 9.999999)
        m *= 0.1;
    struct MantRank
    {
        double m;
        int r;
    };
    static const MantRank kMantissas[] = {
        { 1.0, 0 },  { 5.0, 1 },  { 2.0, 2 },  { 3.0, 4 },  { 2.5, 5 },  { 4.0, 6 },
        { 8.0, 7 },  { 6.0, 8 },  { 7.0, 9 },  { 1.5, 10 }, { 9.0, 11 }, { 1.2, 13 },
        { 1.4, 14 }, { 1.6, 14 }, { 1.8, 14 }, { 3.5, 15 }, { 4.5, 15 }, { 5.5, 15 },
        { 6.5, 15 }, { 7.5, 15 }, { 8.5, 15 }
    };
    for (const MantRank &mr : kMantissas) {
        if (std::fabs(m - mr.m) <= 1e-6)
            return mr.r;
    }
    return 20;
}

} // namespace

//! Prunes crowded major ticks on linked horizontal axes (such as Arrhenius xTop) while
//! preserving the FormulaLinkedScaleEngine and keeping at least ~6 px (at 1.0x) clearance.
void pruneCrowdedLinkedHorizontalTicks(MultiLayer *ml)
{
    if (!ml)
        return;
    const double zoom = qMax(0.25, ml->pageZoom());
    const double minClearancePx = 6.0 * zoom;
    const double fallbackClearancePx = 3.0 * zoom;
    bool anyChanged = false;

    for (Graph *g : ml->layersList()) {
        if (!g || g->isHidden() || !g->linkedParentLayer() || !g->plotWidget())
            continue;
        if (g->isTernaryPlot() || g->isPolarPlot() || g->isPoleFigurePlot() || g->isPiePlot())
            continue;
        Plot *plt = g->plotWidget();
        plt->updateLayout();
        for (int ax : { QwtPlot::xTop, QwtPlot::xBottom }) {
            if (!plt->axisEnabled(ax))
                continue;
            if (QwtScaleWidget *sw = plt->axisWidget(ax)) {
                QResizeEvent re(sw->size(), sw->size());
                QCoreApplication::sendEvent(sw, &re);
            }
        }

        bool layerChanged = false;
        for (int ax : { QwtPlot::xTop, QwtPlot::xBottom }) {
            if (!plt->axisEnabled(ax) || g->labelsRotation(ax) != 0)
                continue;
            if (g->hasWeibullProbabilityAxis(ax) || g->hasCustomTickLabels(ax)
                || g->hasColorScaleOnAxis(ax))
                continue;
            const QwtScaleDiv *sdiv = plt->axisScaleDiv(ax);
            const QwtScaleDraw *sd = plt->axisScaleDraw(ax);
            if (!sdiv || !sd || !sd->hasComponent(QwtAbstractScaleDraw::Labels))
                continue;
            const QwtValueList origMaj = sdiv->ticks(QwtScaleDiv::MajorTick);
            if (origMaj.size() <= 2)
                continue;

            const QwtScaleWidget *sw = plt->axisWidget(ax);
            const QFont axFont = sw ? sw->font() : plt->displayFont(g->axisFont(ax));
            const double lo = qMin(sdiv->lowerBound(), sdiv->upperBound());
            const double hi = qMax(sdiv->lowerBound(), sdiv->upperBound());
            const double span = hi - lo;
            const double spanEps = (span > 0.0) ? (1e-7 * span) : 1e-12;

            struct CandTick
            {
                double val = 0.0;
                double px = 0.0;
                double halfW = 0.0;
                int rank = 0;
                int origIdx = 0;
            };
            QVector<CandTick> cands;
            cands.reserve(origMaj.size());
            for (int ti = 0; ti < origMaj.size(); ++ti) {
                const double v = origMaj[ti];
                if (!std::isfinite(v) || v < lo - spanEps || v > hi + spanEps)
                    continue;
                const QwtText lbl = sd->label(v);
                if (lbl.text().trimmed().isEmpty())
                    continue;
                const double px = double(plt->transform(ax, v));
                const QSizeF lsz = lbl.textSize(axFont);
                const bool isRich = Qt::mightBeRichText(lbl.text());
                const double w = isRich ? qMax(1.0, lsz.width() - 8.0) : lsz.width();
                cands.append({ v, px, 0.5 * w, linkedTickRoundnessRank(v, span), ti });
            }
            if (cands.size() <= 2)
                continue;

            QVector<CandTick> byPx = cands;
            std::sort(byPx.begin(), byPx.end(),
                      [](const CandTick &a, const CandTick &b) { return a.px < b.px; });
            bool anyCrowded = false;
            for (int i = 0; i + 1 < byPx.size(); ++i) {
                const double gap = (byPx[i + 1].px - byPx[i + 1].halfW)
                        - (byPx[i].px + byPx[i].halfW);
                if (gap < minClearancePx) {
                    anyCrowded = true;
                    break;
                }
            }
            if (!anyCrowded)
                continue;

            const double midPx = 0.5 * (byPx.first().px + byPx.last().px);
            QVector<CandTick> ranked = cands;
            std::sort(ranked.begin(), ranked.end(), [midPx](const CandTick &a, const CandTick &b) {
                if (a.rank != b.rank)
                    return a.rank < b.rank;
                return std::fabs(a.px - midPx) < std::fabs(b.px - midPx);
            });

            auto selectWithClearance = [&](double reqGap) {
                QVector<CandTick> picked;
                for (const CandTick &c : ranked) {
                    bool fits = true;
                    for (const CandTick &p : picked) {
                        const double gap = std::fabs(c.px - p.px) - (c.halfW + p.halfW);
                        if (gap < reqGap) {
                            fits = false;
                            break;
                        }
                    }
                    if (fits)
                        picked.append(c);
                }
                return picked;
            };

            QVector<CandTick> kept = selectWithClearance(minClearancePx);
            if (kept.size() < 2)
                kept = selectWithClearance(fallbackClearancePx);
            if (kept.size() < 2) {
                kept.clear();
                kept.append(byPx.first());
                kept.append(byPx.last());
            }
            if (kept.size() == cands.size())
                continue;

            std::sort(kept.begin(), kept.end(),
                      [](const CandTick &a, const CandTick &b) { return a.origIdx < b.origIdx; });
            QwtValueList ticks[QwtScaleDiv::NTickTypes];
            ticks[QwtScaleDiv::MinorTick] = sdiv->ticks(QwtScaleDiv::MinorTick);
            ticks[QwtScaleDiv::MediumTick] = sdiv->ticks(QwtScaleDiv::MediumTick);
            for (const CandTick &c : kept)
                ticks[QwtScaleDiv::MajorTick].append(c.val);

            QwtScaleDiv prunedDiv(sdiv->lowerBound(), sdiv->upperBound(), ticks);
            plt->setAxisScaleDiv(ax, prunedDiv);
            layerChanged = true;
        }
        if (layerChanged) {
            plt->replot();
            anyChanged = true;
        }
    }
    // A label at the end of the axis moved the frame of its layer: put it back on the parent's.
    if (anyChanged)
        ml->syncChildOverlayAndInsetGeometries();
}

} // namespace LayoutLint

// -------------------------------------------------------------------------------------------------
// LayoutLintMonitor
// -------------------------------------------------------------------------------------------------

namespace {

class LayoutLintOverlay : public QWidget
{
public:
    explicit LayoutLintOverlay(QWidget *parent) : QWidget(parent)
    {
        setObjectName(QStringLiteral("MultiLayerLayoutLintOverlay"));
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setFocusPolicy(Qt::NoFocus);
        hide();
    }
    LayoutLint::Report report;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setPen(QPen(QColor(220, 38, 38), 1.0, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRect(report.page.adjusted(0, 0, -1, -1));
        for (const LayoutLint::Problem &pr : report.problems) {
            p.setPen(QPen(QColor(220, 38, 38), 2.0));
            p.setBrush(QColor(220, 38, 38, 40));
            p.drawRect(pr.element.rect);
            if (!pr.other.rect.isEmpty()) {
                p.setBrush(Qt::NoBrush);
                p.drawRect(pr.other.rect);
            }
            if (!pr.area.isEmpty()) {
                p.setBrush(QColor(220, 38, 38, 90));
                p.setPen(Qt::NoPen);
                p.drawRect(pr.area);
            }
        }
    }
};

} // namespace

static MultiLayer *aliveParentMultiLayer(const QObject *mon)
{
    return mon ? qobject_cast<MultiLayer *>(mon->parent()) : nullptr;
}

LayoutLintMonitor::LayoutLintMonitor(MultiLayer *ml) : QObject(ml), d_ml(ml)
{
    setObjectName(QStringLiteral("LayoutLintMonitor"));
    LayoutLint::monitors().append(this);
    d_timer = new QTimer(this);
    d_timer->setSingleShot(true);
    d_timer->setInterval(debounceMs());
    connect(d_timer, &QTimer::timeout, this, &LayoutLintMonitor::runNow);
    if (!ml)
        return;
    connect(ml, &MultiLayer::modifiedPlot, this, &LayoutLintMonitor::schedule);
    connect(ml, &MultiLayer::pageZoomChanged, this, &LayoutLintMonitor::schedule);
    if (QUndoStack *st = ml->undoStack())
        connect(st, &QUndoStack::indexChanged, this, &LayoutLintMonitor::schedule);
    if (QWidget *cv = ml->canvasWidget())
        cv->installEventFilter(this);
    if (QWidget *host = ml->widget())
        host->installEventFilter(this);
    if (QWidget *pill = ml->canvasStatusPill())
        pill->installEventFilter(this);
}

LayoutLintMonitor::~LayoutLintMonitor()
{
    LayoutLint::monitors().removeAll(this);
}

LayoutLintMonitor *LayoutLintMonitor::attach(MultiLayer *ml)
{
    if (!ml)
        return nullptr;
    if (LayoutLintMonitor *m = find(ml))
        return m;
    return new LayoutLintMonitor(ml);
}

LayoutLintMonitor *LayoutLintMonitor::find(const MultiLayer *ml)
{
    if (!ml)
        return nullptr;
    return ml->findChild<LayoutLintMonitor *>(QStringLiteral("LayoutLintMonitor"),
                                              Qt::FindDirectChildrenOnly);
}

bool LayoutLintMonitor::notificationsAllowed() const
{
    MultiLayer *ml = aliveParentMultiLayer(this);
    return ml && !ApplicationWindow::isNonInteractiveContext(ml);
}

void LayoutLintMonitor::schedule()
{
    MultiLayer *ml = aliveParentMultiLayer(this);
    if (d_running || !ml || ml->isRestoringSnapshot())
        return;
    // Scripts and automated tests change graphs many times in a row; they get no notice and
    // pay nothing for the check.
    if (!notificationsAllowed())
        return;
    d_timer->start();
}

bool LayoutLintMonitor::isScheduled() const
{
    return d_timer && d_timer->isActive();
}

void LayoutLintMonitor::runNow()
{
    MultiLayer *ml = aliveParentMultiLayer(this);
    if (d_running || !ml)
        return;
    if (ml->property("isExporting").toBool()) {
        d_timer->start();
        return;
    }
    for (Graph *g : ml->layersList()) {
        if (g && g->isExporting()) {
            d_timer->start();
            return;
        }
    }
    d_running = true;
    d_report = LayoutLint::check(ml);
    ++d_checks;
    d_running = false;
    updateNotice();
    updateOverlay();
}

bool LayoutLintMonitor::isNoticeShown() const
{
    return d_notice && !d_notice->isHidden();
}

void LayoutLintMonitor::ensureNotice()
{
    MultiLayer *ml = aliveParentMultiLayer(this);
    if (d_notice || !ml || !ml->widget())
        return;
    d_notice = new QToolButton(ml->widget());
    d_notice->setObjectName(QStringLiteral("MultiLayerLayoutLintPill"));
    d_notice->setFocusPolicy(Qt::NoFocus);
    d_notice->setCursor(Qt::PointingHandCursor);
    d_notice->setPopupMode(QToolButton::MenuButtonPopup);
    d_notice->setToolButtonStyle(Qt::ToolButtonTextOnly);
    d_notice->setStyleSheet(
            QStringLiteral("QToolButton#MultiLayerLayoutLintPill {"
                           "  background-color: rgba(255, 251, 235, 240);"
                           "  color: #92400E;"
                           "  border: 1px solid #FCD34D;"
                           "  border-radius: 11px;"
                           "  padding: 1px 18px 1px 10px;"
                           "  font-family: 'Segoe UI', 'Yu Gothic UI', 'Meiryo UI', sans-serif;"
                           "  font-size: 9pt;"
                           "  min-height: 20px;"
                           "}"
                           "QToolButton#MultiLayerLayoutLintPill:hover {"
                           "  background-color: #FEF3C7;"
                           "  border: 1px solid #D97706;"
                           "}"
                           "QToolButton#MultiLayerLayoutLintPill::menu-button {"
                           "  border: none;"
                           "  border-left: 1px solid rgba(217, 119, 6, 80);"
                           "  width: 16px;"
                           "  border-top-right-radius: 11px;"
                           "  border-bottom-right-radius: 11px;"
                           "}"));
    connect(d_notice, &QToolButton::clicked, this, [this]() { autoAdjustNow(); });
    QMenu *menu = new QMenu(d_notice);
    connect(menu, &QMenu::aboutToShow, this, [this, menu]() {
        menu->clear();
        const int shown = qMin(6, d_report.problems.size());
        for (int i = 0; i < shown; ++i) {
            QAction *a = menu->addAction(d_report.problems.at(i).describe(true));
            a->setEnabled(false);
        }
        if (d_report.problems.size() > shown) {
            QAction *a = menu->addAction(
                    LayoutLint::tl("%1 more").arg(d_report.problems.size() - shown));
            a->setEnabled(false);
        }
        menu->addSeparator();
        QAction *overlayAct =
                menu->addAction(LayoutLint::tl("Show Problem Highlights (Red Box)"));
        overlayAct->setCheckable(true);
        overlayAct->setChecked(LayoutLint::overlayEnabled());
        connect(overlayAct, &QAction::triggered, this,
                []() { LayoutLint::setOverlayEnabled(!LayoutLint::overlayEnabled()); });
        QAction *fix = menu->addAction(LayoutLint::tl("Auto-adjust Margins"));
        fix->setObjectName(QStringLiteral("actionLayoutLintAutoAdjust"));
        connect(fix, &QAction::triggered, this, [this]() { autoAdjustNow(); });
        QAction *hide = menu->addAction(LayoutLint::tl("Hide This Notice"));
        connect(hide, &QAction::triggered, this, [this]() {
            d_dismissed_signature = d_report.signature();
            if (d_notice)
                d_notice->hide();
        });
    });
    d_notice->setMenu(menu);
    d_notice->hide();
}

void LayoutLintMonitor::updateNotice()
{
    const bool want = !d_report.isClean() && notificationsAllowed()
            && d_report.signature() != d_dismissed_signature;
    if (!want) {
        if (d_notice)
            d_notice->hide();
        if (d_report.isClean())
            d_dismissed_signature.clear();
        return;
    }
    ensureNotice();
    if (!d_notice)
        return;
    QString text = d_report.problems.first().describe(false);
    if (d_report.problems.size() > 1)
        text = LayoutLint::tl("%1 (+%2 more)").arg(text).arg(d_report.problems.size() - 1);
    d_notice->setText(text);
    QStringList tip;
    tip << LayoutLint::tl("Text extends beyond the page, is cut off or overlaps:");
    for (const LayoutLint::Problem &p : d_report.problems)
        tip << QStringLiteral("- ") + p.describe(true);
    tip << LayoutLint::tl("Click for \"Auto-adjust Margins\".");
    d_notice->setToolTip(tip.join(QLatin1Char('\n')));
    d_notice->adjustSize();
    d_notice->show();
    d_notice->raise();
    positionNotice();
}

void LayoutLintMonitor::positionNotice()
{
    MultiLayer *ml = aliveParentMultiLayer(this);
    if (!d_notice || d_notice->isHidden() || !ml || !ml->widget())
        return;
    QWidget *host = ml->widget();
    int sbRight = 0;
    if (QScrollArea *cs =
                host->findChild<QScrollArea *>(QStringLiteral("MultiLayerCanvasScroll"))) {
        if (cs->verticalScrollBar() && cs->verticalScrollBar()->isVisible())
            sbRight = cs->verticalScrollBar()->width();
    }
    d_notice->adjustSize();
    const int maxW = qMax(120, host->width() - 24 - sbRight);
    QSize sz = d_notice->sizeHint();
    sz.setWidth(qMin(sz.width(), maxW));
    d_notice->resize(sz);
    int x = host->width() - sz.width() - 10 - sbRight;
    int y = LayerButton::btnSize() + 10;
    if (QToolButton *pill = ml->canvasStatusPill()) {
        if (!pill->isHidden() && pill->parentWidget() == host) {
            x = pill->x() + pill->width() - sz.width();
            y = pill->y() + pill->height() + 4;
        }
    }
    d_notice->move(qMax(8, x), qMax(4, y));
    d_notice->raise();
}

void LayoutLintMonitor::updateOverlay()
{
    MultiLayer *ml = aliveParentMultiLayer(this);
    if (!ml || !ml->canvasWidget())
        return;
    QWidget *cv = ml->canvasWidget();
    if (!LayoutLint::overlayEnabled()) {
        if (d_overlay)
            d_overlay->hide();
        return;
    }
    if (!d_overlay && cv->parentWidget()) {
        // A sibling of the page, never a child: exports render the page and its children.
        d_overlay = new LayoutLintOverlay(cv->parentWidget());
    }
    auto *ov = static_cast<LayoutLintOverlay *>(d_overlay);
    if (!ov)
        return;
    ov->report = d_report;
    ov->setGeometry(cv->geometry());
    ov->show();
    ov->raise();
    ov->update();
}

bool LayoutLintMonitor::autoAdjustNow()
{
    MultiLayer *ml = aliveParentMultiLayer(this);
    if (!ml)
        return false;
    QString msg;
    const bool changed = LayoutLint::autoAdjustMargins(ml, &msg);
    d_timer->stop();
    runNow();
    if (!msg.isEmpty() && notificationsAllowed()) {
        if (ApplicationWindow *app = LayoutLint::appOf(ml)) {
            if (app->statusBar())
                app->statusBar()->showMessage(msg, 8000);
        }
    }
    return changed;
}

bool LayoutLintMonitor::eventFilter(QObject *watched, QEvent *event)
{
    if (MultiLayer *ml = aliveParentMultiLayer(this)) {
        const QEvent::Type t = event->type();
        if (watched == ml->canvasWidget()) {
            if (t == QEvent::Resize) {
                schedule();
                if (d_overlay && !d_overlay->isHidden())
                    d_overlay->setGeometry(ml->canvasWidget()->geometry());
            } else if (t == QEvent::Move && d_overlay && !d_overlay->isHidden()) {
                d_overlay->setGeometry(ml->canvasWidget()->geometry());
            }
        } else if (t == QEvent::Resize || t == QEvent::Move || t == QEvent::Show
                   || t == QEvent::Hide) {
            if (isNoticeShown())
                QTimer::singleShot(0, this, [this]() { positionNotice(); });
        }
    }
    return QObject::eventFilter(watched, event);
}
