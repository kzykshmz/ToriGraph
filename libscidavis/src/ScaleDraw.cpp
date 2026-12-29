/***************************************************************************
    File                 : ScaleDraw.cpp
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
#include "ScaleDraw.h"
#include "Plot.h"
#include "MyParser.h"
#include "core/datatypes/NumericDateTimeBaseFilter.h"

#include <QApplication>
#include <QDateTime>
#include <QFontMetricsF>
#include <QLocale>
#include <QMessageBox>
#include <QPainter>
#include <QPair>
#include <QRegularExpression>
#include <QSet>
#include <QTextDocument>
#include <QVector>
#include <algorithm>
#include <cmath>
#include <limits>
#include <typeinfo>

#include <qwt_layout_metrics.h>
#include <qwt_painter.h>
#include <qwt_plot.h>
#include <qwt_scale_map.h>
#include <qwt_text.h>

namespace {

void stripNegativeZeroString(QString &s)
{
    if (!s.startsWith(QLatin1Char('-')))
        return;
    for (int i = 1; i < s.size(); ++i) {
        const QChar ch = s.at(i);
        if (ch == QLatin1Char('e') || ch == QLatin1Char('E'))
            break;
        if (ch != QLatin1Char('0') && ch != QLatin1Char('.'))
            return;
    }
    s.remove(0, 1);
}

//! \a minDigits: at least so many decimals of the mantissa, see ScaleDraw::superscriptDigits().
QwtText formatSuperscriptScientificLabel(double transformed, char fmt, int prec,
                                         const QString &prefix, const QString &suffix,
                                         int minDigits = 0)
{
    if (!std::isfinite(transformed))
        return QwtText();
    if (transformed == 0.0)
        return QwtText(prefix + QStringLiteral("0") + suffix);

    const bool autoTrimMantissa = (prec <= 0) || (fmt == 'g');
    const int effPrec =
            qMax(minDigits, (prec <= 0) ? 6 : (fmt == 'g' ? qBound(2, prec, 6) : prec));
    QString txt = QLocale::c().toString(transformed, 'e', effPrec);
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    QStringList list = txt.split(QLatin1Char('e'), Qt::SkipEmptyParts, Qt::CaseInsensitive);
#else
    QStringList list = txt.split(QLatin1Char('e'), QString::SkipEmptyParts, Qt::CaseInsensitive);
#endif
    if (list.size() < 2)
        return QwtText(prefix + txt + suffix);

    QString mantStr = list[0];
    if (autoTrimMantissa && mantStr.contains(QLatin1Char('.'))) {
        while (mantStr.endsWith(QLatin1Char('0')))
            mantStr.chop(1);
        if (mantStr.endsWith(QLatin1Char('.')))
            mantStr.chop(1);
    }

    bool okMant = false;
    double mant = QLocale::c().toDouble(mantStr, &okMant);
    if (!okMant)
        mant = mantStr.toDouble(&okMant);
    if (okMant && mant == 0.0)
        return QwtText(prefix + QStringLiteral("0") + suffix);

    QString s = list[1];
    QChar sign;
    if (!s.isEmpty() && (s[0] == QLatin1Char('+') || s[0] == QLatin1Char('-'))) {
        sign = s[0];
        s.remove(0, 1);
    }
    while (s.length() > 1 && s.startsWith(QLatin1Char('0')))
        s.remove(0, 1);
    if (sign == QLatin1Char('-'))
        s.prepend(sign);

    QString core;
    if (okMant && qAbs(mant - 1.0) < 1e-9)
        core = QStringLiteral("10<sup>") + s + QStringLiteral("</sup>");
    else if (okMant && qAbs(mant + 1.0) < 1e-9)
        core = QStringLiteral("-10<sup>") + s + QStringLiteral("</sup>");
    else
        core = mantStr + QString::fromUtf8("\xC3\x97") + QStringLiteral("10<sup>") + s
                + QStringLiteral("</sup>");

    return QwtText(prefix + core + suffix);
}

QFont makeSuperscriptFont(const QFont &base)
{
    QFont sup = base;
    if (sup.pointSizeF() > 0.0)
        sup.setPointSizeF(qMax(1.0, sup.pointSizeF() * 0.7));
    else if (sup.pixelSize() > 0)
        sup.setPixelSize(qMax(1, qRound(double(sup.pixelSize()) * 0.7)));
    return sup;
}

QString stripHtmlTags(const QString &s)
{
    QString out;
    out.reserve(s.size());
    bool inTag = false;
    for (const QChar ch : s) {
        if (ch == QLatin1Char('<')) {
            inTag = true;
        } else if (ch == QLatin1Char('>')) {
            inTag = false;
        } else if (!inTag) {
            out.append(ch);
        }
    }
    return out;
}

double measureSuperscriptLabelWidth(const QString &richText, const QFont &font, double rotDeg)
{
    const QFontMetricsF fm(font);
    const QFontMetricsF supFm(makeSuperscriptFont(font));

    double w = 0.0;
    int pos = 0;
    const QString openTag = QStringLiteral("<sup>");
    const QString closeTag = QStringLiteral("</sup>");
    while (pos < richText.size()) {
        const int openIdx = richText.indexOf(openTag, pos, Qt::CaseInsensitive);
        if (openIdx < 0) {
            w += fm.horizontalAdvance(stripHtmlTags(richText.mid(pos)));
            break;
        }
        if (openIdx > pos)
            w += fm.horizontalAdvance(stripHtmlTags(richText.mid(pos, openIdx - pos)));
        const int bodyStart = openIdx + openTag.size();
        const int closeIdx = richText.indexOf(closeTag, bodyStart, Qt::CaseInsensitive);
        if (closeIdx < 0) {
            w += supFm.horizontalAdvance(stripHtmlTags(richText.mid(bodyStart)));
            break;
        }
        w += supFm.horizontalAdvance(stripHtmlTags(richText.mid(bodyStart, closeIdx - bodyStart)));
        pos = closeIdx + closeTag.size();
    }

    if (std::fabs(rotDeg) > 1e-3) {
        constexpr double kDegToRad = 3.14159265358979323846 / 180.0;
        const double rad = std::fabs(rotDeg) * kDegToRad;
        const double h = fm.height();
        return w * std::fabs(std::cos(rad)) + h * std::fabs(std::sin(rad));
    }
    return w;
}

double normalizedMantissa10(double v)
{
    const double e10 = std::floor(std::log10(v) + 1e-9);
    double m = v / std::pow(10.0, e10);
    if (m >= 10.0 - 1e-4)
        m /= 10.0;
    return m;
}

struct LogTickCandidate
{
    double tv;
    double px;
    double widthPx;
    bool isIntMant;
    bool is125;
    bool is15;
    bool isDecade;
};

QVector<int> selectNonCollidingLogTickIndices(const QVector<LogTickCandidate> &items, double minGap)
{
    auto collidesPair = [&](int idxA, int idxB) -> bool {
        const LogTickCandidate &a = items[idxA];
        const LogTickCandidate &b = items[idxB];
        return std::fabs(b.px - a.px) < 0.5 * (a.widthPx + b.widthPx) + minGap;
    };
    auto hasCollision = [&](const QVector<int> &idxs) -> bool {
        for (int k = 0; k + 1 < idxs.size(); ++k) {
            if (collidesPair(idxs[k], idxs[k + 1]))
                return true;
        }
        return false;
    };

    QVector<int> allIdxs(items.size());
    for (int i = 0; i < items.size(); ++i)
        allIdxs[i] = i;
    if (!hasCollision(allIdxs))
        return allIdxs;

    QVector<int> intIdxs, m125Idxs, m15Idxs, decIdxs;
    for (int i = 0; i < items.size(); ++i) {
        if (items[i].isIntMant)
            intIdxs.append(i);
        if (items[i].is125)
            m125Idxs.append(i);
        if (items[i].is15)
            m15Idxs.append(i);
        if (items[i].isDecade)
            decIdxs.append(i);
    }

    if (intIdxs.size() >= 2 && intIdxs.size() < items.size()
        && intIdxs.size() * 5 >= items.size() * 2 && !hasCollision(intIdxs)) {
        return intIdxs;
    }
    if (m125Idxs.size() >= 2 && !hasCollision(m125Idxs))
        return m125Idxs;
    if (m15Idxs.size() >= 2 && !hasCollision(m15Idxs))
        return m15Idxs;
    if (decIdxs.size() >= 2) {
        if (!hasCollision(decIdxs))
            return decIdxs;
        for (int step = 2; step <= decIdxs.size(); ++step) {
            QVector<int> strided;
            for (int k = 0; k < decIdxs.size(); k += step)
                strided.append(decIdxs[k]);
            if (strided.size() >= 2 && !hasCollision(strided))
                return strided;
        }
    }

    QVector<int> fallback;
    const int lastIdx = items.size() - 1;
    fallback.append(0);
    if (lastIdx > 0 && !collidesPair(0, lastIdx)) {
        int prev = 0;
        for (int i = 1; i < lastIdx; ++i) {
            if (!collidesPair(prev, i) && !collidesPair(i, lastIdx)) {
                fallback.append(i);
                prev = i;
            }
        }
        fallback.append(lastIdx);
    }
    return fallback;
}

} // namespace

ScaleDraw::ScaleDraw(const QString &s)
    : formula_string(s),
      d_fmt('g'),
      d_prec(4),
      d_minTicks(In),
      d_majTicks(In),
      d_divide_factor(1.0)
{
}

ScaleDraw::ScaleDraw(const ScaleDraw &other, const QString &s)
    : QwtScaleDraw(other),
      formula_string(s),
      d_minTicks(other.minorTicksStyle()),
      d_majTicks(other.majorTicksStyle()),
      d_divide_factor(other.d_divide_factor),
      d_prefix(other.d_prefix),
      d_suffix(other.d_suffix),
      d_break_enabled(other.d_break_enabled),
      d_break_value(other.d_break_value),
      d_break_to(other.d_break_to),
      d_break_log_before(other.d_break_log_before),
      d_break_log_after(other.d_break_log_after),
      d_colorbar_border(other.d_colorbar_border),
      d_colorbar_width(other.d_colorbar_width),
      d_colorbar_pen_width(other.d_colorbar_pen_width),
      d_tick_pen_scale(other.d_tick_pen_scale),
      d_colorbar_stops(other.d_colorbar_stops),
      d_colorbar_lo(other.d_colorbar_lo),
      d_colorbar_hi(other.d_colorbar_hi),
      d_colorbar_log(other.d_colorbar_log),
      d_axis_font(other.d_axis_font),
      d_has_axis_font(other.d_has_axis_font)
{
    d_fmt = other.d_fmt;
    d_prec = other.d_prec;
    d_auto_digits = other.d_auto_digits;
    invalidateCache();
}

void ScaleDraw::setTickLabelTransform(double divideByFactor, const QString &prefix,
                                      const QString &suffix)
{
    if (std::isfinite(divideByFactor) && std::fabs(divideByFactor) > 1e-300)
        d_divide_factor = divideByFactor;
    else
        d_divide_factor = 1.0;
    d_prefix = prefix;
    d_suffix = suffix;
    invalidateCache();
}

double ScaleDraw::transformValue(double value) const
{
    double res = value;
    if (!formula_string.isEmpty()) {
        const QString normalized = normalizeExprDecimalCommas(formula_string);
        auto tryEval = [&](const QString &expr, double &outVal) -> bool {
            try {
                MyParser parser;
                // by name only: "exp(y)" contains an x too
                parser.DefineVar(_T("x"), &value);
                parser.DefineVar(_T("y"), &value);

                parser.SetExpr(expr);
                int nRes = 0;
                const double *vals = parser.Eval(nRes);
                if (nRes != 1 || !vals)
                    return false;
                outVal = vals[0];
                return true;
            } catch (mu::ParserError &) {
                return false;
            }
        };
        double evalRes = 0.0;
        if (tryEval(normalized, evalRes)
            || (normalized != formula_string && tryEval(formula_string, evalRes))) {
            res = evalRes;
        } else {
            return 0;
        }
    }
    if (std::isfinite(d_divide_factor) && std::fabs(d_divide_factor) > 1e-300
        && std::fabs(d_divide_factor - 1.0) > 1e-15) {
        res /= d_divide_factor;
    }
    return res;
}

/*!
  \brief Set the number format for the major scale labels

  Format character and precision have the same meaning as for
  sprintf().
  \param f format character 'e', 'f', 'g'
  \param prec
    - for 'e', 'f': the number of digits after the radix character (point)
    - for 'g': the maximum number of significant digits

  \sa labelFormat()
*/
void ScaleDraw::setLabelFormat(char f, int prec)
{
    d_fmt = f;
    d_prec = prec;
    d_auto_digits = false;
    forgetTexts();
    d_choice_made = false;
}

