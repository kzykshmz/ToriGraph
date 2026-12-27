/***************************************************************************
    File                 : LayoutLint.h
    Project              : ToriGraph
    Description          : Checks a graph page for text that leaves the page, is cut off
                           or overlaps other text, tells the user, and adjusts the margins
 ***************************************************************************/
#ifndef TORIGRAPH_LAYOUT_LINT_H
#define TORIGRAPH_LAYOUT_LINT_H

#include <QObject>
#include <QPointer>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QVector>

class MultiLayer;
class QFont;
class QMenu;
class QSize;
class QTimer;
class QToolButton;
class QWidget;
class QwtText;

//! グラフの文字のはみ出し・見切れ・重なりの検査（GUI 改良 項目 2・8）。
//!
//! Every rectangle is in page coordinates: the pixels of the page widget
//! (MultiLayer::canvasWidget()) at the current view zoom, the frame MultiLayer::layerFrameRect()
//! uses. Report::pxPerMm converts them to millimetres of the page.
namespace LayoutLint {

enum class ElementKind { AxisTitle, TickLabel, Legend, Annotation, GraphTitle, PanelLabel };

enum class ProblemKind {
    OutsidePage, //!< leaves the page (the area printed and exported)
    Clipped, //!< cut off by the widget that draws it (axis widget, layer) inside the page
    Overlap, //!< two pieces of text overlap
    LegendOverlapsOuterText //!< a legend / annotation lies over text outside the plot frame
};

struct TextElement
{
    ElementKind kind = ElementKind::AxisTitle;
    int layer = 0; //!< 1-based layer number in the page
    int axis = -1; //!< QwtPlot axis of an axis title / tick label, else -1
    int markerId = -1; //!< marker key of a legend / annotation, else -1
    QRect rect; //!< box of the drawn text, page px
    QPolygonF turned; //!< the text itself if it is a tick label at an angle (rect is around it)
    QRect clip; //!< part of the page the widget drawing it can show (page px)
    QString text; //!< the text (shortened), for messages and logs
    bool longTitle = false; //!< axis title that runs past the ends of its axis but fits the layer
};

struct Problem
{
    ProblemKind kind = ProblemKind::OutsidePage;
    TextElement element;
    TextElement other; //!< the second element of an overlap
    QRect area; //!< the part outside / cut off / overlapping, page px
    //! Short sentence in the user interface language, e.g. "Axis title extends beyond the page".
    QString describe(bool withLayer = false) const;
    QString describeEnglish(bool withLayer = false) const;
};

struct Report
{
    QRect page; //!< printed / exported area, page px
    double pxPerMm = 0.0;
    QVector<TextElement> elements;
    QVector<Problem> problems;
    bool isClean() const { return problems.isEmpty(); }
    int count(ProblemKind kind) const;
    //! A key that changes when the set of problems changes (not when they only move).
    QString signature() const;
    //! One line per problem (English, with layer, element text and rectangles in mm) for logs.
    QStringList logLines() const;
};

//! Measures the wrapped width and height of \a text in \a font constrained to \a avail px
//! along the reading direction without clamping overflowing lines to \a avail.
QSize measureWrappedTextExtent(const QwtText &text, const QFont &font, int avail,
                               bool stripDocMargin = true);

//! The text elements actually drawn on the page (axis titles, tick labels, legends,
//! annotations, graph titles, panel labels), laid out as they are now.
QVector<TextElement> collectElements(MultiLayer *ml, QRect *pageOut = nullptr);
//! Checks every text element of the page. Cheap enough for a debounced run after each edit,
//! but not for every repaint.
Report check(MultiLayer *ml);
//! True when the two elements of \a p sit on a layer and on the parent it is linked to
//! (Graph::linkedParentLayer), i.e. on axes drawn around the same frame.
bool isLinkedLayerPair(MultiLayer *ml, const Problem &p);

QString elementName(ElementKind kind);
QString elementNameEnglish(ElementKind kind);
//! Stable id for logs and scripts: "outside_page", "clipped", "overlap", "legend_overlap".
QString problemId(ProblemKind kind);
QString elementId(ElementKind kind);

//! Moves (and, only if it cannot fit otherwise, shrinks) the plot frames so that the text of
//! every panel lies inside the page and the panels' text does not overlap. A fixed frame size
//! (MultiLayer::hasFixedFrameSize) is kept when moving is enough; when the frames have to
//! shrink, the fixed size becomes the new one. One Undo step. Returns true if the layout
//! changed; \a message gets a sentence for the status bar.
bool autoAdjustMargins(MultiLayer *ml, QString *message = nullptr);

//! Developer aid: red boxes over the problems on every graph page. Starts on when the
//! environment variable TORIGRAPH_LAYOUT_LINT_OVERLAY is set to 1.
bool overlayEnabled();
void setOverlayEnabled(bool on);
//! Adds the "Developer" submenu (created once, object name "DeveloperMenu") with the overlay
//! toggle to \a helpMenu.
void addDeveloperMenuActions(QMenu *helpMenu, QObject *owner);
//! Sets the "Developer" title and the overlay toggle text of \a helpMenu again in the current
//! UI language (ApplicationWindow::insertTranslatedStrings after a language switch).
void retranslateDeveloperMenuActions(QMenu *helpMenu);

} // namespace LayoutLint

//! Runs the check a moment after the layout of one graph page changed (debounced), shows a
//! quiet notice next to the status pill when text leaves the page or overlaps, and offers
//! "Auto-adjust Margins". Never notifies in a non-interactive context (tests, scripts).
class LayoutLintMonitor : public QObject
{
    Q_OBJECT

public:
    explicit LayoutLintMonitor(MultiLayer *ml);
    ~LayoutLintMonitor() override;

    //! The monitor of \a ml, created on first use.
    static LayoutLintMonitor *attach(MultiLayer *ml);
    static LayoutLintMonitor *find(const MultiLayer *ml);
    static int debounceMs() { return 600; }

    //! Restarts the debounce timer (ignored while scripts or tests drive the application).
    void schedule();
    bool isScheduled() const;
    //! Checks now and updates the notice / overlay.
    void runNow();
    const LayoutLint::Report &lastReport() const { return d_report; }
    int checksRun() const { return d_checks; }
    QToolButton *noticeButton() const { return d_notice; }
    bool isNoticeShown() const;
    QWidget *overlayWidget() const { return d_overlay; }
    //! The notice's "Auto-adjust Margins" action.
    bool autoAdjustNow();
    void updateOverlay();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    bool notificationsAllowed() const;
    void updateNotice();
    void positionNotice();
    void ensureNotice();

    QPointer<MultiLayer> d_ml;
    QTimer *d_timer = nullptr;
    QToolButton *d_notice = nullptr;
    QWidget *d_overlay = nullptr;
    LayoutLint::Report d_report;
    QString d_dismissed_signature;
    bool d_running = false;
    int d_checks = 0;
};

#endif // TORIGRAPH_LAYOUT_LINT_H
