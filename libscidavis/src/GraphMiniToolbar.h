/***************************************************************************
    File                 : GraphMiniToolbar.h
    Project              : ToriGraph / SciDAVis
    Description          : OriginPro-style slimmed zero-flash floating mini-toolbar
 ***************************************************************************/
#ifndef GRAPHMINITOOLBAR_H
#define GRAPHMINITOOLBAR_H

#include <QFrame>
#include <QKeySequence>
#include <QMap>
#include <QPoint>
#include <QPointer>

class QAction;
class QCoreApplication;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QMenu;
class QVBoxLayout;
class QTimer;
class QToolButton;
class Graph;
class Legend;

class GraphMiniToolbar : public QFrame
{
    Q_OBJECT

public:
    enum TargetType {
        TargetCanvas = 0,
        TargetAxis = 1,
        TargetCurve = 2,
        TargetLegend = 3,
        TargetAxisTitle = 4,
        TargetGraphTitle = 5,
        TargetArrow = 6,
        TargetReferenceLine = 7
    };

    explicit GraphMiniToolbar(QWidget *parent = nullptr);
    ~GraphMiniToolbar() override;

    static GraphMiniToolbar *instance();
    static void setMiniToolbarEnabled(bool enabled);
    static bool isMiniToolbarEnabled();
    // Applies or removes <sub>/<sup> markup on the label part of every legend line
    // (after the \c{n} / \l(n) symbol tokens). Public for the regression tests.
    static QString toggleMarkupPerLine(const QString &text, const QString &openTag,
                                       const QString &closeTag);

    TargetType currentTarget() const { return d_target; }
    Graph *currentGraph() const;
    int currentCurveIndex() const { return d_curve_index; }

    void popupForCanvas(Graph *g, const QPoint &globalPos);
    void popupForAxis(Graph *g, int qwtAxisId, const QPoint &globalPos,
                      bool emphasizeTickText = false);
    void popupForCurve(Graph *g, int curveIndex, const QPoint &globalPos, int pointIndex = -1);
    void popupForLegend(Graph *g, Legend *legend, const QPoint &globalPos,
                        int legendLineIndex = -1);
    //! Text toolbar for an axis title (size, colour, sub/superscript, edit).
    void popupForAxisTitle(Graph *g, int qwtAxisId, const QPoint &globalPos);
    //! Text toolbar for the graph title.
    void popupForGraphTitle(Graph *g, const QPoint &globalPos);
    void popupForArrow(Graph *g, long arrowKey, const QPoint &globalPos);
    void popupForReferenceLine(Graph *g, int refLineIndex, const QPoint &globalPos);
    int currentAxisId() const { return d_axis_id; }
    bool isEmphasizingTickText() const { return d_emphasize_tick_text; }
    int currentLegendLineIndex() const { return d_legend_line_index; }
    //! Whether the axis text size controls change all four axes: follows the Inspector's
    //! "All 4 axes" check box (on by default, also when the Inspector is not built yet).
    bool axisFontAppliesToAllAxes() const;
    void showForLegend(Graph *g, Legend *legend, const QPoint &globalPos)
    {
        popupForLegend(g, legend, globalPos);
    }

    void cancelScheduledAndHide();
    void retranslateUi();