void ScaleDraw::setAutoDigits(int least)
{
    if (least < 0) {
        if (d_auto_digits)
            setLabelFormat(d_fmt, shownDigits());
        return;
    }
    if (d_fmt != 'f' && d_fmt != 'e')
        return; // the other formats raise the digits by themselves
    d_prec = least;
    d_auto_digits = true;
    invalidateCache();
}

int ScaleDraw::digitsForTicks(const QwtScaleDiv &div, char format) const
{
    QVector<double> ticks;
    for (double v : div.ticks(QwtScaleDiv::MajorTick)) {
        const double shown = transformValue(v);
        if (div.contains(v) && std::isfinite(shown))
            ticks.append(shown);
    }
    std::sort(ticks.begin(), ticks.end());
    double gap = std::numeric_limits<double>::infinity();
    for (int i = 0; i + 1 < ticks.size(); ++i) {
        if (ticks[i + 1] > ticks[i])
            gap = qMin(gap, ticks[i + 1] - ticks[i]);
    }
    int prec = 0;
    const auto exact = [&](double v) {
        const QString text = QLocale::c().toString(v, format, prec);
        return std::fabs(text.toDouble() - v) <= qMin(1e-3 * std::fabs(v), 1e-2 * gap);
    };
    while (prec < 10 && !std::all_of(ticks.begin(), ticks.end(), exact))
        ++prec;
    return prec;
}

