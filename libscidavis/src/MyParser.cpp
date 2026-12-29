/***************************************************************************
    File                 : MyParser.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Parser class based on muParser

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
#include "MyParser.h"
#include "MuParserScript.h"
#include "MuParserScripting.h"
#include <QLocale>
#include <QObject>
#include <QPair>
#include <QRegularExpression>
#include <QSet>
#include <QVector>

#include <cmath>

MyParser::MyParser() : Parser()
{
    DefineConst(_T("pi"), M_PI);
    DefineConst(_T("Pi"), M_PI);
    DefineConst(_T("PI"), M_PI);

    DefineFun(_T("bessel_j0"), bessel_J0);
    DefineFun(_T("bessel_j1"), bessel_J1);
    DefineFun(_T("bessel_jn"), bessel_Jn);
    DefineFun(_T("bessel_y0"), bessel_Y0);
    DefineFun(_T("bessel_y1"), bessel_Y1);
    DefineFun(_T("bessel_yn"), bessel_Yn);
    DefineFun(_T("beta"), beta);
    DefineFun(_T("erf"), erf);
    DefineFun(_T("erfc"), erfc);
    DefineFun(_T("erfz"), erfz);
    DefineFun(_T("erfq"), erfq);
    DefineFun(_T("gamma"), gamma);
    DefineFun(_T("gammaln"), gammaln);
    DefineFun(_T("hazard"), hazard);
    DefineFun(_T("log"), [](double x) -> double { return std::log10(x); });
    DefineFun(_T("acosh"), MuParserScripting::acosh_fn);
    DefineFun(_T("asinh"), MuParserScripting::asinh_fn);
    DefineFun(_T("atanh"), MuParserScripting::atanh_fn);
    DefineFun(_T("prec"), MuParserScripting::prec_fn);
    DefineFun(_T("round"), MuParserScripting::round_var_fn);
}

QStringList MyParser::functionsList()
{
    QStringList l;
    l << "abs()"
      << "acos()"
      << "acosh()"
      << "asin()"
      << "asinh()"
      << "atan()";
    l << "atanh()"
      << "avg(,)"
      << "bessel_j0()"
      << "bessel_j1()"
      << "bessel_jn(,)";
    l << "bessel_y0()"
      << "bessel_y1()"
      << "bessel_yn(,)"
      << "beta(,)";
    l << "cos()"
      << "cosh()"
      << "erf()"
      << "erfc()"
      << "erfz()"
      << "erfq()";
    l << "exp()"
      << "gamma()"
      << "gammaln()"
      << "hazard()";
    l << "() ? () : ()"
      << "ln()"
      << "log()"
      << "log2()"
      << "min()"
      << "max()";
    l << "rint()"
      << "sign()"
      << "sin()"
      << "sinh()"
      << "sqrt()"
      << "tan()"
      << "tanh()";
    return l;
}

QString MyParser::explainFunction(int index)
{
    static const char *const kExplanations[] = {
        QT_TR_NOOP("abs(x):\n Absolute value of x."),
        QT_TR_NOOP("acos(x):\n Inverse cos function."),
        QT_TR_NOOP("acosh(x):\n Hyperbolic inverse cos function."),
        QT_TR_NOOP("asin(x):\n Inverse sin function."),
        QT_TR_NOOP("asinh(x):\n Hyperbolic inverse sin function."),
        QT_TR_NOOP("atan(x):\n Inverse tan function."),
        QT_TR_NOOP("atanh(x):\n  Hyperbolic inverse tan function."),
        QT_TR_NOOP("avg(x,y,...):\n  Mean value of all arguments."),
        QT_TR_NOOP("bessel_j0(x):\n  Regular cylindrical Bessel function of zeroth order, J_0(x)."),
        QT_TR_NOOP("bessel_j1(x):\n  Regular cylindrical Bessel function of first order, J_1(x)."),
        QT_TR_NOOP("bessel_jn(double x, int n):\n Regular cylindrical Bessel function of order n, "
                   "J_n(x)."),
        QT_TR_NOOP("bessel_y0(x):\n Irregular cylindrical Bessel function of zeroth order, Y_0(x), "
                   "for x>0."),
        QT_TR_NOOP("bessel_y1(x):\n Irregular cylindrical Bessel function of first order, Y_1(x), "
                   "for x>0."),
        QT_TR_NOOP("bessel_yn(double x, int n):\n Irregular cylindrical Bessel function of order n, "
                   "Y_n(x), for x>0."),
        QT_TR_NOOP("beta(a,b):\n Computes the Beta Function, B(a,b) = Gamma(a)*Gamma(b)/Gamma(a+b) "
                   "for a > 0, b > 0."),
        QT_TR_NOOP("cos(x):\n Calculate cosine."),
        QT_TR_NOOP("cosh(x):\n Hyperbolic cos function."),
        QT_TR_NOOP("erf(x):\n  The error function."),
        QT_TR_NOOP("erfc(x):\n Complementary error function erfc(x) = 1 - erf(x)."),
        QT_TR_NOOP("erfz(x):\n The Gaussian probability density function Z(x)."),
        QT_TR_NOOP("erfq(x):\n The upper tail of the Gaussian probability function Q(x)."),
        QT_TR_NOOP("exp(x):\n Exponential function: e raised to the power of x."),
        QT_TR_NOOP("gamma(x):\n Computes the Gamma function, subject to x not being a negative "
                   "integer."),
        QT_TR_NOOP("gammaln(x):\n Computes the logarithm of the Gamma function, subject to x not a "
                   "being negative integer. For x<0, log(|Gamma(x)|) is returned."),
        QT_TR_NOOP("hazard(x):\n Computes the hazard function for the normal distribution h(x) = "
                   "erfz(x)/erfq(x)."),
        QT_TR_NOOP("(e1)?(e2):(e3):\n if e1 then e2 else e3."),
        QT_TR_NOOP("ln(x):\n Calculate natural logarithm log_e."),
        QT_TR_NOOP("log(x):\n Calculate decimal logarithm log_10."),
        QT_TR_NOOP("log2(x):\n Calculate binary logarithm log_2."),
        QT_TR_NOOP("min(x,y,...):\n Calculate minimum of all arguments."),
        QT_TR_NOOP("max(x,y,...):\n Calculate maximum of all arguments."),
        QT_TR_NOOP("rint(x):\n Round to nearest integer."),
        QT_TR_NOOP("sign(x):\n Sign function: -1 if x<0; 1 if x>0."),
        QT_TR_NOOP("sin(x):\n Calculate sine."),
        QT_TR_NOOP("sinh(x):\n Hyperbolic sin function."),
        QT_TR_NOOP("sqrt(x):\n Square root function."),
        QT_TR_NOOP("tan(x):\n Calculate tangent function."),
        QT_TR_NOOP("tanh(x):\n Hyperbolic tan function.")
    };
    const int n = static_cast<int>(sizeof(kExplanations) / sizeof(kExplanations[0]));
    if (index < 0 || index >= n)
        return QString();
    return QObject::tr(kExplanations[index]);
}

namespace {
bool parseLocaleOrCScalar(const QString &trimmed, double *outVal)
{
    if (trimmed.isEmpty())
        return false;
    const QLocale curLoc = QLocale();
    QLocale locNoGroup = curLoc;
    locNoGroup.setNumberOptions((curLoc.numberOptions() & ~QLocale::OmitGroupSeparator)
                                | QLocale::RejectGroupSeparator);
    bool ok = false;
    double val = locNoGroup.toDouble(trimmed, &ok);
    if (ok && std::isfinite(val)) {
        if (outVal)
            *outVal = val;
        return true;
    }
    QLocale cLoc = QLocale::c();
    cLoc.setNumberOptions(QLocale::RejectGroupSeparator);
    val = cLoc.toDouble(trimmed, &ok);
    if (ok && std::isfinite(val)) {
        if (outVal)
            *outVal = val;
        return true;
    }
    if (!(curLoc.numberOptions() & (QLocale::OmitGroupSeparator | QLocale::RejectGroupSeparator))) {
        val = curLoc.toDouble(trimmed, &ok);
        if (ok && std::isfinite(val)) {
            if (outVal)
                *outVal = val;
            return true;
        }
    }
    return false;
}

} // namespace

void MyParser::SetExpr(const QString &x)
{
    const QString error = strayCommaError(x);
    if (!error.isEmpty())
        throw mu::ParserError(toString<mu::string_type>(error));
    Parser::SetExpr(toString<string_type>(x));
}

QString strayCommaError(const QString &formula)
{
    if (!formula.contains(QLatin1Char(',')))
        return QString();
    // The items of the list and the character before each: a comma, ';', a line end or none.
    QStringList items = { QString() };
    QString separators = QStringLiteral(" ");
    const auto lineEnds = [&items]() { // not within "a +\n b"
        const QString item = items.last().trimmed();
        return item.isEmpty()
                || !QStringLiteral("+-*/^=<>&|?:").contains(item.at(item.size() - 1));
    };
    int depth = 0;
    const int n = formula.size();
    for (int i = 0; i < n; ++i) {
        const QChar c = formula.at(i);
        if (c == QLatin1Char('#')) { // a comment
            while (i + 1 < n && formula.at(i + 1) != QLatin1Char('\n'))
                ++i;
            continue;
        }
        const int start = i;
        if (c == QLatin1Char('"')) {
            for (++i; i < n && formula.at(i) != QLatin1Char('"'); ++i) {
                if (formula.at(i) == QLatin1Char('\\'))
                    ++i;
            }
        } else if (c == QLatin1Char('(') || c == QLatin1Char('[')) {
            ++depth;
        } else if (c == QLatin1Char(')') || c == QLatin1Char(']')) {
            --depth;
        } else if (depth == 0
                   && (c == QLatin1Char(',') || c == QLatin1Char(';')
                       || (c == QLatin1Char('\n') && lineEnds()))) {
            items << QString();
            separators += c;
            continue;
        }
        items.last() += formula.midRef(start, i - start + 1);
    }

    static const QRegularExpression assignment(QStringLiteral("^\\s*(\\w+)\\s*=(?!=)"),
                                               QRegularExpression::UseUnicodePropertiesOption);
    for (int i = 1; i < items.size(); ++i) {
        if (separators.at(i) != QLatin1Char(','))
            continue;
        const QString &before = items.at(i - 1), &after = items.at(i);
        const QRegularExpressionMatch m = assignment.match(before);
        bool decimal = !m.hasMatch();
        if (!decimal && !before.isEmpty() && !after.isEmpty() && before.at(before.size() - 1).isDigit()
            && after.at(0).isDigit()) {
            // "k=1,5" or "y=0,5*x"; the item after the parameter in "E=70,2*E*x" uses it
            decimal = !after.contains(
                    QRegularExpression(QStringLiteral("\\b%1\\b").arg(m.captured(1)),
                                       QRegularExpression::UseUnicodePropertiesOption));
        }
        if (decimal)
            return MuParserScript::tr("Unexpected comma in formula. Write decimal numbers with a "
                                      "point: 1.5, not 1,5.");
    }
    return QString();
}

