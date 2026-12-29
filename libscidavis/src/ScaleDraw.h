/***************************************************************************
    File                 : ScaleDraw.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Extension to QwtScaleDraw

 ***************************************************************************/

/***************************************************************************
 *                                                                         *
 *  This program is free software; you can redistribute it and/or modify   *
 *  it under the terms of the GNU General Public License as published by   *
 *  the Free Software Foundation; either version 2 of the License, or      *
 *  (at your option) any later version.                                    *
 *                                                                         *
 *  This program is distributed in the hope that it will be useful,        *
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of         *
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the          *
 *  GNU General Public License for more details.                           *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, write to the Free Software           *
 *   Foundation, Inc., 51 Franklin Street, Fifth Floor,                    *
 *   Boston, MA  02110-1301  USA                                           *
 *                                                                         *
 ***************************************************************************/
#ifndef SCALES_H
#define SCALES_H

#include <QDateTime>
#include <QFont>
#include <QLinearGradient>
#include <QStringList>
#include <QLocale>
#include <QMap>
#include <QVector>

#include <qwt_scale_draw.h>

class QwtPlot;

//! Extension to QwtScaleDraw
class ScaleDraw : public QwtScaleDraw
{
public:
    enum TicksStyle { None = 0, Out = 1, Both = 2, In = 3 };

    ScaleDraw(const QString &s = {});
    ScaleDraw(const ScaleDraw &other, const QString &s = {});
    virtual ~ScaleDraw() {};

    QString formulaString() { return formula_string; };
    void setFormulaString(const QString &formula)
    {
        formula_string = formula;
        forgetTexts();
        d_choice_made = false;
    };

    double transformValue(double value) const;

    void setTickLabelTransform(double divideByFactor, const QString &prefix = QString(),
                               const QString &suffix = QString());
    double divideByFactor() const { return d_divide_factor; }
    QString prefix() const { return d_prefix; }
    QString suffix() const { return d_suffix; }

    void setAxisBreakIndicator(bool enabled, double breakValue = 0.0, double breakTo = 0.0,
                               bool logBefore = false, bool logAfter = false)
    {
        const double to = (breakTo != 0.0 || breakValue == 0.0) ? breakTo : breakValue;
        if (enabled == d_break_enabled && breakValue == d_break_value && to == d_break_to
            && (enabled && logBefore) == d_break_log_before
            && (enabled && logAfter) == d_break_log_after)
            return; // the measured labels stay
        d_break_enabled = enabled;
        d_break_value = breakValue;
        d_break_to = to;
        d_break_log_before = enabled && logBefore;
        d_break_log_after = enabled && logAfter;
        invalidateCache();
    }
    bool hasAxisBreakIndicator() const { return d_break_enabled; }
    double axisBreakValue() const { return d_break_value; }

    void setColorBarBorder(bool enabled, int widthPx = 0, int penWidth = 1)
    {
        d_colorbar_border = enabled;
        d_colorbar_width = qMax(0, widthPx);
        d_colorbar_pen_width = qMax(1, penWidth);
        if (!enabled)
            d_colorbar_stops.clear();
        invalidateCache();
    }
    //! \a lo and \a hi are the axis values of the first and the last colour; \a log10 tells that
    //! the colours between them follow the logarithm of the value.
    void setColorBarGradient(const QGradientStops &stops, double lo, double hi, bool log10)
    {
        d_colorbar_stops = stops;
        d_colorbar_lo = lo;
        d_colorbar_hi = hi;
        d_colorbar_log = log10;
        invalidateCache();
    }
    bool hasColorBarBorder() const { return d_colorbar_border; }
    int colorBarBorderWidth() const { return d_colorbar_width; }
    int colorBarBorderPenWidth() const { return d_colorbar_pen_width; }

    int extent(const QPen &pen, const QFont &font) const override;

    void setAxisFontHint(const QFont &font);
    QFont axisFontHint() const;
    void syncLayoutMetrics(int axisLengthPx, const QFont &font);

    //! The label drawn at a major tick. Where the labels would overlap, an even part of them is
    //! left out (empty text) after a date format has been shortened.
    QwtText label(double value) const override;
    //! The text of the label at \a value, also when label() leaves it out.
    virtual QwtText tickText(double value) const;
    //! The text of \a value in the full format, see axisValueText().
    QString valueText(double value) const;
    //! Whether all labels have room on an axis of \a lengthPx pixels when turned by \a rotation.
    bool tickLabelsFit(double rotation, const QFont &font, double lengthPx) const;
    //! Forgets the labels: call it after anything they depend on has changed.
    void invalidateCache()
    {
        forgetTexts();
        d_choice_made = false;
        QwtScaleDraw::invalidateCache();
    }

    void labelFormat(char &f, int &prec) const;
    void setLabelFormat(char f, int prec);