int ScaleDraw::shownDigits() const
{
    if (!d_auto_digits)
        return d_prec;
    majorTicks(); // forgets the digits when the ticks have changed
    if (d_major.autoDigits < 0)
        d_major.autoDigits = qMax(d_prec, digitsForTicks(scaleDiv(), d_fmt));
    return d_major.autoDigits;
}

/*!
  \brief Return the number format for the major scale labels

  Format character and precision have the same meaning as for
  sprintf().
  \param f format character 'e', 'f' or 'g'
  \param prec
    - for 'e', 'f': the number of digits after the radix character (point)
    - for 'g': the maximum number of significant digits

  \sa setLabelFormat()
*/
void ScaleDraw::labelFormat(char &f, int &prec) const
{
    f = d_fmt;
    prec = shownDigits();
}

double tickLabelGapPx(double distPx, const QSizeF &a, const QSizeF &b, double rotationDeg,
                      bool horizontalAxis)
{
    const double rot = std::abs(rotationDeg) * 3.14159265358979323846 / 180.0;
    if (rotationDeg == 0.0)
        return distPx
                - 0.5 * (horizontalAxis ? a.width() + b.width() : a.height() + b.height());
    // shares of the distance across and along the text
    const double across = std::abs(horizontalAxis ? std::sin(rot) : std::cos(rot));
    const double along = std::abs(horizontalAxis ? std::cos(rot) : std::sin(rot));
    double gap = -std::numeric_limits<double>::max();
    if (across > 1e-6)
        gap = std::max(gap, distPx - 0.5 * (a.height() + b.height()) / across);
    if (along > 1e-6)
        gap = std::max(gap, distPx - std::max(a.width(), b.width()) / along);
    return gap;
}

QString axisValueText(const QwtScaleDraw *axis, double value)
{
    const auto *sd = dynamic_cast<const ScaleDraw *>(axis);
    return sd ? sd->valueText(value) : axis->label(value).text();
}

QString axisReadoutText(const QwtPlot *plot, int axis, double value, int minDigits)
{
    const QwtScaleDraw *sd = plot ? plot->axisScaleDraw(axis) : nullptr;
    if (std::isfinite(value)
        && (dynamic_cast<const TimeScaleDraw *>(sd) || dynamic_cast<const DateScaleDraw *>(sd)
            || dynamic_cast<const DateTimeScaleDraw *>(sd))) {
        const QString text = axisValueText(sd, value).simplified();
        if (!text.isEmpty())
            return text;
    }
    int digits = minDigits;
    const QwtScaleDiv *div = plot ? plot->axisScaleDiv(axis) : nullptr;
    const double step = div ? std::fabs(div->range()) / 1000.0 : 0.0;
    if (step > 0.0 && std::isfinite(step) && std::isfinite(value) && value != 0.0) {
        const double needed = std::floor(std::log10(std::fabs(value))) - std::floor(std::log10(step)) + 1;
        digits = int(qBound(double(minDigits), needed, 15.0));
    }
    return QString::number(value, 'g', digits);
}

QString axisReadoutSpan(const QwtPlot *plot, int axis, double span)
{
    const QwtScaleDraw *sd = plot ? plot->axisScaleDraw(axis) : nullptr;
    const QString text = QString::number(span, 'g', 6);
    if (dynamic_cast<const TimeScaleDraw *>(sd))
        return text + QStringLiteral(" ms");
    if (dynamic_cast<const DateScaleDraw *>(sd) || dynamic_cast<const DateTimeScaleDraw *>(sd))
        return text + QStringLiteral(" d");
    return text;
}

QString ScaleDraw::valueText(double value) const
{
    QString text = label(value).text();
    if (!d_left_out.isEmpty() || !d_short_format.isEmpty()) {
        QString shortFormat;
        shortFormat.swap(d_short_format);
        text = tickText(value).text();
        d_short_format.swap(shortFormat);
    }
    return text;
}

QVector<ScaleDraw::TickLabel> ScaleDraw::tickLabels(double lengthPx) const
{
    QVector<TickLabel> labels;
    const double p1 = map().p1();
    const double len = map().p2() - p1;
    if (len == 0.0)
        return labels;
    const QwtScaleDiv &div = scaleDiv();
    for (double v : div.ticks(QwtScaleDiv::MajorTick)) {
        const double px = (map().xTransform(v) - p1) / len * lengthPx;
        if (div.contains(v) && std::isfinite(px))
            labels.append({ v, px, QSizeF() });
    }
    std::sort(labels.begin(), labels.end(),
              [](const TickLabel &a, const TickLabel &b) { return a.value < b.value; });
    return labels;
}

bool ScaleDraw::measure(TickLabel &label, const QFont &font) const
{
    const QwtText text = tickText(label.value);
    if (text.isEmpty())
        return false;
    label.size = text.textSize(font);
    if (Plot::hasRichText(text.text())) // the empty margin of a QTextDocument
        label.size = QSizeF(qMax(1.0, label.size.width() - 8.0),
                            qMax(1.0, label.size.height() - 8.0));
    return true;
}

bool ScaleDraw::labelsFit(const TickLabel &a, const TickLabel &b, double rotation,
                          double minGap) const
{
    const bool horizontal = orientation() == Qt::Horizontal;
    return tickLabelGapPx(std::fabs(b.px - a.px), a.size, b.size, rotation, horizontal)
            >= (horizontal && rotation == 0.0 ? minGap : -1.5);
}

//! Labels side by side need about the width of a space between them.
static double minTickLabelGap(const QFont &font)
{
    return qMax(3.0, 0.25 * QFontMetricsF(font).height());
}

bool ScaleDraw::tickLabelsFit(double rotation, const QFont &font, double lengthPx) const
{
    // Measured one by one: of thousands of labels the first two already have no room.
    const double minGap = minTickLabelGap(font);
    const TickLabel *last = nullptr;
    QVector<TickLabel> labels = tickLabels(lengthPx);
    for (TickLabel &label : labels) {
        if (!measure(label, font))
            continue;
        if (last && !labelsFit(*last, label, rotation, minGap))
            return false;
        last = &label;
    }
    return true;
}