QString normalizeExprDecimalCommas(const QString &expr)
{
    if (QLocale().decimalPoint() != QLatin1Char(','))
        return expr;
    static const QSet<QString> kMultiArgFns = {
        QStringLiteral("avg"),  QStringLiteral("min"),       QStringLiteral("max"),
        QStringLiteral("sum"),  QStringLiteral("beta"),      QStringLiteral("bessel_jn"),
        QStringLiteral("bessel_yn")
    };
    QVector<QPair<int, int>> skipRanges;
    const int n = expr.size();
    for (int i = 0; i < n; ++i) {
        if (!expr[i].isLetter() && expr[i] != QLatin1Char('_'))
            continue;
        const int idStart = i;
        while (i < n && (expr[i].isLetterOrNumber() || expr[i] == QLatin1Char('_')))
            ++i;
        const QString fnName = expr.mid(idStart, i - idStart).toLower();
        int j = i;
        while (j < n && expr[j].isSpace())
            ++j;
        if (j < n && expr[j] == QLatin1Char('(') && kMultiArgFns.contains(fnName)) {
            int depth = 1;
            int k = j + 1;
            bool hasCommaSpace = false;
            bool hasTightComma = false;
            while (k < n && depth > 0) {
                if (expr[k] == QLatin1Char('('))
                    ++depth;
                else if (expr[k] == QLatin1Char(')'))
                    --depth;
                else if (depth == 1 && expr[k] == QLatin1Char(',')) {
                    if ((k + 1 < n && expr[k + 1].isSpace())
                        || (k > 0 && expr[k - 1].isSpace()))
                        hasCommaSpace = true;
                    else
                        hasTightComma = true;
                }
                ++k;
            }
            if (depth == 0 && hasTightComma && !hasCommaSpace)
                skipRanges.append(qMakePair(j, k));
        }
        --i;
    }

    QString out = expr;
    for (int i = 1; i + 1 < n; ++i) {
        if (out[i] != QLatin1Char(',') || !out[i - 1].isDigit() || !out[i + 1].isDigit())
            continue;
        bool inSkip = false;
        for (const auto &rng : skipRanges) {
            if (i > rng.first && i < rng.second) {
                inSkip = true;
                break;
            }
        }
        if (!inSkip)
            out[i] = QLatin1Char('.');
    }
    return out;
}

