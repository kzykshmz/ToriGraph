/***************************************************************************
    File                 : Double2StringFilter.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2007 by Knut Franke, Tilman Benkert
    Email (use @ for *)  : knut.franke*gmx.de, thzs@gmx.net
    Description          : Locale-aware conversion filter double -> QString.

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

#include "Double2StringFilter.h"
#include "lib/XmlStreamReader.h"
#include <QXmlStreamWriter>
#include <cmath>

void Double2StringFilter::writeExtraAttributes(QXmlStreamWriter *writer) const
{
    writer->writeAttribute("format", QString(QChar(numericFormat())));
    writer->writeAttribute("digits", QString::number(numDigits()));
    if (d_default_format)
        writer->writeAttribute("display_default", QStringLiteral("1"));
    if (d_engineering_notation)
        writer->writeAttribute("engineering", QStringLiteral("1"));
    if (d_thousands_separator)
        writer->writeAttribute("thousands", QStringLiteral("1"));
}

bool Double2StringFilter::load(XmlStreamReader *reader)
{
    QXmlStreamAttributes attribs = reader->attributes();
    QString format_str = attribs.value(reader->namespaceUri().toString(), "format").toString();
    QString digits_str = attribs.value(reader->namespaceUri().toString(), "digits").toString();
    const bool useDefault =
            attribs.value(reader->namespaceUri().toString(), "display_default")
                    == QLatin1String("1");
    const bool eng =
            attribs.value(reader->namespaceUri().toString(), "engineering") == QLatin1String("1");
    const bool thousands =
            attribs.value(reader->namespaceUri().toString(), "thousands") == QLatin1String("1");

    if (AbstractSimpleFilter::load(reader)) {
        bool ok;
        int digits = digits_str.toInt(&ok);
        if ((format_str.size() != 1) || !ok)
            reader->raiseError(tr("missing or invalid format attribute(s)"));
        else {
            setNumericFormat(format_str.at(0).toLatin1());
            setNumDigits(digits);
            if (useDefault || eng || thousands)
                setDisplayOptions(useDefault, eng, thousands);
        }
    } else
        return false;

    return !reader->hasError();
}

void Double2StringFilter::setNumericFormat(char format)
{
    if (format != 'f' && format != 'e' && format != 'g' && format != 'E' && format != 'G')
        format = 'g';
    exec(new Double2StringFilterSetFormatCmd(this, format));
}

void Double2StringFilter::setNumDigits(int digits)
{
    // a damaged file or setting: millions of digits exhaust the memory
    exec(new Double2StringFilterSetDigitsCmd(this, qMin(digits, 99)));
}

void Double2StringFilter::setDisplayOptions(bool useDefault, bool engineering,
                                            bool thousandsSeparator)
{
    if (d_default_format == useDefault && d_engineering_notation == engineering
        && d_thousands_separator == thousandsSeparator) {
        return;
    }
    exec(new Double2StringFilterSetOptionsCmd(this, useDefault, engineering, thousandsSeparator));
}

QString Double2StringFilter::formatDouble(double val, char format, int digits, bool useDefault,
                                          bool engineering, bool thousandsSeparator)
{
    QLocale loc = QLocale();
    if (thousandsSeparator) {
        if (loc.groupSeparator().isNull() || loc == QLocale::c())
            loc = QLocale(QLocale::English);
        loc.setNumberOptions(loc.numberOptions() & ~QLocale::OmitGroupSeparator);
    } else {
        loc.setNumberOptions(loc.numberOptions() | QLocale::OmitGroupSeparator);
    }

    if (engineering) {
        if (!std::isfinite(val))
            return loc.toString(val, 'e', digits);
        const int dec = qBound(0, digits, 16);
        if (val == 0.0)
            return loc.toString(0.0, 'f', dec) + QStringLiteral("e+00");
        int exp = static_cast<int>(std::floor(std::log10(std::abs(val)) / 3.0)) * 3;
        double mant = val / std::pow(10.0, exp);
        const double scale = std::pow(10.0, dec);
        if (std::round(std::abs(mant) * scale) / scale >= 1000.0) {
            exp += 3;
            mant = val / std::pow(10.0, exp);
        } else if (std::abs(mant) < 1.0 && std::abs(mant) > 0.0) {
            exp -= 3;
            mant = val / std::pow(10.0, exp);
        }
        const QString mantStr = loc.toString(mant, 'f', dec);
        const QString expSign = (exp >= 0) ? QStringLiteral("+") : QStringLiteral("-");
        const QString expNum = QStringLiteral("%1").arg(qAbs(exp), 2, 10, QLatin1Char('0'));
        return mantStr + QLatin1Char('e') + expSign + expNum;
    }

    if (useDefault)
        return loc.toString(val, 'g', 6);

    return loc.toString(val, format, digits);
}

QString Double2StringFilter::formatValue(double val) const
{
    return formatDouble(val, d_format, d_digits, d_default_format, d_engineering_notation,
                        d_thousands_separator);
}

Double2StringFilterSetFormatCmd::Double2StringFilterSetFormatCmd(Double2StringFilter *target,
                                                                 char new_format)
    : d_target(target), d_other_format(new_format)
{
    if (d_target->parentAspect())
        setText(QObject::tr("%1: set numeric format to '%2'")
                        .arg(d_target->parentAspect()->name())
                        .arg(new_format));
    else
        setText(QObject::tr("set numeric format to '%1'").arg(new_format));
}

void Double2StringFilterSetFormatCmd::redo()
{
    char tmp = d_target->d_format;
    d_target->d_format = d_other_format;
    d_other_format = tmp;
    emit d_target->formatChanged();
}

void Double2StringFilterSetFormatCmd::undo()
{
    redo();
}

Double2StringFilterSetDigitsCmd::Double2StringFilterSetDigitsCmd(Double2StringFilter *target,
                                                                 int new_digits)
    : d_target(target), d_other_digits(new_digits)
{
    if (d_target->parentAspect())
        setText(QObject::tr("%1: set decimal digits to %2")
                        .arg(d_target->parentAspect()->name())
                        .arg(new_digits));
    else
        setText(QObject::tr("set decimal digits to %1").arg(new_digits));
}

void Double2StringFilterSetDigitsCmd::redo()
{
    int tmp = d_target->d_digits;
    d_target->d_digits = d_other_digits;
    d_other_digits = tmp;
    emit d_target->formatChanged();
}

void Double2StringFilterSetDigitsCmd::undo()
{
    redo();
}

Double2StringFilterSetOptionsCmd::Double2StringFilterSetOptionsCmd(Double2StringFilter *target,
                                                                   bool useDefault,
                                                                   bool engineering,
                                                                   bool thousandsSeparator)
    : d_target(target),
      d_other_default(useDefault),
      d_other_engineering(engineering),
      d_other_thousands(thousandsSeparator)
{
    setText(QObject::tr("set numeric display options"));
}

void Double2StringFilterSetOptionsCmd::redo()
{
    const bool prevDef = d_target->d_default_format;
    const bool prevEng = d_target->d_engineering_notation;
    const bool prevTh = d_target->d_thousands_separator;
    d_target->d_default_format = d_other_default;
    d_target->d_engineering_notation = d_other_engineering;
    d_target->d_thousands_separator = d_other_thousands;
    d_other_default = prevDef;
    d_other_engineering = prevEng;
    d_other_thousands = prevTh;
    emit d_target->formatChanged();
}

void Double2StringFilterSetOptionsCmd::undo()
{
    redo();
}