void ScaleDraw::chooseLabels() const
{
    const QwtScaleDiv &div = scaleDiv();
    const QwtValueList &major = div.ticks(QwtScaleDiv::MajorTick);
    const double key[8] = { div.lowerBound(),
                            div.upperBound(),
                            double(major.size()),
                            major.isEmpty() ? 0.0 : major.first(),
                            major.isEmpty() ? 0.0 : major.last(),
                            map().p2() - map().p1(),
                            labelRotation(),
                            double(alignment()) };
    if (d_choice_made && std::equal(key, key + 8, d_choice_key) && d_choice_font == d_axis_font)
        return;
    std::copy(key, key + 8, d_choice_key);
    d_choice_font = d_axis_font;
    d_choice_made = true;
    d_left_out.clear();
    d_short_format.clear();
    const double length = std::fabs(key[5]);
    if (!d_has_axis_font || length < 20.0 || major.size() < 2)
        return;

    const double rotation = labelRotation();
    // A label may reach past the end of the axis by about the margin beside a frame.
    const auto fitInside = [&]() {
        if (!tickLabelsFit(rotation, d_axis_font, length))
            return false;
        QVector<TickLabel> labels = tickLabels(length);
        for (TickLabel &l : labels) {
            if (measure(l, d_axis_font)
                && qMax(0.5 * l.size.width() - l.px, l.px + 0.5 * l.size.width() - length)
                        > 0.2 * length)
                return false;
        }
        return true;
    };
    const bool sideBySide = orientation() == Qt::Horizontal && rotation == 0.0;
    if (sideBySide ? fitInside() : tickLabelsFit(rotation, d_axis_font, length))
        return;
    QVector<double> values;
    for (double v : major) {
        if (div.contains(v))
            values.append(v);
    }
    if (orientation() == Qt::Horizontal) // shorter texts make no room between lines
        d_short_format = shortFormat(values);
    if (sideBySide && !d_short_format.isEmpty() && !fitInside()) { // the time below the date
        static const QRegularExpression gap(QStringLiteral("(?<=[dMy])\\s+(?=[hH])"));
        if (!d_short_format.contains(QLatin1Char('\'')))
            d_short_format.replace(gap, QStringLiteral("\n"));
    }
    if (tickLabelsFit(rotation, d_axis_font, length))
        return;

    QVector<TickLabel> labels;
    for (const TickLabel &l : tickLabels(length)) {
        if (!tickText(l.value).isEmpty())
            labels.append(l);
    }
    const double minGap = minTickLabelGap(d_axis_font);
    const int n = labels.size();
    if (n < 2)
        return;
    double minDist = length, maxDist = 0.0;
    for (int i = 0; i + 1 < n; ++i) {
        const double dist = std::fabs(labels[i + 1].px - labels[i].px);
        minDist = qMin(minDist, dist);
        maxDist = qMax(maxDist, dist);
    }
    // At uneven ticks (1000/T, an axis break, a list of the user) a missing number cannot be read
    // from its neighbours: all stay, and the layout check reports them.
    if (maxDist > 1.1 * minDist)
        return;
    // Every k-th label: of numbers the round ones (0, 10000, 20000 of a step of 5000), of names
    // and dates from the first one.
    const double step = labels[1].value - labels[0].value;
    const double index0 = labels[0].value / step;
    const bool multiples = typeid(*this) == typeid(ScaleDraw) && std::fabs(index0) < 1e9
            && std::fabs(index0 - std::round(index0)) < 1e-6
            && std::fabs(labels[n - 1].value - labels[0].value - (n - 1) * step)
                    < 1e-6 * std::fabs(step);
    QVector<int> kept;
    const auto tryEvery = [&](int k, int from) {
        QVector<int> chosen;
        for (int i = from; i < n; i += k) {
            if (!labels[i].size.isValid()) // only the candidates are measured
                measure(labels[i], d_axis_font);
            if (!chosen.isEmpty()
                && !labelsFit(labels[chosen.last()], labels[i], rotation, minGap))
                return false;
            chosen.append(i);
        }
        if (chosen.size() < 2)
            return false;
        kept = chosen;
        return true;
    };
    const auto isRound = [](int k) {
        while (k % 10 == 0)
            k /= 10;
        return k == 1 || k == 2 || k == 4 || k == 5;
    };
    for (int k = 1; k < n && kept.isEmpty(); ++k) {
        if (!multiples)
            tryEvery(k, 0);
        else if (isRound(k))
            tryEvery(k, int(((-qint64(std::llround(index0))) % k + k) % k));
    }
    const int stride = qMax(1, n / 100); // of thousands of labels not every combination
    for (int k = 2; k < n && kept.isEmpty(); k += stride) {
        for (int from = 0; from < k && kept.isEmpty(); from += stride)
            tryEvery(k, from);
    }
    if (kept.isEmpty())
        kept.append(n / 2);
    for (int i = 0; i < n; ++i) {
        if (!std::binary_search(kept.begin(), kept.end(), i))
            d_left_out.append(labels[i].value);
    }
    std::sort(d_left_out.begin(), d_left_out.end());
}

QwtText ScaleDraw::label(double value) const
{
    chooseLabels();
    if (!d_show_all && std::binary_search(d_left_out.begin(), d_left_out.end(), value))
        return QwtText();
    return tickText(value);
}

QString ScaleDraw::shortTimeFormat(const QString &format, const QVector<QTime> &times)
{
    static const QRegularExpression ms(QStringLiteral("[.:]z+"));
    static const QRegularExpression seconds(QStringLiteral("(?<=m):s+(?![.:]z)"));
    if (format.contains(QLatin1Char('\'')))
        return format;
    QString text = format;
    if (std::all_of(times.begin(), times.end(), [](const QTime &t) { return t.msec() == 0; }))
        text.remove(ms);
    if (text.contains(QLatin1Char('h'), Qt::CaseInsensitive)
        && std::all_of(times.begin(), times.end(),
                       [](const QTime &t) { return t.second() == 0 && t.msec() == 0; }))
        text.remove(seconds);
    return text;
}

const ScaleDraw::MajorTicks &ScaleDraw::majorTicks() const
{
    const QwtScaleDiv &div = scaleDiv();
    const QwtValueList &maj = div.ticks(QwtScaleDiv::MajorTick);
    MajorTicks &m = d_major;
    if (m.valid && m.lower == div.lowerBound() && m.upper == div.upperBound() && m.source == maj) {
        m.source = maj; // shares the list again: the next comparison is one of pointers
        return m;
    }
    m = MajorTicks();
    m.valid = true;
    m.source = maj;
    m.lower = div.lowerBound();
    m.upper = div.upperBound();
    if (maj.size() < 2)
        return m;

    const double rawLo = qMin(m.lower, m.upper);
    const double rawHi = qMax(m.lower, m.upper);
    double tSpan = std::fabs(transformValue(rawHi) - transformValue(rawLo));
    if (!std::isfinite(tSpan)) // e.g. a 1/x axis formula at 0
        tSpan = rawHi - rawLo;
    QVector<double> &tMaj = m.values;
    tMaj.reserve(maj.size());
    double maxAbsMaj = 0.0;
    for (int i = 0; i < maj.size(); ++i) {
        double tv = transformValue(maj[i]);
        if (!std::isfinite(tv))
            continue;
        if (rawLo <= 0.0 && rawHi >= 0.0 && std::fabs(tv) <= 1e-11 * tSpan)
            tv = 0.0;
        tMaj.append(tv);
        maxAbsMaj = qMax(maxAbsMaj, std::fabs(tv));
    }
    std::sort(tMaj.begin(), tMaj.end());
    for (int i = 0; i + 1 < tMaj.size(); ++i) {
        const double dt = tMaj[i + 1] - tMaj[i];
        if (dt > 0.0 && (m.minGap <= 0.0 || dt < m.minGap))
            m.minGap = dt;
    }

    bool uniformStep = (tMaj.size() >= 2);
    if (uniformStep && !d_break_enabled && tMaj.size() >= 3) {
        double minDt = 1e300;
        double maxDt = 0.0;
        for (int i = 0; i + 1 < tMaj.size(); ++i) {
            const double dt = tMaj[i + 1] - tMaj[i];
            if (dt > 1e-300) {
                minDt = qMin(minDt, dt);
                maxDt = qMax(maxDt, dt);
            }
        }
        if (!(minDt < 1e290 && maxDt <= 1.03 * minDt))
            uniformStep = false;
    }

    if (uniformStep && maxAbsMaj >= 1e-4 && maxAbsMaj <= 99999.5) {
        double pow10 = 1.0;
        for (int d = 0; d <= 6 && d <= qMax(4, d_prec) && m.decimals < 0; ++d) {
            bool allExact = true;
            for (double tv : tMaj) {
                // The rounding must also be small against the tick spacing: at
                // 60000 the relative tolerance alone accepts an error of 0.6, so
                // ticks every 0.5 were labelled 60000, 60000, 60001, 60001.
                const double sc = tv * pow10;
                if (std::fabs(sc - std::round(sc))
                    > qMin(1e-5 * qMax(1.0, std::fabs(sc)), 1e-3 * m.minGap * pow10)) {
                    allExact = false;
                    break;
                }
            }
            if (allExact)
                m.decimals = d;
            pow10 *= 10.0;
        }
    }
    return m;
}