    //! H5: key that moves the keyboard focus from the canvas into the visible mini toolbar.
    //! The bar does not take focus on its own (it must not steal typing from the canvas).
    static QKeySequence keyboardFocusShortcut();
    //! H5: makes the visible bar focusable and focuses its first button (Tab moves on)
    bool enterKeyboardFocus();
    //! H5: Esc - hides the bar and gives the focus back to the canvas
    void leaveKeyboardFocus(bool returnFocus = true);
    bool isKeyboardFocusMode() const { return d_keyboard_mode; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void changeEvent(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private slots:
    void onPopupTimerTimeout();

    // Curve actions
    void onCurvePickColor();
    void onCurvePickSymbolShape();
    void onCurvePickLineWidth();
    void onCurvePickLineStyle();
    void onCurveLineWidthDec();
    void onCurveLineWidthInc();
    void onCurvePickSymbolSize();
    void onCurveSymbolSizeDec();
    void onCurveSymbolSizeInc();
    void onCurveStyleLine();
    void onCurveStyleScatter();
    void onCurveStyleLineSymbol();
    void onCurveToggleHollowSymbol();
    void onCurveToggleRightY();
    void onCurveMatchRightYColor();
    void onCurveToggleErrorBars();
    void onCurveErrorBarFormat();
    void onCurveClearMask();

    // Axis actions
    void onAxisAutoRange();
    void onAxisToggleLog();
    void onAxisToggleReverse();
    void onAxisToggleTicksInOut();
    void onAxisToggleOppositeLine();
    void onAxisToggleZeroYLine();
    void onAxisToggleZeroXLine();
    void onAxisAddMeanLine();
    void onAxisAddRefLineDialog();
    void onAxisToggleGrid();
    void onAxisOpenBreakDialog();
    // Tick numbers (目盛り数字) and axis titles (軸タイトル) have their own size controls.
    void onAxisFontDec();
    void onAxisFontInc();
    void onAxisPickFontSize();
    void onAxisTitleFontDec();
    void onAxisTitleFontInc();
    void onAxisPickTitleFontSize();
    void onAxisPickTextColor();
    void onAxisPickFontFamily();
    void onAxisToggleTickBold();
    void onAxisToggleTickItalic();
    void onAxisInlineScaleCommit();

    // Curve stepping (overlapping curves): same as the [ and ] keys
    void onCurvePrev();
    void onCurveNext();

    // Axis title / graph title text actions
    void onTitlePickTextColor();
    void onTitleFontDec();
    void onTitleFontInc();
    void onTitlePickFontSize();
    void onTitlePickFontFamily();
    void onTitleToggleBold();
    void onTitleToggleItalic();
    void onTitleInsertGreek();
    void onTitleInlineTextCommit();
    void onTitleSubscript();
    void onTitleSuperscript();
    void onTitleEditInline();

    // Layer / Canvas actions
    void onCanvasToggleBoxFrame();
    void onCanvasSetBoxInward();
    void onCanvasSetOpenL();
    void onCanvasToggleMajorGrid();
    void onCanvasRescaleAll();
    void onCanvasAspectSquare();
    void onCanvasFitPageToLayers();
    void onCanvasAddCurves();
    void onCanvasNewLegend();
    void onCanvasAddText();
    void onFrameLineWidthDec();
    void onFrameLineWidthInc();
    void onFramePickLineWidth();

    // Legend / Text annotation actions
    void onLegendAutoPlace();
    void onLegendPickTextColor();
    void onLegendPickFontFamily();
    void onLegendToggleBold();
    void onLegendToggleItalic();
    void onLegendInsertGreek();
    void onLegendPickEditRow();
    void onLegendInlineTextCommit();
    void onLegendToggleFrame();
    void onLegendToggleTransparent();
    void onLegendToggleSubscript();
    void onLegendToggleSuperscript();
    void onLegendEditInline();
    void onLegendFontDec();
    void onLegendFontInc();
    void onLegendPickFontSize();
    void onLegendReconstruct();
    void onLegendCycleColumns();

    // Curve selected-point actions
    void onCurveOpenPointTable();
    void onCurveToggleMaskPoint();

    // Arrow marker actions
    void onArrowPickColor();
    void onArrowPickWidth();
    void onArrowPickLineStyle();
    void onArrowToggleStartHead();
    void onArrowToggleEndHead();
    void onArrowDelete();

    // Reference line actions
    void onRefLineToggleOrientation();
    void onRefLineEditValue();
    void onRefLinePickColor();
    void onRefLinePickLineStyle();
    void onRefLineDelete();

    // Common full-settings action
    void onOpenDetails();
    // Item 7: Format Painter (copy this object's format, click the target to paste it)
    void onFormatPainter();

private:
    struct SavedSymbolState {
        int style = 0;
        int size = 7;
        double penWidth = 1.0;
        bool hollowWhite = false;
        bool noFill = false;
    };

    void applyThemeStyle();
    void clearButtons();
    void clearPrimaryRow();
    void updateHeaderBadge();
    void updateRowEmphasis();
    void enableInlineLineEditFocus(QLineEdit *ed);
    void activateFocusForWidget(QWidget *target);
    bool flushDirtyInlineEdits();
    bool tryCommitAxisInlineScale();
    int resolveScaleTargetAxis(const Graph *g, int axisId) const;
    QString pickFontFamilyMenu(QWidget *anchorWidget, const QString &currentFamily);
    QString pickGreekSymbolMenu(QWidget *anchorWidget);
    void applyAxisFontStyle(bool toggleBold, bool toggleItalic, const QString &family);
    void applyTitleFontStyle(bool toggleBold, bool toggleItalic, const QString &family);
    void applyLegendFontStyle(bool toggleBold, bool toggleItalic, const QString &family);
    int resolvedLegendEditLineIndex() const;
    //! A bar wider than the graph window (a graph tiled beside a worksheet) is laid out in rows,
    //! split at its separators, so that it does not spread over the neighbouring window.
    void wrapRowsToFit();
    //! One pass of wrapRowsToFit(): rows no wider than \a limit; returns the number of rows.
    int wrapRowsWithin(int limit);
    int wrapBandLayoutWithin(QHBoxLayout *mainRow, QList<QHBoxLayout *> &extraRows,
                             int insertIndexInRowsLayout, int limit);
    int wrapWidthLimit() const;
    void rebuildCurrentButtons();
    QToolButton *addActionBtn(const QString &text, const QString &tooltip, const char *slotName,
                              bool checkable = false, bool checked = false,
                              const QString &semanticIconId = QString());
    QToolButton *addRowBtn(QHBoxLayout *row, const QString &text, const QString &tooltip,
                           const char *slotName, bool checkable = false, bool checked = false,
                           const QString &semanticIconId = QString());
    void addSeparatorLine();
    void addSeparatorLineTo(QHBoxLayout *row);
    void foldSecondaryActions(int first, int last);
    void ensureEventFilterInstalled();
    void schedulePopup(const QPoint &globalPos);
    void showNearGlobalPos(const QPoint &globalPos);
    //! Global rect of the picked text (axis title, graph title, legend) the bar must not cover;
    //! invalid for other targets.
    QRect targetAvoidRectGlobal() const;
    QRect computeAvailableBounds(const QPoint &anchorGlobal) const;
    QPoint computeBarPosition(const QPoint &anchorGlobal, const QRect &avail) const;
    void reclampToAvailableBounds();
    QAction *execNonOverlappingMenu(QMenu &menu, QWidget *anchorWidget = nullptr);
    bool isLegendValid() const;
    void applyCurveLineSymbolMode(int mode);
    enum class FontPart { AxisTicks, AxisTitle, Legend, GraphTitle };
    //! Opens the inline editor for the legend / text / title under the bar; with a tag the
    //! matching format button is emphasised (x2 / x^2 act on the characters chosen there).
    void openInlineEditorForTarget(const QString &emphasizeTag);
    //! Sets (absolutePt > 0) or steps the size of one kind of axis text, on this axis or on all
    //! four axes, keeping the plot frame where it is.
    void applyAxisFontSize(bool title, double deltaPt, double absolutePt = -1.0);
    void applyGraphTitleFontSize(double deltaPt, double absolutePt = -1.0);
    void adjustLegendFont(int deltaPt);
    void pickFontSize(FontPart part);
    double currentFontPt(FontPart part) const;
    void stepCurve(int step);
    QColor pickColorWithPalettePopup(QWidget *anchorWidget, const QColor &initial,
                                     const QString &dialogTitle);
    void shutdownForQuit();
    QString beginGraphUndo() const;
    void commitGraphUndo(const QString &label, const QString &beforeSnapshot, int mergeId = -1);

    static bool s_enabled;
    static QPointer<GraphMiniToolbar> s_instance;
    static QPointer<QCoreApplication> s_bound_app;
    static bool s_shutting_down;

    QLabel *d_header_badge_lbl = nullptr;
    QHBoxLayout *d_primary_row_layout = nullptr;
    QList<QHBoxLayout *> d_primary_extra_rows;
    QHBoxLayout *d_layout;
    //! The rows: header badge, d_primary_row_layout (+ primary extras), then d_layout (+ extras).
    QVBoxLayout *d_rows_layout = nullptr;
    QList<QHBoxLayout *> d_extra_rows;
    int d_emphasized_band = 0; //!< 0 = none, 1 = primary band, 2 = secondary band
    QTimer *d_popup_timer;
    QTimer *d_activation_timer = nullptr; //!< ends d_activating
    QTimer *d_background_timer = nullptr; //!< hides the bar when the application stays inactive
    TargetType d_target;
    QPointer<Graph> d_graph;
    int d_axis_id;
    bool d_emphasize_tick_text = false;
    int d_curve_index;
    int d_curve_point_index = -1;
    Legend *d_legend;
    int d_legend_line_index = -1;
    QString d_legend_inline_prefix;
    bool d_legend_inline_multiline = false;
    long d_arrow_key = -1;
    int d_ref_line_index = -1;
    QPointer<QLineEdit> d_axis_min_edit;
    QPointer<QLineEdit> d_axis_max_edit;
    QPointer<QLineEdit> d_axis_step_edit;
    QPointer<QLineEdit> d_title_inline_edit;
    QPointer<QLineEdit> d_legend_inline_edit;
    bool d_committing_inline = false;
    QPoint d_scheduled_global_pos;
    QPoint d_last_anchor_global;
    QPoint d_press_origin_global;
    bool d_popup_pending;
    bool d_filter_installed;
    bool d_in_modal_dialog;
    QMap<long, SavedSymbolState> d_saved_symbol_states;
    QPointer<QWidget> d_return_focus;
    bool d_keyboard_mode = false;
    bool d_changing_flags = false;
    bool d_activating = false; //!< activation moving from the main window to the bar
    void setAcceptsFocus(bool accept);
};

#endif // GRAPHMINITOOLBAR_H