bool evalAxisScalarExpr(const QString &raw, double *out, QString *errMsg)
{
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) {
        if (errMsg)
            *errMsg = QObject::tr("Expression is empty.");
        return false;
    }

    double val = 0.0;
    if (parseLocaleOrCScalar(trimmed, &val)) {
        if (out)
            *out = val;
        return true;
    }

    const QString normalized = normalizeExprDecimalCommas(trimmed);
    auto tryEval = [&](const QString &expr, double &res, QString *localErr) -> bool {
        try {
            MyParser parser;
            parser.SetExpr(expr);
            int nRes = 0;
            const double *vals = parser.Eval(nRes);
            if (nRes != 1 || !vals) {
                if (localErr)
                    *localErr = QObject::tr("Multiple comma-separated expressions are not allowed.");
                return false;
            }
            res = vals[0];
            if (!std::isfinite(res)) {
                if (localErr)
                    *localErr = QObject::tr("Expression evaluates to a non-finite value.");
                return false;
            }
            return true;
        } catch (mu::ParserError &e) {
            if (localErr)
                *localErr = formatMuParserError(e);
            return false;
        }
    };

    QString primaryErr;
    if (tryEval(normalized, val, &primaryErr)) {
        if (out)
            *out = val;
        return true;
    }
    if (normalized != trimmed) {
        double rawVal = 0.0;
        if (tryEval(trimmed, rawVal, nullptr)) {
            if (out)
                *out = rawVal;
            return true;
        }
    }
    if (errMsg)
        *errMsg = primaryErr;
    return false;
}
