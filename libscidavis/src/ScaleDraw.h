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

#include <qwt_scale_draw.h>

//! Extension to QwtScaleDraw
class ScaleDraw : public QwtScaleDraw
{
public:
    enum TicksStyle { None = 0, Out = 1, Both = 2, In = 3 };

    ScaleDraw(const QString &s = {});
    ScaleDraw(const ScaleDraw &other, const QString &s = {});
    virtual ~ScaleDraw() {};

    QString formulaString() { return formula_string; };
    void setFormulaString(const QString &formula) { formula_string = formula; };

    double transformValue(double value) const;

    void setTickLabelTransform(double divideByFactor, const QString &prefix = QString(),
                               const QString &suffix = QString());
    double divideByFactor() const { return d_divide_factor; }
    QString prefix() const { return d_prefix; }
    QString suffix() const { return d_suffix; }

    void setAxisBreakIndicator(bool enabled, double breakValue = 0.0, double breakTo = 0.0,
                               bool logBefore = false, bool logAfter = false)
    {
        d_break_enabled = enabled;
        d_break_value = breakValue;
        d_break_to = (breakTo != 0.0 || breakValue == 0.0) ? breakTo : breakValue;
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

    QwtText label(double value) const override;

    void labelFormat(char &f, int &prec) const;
    void setLabelFormat(char f, int prec);

    int labelNumericPrecision() const { return d_prec; };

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
    void drawTick(QPainter *p, double value, int len) const;
    void drawBackbone(QPainter *p) const override;
    void drawLabel(QPainter *p, double value) const override;

private:
    QGradientStops shownColorBarStops(double pLo, double pHi) const;

    QString formula_string;
    char d_fmt;
    int d_prec;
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

    QwtText label(double value) const;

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

    QwtText label(double value) const;

private:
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
    QwtText label(double value) const;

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
    QwtText label(double value) const;

private:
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
    QwtText label(double value) const;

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
    QwtText label(double value) const;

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

#endif
