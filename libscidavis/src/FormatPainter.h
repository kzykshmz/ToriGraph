/***************************************************************************
    File                 : FormatPainter.h
    Project              : ToriGraph / SciDAVis
    Description          : Format painter (Office-style "copy format and paste it by clicking")
 ***************************************************************************/
#ifndef FORMATPAINTER_H
#define FORMATPAINTER_H

#include "Graph.h"

#include <QBrush>
#include <QColor>
#include <QElapsedTimer>
#include <QFont>
#include <QObject>
#include <QPen>
#include <QPointer>
#include <QVariant>

#include <qwt_symbol.h>

//! Takes the format of one selected thing (a curve, a graph layer, or a text: legend,
//! annotation, graph title, axis title, tick numbers) and writes it onto the next thing the
//! user clicks, as one Undo step. Data values and axis ranges are never copied, and the plot
//! frame keeps its size and place.
//!
//! The mode starts from the "Format Painter" button (mini toolbar, ribbon, menus); the cursor
//! turns into a brush. One click pastes and ends the mode; pressing the button twice quickly
//! (a double-click) keeps the mode on for several clicks. Esc or the button again ends it.
class FormatPainter : public QObject
{
    Q_OBJECT

public:
    enum class Kind { None = 0, Curve, Layer, Text, Arrow, Image };

    //! The one painter of the application (a child of qApp).
    static FormatPainter *instance();
    //! What kind of format a selection gives (a layer for Page / Layer / None).
    static Kind kindOf(const Graph::GraphSelection &sel);

    //! The button: starts the mode with the format of \a sel in \a g; pressed again soon
    //! after (double-click) it keeps the mode on for several clicks; later it ends the mode.
    void toggle(Graph *g, const Graph::GraphSelection &sel);
    //! Takes the format of \a sel in \a g (without starting the mode); false if nothing fits.
    bool pickUp(Graph *g, const Graph::GraphSelection &sel);
    //! Writes the taken format onto \a sel in \a g as one Undo step; false if it does not fit
    //! (e.g. a curve format onto a text). With a layer format any click in \a g fits.
    bool applyTo(Graph *g, const Graph::GraphSelection &sel);
    //! Starts the mode with the format already taken (brush cursor, waits for a click).
    void arm(bool sticky = false);
    //! Ends the mode (Esc, the button, or after one paste).
    void cancel();

    bool isArmed() const { return d_armed; }
    bool isSticky() const { return d_sticky; }
    Kind kind() const { return d_kind; }

signals:
    void armedChanged(bool armed);
    //! A format was written onto \a g.
    void applied(Graph *g);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    explicit FormatPainter(QObject *parent);
    void finishClick(Graph *g);
    void showStatus(Graph *g, const QString &message) const;

    struct TextFormat
    {
        QString family;
        double pointSize = 0.0;
        int weight = QFont::Normal;
        bool italic = false;
        bool underline = false;
        QColor color;
    };

    struct ArrowFormat
    {
        QColor color = Qt::black;
        double widthF = 1.0;
        Qt::PenStyle style = Qt::SolidLine;
        QVector<qreal> dashPattern; //!< of a custom dash
        Qt::PenCapStyle capStyle = Qt::FlatCap;
        Qt::PenJoinStyle joinStyle = Qt::MiterJoin;
        bool startArrow = false;
        bool endArrow = true;
        int headLength = 10;
        int headAngle = 45;
        bool fillHead = true;
    };

    struct ImageFormat
    {
        QSize size;
    };
    struct CurveFormat
    {
        QPen pen;
        QwtSymbol symbol;
        bool hollow = false;
        bool hasErrorColor = false;
        QColor errorColor;
    };
    struct LayerFormat
    {
        QFont axisTitleFont[4];
        QColor axisTitleColor[4];
        QFont tickFont[4];
        QStringList tickColors;
        QList<int> majorTicksType;
        QList<int> minorTicksType;
        int majorTickLength = 6;
        int minorTickLength = 3;
        int ticksLineWidth = 0; // 0 = 枠線と同じ
        bool framed = false;
        int frameWidth = 1;
        QColor frameColor;
        int axesLineWidth = 1;
        QStringList axesColors;
        bool axisColorFixed[4] = { false, false, false, false }; //!< drawn, not in its curve's colour
        bool backbone[4] = { true, true, true, true };
        QColor canvasBackground;
        QColor background;
        bool hasLegend = false;
        QFont legendFont;
        QColor legendTextColor;
        QColor legendBackground;
        int legendFrameStyle = 0;
        double legendX = 0.0;
        double legendY = 0.0;
        bool hasLegendPos = false;
        QVariant legendAnchor;
    };

    static bool takeText(Graph *g, const Graph::GraphSelection &sel, TextFormat &out);
    static bool putText(Graph *g, const Graph::GraphSelection &sel, const TextFormat &f);
    static bool takeArrow(Graph *g, const Graph::GraphSelection &sel, ArrowFormat &out);
    static bool putArrow(Graph *g, const Graph::GraphSelection &sel, const ArrowFormat &f);
    static bool takeImage(Graph *g, const Graph::GraphSelection &sel, ImageFormat &out);
    static bool putImage(Graph *g, const Graph::GraphSelection &sel, const ImageFormat &f);
    static bool takeCurve(Graph *g, int index, CurveFormat &out);
    static bool putCurve(Graph *g, int index, const CurveFormat &f);
    static void takeLayer(Graph *g, LayerFormat &out);
    static void putLayer(Graph *g, const LayerFormat &f);
    static void putLegendPosition(Graph *g, const LayerFormat &f);

    Kind d_kind = Kind::None;
    TextFormat d_text;
    ArrowFormat d_arrow;
    ImageFormat d_image;
    CurveFormat d_curve;
    LayerFormat d_layer;
    bool d_armed = false;
    bool d_sticky = false;
    bool d_cursor_set = false;
    bool d_clicked_since_arm = false;
    QElapsedTimer d_armed_at;
    QPointer<Graph> d_press_graph;
};

#endif // FORMATPAINTER_H