int ScaleDraw::superscriptDigits() const
{
    const int wanted = d_prec > 0 ? d_prec : 6;
    const QVector<double> &ticks = majorTicks().values;
    if (d_major.mantissaDigits >= 0)
        return d_major.mantissaDigits;
    const auto text = [](double v, int digits) { return QLocale::c().toString(v, 'e', digits); };
    // Once more digits are needed, the rounding must also be small against the tick spacing.
    const auto enough = [&](int digits, double tolerance) {
        for (int i = 0; i + 1 < ticks.size(); ++i) {
            const double gap = ticks[i + 1] - ticks[i];
            if (gap <= 0.0)
                continue;
            const QString a = text(ticks[i], digits);
            const QString b = text(ticks[i + 1], digits);
            if (a == b || std::fabs(a.toDouble() - ticks[i]) > tolerance * gap
                || std::fabs(b.toDouble() - ticks[i + 1]) > tolerance * gap)
                return false;
        }
        return true;
    };
    int digits = wanted;
    if (!enough(digits, 1.0)) {
        while (digits < 15 && !enough(digits, 0.05))
            ++digits;
    }
    d_major.mantissaDigits = digits;
    return digits;
}

QwtText ScaleDraw::tickText(double value) const
{
    double v = transformValue(value);
    if (!std::isfinite(v))
        return QwtText();

    if (d_break_enabled && (d_break_log_after || d_break_log_before)) {
        const double bf = qMin(d_break_value, d_break_to);
        const double bt = qMax(d_break_value, d_break_to);
        if (std::fabs(v) <= 1e-13 * std::fabs(bt))
            return QwtText(d_prefix + QStringLiteral("0") + d_suffix);
        const bool inLogAfter = d_break_log_after && bt > 0.0 && value >= bt * (1.0 - 1e-11);
        const bool inLogBefore = d_break_log_before && bf > 0.0 && value > 0.0
                && value <= bf * (1.0 + 1e-11);
        if ((inLogAfter || inLogBefore) && d_fmt != 'f') {
            return formatSuperscriptScientificLabel(v, d_fmt, shownDigits(), d_prefix, d_suffix);
        }
    }

    const QwtScaleDiv scDiv = scaleDiv();
    const bool isLog10 = map().transformation()
            && map().transformation()->type() == QwtScaleTransformation::Log10;
    const double rawLo = qMin(scDiv.lowerBound(), scDiv.upperBound());
    const double rawHi = qMax(scDiv.lowerBound(), scDiv.upperBound());
    if (!isLog10 && rawLo <= 0.0 && rawHi >= 0.0) {
        const double tLo = transformValue(rawLo);
        const double tHi = transformValue(rawHi);
        const double spanT = (std::isfinite(tLo) && std::isfinite(tHi))
                ? std::fabs(tHi - tLo)
                : std::fabs(rawHi - rawLo);
        if (spanT > 0.0 && std::fabs(v) <= 1e-11 * spanT)
            v = 0.0;
    }

    const QLocale cLoc = QLocale::c();
    QString num;

    if (d_fmt == 'f') {
        num = cLoc.toString(v, 'f', qMax(0, shownDigits()));
        stripNegativeZeroString(num);
    } else if (d_fmt == 'e') {
        if (v == 0.0)
            v = 0.0;
        num = cLoc.toString(v, 'e', qMax(0, shownDigits()));
        stripNegativeZeroString(num);
    } else {
        bool formattedLinear = false;
        const MajorTicks &major = majorTicks();
        const QVector<double> &tMaj = major.values;
        const double minGap = major.minGap;
        if (!isLog10 && major.decimals >= 0) {
            const double pow10 = std::pow(10.0, major.decimals);
            const double vSc = v * pow10;
            if (std::fabs(vSc - std::round(vSc))
                <= qMin(1e-4 * qMax(1.0, std::fabs(vSc)), 1e-2 * minGap * pow10)) {
                num = cLoc.toString(v, 'f', major.decimals);
                stripNegativeZeroString(num);
                formattedLinear = true;
            }
        }

        if (!formattedLinear) {
            const double snapTol = (!isLog10 && minGap > 0.0) ? 1e-3 * minGap : 1e300;
            auto formatAuto = [&cLoc, snapTol](double x, int prec) -> QString {
                QString s;
                if (x == 0.0) {
                    s = QStringLiteral("0");
                } else if (std::fabs(x) >= 1.0 && std::fabs(x) <= 99999.5
                           && std::fabs(x - std::round(x)) <= qMin(1e-7 * std::fabs(x), snapTol)) {
                    s = cLoc.toString(std::round(x), 'f', 0);
                    stripNegativeZeroString(s);
                } else {
                    s = cLoc.toString(x, 'g', qMax(1, prec));
                    stripNegativeZeroString(s);
                }
                return s;
            };

            // Neighbouring major ticks must not share a label (101300/101320/101340 all became
            // "1.013e+05"; 1.00000/1.00005/1.00010 all became "1"). If this label equals a
            // neighbour's at the configured precision, or if the rounding moves it by a visible part
            // of the tick spacing (101350 beside 101340 became "1.014e+05"), raise the significant
            // digits to what the local tick spacing needs. Other labels are left untouched.
            int prec = d_prec;
            int idx = -1;
            const int from = int(std::lower_bound(tMaj.begin(), tMaj.end(), v) - tMaj.begin());
            for (int i = qMax(0, from - 1); tMaj.size() >= 2 && i < qMin(from + 2, tMaj.size());
                 ++i) {
                const double gap = (i + 1 < tMaj.size()) ? (tMaj[i + 1] - tMaj[i])
                                                         : (tMaj[i] - tMaj[i - 1]);
                if (std::fabs(tMaj[i] - v) <= 1e-6 * std::fabs(gap)) {
                    idx = i;
                    break;
                }
            }
            if (idx >= 0) {
                QVector<double> nb;
                if (idx > 0)
                    nb.append(tMaj[idx - 1]);
                if (idx + 1 < tMaj.size())
                    nb.append(tMaj[idx + 1]);
                double nbGap = 1e300;
                double maxAbs = std::fabs(v);
                for (double x : nb) {
                    if (std::fabs(x - v) > 0.0)
                        nbGap = qMin(nbGap, std::fabs(x - v));
                    maxAbs = qMax(maxAbs, std::fabs(x));
                }
                auto misleads = [&](int p) {
                    const QString self = formatAuto(v, p);
                    for (double x : nb) {
                        if (formatAuto(x, p) == self)
                            return true;
                    }
                    return std::fabs(cLoc.toDouble(self) - v) > 0.05 * nbGap;
                };
                if (misleads(prec)) {
                    int need = prec + 1;
                    if (nbGap < 1e300 && maxAbs > 0.0)
                        need = int(std::ceil(std::log10(maxAbs / nbGap))) + 1;
                    int p = qMin(15, qMax(prec + 1, need));
                    while (p < 15 && misleads(p))
                        ++p;
                    prec = p;
                }
            }
            num = formatAuto(v, prec);
        }
    }

    return QwtText(d_prefix + num + d_suffix);
}

