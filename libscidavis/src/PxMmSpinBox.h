/***************************************************************************
    File                 : PxMmSpinBox.h
    Project              : ToriGraph
    Description          : Pixel spin box that can show and take its value in mm
 ***************************************************************************/

/***************************************************************************
 *                                                                         *
 *  This program is free software; you can redistribute it and/or modify   *
 *  it under the terms of the GNU General Public License as published by   *
 *  the Free Software Foundation; either version 2 of the License, or      *
 *  (at your option) any later version.                                    *
 *                                                                         *
 ***************************************************************************/
#ifndef PXMMSPINBOX_H
#define PXMMSPINBOX_H

#include <QFontMetrics>
#include <QLineEdit>
#include <QLocale>
#include <QSpinBox>
#include <QValidator>

#include <cmath>

//! E7: integer pixel spin box that can show/enter its value in millimetres. The stored value
//! (value()/setValue()) stays in screen pixels (1 px = 1/96 in at 100 % zoom), so all callers
//! keep working; only the display changes.
//!
//! setZoom() is for values measured on the zoomed page (layer positions and sizes): the mm
//! shown are those at 100 %, so a 60 mm frame reads 60 mm at 160 % as well.
class PxMmSpinBox : public QSpinBox
{
public:
    explicit PxMmSpinBox(QWidget *parent = nullptr) : QSpinBox(parent) { }
    void setMmMode(bool on)
    {
        if (d_mm == on)
            return;
        d_mm = on;
        setSuffix(on ? QStringLiteral(" mm") : d_px_suffix);
        setSingleStep(on ? mmStep() : d_px_step); // about 1 mm
        lineEdit()->setText(prefix() + textFromValue(value()) + suffix());
    }
    bool mmMode() const { return d_mm; }
    void setPixelSuffixAndStep(const QString &suffix, int step)
    {
        d_px_suffix = suffix;
        d_px_step = step;
        if (!d_mm) {
            setSuffix(suffix);
            setSingleStep(step);
        }
    }
    //! Zoom the pixel values are measured at (1 = 100 %).
    void setZoom(double zoom)
    {
        d_zoom = (zoom > 0.05) ? zoom : 1.0;
        if (d_mm) {
            setSingleStep(mmStep());
            setSuffix(suffix()); // the size hint follows the new texts
            lineEdit()->setText(prefix() + textFromValue(value()) + suffix());
        }
    }
    double zoom() const { return d_zoom; }
    double valueMm() const { return pxToMm(value()) / d_zoom; }
    static double pxToMm(int px) { return double(px) * 25.4 / 96.0; }
    static int mmToPx(double mm) { return int(std::lround(mm * 96.0 / 25.4)); }

    //! The same width in px and in mm, so switching the unit (or loading another graph) does not
    //! change the layout of a dialog that was sized when it opened.
    QSize sizeHint() const override { return widened(QSpinBox::sizeHint()); }
    QSize minimumSizeHint() const override { return widened(QSpinBox::minimumSizeHint()); }

protected:
    QString textFromValue(int v) const override
    {
        if (!d_mm)
            return QSpinBox::textFromValue(v);
        // One decimal keeps px -> mm -> px exact up to about 250 %; above it, two.
        return QLocale().toString(pxToMm(v) / d_zoom, 'f', d_zoom > 2.5 ? 2 : 1);
    }
    int valueFromText(const QString &text) const override
    {
        if (!d_mm)
            return QSpinBox::valueFromText(text);
        QString t = text;
        t.remove(suffix());
        QLocale loc;
        loc.setNumberOptions(QLocale::RejectGroupSeparator); // "1.234" in German is 1.234
        bool ok = false;
        double mm = loc.toDouble(t.trimmed(), &ok);
        if (!ok)
            mm = t.trimmed().toDouble(&ok);
        return ok ? int(std::lround(mm * d_zoom * 96.0 / 25.4)) : value();
    }
    QValidator::State validate(QString &input, int &pos) const override
    {
        if (!d_mm)
            return QSpinBox::validate(input, pos);
        Q_UNUSED(pos);
        QString t = input;
        t.remove(suffix());
        t = t.trimmed();
        if (t.isEmpty())
            return QValidator::Intermediate;
        bool ok = false;
        QLocale().toDouble(t, &ok);
        if (!ok)
            t.toDouble(&ok);
        return ok ? QValidator::Acceptable : QValidator::Intermediate;
    }

private:
    QSize widened(QSize hint) const
    {
        const QFontMetrics fm(font());
        auto widest = [&fm](const QString &a, const QString &b) {
            return qMax(fm.horizontalAdvance(a), fm.horizontalAdvance(b));
        };
        const int pxW = widest(QSpinBox::textFromValue(minimum()),
                               QSpinBox::textFromValue(maximum()))
                + fm.horizontalAdvance(d_px_suffix);
        // mm at 100 % with two decimals: at least as wide as at any zoom from 100 % up.
        const int mmW = widest(QLocale().toString(pxToMm(minimum()), 'f', 2),
                               QLocale().toString(pxToMm(maximum()), 'f', 2))
                + fm.horizontalAdvance(QStringLiteral(" mm"));
        const int curW = d_mm ? widest(textFromValue(minimum()), textFromValue(maximum()))
                        + fm.horizontalAdvance(suffix())
                              : pxW;
        hint.rwidth() += qMax(0, qMax(pxW, mmW) - curW);
        return hint;
    }
    int mmStep() const { return qMax(1, int(std::lround(d_zoom * 96.0 / 25.4))); }

    bool d_mm = false;
    QString d_px_suffix;
    int d_px_step = 5;
    double d_zoom = 1.0;
};

#endif // PXMMSPINBOX_H