    int labelNumericPrecision() const { return shownDigits(); };
    //! Digits after the point chosen by the program, not by the user ('f' and 'e' only): at least
    //! \a least, more where the major ticks need them. A negative number makes the present digits
    //! the user's; so does setLabelFormat().
    void setAutoDigits(int least);
    //! The least number given to setAutoDigits(); -1 if the digits are the user's.
    int autoDigits() const { return d_auto_digits ? d_prec : -1; }
    //! Digits after the point with which the major ticks of \a div are exact in format 'f' or 'e'.
    int digitsForTicks(const QwtScaleDiv &div, char format) const;

    int majorTicksStyle() const { return d_majTicks; };
    void setMajorTicksStyle(TicksStyle type) { d_majTicks = type; };

    int minorTicksStyle() const { return d_minTicks; };
    void setMinorTicksStyle(TicksStyle type) { d_minTicks = type; };

    //! 外向き目盛り線のペン幅を、軸ウィジェットのペン幅 (= 枠線の太さ) に掛ける倍率。
    //! Plot::syncTickPenWidths() が「目盛線の太さ / 枠線の太さ」を入れる。印刷時に
    //! 軸ペンが拡大されても比が保たれるよう、絶対値ではなく倍率で持つ。
    void setTickPenScale(double scale) { d_tick_pen_scale = scale > 0.0 ? scale : 1.0; }
    double tickPenScale() const { return d_tick_pen_scale; }

protected:
    //! The decimals of the numbers written as m x 10^n: those of the label format, more if
    //! neighbouring major ticks would share a number.
    int superscriptDigits() const;
    //! The precision of the label format, or the digits found for the present ticks.
    int shownDigits() const;
    void drawTick(QPainter *p, double value, int len) const;
    void drawBackbone(QPainter *p) const override;
    void drawLabel(QPainter *p, double value) const override;

    //! For date and time labels: \a format without the milliseconds and seconds that are zero
    //! in all \a times.
    static QString shortTimeFormat(const QString &format, const QVector<QTime> &times);
    //! The short format of the labels at \a ticks; empty when there is none.
    virtual QString shortFormat(const QVector<double> &ticks) const
    {
        Q_UNUSED(ticks);
        return QString();
    }
    QString shownFormat(const QString &format) const
    {
        return d_short_format.isEmpty() ? format : d_short_format;
    }

private:
    struct TickLabel
    {
        double value;
        double px; //!< from the start of the axis
        QSizeF size;
    };
    //! What the texts of the numbers need to know about all major ticks, for one scale division.
    struct MajorTicks
    {
        bool valid = false;
        QwtValueList source;
        double lower = 0.0;
        double upper = 0.0;
        QVector<double> values; //!< transformed and sorted; empty for fewer than two ticks
        double minGap = 0.0;    //!< smallest distance between two of them (0 = unknown)
        int decimals = -1;      //!< with which all of them are exact; -1 = none
        int mantissaDigits = -1; //!< see superscriptDigits(); -1 = not counted yet
        int autoDigits = -1;     //!< see shownDigits(); -1 = not counted yet
    };

    QGradientStops shownColorBarStops(double pLo, double pHi) const;
    struct AllLabelsExtent
    {
        bool valid = false;
        QwtValueList ticks;
        QVector<double> key;
        QFont font;
        QString shortFormat;
        int extent = 0;
    };
    const MajorTicks &majorTicks() const;
    void forgetTexts()
    {
        d_major.valid = false;
        d_all_labels.valid = false;
    }
    int extentOfAllLabels(const QPen &pen, const QFont &font) const;
    //! The major ticks in the order of their values, not measured yet.
    QVector<TickLabel> tickLabels(double lengthPx) const;
    //! Sets the size of \a label. Returns false if the tick has no text.
    bool measure(TickLabel &label, const QFont &font) const;
    bool labelsFit(const TickLabel &a, const TickLabel &b, double rotation, double minGap) const;
    void chooseLabels() const;

    QString formula_string;
    char d_fmt;
    int d_prec;
    bool d_auto_digits = false; //!< see setAutoDigits()
    int d_minTicks, d_majTicks;
    double d_divide_factor;
    QString d_prefix;
    QString d_suffix;
    bool d_break_enabled = false;
    double d_break_value = 0.0;
    double d_break_to = 0.0;
    bool d_break_log_before = false;
    bool d_break_log_after = false;
    bool d_colorbar_border = false;
    int d_colorbar_width = 0;
    int d_colorbar_pen_width = 1;
    double d_tick_pen_scale = 1.0;
    QGradientStops d_colorbar_stops;
    double d_colorbar_lo = 0.0;
    double d_colorbar_hi = 0.0;
    bool d_colorbar_log = false;
    mutable QFont d_axis_font;
    mutable bool d_has_axis_font = false;
    mutable int d_cached_layout_len = -1;
    double d_cached_rotation = 0.0;
    mutable MajorTicks d_major;
    mutable AllLabelsExtent d_all_labels;
    // Which labels are left out, for the ticks, the length, the turn and the font below.
    mutable bool d_choice_made = false;
    mutable double d_choice_key[8] = {};
    mutable QFont d_choice_font;
    mutable QVector<double> d_left_out; //!< sorted
    mutable QString d_short_format;
    mutable bool d_show_all = false; //!< while the room beside the axis is measured
};