void ScaleDraw::drawTick(QPainter *p, double value, int len) const
{
    QwtScaleDiv scDiv = scaleDiv();
    QwtValueList majTicks = scDiv.ticks(QwtScaleDiv::MajorTick);
    if (majTicks.contains(value) && (d_majTicks == In || d_majTicks == None))
        return;

    QwtValueList medTicks = scDiv.ticks(QwtScaleDiv::MediumTick);
    if (medTicks.contains(value) && (d_minTicks == In || d_minTicks == None))
        return;

    QwtValueList minTicks = scDiv.ticks(QwtScaleDiv::MinorTick);
    if (minTicks.contains(value) && (d_minTicks == In || d_minTicks == None))
        return;

    if (!p || len <= 0)
        return;

    if (d_colorbar_border) {
        QwtScaleDraw::drawTick(p, value, len);
        return;
    }

    // Draw outward ticks starting flush at the canvas boundary (without QwtScaleDraw's pw2 offset),
    // connecting seamlessly to the unified frame drawn inside Plot::drawItems.
    const int tval = map().transform(value);
    const QPoint p0 = pos();
    // 目盛線の太さが枠線と違うときだけペンを差し替える (倍率 1 なら従来どおり)。
    const bool ownTickPen = std::abs(d_tick_pen_scale - 1.0) > 1e-9;
    if (ownTickPen) {
        p->save();
        QPen tickPen = p->pen();
        const double basePw = tickPen.widthF() > 0.0 ? tickPen.widthF() : 1.0;
        tickPen.setWidthF(qMax(1.0, basePw * d_tick_pen_scale));
        p->setPen(tickPen);
    }
    switch (alignment()) {
    case LeftScale:
        QwtPainter::drawLine(p, p0.x() + 1, tval, p0.x() - len, tval);
        break;
    case RightScale:
        QwtPainter::drawLine(p, p0.x() - 1, tval, p0.x() + len, tval);
        break;
    case BottomScale:
        QwtPainter::drawLine(p, tval, p0.y() - 1, tval, p0.y() + len);
        break;
    case TopScale:
        QwtPainter::drawLine(p, tval, p0.y() + 1, tval, p0.y() - len);
        break;
    }
    if (ownTickPen)
        p->restore();
}

void ScaleDraw::setAxisFontHint(const QFont &font)
{
    if (!d_has_axis_font || d_axis_font != font) {
        d_axis_font = font;
        d_has_axis_font = true;
        invalidateCache();
    }
}

QFont ScaleDraw::axisFontHint() const
{
    if (d_has_axis_font)
        return d_axis_font;
    return QApplication::font();
}

void ScaleDraw::syncLayoutMetrics(int axisLengthPx, const QFont &font)
{
    if (d_cached_layout_len != axisLengthPx || d_cached_rotation != labelRotation()
        || !d_has_axis_font || d_axis_font != font) {
        d_cached_layout_len = axisLengthPx;
        d_cached_rotation = labelRotation();
        d_axis_font = font;
        d_has_axis_font = true;
        d_choice_made = false;
        QwtScaleDraw::invalidateCache();
    }
}

//! extent() with the labels that are left out. It does not depend on the length of the axis, which
//! the layout changes many times: thousands of labels are measured once only.
int ScaleDraw::extentOfAllLabels(const QPen &pen, const QFont &font) const
{
    const QwtScaleDiv &div = scaleDiv();
    const QwtValueList &major = div.ticks(QwtScaleDiv::MajorTick);
    const QVector<double> key { div.lowerBound(),
                                div.upperBound(),
                                double(map().transformation()->type()),
                                labelRotation(),
                                double(alignment()),
                                double(labelAlignment()),
                                double(spacing()),
                                double(majTickLength()),
                                double(minimumExtent()),
                                double(pen.width()),
                                double(hasComponent(Labels)),
                                double(hasComponent(Ticks)),
                                double(hasComponent(Backbone)) };
    const bool onScreen = QwtPainter::metricsMap().isIdentity();
    AllLabelsExtent &all = d_all_labels;
    if (onScreen && all.valid && all.key == key && all.font == font
        && all.shortFormat == d_short_format && all.ticks == major) {
        all.ticks = major;
        return all.extent;
    }
    auto *self = const_cast<ScaleDraw *>(this);
    d_show_all = true;
    self->QwtScaleDraw::invalidateCache();
    const int ext = QwtScaleDraw::extent(pen, font);
    self->QwtScaleDraw::invalidateCache();
    d_show_all = false;
    all = { onScreen, major, key, font, d_short_format, ext };
    return ext;
}

int ScaleDraw::extent(const QPen &pen, const QFont &font) const
{
    auto *self = const_cast<ScaleDraw *>(this);
    self->syncLayoutMetrics(length(), font);
    chooseLabels();
    // Labels that are left out keep their room: otherwise a narrower column of numbers would make
    // the frame larger, the labels would fit again, and the frame would never settle.
    const int ext = d_left_out.isEmpty() ? QwtScaleDraw::extent(pen, font)
                                         : extentOfAllLabels(pen, font);
    if (d_colorbar_border) {
        const QwtMetricsMap map = QwtPainter::metricsMap();
        const int extra = map.isIdentity() ? 6 : map.screenToLayoutX(6);
        return ext + extra;
    }
    return ext;
}

void ScaleDraw::drawLabel(QPainter *painter, double value) const
{
    if (painter)
        const_cast<ScaleDraw *>(this)->syncLayoutMetrics(length(), painter->font());
    // Qwt clears the flags of the labels it caches; the time belongs below the middle of the date.
    if (painter && d_short_format.contains(QLatin1Char('\n')))
        const_cast<QwtText &>(tickLabel(painter->font(), value)).setRenderFlags(Qt::AlignHCenter);
    QwtScaleDraw::drawLabel(painter, value);
}

static int s_suppressScaleBackboneDepth = 0;

void setToriSuppressScaleBackboneInPrint(bool suppress)
{
    if (suppress)
        ++s_suppressScaleBackboneDepth;
    else if (s_suppressScaleBackboneDepth > 0)
        --s_suppressScaleBackboneDepth;
}

