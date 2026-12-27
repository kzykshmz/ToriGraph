/***************************************************************************
    File                 : DataValueSpinBox.h
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Spin box for a value in the units of the user's data
 ***************************************************************************/
#ifndef DATAVALUESPINBOX_H
#define DATAVALUESPINBOX_H

#include <QDoubleSpinBox>
#include <QLocale>
#include <QRegularExpression>

#include <cmath>

//! Number box for a value in the units of the data. A fixed number of decimals turns 3.5e-7 into
//! 0; this box takes every magnitude (typed as 0.00000035 or 3.5e-7), shows 12 significant
//! digits and returns the value it was given, not the rounded text.
class DataValueSpinBox : public QDoubleSpinBox
{
public:
    explicit DataValueSpinBox(QWidget *parent = nullptr) : QDoubleSpinBox(parent)
    {
        setDecimals(323);
        setRange(-1e300, 1e300);
        setMinimumWidth(fontMetrics().horizontalAdvance(QStringLiteral("-1.23456789012e-123")) + 40);
    }

    void stepBy(int steps) override
    {
        // Below one step a small value moves by one unit of its first digit.
        const double v = value();
        double step = singleStep();
        if (v != 0.0 && std::fabs(v) < step)
            step = std::pow(10.0, std::floor(std::log10(std::fabs(v))));
        setValue(v + steps * step);
        selectAll();
    }

protected:
    QString textFromValue(double v) const override
    {
        QLocale loc = locale();
        loc.setNumberOptions(loc.numberOptions() | QLocale::OmitGroupSeparator);
        return loc.toString(v, 'g', 12);
    }

    double valueFromText(const QString &text) const override
    {
        double v = value();
        if (text != textFromValue(v))
            parse(text, &v);
        return v;
    }

    QValidator::State validate(QString &text, int &) const override
    {
        static const QRegularExpression partial(
                QStringLiteral("^\\s*[+-]?\\d*[.,]?\\d*([eE][+-]?\\d*)?\\s*$"));
        if (!partial.match(text).hasMatch()
            || (text.contains(QLatin1Char(',')) && locale().decimalPoint() != QLatin1Char(','))
            || (minimum() >= 0.0 && text.trimmed().startsWith(QLatin1Char('-'))))
            return QValidator::Invalid;
        double v = 0.0;
        return parse(text, &v) && v >= minimum() && v <= maximum() ? QValidator::Acceptable
                                                                   : QValidator::Intermediate;
    }

    void fixup(QString &) const override { }

private:
    bool parse(const QString &text, double *out) const
    {
        QLocale loc = locale();
        loc.setNumberOptions(QLocale::RejectGroupSeparator); // "1.234" in German is 1.234
        bool ok = false;
        double v = loc.toDouble(text.trimmed(), &ok);
        if (!ok)
            v = text.trimmed().toDouble(&ok);
        if (ok && std::isfinite(v))
            *out = v;
        return ok && std::isfinite(v);
    }
};

#endif