class QwtTextScaleDraw : public ScaleDraw
{
public:
    QwtTextScaleDraw(const QMap<int, QString> &list);
    QwtTextScaleDraw(const ScaleDraw &other, const QMap<int, QString> &list)
        : ScaleDraw(other), labels(list)
    {
    }
    ~QwtTextScaleDraw() {};

    QwtText tickText(double value) const override;

    QStringList labelsList() const { return QStringList(labels.values()); }
    QMap<int, QString> labelsMap() const { return labels; }
    void setLabelsMap(const QMap<int, QString> &list)
    {
        labels = list;
        invalidateCache();
    }

private:
    QMap<int, QString> labels;
};

class TimeScaleDraw : public ScaleDraw
{
public:
    TimeScaleDraw(const QTime &t, const QString &format);
    TimeScaleDraw(const ScaleDraw &other, const QTime &t, const QString &format)
        : ScaleDraw(other), t_origin(t), t_format(format)
    {
    }
    ~TimeScaleDraw() {};

    QString origin();
    QString timeFormat() { return t_format; };

    QwtText tickText(double value) const override;

protected:
    QString shortFormat(const QVector<double> &ticks) const override;

private:
    QTime timeAt(double value) const;

    QTime t_origin;
    QString t_format;
};

class DateScaleDraw : public ScaleDraw
{
public:
    DateScaleDraw(const QDate &t, const QString &format);
    DateScaleDraw(const ScaleDraw &other, const QDate &t, const QString &format)
        : ScaleDraw(other), t_origin(t), t_format(format)
    {
    }
    ~DateScaleDraw() {};

    QString origin();

    QString format() { return t_format; };
    QwtText tickText(double value) const override;

private:
    QDate t_origin;
    QString t_format;
};

class DateTimeScaleDraw : public ScaleDraw
{
public:
    DateTimeScaleDraw(const QDateTime &origin, const QString &format);
    DateTimeScaleDraw(const ScaleDraw &other, const QDateTime &origin, const QString &format)
        : ScaleDraw(other), d_origin(origin), d_format(format)
    {
    }
    ~DateTimeScaleDraw() {};

    QString origin();

    QString format() { return d_format; };
    QwtText tickText(double value) const override;

protected:
    QString shortFormat(const QVector<double> &ticks) const override;

private:
    QDateTime dateTimeAt(double value) const;

    QDateTime d_origin;
    QString d_format;
};

class WeekDayScaleDraw : public ScaleDraw
{
public:
    enum NameFormat { ShortName, LongName, Initial };

    WeekDayScaleDraw(NameFormat format = ShortName);
    WeekDayScaleDraw(const ScaleDraw &other, NameFormat format = ShortName)
        : ScaleDraw(other), d_format(format)
    {
    }
    ~WeekDayScaleDraw() {};

    NameFormat format() { return d_format; };
    QwtText tickText(double value) const override;

private:
    NameFormat d_format;
};

class MonthScaleDraw : public ScaleDraw
{
public:
    enum NameFormat { ShortName, LongName, Initial };

    MonthScaleDraw(NameFormat format = ShortName);
    MonthScaleDraw(const ScaleDraw &other, NameFormat format = ShortName)
        : ScaleDraw(other), d_format(format)
    {
    }
    ~MonthScaleDraw() {};

    NameFormat format() { return d_format; };
    QwtText tickText(double value) const override;

private:
    NameFormat d_format;
};

class QwtSupersciptsScaleDraw : public ScaleDraw
{
public:
    QwtSupersciptsScaleDraw(const QString &s = {});
    QwtSupersciptsScaleDraw(const ScaleDraw &other, const QString &s = {}) : ScaleDraw(other)
    {
        setFormulaString(s);
    }
    ~QwtSupersciptsScaleDraw() {};

    QwtText label(double value) const;
};

//! Free space in pixels between two tick labels whose ticks are `distPx` apart; negative when they
//! overlap. Slanted labels run side by side: they touch only if they are closer than their height
//! measured across the text and closer than their width measured along it.
double tickLabelGapPx(double distPx, const QSizeF &a, const QSizeF &b, double rotationDeg,
                      bool horizontalAxis);

//! The text of \a value on an axis as if there were room for every label: never left out or
//! shortened. For trackers, and to measure whether an axis has too many ticks.
QString axisValueText(const QwtScaleDraw *axis, double value);

//! \a value of an axis for a readout: a date or time in the format of the axis, a number with
//! enough digits (at least \a minDigits) to tell apart two places on the visible part of the axis.
QString axisReadoutText(const QwtPlot *plot, int axis, double value, int minDigits = 6);
//! The distance between two values of an axis; with its unit (days or ms) on a date or time axis.
QString axisReadoutSpan(const QwtPlot *plot, int axis, double span);

#endif