//! The colours between the positions \a pLo and \a pHi of the axis. They are the whole colour map
//! unless the axis shows another range (or a log / linear scale) than the colours were made for.
QGradientStops ScaleDraw::shownColorBarStops(double pLo, double pHi) const
{
    const auto pos01 = [this, pLo, pHi](double f) {
        double v = map().invTransform(pLo + f * (pHi - pLo));
        double lo = d_colorbar_lo, hi = d_colorbar_hi;
        if (d_colorbar_log) {
            v = std::log10(qMax(v, 1e-300));
            lo = std::log10(qMax(lo, 1e-300));
            hi = std::log10(qMax(hi, 1e-300));
        }
        return (v - lo) / (hi - lo);
    };
    if (!(d_colorbar_hi > d_colorbar_lo) || d_colorbar_stops.size() < 2
        || (std::fabs(pos01(0.0)) < 1e-6 && std::fabs(pos01(0.5) - 0.5) < 1e-6
            && std::fabs(pos01(1.0) - 1.0) < 1e-6))
        return d_colorbar_stops;

    constexpr int kSamples = 64;
    const int last = d_colorbar_stops.size() - 1; // evenly spaced
    QGradientStops shown;
    shown.reserve(kSamples + 1);
    for (int k = 0; k <= kSamples; ++k) {
        const double f = double(k) / double(kSamples);
        const double at = pos01(f);
        const double t = std::isfinite(at) ? qBound(0.0, at, 1.0) * last : 0.0;
        const int i = qMin(int(t), last - 1);
        const double w = t - i;
        const QColor a = d_colorbar_stops[i].second, b = d_colorbar_stops[i + 1].second;
        shown.append(qMakePair(qreal(f),
                               QColor(qRound(a.red() + w * (b.red() - a.red())),
                                      qRound(a.green() + w * (b.green() - a.green())),
                                      qRound(a.blue() + w * (b.blue() - a.blue())))));
    }
    return shown;
}

void ScaleDraw::drawBackbone(QPainter *painter) const
{
    if (d_colorbar_border && d_colorbar_width > 0 && painter && length() > 1) {
        const QwtMetricsMap map = QwtPainter::metricsMap();
        const int cbW = map.isIdentity() ? d_colorbar_width : map.screenToLayoutX(d_colorbar_width);
        const int cbH = map.isIdentity() ? d_colorbar_width : map.screenToLayoutY(d_colorbar_width);
        const int layoutPw =
                map.isIdentity() ? d_colorbar_pen_width : map.screenToLayoutX(d_colorbar_pen_width);
        const int pw = qMax(1, qMax(layoutPw, painter->pen().width()));
        const QPoint p0 = pos();
        const int len = length();

        QRectF cbBase;
        switch (alignment()) {
        case RightScale:
            cbBase = QRectF(double(p0.x() - cbW), double(p0.y()), double(cbW), double(len));
            break;
        case LeftScale:
            cbBase = QRectF(double(p0.x()), double(p0.y()), double(cbW), double(len));
            break;
        case TopScale:
            cbBase = QRectF(double(p0.x()), double(p0.y()), double(len), double(cbH));
            break;
        case BottomScale:
            cbBase = QRectF(double(p0.x()), double(p0.y() - cbH), double(len), double(cbH));
            break;
        }

        const double pwF = double(pw);
        const QRectF cbOutline = cbBase.adjusted(-0.5 * pwF, -0.5 * pwF, 0.5 * pwF, 0.5 * pwF);

        painter->save();
        if (!d_colorbar_stops.isEmpty()) {
            const QwtScaleDiv scDiv = scaleDiv();
            const double loVal = qMin(scDiv.lowerBound(), scDiv.upperBound());
            const double hiVal = qMax(scDiv.lowerBound(), scDiv.upperBound());
            const double pLo = this->map().xTransform(loVal);
            const double pHi = this->map().xTransform(hiVal);
            QLinearGradient grad;
            if (alignment() == LeftScale || alignment() == RightScale) {
                grad.setStart(cbBase.left(), pLo);
                grad.setFinalStop(cbBase.left(), pHi);
            } else {
                grad.setStart(pLo, cbBase.top());
                grad.setFinalStop(pHi, cbBase.top());
            }
            grad.setStops(shownColorBarStops(pLo, pHi));
            painter->fillRect(cbBase, grad);
        }
        QPen cbPen(painter->pen().color(), pwF, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin);
        cbPen.setCosmetic(false);
        painter->setPen(cbPen);
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(cbOutline);
        painter->restore();
        return;
    }

    // Non-colorbar 2D axis backbones and frame corners are drawn as a unified mitered rectangle
    // inside Plot::drawItems so the 4 corners never have disconnected 2x2-pixel gaps on screen.
    return;
}

/*****************************************************************************
 *
 * Class QwtTextScaleDraw
 *
 *****************************************************************************/

QwtTextScaleDraw::QwtTextScaleDraw(const QMap<int, QString> &list) : labels(list) { }

QwtText QwtTextScaleDraw::tickText(double value) const
{
    if (!std::isfinite(value))
        return QwtText();
    const QwtScaleDiv scDiv = scaleDiv();
    if (!scDiv.contains(value))
        return QwtText();

    const double nearest = std::round(value);
    if (std::fabs(value - nearest) > 1e-4
        || nearest < double(std::numeric_limits<int>::min() + 1)
        || nearest > double(std::numeric_limits<int>::max() - 1)) {
        return QwtText();
    }
    const int int_value = static_cast<int>(nearest);
    return labels.contains(int_value) ? QwtText(labels.value(int_value)) : QwtText();
}

/*****************************************************************************
 *
 * Class TimeScaleDraw
 *
 *****************************************************************************/

TimeScaleDraw::TimeScaleDraw(const QTime &t, const QString &format) : t_origin(t), t_format(format)
{
}

QString TimeScaleDraw::origin()
{
    return t_origin.toString("hh:mm:ss.zzz");
}

QTime TimeScaleDraw::timeAt(double value) const
{
    if (!std::isfinite(value) || value < -9e18 || value > 9e18)
        return QTime();
    // Compute in 64-bit ms modulo 24h before QTime::addMSecs(int) so spans >= 24.85 days never
    // overflow 32-bit int.
    constexpr qint64 kMsPerDay = 86400000LL;
    const qint64 ms = static_cast<qint64>(std::llround(value));
    const int dayMs = static_cast<int>(ms % kMsPerDay);
    return t_origin.addMSecs(dayMs);
}

QwtText TimeScaleDraw::tickText(double value) const
{
    return QwtText(timeAt(value).toString(shownFormat(t_format)));
}

QString TimeScaleDraw::shortFormat(const QVector<double> &ticks) const
{
    QVector<QTime> times;
    for (double v : ticks)
        times.append(timeAt(v));
    return shortTimeFormat(t_format, times);
}

/*****************************************************************************
 *
 * Class DateScaleDraw
 *
 *****************************************************************************/

DateScaleDraw::DateScaleDraw(const QDate &t, const QString &format) : t_origin(t), t_format(format)
{
}

QString DateScaleDraw::origin()
{
    return t_origin.toString();
}

QwtText DateScaleDraw::tickText(double value) const
{
    QDate t;
    if (t_origin.isValid())
        t = t_origin.addDays((int)floor(value));
    else
        t = QDate::fromJulianDay((int)floor(value));
    return QwtText(t.toString(t_format));
}

/*****************************************************************************
 *
 * Class DateTimeScaleDraw
 *
 *****************************************************************************/

