/***************************************************************************
    File                 : CanvasInlineTextEditor.h
    Project              : ToriGraph
    Description          : Frameless inline rich-text popup editor for titles,
                           legend items, and text annotations on 2D graphs
 ***************************************************************************/
#ifndef CANVAS_INLINE_TEXT_EDITOR_H
#define CANVAS_INLINE_TEXT_EDITOR_H

#include <QFrame>
#include <QMap>
#include <QPointer>
#include <QRect>
#include <QString>

class Graph;
class MultiLayer;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QToolButton;

class CanvasInlineTextEditor : public QFrame
{
    Q_OBJECT

public:
    enum class TargetKind {
        AxisTitle,
        PlotTitle,
        LegendItem,
        TextAnnotation
    };

    static CanvasInlineTextEditor *openForAxisTitle(Graph *graph, int qwtAxisId,
                                                    const QRect &anchorGlobalRect);
    static CanvasInlineTextEditor *openForPlotTitle(Graph *graph, const QRect &anchorGlobalRect);
    static CanvasInlineTextEditor *openForLegendOrText(Graph *graph, long markerKey,
                                                       int legendLineIndex,
                                                       const QRect &anchorGlobalRect);

    static void cancelActiveForMultiLayer(MultiLayer *ml);
    static void cancelActiveForGraph(Graph *g);
    //! Closes the editor of a graph that is being deleted without touching the graph.
    static void discardActiveForGraph(Graph *g);
    //! The editor that is open now, or nullptr.
    static CanvasInlineTextEditor *activeEditor();

    //! Marks the edited text annotation as just placed on the canvas. Confirming a change
    //! pushes one Undo step "Add Text Annotation" from  beforeSnapshot (the page before the
    //! text was placed); Esc, or closing without a change, removes the text again.
    void setNewTextAnnotation(const QString &beforeSnapshot);
    //! Shows which format button to press next (opened from the mini toolbar's x2 / x^2):
    //! the button is emphasised and the hint asks for the characters to format.
    void emphasizeFormatButton(const QString &openTag);

    static QString normalizeOriginRichText(const QString &input);
    //! Converts stored HTML tags (<sup>, <sub>, <i>, <b>, <u>, <font>) back into Origin
    //! escape notation (\+(), \-(), \i(), \b(), \u(), \f:font(), \c()()) for re-editing.
    static QString htmlToOriginRichText(const QString &html);
    //! What a typed legend / title / note text is stored as when it is confirmed: Origin's
    //! \i( ) forms and the shorthand "m^2", "T_m" become tags, as they do in axis titles.
    static QString normalizeTypedRichText(const QString &input);
    //! B / I / x2 / x^2 buttons: wraps the selection in the tags, or takes them away when the
    //! selection (or the empty cursor spot) is already inside that pair. The change goes
    //! through the field's own undo, so Ctrl+Z in the field takes it back.
    static void toggleTagInField(QLineEdit *le, const QString &openTag, const QString &closeTag);
    static void toggleTagInField(QPlainTextEdit *te, const QString &openTag,
                                 const QString &closeTag);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    explicit CanvasInlineTextEditor(Graph *graph, TargetKind kind, QWidget *parent = nullptr);

    void buildUi(bool multiLine, const QString &initialText);
    void popupNearRect(const QRect &anchorGlobalRect);

    QString currentEditorText() const;
    void wrapSelection(const QString &openTag, const QString &closeTag);
    void insertSnippet(const QString &snippet);
    void updateRichPreview();

    void commitIfNeeded();
    void cancelAndClose();
    void removeNewTextAnnotation();
    QString keyHintText() const;
    void openLegacyDetailsDialog();

    static QPointer<CanvasInlineTextEditor> s_active;

    QPointer<Graph> d_graph;
    TargetKind d_kind;
    int d_qwt_axis = -1;
    long d_marker_key = -1;
    int d_legend_line_index = -1;

    QString d_initial_clean_text;
    QString d_initial_stored_text;
    QString d_preserved_prefix;
    QString d_original_placeholder_tail;
    bool d_had_placeholder = false;

    QLineEdit *d_line_edit = nullptr;
    QPlainTextEdit *d_text_edit = nullptr;
    QLabel *d_preview_label = nullptr;
    QLabel *d_key_hint = nullptr;
    QLabel *d_markup_hint = nullptr;
    QMap<QString, QToolButton *> d_format_buttons;

    bool d_new_text = false;
    bool d_keep_new_text = false;
    QString d_new_text_before;

    bool d_finished = false;
};

#endif // CANVAS_INLINE_TEXT_EDITOR_H