DateTimeScaleDraw::DateTimeScaleDraw(const QDateTime &origin, const QString &format)
    : d_origin(origin), d_format(format)
{
}

QString DateTimeScaleDraw::origin()
{
    return d_origin.toString(d_format);
}

QDateTime DateTimeScaleDraw::dateTimeAt(double value) const
{
    if (!std::isfinite(value))
        return QDateTime();

    // ColumnMode::DateTime values (PlotCurve/VectorCurve/AxesDialog) are stored as absolute
    // Julian Days (>= ~1.72e6 for AD dates, ~2.44e6 around 1970..2030), while PlotCurve also
    // records the first sample's QDateTime in d_origin. Small offsets (< 1721058.0, i.e. before
    // Julian Day 0001-01-01) represent days elapsed relative to d_origin when d_origin is valid.
    constexpr double kJulianDayAd1 = 1721058.0;
    constexpr double kMsPerDay = 86400000.0;

    if (d_origin.isValid() && value < kJulianDayAd1) {
        if (std::fabs(value) > 1e11)
            return QDateTime();
        const qint64 offsetMs = static_cast<qint64>(std::llround(value * kMsPerDay));
        return NumericDateTimeBaseFilter::localWallClock(
                QDateTime(d_origin.date(), d_origin.time(), Qt::UTC).addMSecs(offsetMs));
    }

    return NumericDateTimeBaseFilter::axisDateTime(value);
}

QwtText DateTimeScaleDraw::tickText(double value) const
{
    return QwtText(dateTimeAt(value).toString(shownFormat(d_format)));
}

QString DateTimeScaleDraw::shortFormat(const QVector<double> &ticks) const
{
    QVector<QTime> times;
    for (double v : ticks)
        times.append(dateTimeAt(v).time());
    return shortTimeFormat(d_format, times);
}

/*****************************************************************************
 *
 * Class WeekDayScaleDraw
 *
 *****************************************************************************/

//! Weekdays and months are whole numbers. A tick at 1.5 has no name: it showed the name of 1 a second
//! time, and where the names are too long for every tick only the one at the wrong place was left.
static bool isBetweenNames(double value)
{
    return !std::isfinite(value) || std::fabs(value - std::round(value)) > 1e-6;
}

WeekDayScaleDraw::WeekDayScaleDraw(NameFormat format) : d_format(format) { }

QwtText WeekDayScaleDraw::tickText(double value) const
{
    if (isBetweenNames(transformValue(value)))
        return QwtText();
    int val = int(std::round(transformValue(value))) % 7;

    if (val < 0)
        val = 7 - abs(val);
    else if (val == 0)
        val = 7;

    QString day;
    switch (d_format) {
    case ShortName:
        day = QLocale().dayName(val, QLocale::ShortFormat);
        break;

    case LongName:
        day = QLocale().dayName(val, QLocale::LongFormat);
        break;

    case Initial:
        day = (QLocale().dayName(val, QLocale::ShortFormat)).left(1);
        break;
    }
    return QwtText(day);
}

/*****************************************************************************
 *
 * Class MonthScaleDraw
 *
 *****************************************************************************/

MonthScaleDraw::MonthScaleDraw(NameFormat format) : d_format(format) { }

QwtText MonthScaleDraw::tickText(double value) const
{
    if (isBetweenNames(transformValue(value)))
        return QwtText();
    int val = int(std::round(transformValue(value))) % 12;

    if (val < 0)
        val = 12 - abs(val);
    else if (val == 0)
        val = 12;

    QString month;
    switch (d_format) {
    case ShortName:
        month = QLocale().monthName(val, QLocale::ShortFormat);
        break;

    case LongName:
        month = QLocale().monthName(val, QLocale::LongFormat);
        break;

    case Initial:
        month = (QLocale().monthName(val, QLocale::ShortFormat)).left(1);
        break;
    }
    return QwtText(month);
}

/*****************************************************************************
 *
 * Class QwtSupersciptsScaleDraw
 *
 *****************************************************************************/

QwtSupersciptsScaleDraw::QwtSupersciptsScaleDraw(const QString &s)
{
    setFormulaString(s);
}

QwtText QwtSupersciptsScaleDraw::label(double value) const
{
    char f;
    int prec;
    labelFormat(f, prec);

    const double transformed = transformValue(value);
    if (!std::isfinite(transformed))
        return QwtText();
    const int digits = superscriptDigits();

    // Dynamically prevent horizontal rich-text superscript collisions on Log10 X axes using actual
    // scale-map pixel positions and QFontMetricsF label widths of the axis font, keeping 1/2/5
    // preference when thinning is needed (and preserving dense ticks on wide panels).
    if ((alignment() == BottomScale || alignment() == TopScale) && transformed > 0.0
        && this->map().transformation()
        && this->map().transformation()->type() == QwtScaleTransformation::Log10) {
        const QwtScaleMap &scMap = this->map();
        const double spanPx = std::fabs(scMap.p2() - scMap.p1());
        const QwtScaleDiv scDiv = scaleDiv();
        const QwtValueList maj = scDiv.ticks(QwtScaleDiv::MajorTick);
        if (spanPx > 20.0 && maj.size() >= 2) {
            const QFont font = axisFontHint();
            const QFontMetricsF fm(font);
            const double minGap = qMax(4.0, 0.35 * fm.height());
            const double rotDeg = labelRotation();

            QVector<LogTickCandidate> items;
            items.reserve(maj.size());
            for (int i = 0; i < maj.size(); ++i) {
                const double rv = maj[i];
                if (!scDiv.contains(rv))
                    continue;
                const double tv = transformValue(rv);
                if (!(tv > 0.0) || !std::isfinite(tv))
                    continue;
                const double px = scMap.xTransform(rv);
                if (!std::isfinite(px))
                    continue;
                const QwtText candText =
                        formatSuperscriptScientificLabel(tv, f, prec, prefix(), suffix(), digits);
                const double wPx = measureSuperscriptLabelWidth(candText.text(), font, rotDeg);
                const double m = normalizedMantissa10(tv);
                const bool isInt = (std::fabs(m - std::round(m)) <= 1e-4);
                const bool is1 = (std::fabs(m - 1.0) <= 1e-4);
                const bool is2 = (std::fabs(m - 2.0) <= 1e-4);
                const bool is5 = (std::fabs(m - 5.0) <= 1e-4);
                items.append({ tv, px, wPx, isInt, is1 || is2 || is5, is1 || is5, is1 });
            }

            std::sort(items.begin(), items.end(),
                      [](const LogTickCandidate &a, const LogTickCandidate &b) {
                          return a.px < b.px;
                      });

            int matchPos = -1;
            for (int i = 0; i < items.size(); ++i) {
                if (std::fabs(items[i].tv - transformed) <= 1e-7 * std::fabs(transformed)) {
                    matchPos = i;
                    break;
                }
            }

            if (matchPos >= 0 && items.size() >= 2) {
                const QVector<int> chosen = selectNonCollidingLogTickIndices(items, minGap);
                if (!chosen.contains(matchPos))
                    return QwtText();
            }
        }
    }

    return formatSuperscriptScientificLabel(transformed, f, prec, prefix(), suffix(), digits);
}
