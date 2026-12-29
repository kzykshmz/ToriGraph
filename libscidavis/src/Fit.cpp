/***************************************************************************
    File                 : Fit.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Fit base class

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
#include "Fit.h"
#include "core/Project.h"
#include "ApplicationWindow.h"
#include "fit_gsl.h"
#include "Table.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "PlotCurve.h"
#include "QwtErrorPlotCurve.h"
#include "Legend.h"
#include "FunctionCurve.h"
#include "ColorButton.h"
#include "Script.h"
#include "NonLinearFit.h"
#include "PolynomialFit.h"
#include "RecalcEngine.h"
#include "MultiPeakFit.h"
#include "ExponentialFit.h"
#include "SigmoidalFit.h"
#include "CurveMathTools.h"
#include "future/core/column/Column.h"
#include "core/datatypes/DateTime2StringFilter.h"
#include "core/datatypes/NumericDateTimeBaseFilter.h"
#include "I18nJapanese.h"

#include <gsl/gsl_statistics.h>
#include <gsl/gsl_blas.h>
#include <gsl/gsl_cdf.h>
#include <gsl/gsl_deriv.h>
#include <gsl/gsl_linalg.h>
#include <gsl/gsl_version.h>

#include <QApplication>
#include <QDateTime>
#include <QFontMetricsF>
#include <QLocale>
#include "SafeModalDialog.h"
#include <QMessageBox>
#include <QRegExp>
#include <qwt_plot_canvas.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <numeric>
#include <random>

using namespace std;

namespace {

bool isNonInteractiveFit(const QObject *parentObj, bool silent = false)
{
    if (silent)
        return true;
    if (qApp && qApp->property("torigraph_noninteractive").toBool())
        return true;
    const ApplicationWindow *app = dynamic_cast<const ApplicationWindow *>(parentObj);
    return app && app->isHeadlessMode();
}

struct AffineExpr
{
    std::map<QString, double> coeffs;
    double constant = 0.0;

    bool isConstant() const
    {
        for (const auto &kv : coeffs) {
            if (std::abs(kv.second) > 1e-15)
                return false;
        }
        return true;
    }
};

class LinearSideParser
{
public:
    explicit LinearSideParser(const QString &src) : s(src), pos(0) {}

    bool parse(AffineExpr &out)
    {
        if (!parseAddSub(out))
            return false;
        skipSpaces();
        return pos == s.size();
    }

private:
    QString s;
    int pos;

    void skipSpaces()
    {
        while (pos < s.size() && s[pos].isSpace())
            ++pos;
    }

    bool parseAddSub(AffineExpr &out)
    {
        if (!parseMulDiv(out))
            return false;
        while (true) {
            skipSpaces();
            if (pos >= s.size() || (s[pos] != QLatin1Char('+') && s[pos] != QLatin1Char('-')))
                break;
            const double sign = (s[pos] == QLatin1Char('+')) ? 1.0 : -1.0;
            ++pos;
            AffineExpr rhs;
            if (!parseMulDiv(rhs))
                return false;
            out.constant += sign * rhs.constant;
            for (const auto &kv : rhs.coeffs)
                out.coeffs[kv.first] += sign * kv.second;
        }
        return true;
    }

    bool parseMulDiv(AffineExpr &out)
    {
        if (!parseUnary(out))
            return false;
        while (true) {
            skipSpaces();
            if (pos >= s.size() || (s[pos] != QLatin1Char('*') && s[pos] != QLatin1Char('/')))
                break;
            const QChar op = s[pos++];
            AffineExpr rhs;
            if (!parseUnary(rhs))
                return false;
            if (op == QLatin1Char('*')) {
                if (out.isConstant()) {
                    const double c = out.constant;
                    out.constant = c * rhs.constant;
                    out.coeffs.clear();
                    for (const auto &kv : rhs.coeffs)
                        out.coeffs[kv.first] = c * kv.second;
                } else if (rhs.isConstant()) {
                    const double c = rhs.constant;
                    out.constant *= c;
                    for (auto &kv : out.coeffs)
                        kv.second *= c;
                } else {
                    return false; // Nonlinear product of two parameters
                }
            } else {
                if (!rhs.isConstant() || std::abs(rhs.constant) <= 1e-30)
                    return false; // Nonlinear division or division by zero
                const double inv = 1.0 / rhs.constant;
                out.constant *= inv;
                for (auto &kv : out.coeffs)
                    kv.second *= inv;
            }
        }
        return true;
    }

    bool parseUnary(AffineExpr &out)
    {
        skipSpaces();
        if (pos < s.size() && (s[pos] == QLatin1Char('+') || s[pos] == QLatin1Char('-'))) {
            const double sign = (s[pos] == QLatin1Char('+')) ? 1.0 : -1.0;
            ++pos;
            if (!parseUnary(out))
                return false;
            out.constant *= sign;
            for (auto &kv : out.coeffs)
                kv.second *= sign;
            return true;
        }
        return parsePrimary(out);
    }

    bool parsePrimary(AffineExpr &out)
    {
        skipSpaces();
        if (pos >= s.size())
            return false;

        if (s[pos] == QLatin1Char('(')) {
            ++pos;
            if (!parseAddSub(out))
                return false;
            skipSpaces();
            if (pos >= s.size() || s[pos] != QLatin1Char(')'))
                return false;
            ++pos;
            return true;
        }

        // Number literal (supports scientific notation)
        if (s[pos].isDigit() || s[pos] == QLatin1Char('.')) {
            int start = pos;
            bool seenDot = false;
            while (pos < s.size() && (s[pos].isDigit() || (!seenDot && s[pos] == QLatin1Char('.')))) {
                if (s[pos] == QLatin1Char('.'))
                    seenDot = true;
                ++pos;
            }
            if (pos < s.size() && (s[pos] == QLatin1Char('e') || s[pos] == QLatin1Char('E'))) {
                int expPos = pos + 1;
                if (expPos < s.size() && (s[expPos] == QLatin1Char('+') || s[expPos] == QLatin1Char('-')))
                    ++expPos;
                if (expPos < s.size() && s[expPos].isDigit()) {
                    pos = expPos;
                    while (pos < s.size() && s[pos].isDigit())
                        ++pos;
                }
            }
            bool ok = false;
            double val = s.mid(start, pos - start).toDouble(&ok);
            if (!ok || !std::isfinite(val))
                return false;
            out = AffineExpr();
            out.constant = val;
            return true;
        }

        // Parameter identifier
        if (s[pos].isLetter() || s[pos] == QLatin1Char('_')) {
            int start = pos;
            while (pos < s.size() && (s[pos].isLetterOrNumber() || s[pos] == QLatin1Char('_')))
                ++pos;
            QString ident = s.mid(start, pos - start);
            out = AffineExpr();
            out.coeffs[ident] = 1.0;
            return true;
        }

        return false;
    }
};

struct ParsedLinearEquation
{
    std::map<QString, double> coeffs; // sum(coeff * var) = rhs
    double rhs = 0.0;
};

static bool parseLinearConstraintList(const QString &exprList,
                                      std::vector<ParsedLinearEquation> &equationsOut)
{
    equationsOut.clear();
    QString trimmedAll = exprList.trimmed();
    if (trimmedAll.isEmpty())
        return true;

    const QStringList rawLines = trimmedAll.split(QRegExp("[;\\r\\n]+"));
    QStringList rawEqs;
    for (const QString &line : rawLines) {
        QString chunk = line.trimmed();
        if (chunk.isEmpty())
            continue;
        // Support comma-separated equations like "w1=w2, A2=0.5*A1"
        if (chunk.count(QLatin1Char('=')) > 1 && chunk.contains(QLatin1Char(','))) {
            const QStringList sub = chunk.split(QLatin1Char(','));
            for (const QString &part : sub) {
                if (!part.trimmed().isEmpty())
                    rawEqs.append(part.trimmed());
            }
        } else {
            rawEqs.append(chunk);
        }
    }

    for (const QString &eqStr : rawEqs) {
        int eqIdx = eqStr.indexOf(QLatin1Char('='));
        if (eqIdx <= 0 || eqIdx != eqStr.lastIndexOf(QLatin1Char('=')))
            return false;
        QString lhsStr = eqStr.left(eqIdx).trimmed();
        QString rhsStr = eqStr.mid(eqIdx + 1).trimmed();
        if (lhsStr.isEmpty() || rhsStr.isEmpty())
            return false;

        AffineExpr lhs, rhs;
        LinearSideParser lp(lhsStr), rp(rhsStr);
        if (!lp.parse(lhs) || !rp.parse(rhs))
            return false;

        ParsedLinearEquation peq;
        peq.rhs = rhs.constant - lhs.constant;
        for (const auto &kv : lhs.coeffs)
            peq.coeffs[kv.first] += kv.second;
        for (const auto &kv : rhs.coeffs)
            peq.coeffs[kv.first] -= kv.second;

        bool hasNonZeroVar = false;
        for (auto it = peq.coeffs.begin(); it != peq.coeffs.end();) {
            if (std::abs(it->second) <= 1e-15) {
                it = peq.coeffs.erase(it);
            } else {
                hasNonZeroVar = true;
                ++it;
            }
        }
        if (!hasNonZeroVar) {
            if (std::abs(peq.rhs) > 1e-10)
                return false;
            continue;
        }
        equationsOut.push_back(peq);
    }
    return true;
}

static int resolveParamNameIndex(const QString &varName, const QStringList &paramNames,
                                 unsigned d_p, bool useZeroBasedP)
{
    for (int j = 0; j < paramNames.size() && unsigned(j) < d_p; ++j) {
        if (paramNames[j] == varName)
            return j;
    }
    for (int j = 0; j < paramNames.size() && unsigned(j) < d_p; ++j) {
        if (paramNames[j].compare(varName, Qt::CaseInsensitive) == 0)
            return j;
    }
    QRegExp pRx("^[pP](\\d+)$");
    if (pRx.exactMatch(varName)) {
        int idx = pRx.cap(1).toInt();
        int mapped = useZeroBasedP ? idx : (idx - 1);
        if (mapped >= 0 && unsigned(mapped) < d_p)
            return mapped;
    }
    return -1;
}

struct CompiledLinearConstraints
{
    bool valid = true;
    std::vector<int> dep_indices;
    std::vector<double> dep_const;
    std::vector<std::vector<double>> dep_full_coeffs; // [m][j_full]

    bool isDependent(int j) const
    {
        return std::find(dep_indices.begin(), dep_indices.end(), j) != dep_indices.end();
    }
};

static CompiledLinearConstraints compileLinearConstraintsForFit(
        const QString &exprList, unsigned d_p, const QStringList &paramNames,
        const std::vector<bool> &fixedFlags, const std::vector<bool> &boundedFlags,
        const std::vector<double> &baseInternalVals,
        const std::vector<double> &internalToUserSlope,
        const std::vector<double> &internalToUserOffset)
{
    CompiledLinearConstraints out;
    if (exprList.trimmed().isEmpty())
        return out;

    std::vector<ParsedLinearEquation> eqs;
    if (!parseLinearConstraintList(exprList, eqs)) {
        out.valid = false;
        return out;
    }
    if (eqs.empty() || d_p == 0)
        return out;

    bool usesPZero = false;
    QRegExp pZeroRx("^[pP]0$");
    for (const auto &eq : eqs) {
        for (const auto &kv : eq.coeffs) {
            bool inExplicitNames = false;
            for (const QString &nm : paramNames) {
                if (nm.compare(kv.first, Qt::CaseInsensitive) == 0) {
                    inExplicitNames = true;
                    break;
                }
            }
            if (!inExplicitNames && pZeroRx.exactMatch(kv.first))
                usesPZero = true;
        }
    }

    const size_t mRows = eqs.size();
    std::vector<std::vector<double>> A(mRows, std::vector<double>(d_p, 0.0));
    std::vector<double> b(mRows, 0.0);

    for (size_t r = 0; r < mRows; ++r) {
        double rhs = eqs[r].rhs;
        for (const auto &kv : eqs[r].coeffs) {
            int j = resolveParamNameIndex(kv.first, paramNames, d_p, usesPZero);
            if (j < 0 || unsigned(j) >= d_p) {
                out.valid = false;
                return out;
            }
            const double alpha = (size_t(j) < internalToUserSlope.size()) ? internalToUserSlope[size_t(j)] : 1.0;
            const double beta = (size_t(j) < internalToUserOffset.size()) ? internalToUserOffset[size_t(j)] : 0.0;
            A[r][size_t(j)] += kv.second * alpha;
            rhs -= kv.second * beta;
        }
        // Substitute fixed parameters into RHS
        for (unsigned j = 0; j < d_p; ++j) {
            if (j < fixedFlags.size() && fixedFlags[j]) {
                double fixedVal = (j < baseInternalVals.size()) ? baseInternalVals[j] : 0.0;
                rhs -= A[r][j] * fixedVal;
                A[r][j] = 0.0;
            }
        }
        b[r] = rhs;
    }

    // Prefer unbounded non-fixed parameters as dependent pivots so box constraints stay on free params
    std::vector<int> colOrder;
    colOrder.reserve(d_p);
    for (unsigned j = 0; j < d_p; ++j) {
        bool fixed = (j < fixedFlags.size() && fixedFlags[j]);
        bool bounded = (j < boundedFlags.size() && boundedFlags[j]);
        if (!fixed && !bounded)
            colOrder.push_back(int(j));
    }
    for (unsigned j = 0; j < d_p; ++j) {
        bool fixed = (j < fixedFlags.size() && fixedFlags[j]);
        bool bounded = (j < boundedFlags.size() && boundedFlags[j]);
        if (!fixed && bounded)
            colOrder.push_back(int(j));
    }

    double bScale = 0.0;
    for (size_t r = 0; r < mRows; ++r)
        bScale = std::max(bScale, std::abs(b[r]));

    size_t pivotRow = 0;
    std::vector<int> pivotCols;
    for (int col : colOrder) {
        if (pivotRow >= mRows)
            break;
        size_t bestR = pivotRow;
        double bestAbs = std::abs(A[pivotRow][size_t(col)]);
        for (size_t r = pivotRow + 1; r < mRows; ++r) {
            double v = std::abs(A[r][size_t(col)]);
            if (v > bestAbs) {
                bestAbs = v;
                bestR = r;
            }
        }
        if (bestAbs <= 1e-12)
            continue;

        if (bestR != pivotRow) {
            std::swap(A[pivotRow], A[bestR]);
            std::swap(b[pivotRow], b[bestR]);
        }

        const double piv = A[pivotRow][size_t(col)];
        for (unsigned j = 0; j < d_p; ++j)
            A[pivotRow][j] /= piv;
        b[pivotRow] /= piv;

        for (size_t r = 0; r < mRows; ++r) {
            if (r == pivotRow)
                continue;
            const double factor = A[r][size_t(col)];
            if (std::abs(factor) <= 1e-15)
                continue;
            for (unsigned j = 0; j < d_p; ++j)
                A[r][j] -= factor * A[pivotRow][j];
            A[r][size_t(col)] = 0.0;
            b[r] -= factor * b[pivotRow];
        }

        pivotCols.push_back(col);
        ++pivotRow;
    }

    // Check residual rows for inconsistency (0 = non-zero)
    for (size_t r = pivotRow; r < mRows; ++r) {
        double maxCoeff = 0.0;
        for (unsigned j = 0; j < d_p; ++j)
            maxCoeff = std::max(maxCoeff, std::abs(A[r][j]));
        if (maxCoeff <= 1e-12 && std::abs(b[r]) > 1e-8 * std::min(1.0, bScale)) {
            out.valid = false;
            return out;
        }
    }

    out.dep_indices = pivotCols;
    out.dep_const.resize(pivotCols.size(), 0.0);
    out.dep_full_coeffs.assign(pivotCols.size(), std::vector<double>(d_p, 0.0));
    for (size_t m = 0; m < pivotCols.size(); ++m) {
        int depCol = pivotCols[m];
        out.dep_const[m] = b[m];
        for (unsigned j = 0; j < d_p; ++j) {
            if (int(j) == depCol)
                continue;
            if (std::abs(A[m][j]) > 1e-15)
                out.dep_full_coeffs[m][j] = -A[m][j];
        }
    }
    return out;
}

enum ParamBoundMode {
    BoundNone = 0,
    BoundBoth = 1,
    BoundLower = 2,
    BoundUpper = 3
};

struct DependentBoundPenalty
{
    size_t dep_slot = 0; // index into dep_indices
    double lo = -std::numeric_limits<double>::infinity();
    double hi = std::numeric_limits<double>::infinity();
    double scale = 1e5;
    double delta = 1e-9;
};

struct ConstrainedFitContext
{
    FitData *orig_data = nullptr;
    Fit::fit_function orig_f = nullptr;
    Fit::fit_function_df orig_df = nullptr;
    Fit::fit_function_fdf orig_fdf = nullptr;
    Fit::fit_function_simplex orig_fsimplex = nullptr;
    size_t n_pts = 0;
    unsigned p_full = 0;
    std::vector<int> free_to_full;
    std::vector<double> base_p;
    std::vector<ParamBoundMode> modes;
    std::vector<double> lo;
    std::vector<double> hi;
    std::vector<double> ref_scale;
    std::vector<int> dep_indices;
    std::vector<double> dep_const;
    std::vector<std::vector<double>> dep_weights; // [m][k_free]
    std::vector<DependentBoundPenalty> dep_penalties;
    gsl_vector *x_full_buf = nullptr;
    gsl_matrix *J_full_buf = nullptr;

    ~ConstrainedFitContext()
    {
        if (x_full_buf)
            gsl_vector_free(x_full_buf);
        if (J_full_buf)
            gsl_matrix_free(J_full_buf);
    }

    double mapUtoP(size_t k, double u) const
    {
        switch (modes[k]) {
        case BoundNone:
            return u;
        case BoundBoth:
            return Fit::boxedParameter(u, lo[k], hi[k]);
        case BoundLower: {
            double uc = std::max(-1e150, std::min(1e150, u));
            return lo[k] + uc * uc;
        }
        case BoundUpper: {
            double uc = std::max(-1e150, std::min(1e150, u));
            return hi[k] - uc * uc;
        }
        }
        return u;
    }

    //! u of a one-sided bound goes with the square root of the parameter
    double minSlope(size_t k) const
    {
        const double rs = (k < ref_scale.size()) ? ref_scale[k] : 0.0;
        return 1e-10 * ((rs > 0.0) ? std::min(1.0, std::sqrt(rs)) : 1.0);
    }

    double dPdU(size_t k, double u) const
    {
        switch (modes[k]) {
        case BoundNone:
            return 1.0;
        case BoundBoth:
            return Fit::boxedParameterSlope(u, lo[k], hi[k]);
        case BoundLower: {
            const double deriv = 2.0 * u, m = minSlope(k);
            return (std::abs(deriv) < m) ? (u >= 0.0 ? m : -m) : deriv;
        }
        case BoundUpper: {
            const double deriv = -2.0 * u, m = minSlope(k);
            return (std::abs(deriv) < m) ? (u >= 0.0 ? -m : m) : deriv;
        }
        }
        return 1.0;
    }

    double snapP(size_t k, double p) const
    {
        const double rs = (k < ref_scale.size()) ? ref_scale[k] : 0.0;
        return (modes[k] == BoundNone) ? p : Fit::snapToBound(p, lo[k], hi[k], rs);
    }

    //! -1 / +1 when free variable k (solver value u) is held at its lower / upper bound (the
    //! value snapP reports is the bound), 0 otherwise.
    int boundSide(size_t k, double u) const
    {
        const double rs = (k < ref_scale.size()) ? ref_scale[k] : 0.0;
        return (modes[k] == BoundNone) ? 0 : Fit::boundSide(mapUtoP(k, u), lo[k], hi[k], rs);
    }

    //! Entry of Fit::lmGradientIsStationary's kktSigns for free variable k.
    int kktSign(size_t k, double u) const { return Fit::kktSignForBound(boundSide(k, u), dPdU(k, u)); }

    void applyDependentParams(std::vector<double> &fullVec) const
    {
        for (size_t m = 0; m < dep_indices.size(); ++m) {
            double val = dep_const[m];
            for (size_t k = 0; k < free_to_full.size(); ++k)
                val += dep_weights[m][k] * fullVec[size_t(free_to_full[k])];
            fullVec[size_t(dep_indices[m])] = val;
        }
    }

    void unpackToFull(const gsl_vector *u_vec, gsl_vector *x_full) const
    {
        for (unsigned j = 0; j < p_full; ++j)
            gsl_vector_set(x_full, j, base_p[j]);
        for (size_t k = 0; k < free_to_full.size(); ++k) {
            double u = gsl_vector_get(u_vec, k);
            gsl_vector_set(x_full, free_to_full[k], mapUtoP(k, u));
        }
        for (size_t m = 0; m < dep_indices.size(); ++m) {
            double val = dep_const[m];
            for (size_t k = 0; k < free_to_full.size(); ++k)
                val += dep_weights[m][k] * gsl_vector_get(x_full, free_to_full[k]);
            gsl_vector_set(x_full, dep_indices[m], val);
        }
    }

    void evalPenaltyResidualAndSlope(size_t q, double &rOut, double &drDpDepOut) const
    {
        const DependentBoundPenalty &pen = dep_penalties[q];
        const int depIdx = dep_indices[pen.dep_slot];
        const double pDep = gsl_vector_get(x_full_buf, size_t(depIdx));
        rOut = 0.0;
        drDpDepOut = 0.0;
        if (std::isfinite(pen.lo) && pDep < pen.lo) {
            const double v = pen.lo - pDep; // > 0, dv/dpDep = -1
            const double hyp = std::hypot(v, pen.delta);
            rOut = pen.scale * (hyp - pen.delta);
            drDpDepOut = -pen.scale * (v / hyp);
        } else if (std::isfinite(pen.hi) && pDep > pen.hi) {
            const double v = pDep - pen.hi; // > 0, dv/dpDep = +1
            const double hyp = std::hypot(v, pen.delta);
            rOut = pen.scale * (hyp - pen.delta);
            drDpDepOut = pen.scale * (v / hyp);
        }
    }

    void projectJacobianToFree(const gsl_vector *u, gsl_matrix *J_free) const
    {
        for (size_t k = 0; k < free_to_full.size(); ++k) {
            int j = free_to_full[k];
            double scale = dPdU(k, gsl_vector_get(u, k));
            for (size_t i = 0; i < n_pts; ++i) {
                double df_dpk = gsl_matrix_get(J_full_buf, i, j);
                for (size_t m = 0; m < dep_indices.size(); ++m) {
                    double w = dep_weights[m][k];
                    if (w != 0.0)
                        df_dpk += gsl_matrix_get(J_full_buf, i, dep_indices[m]) * w;
                }
                gsl_matrix_set(J_free, i, k, df_dpk * scale);
            }
            for (size_t q = 0; q < dep_penalties.size(); ++q) {
                double rPen = 0.0, drDpDep = 0.0;
                evalPenaltyResidualAndSlope(q, rPen, drDpDep);
                const size_t m = dep_penalties[q].dep_slot;
                const double w = dep_weights[m][k];
                gsl_matrix_set(J_free, n_pts + q, k, drDpDep * w * scale);
            }
        }
    }

    //! undetermined (one entry per full parameter): see Fit::undeterminedColumns
    void populateFullCovariance(gsl_matrix *covarOut, double jacobianAccuracy,
                                std::vector<bool> &undetermined) const
    {
        const size_t p_free = free_to_full.size();
        undetermined.assign(p_full, false);
        if (p_free == 0 || !covarOut)
            return;

        // Build full-to-free sensitivity matrix T (p_full x p_free)
        std::vector<std::vector<double>> Tmat(p_full, std::vector<double>(p_free, 0.0));
        for (size_t k = 0; k < p_free; ++k)
            Tmat[size_t(free_to_full[k])][k] = 1.0;
        for (size_t m = 0; m < dep_indices.size(); ++m) {
            for (size_t k = 0; k < p_free; ++k)
                Tmat[size_t(dep_indices[m])][k] = dep_weights[m][k];
        }

        gsl_matrix *J_phys_free = gsl_matrix_alloc(n_pts, p_free);
        gsl_matrix *cov_free = gsl_matrix_alloc(p_free, p_free);
        if (!J_phys_free || !cov_free) {
            if (J_phys_free)
                gsl_matrix_free(J_phys_free);
            if (cov_free)
                gsl_matrix_free(cov_free);
            gsl_matrix_set_zero(covarOut);
            return;
        }
        for (size_t k = 0; k < p_free; ++k) {
            int j = free_to_full[k];
            for (size_t i = 0; i < n_pts; ++i) {
                double df_dpk = gsl_matrix_get(J_full_buf, i, j);
                for (size_t m = 0; m < dep_indices.size(); ++m) {
                    double w = dep_weights[m][k];
                    if (w != 0.0)
                        df_dpk += gsl_matrix_get(J_full_buf, i, dep_indices[m]) * w;
                }
                gsl_matrix_set(J_phys_free, i, k, df_dpk);
            }
        }
        gsl_multifit_covar(J_phys_free, 0.0, cov_free);
        const std::vector<bool> freeFlags = Fit::undeterminedColumns(J_phys_free, jacobianAccuracy);
        for (unsigned a = 0; a < p_full; ++a) {
            for (size_t k = 0; k < p_free; ++k) {
                if (freeFlags[k] && Tmat[a][k] != 0.0)
                    undetermined[a] = true;
            }
        }

        gsl_matrix_set_zero(covarOut);
        for (unsigned a = 0; a < p_full; ++a) {
            for (unsigned b = 0; b < p_full; ++b) {
                double sum = 0.0;
                for (size_t k1 = 0; k1 < p_free; ++k1) {
                    if (Tmat[a][k1] == 0.0)
                        continue;
                    for (size_t k2 = 0; k2 < p_free; ++k2) {
                        if (Tmat[b][k2] != 0.0)
                            sum += Tmat[a][k1] * gsl_matrix_get(cov_free, k1, k2) * Tmat[b][k2];
                    }
                }
                gsl_matrix_set(covarOut, a, b, sum);
            }
        }

        gsl_matrix_free(J_phys_free);
        gsl_matrix_free(cov_free);
    }

    static int eval_f(const gsl_vector *u, void *params, gsl_vector *f)
    {
        ConstrainedFitContext *ctx = static_cast<ConstrainedFitContext *>(params);
        ctx->unpackToFull(u, ctx->x_full_buf);
        gsl_vector_view fData = gsl_vector_subvector(f, 0, ctx->n_pts);
        int st = ctx->orig_f(ctx->x_full_buf, ctx->orig_data, &fData.vector);
        if (st != GSL_SUCCESS)
            return st;
        for (size_t q = 0; q < ctx->dep_penalties.size(); ++q) {
            double rPen = 0.0, drDpDep = 0.0;
            ctx->evalPenaltyResidualAndSlope(q, rPen, drDpDep);
            gsl_vector_set(f, ctx->n_pts + q, rPen);
        }
        return GSL_SUCCESS;
    }

    static int eval_df(const gsl_vector *u, void *params, gsl_matrix *J_free)
    {
        ConstrainedFitContext *ctx = static_cast<ConstrainedFitContext *>(params);
        ctx->unpackToFull(u, ctx->x_full_buf);
        int st = ctx->orig_df(ctx->x_full_buf, ctx->orig_data, ctx->J_full_buf);
        if (st != GSL_SUCCESS)
            return st;
        ctx->projectJacobianToFree(u, J_free);
        return GSL_SUCCESS;
    }

    static int eval_fdf(const gsl_vector *u, void *params, gsl_vector *f, gsl_matrix *J_free)
    {
        ConstrainedFitContext *ctx = static_cast<ConstrainedFitContext *>(params);
        ctx->unpackToFull(u, ctx->x_full_buf);
        gsl_vector_view fData = gsl_vector_subvector(f, 0, ctx->n_pts);
        int st = GSL_SUCCESS;
        if (ctx->orig_fdf) {
            st = ctx->orig_fdf(ctx->x_full_buf, ctx->orig_data, &fData.vector, ctx->J_full_buf);
        } else {
            st = ctx->orig_f(ctx->x_full_buf, ctx->orig_data, &fData.vector);
            if (st == GSL_SUCCESS)
                st = ctx->orig_df(ctx->x_full_buf, ctx->orig_data, ctx->J_full_buf);
        }
        if (st != GSL_SUCCESS)
            return st;
        for (size_t q = 0; q < ctx->dep_penalties.size(); ++q) {
            double rPen = 0.0, drDpDep = 0.0;
            ctx->evalPenaltyResidualAndSlope(q, rPen, drDpDep);
            gsl_vector_set(f, ctx->n_pts + q, rPen);
        }
        ctx->projectJacobianToFree(u, J_free);
        return GSL_SUCCESS;
    }

    static double eval_simplex(const gsl_vector *u, void *params)
    {
        ConstrainedFitContext *ctx = static_cast<ConstrainedFitContext *>(params);
        ctx->unpackToFull(u, ctx->x_full_buf);
        double cost = ctx->orig_fsimplex(ctx->x_full_buf, ctx->orig_data);
        if (!std::isfinite(cost))
            return cost;
        for (size_t q = 0; q < ctx->dep_penalties.size(); ++q) {
            double rPen = 0.0, drDpDep = 0.0;
            ctx->evalPenaltyResidualAndSlope(q, rPen, drDpDep);
            cost += rPen * rPen;
        }
        return cost;
    }
};

static void enforceDependentParameterBounds(unsigned d_p, CompiledLinearConstraints &lc,
                                            std::vector<bool> &fixedMask,
                                            std::vector<bool> &boundedMask,
                                            std::vector<double> &loInternal,
                                            std::vector<double> &hiInternal,
                                            ConstrainedFitContext &ctx)
{
    if (!lc.valid || lc.dep_indices.empty())
        return;

    // 1. Tighten free parameter bounds whenever a bounded dependent parameter depends on <= 1 free param
    bool changed = true;
    for (int pass = 0; pass < int(lc.dep_indices.size()) + 1 && changed; ++pass) {
        changed = false;
        for (size_t m = 0; m < lc.dep_indices.size(); ++m) {
            const int dep = lc.dep_indices[m];
            if (dep < 0 || unsigned(dep) >= d_p || !boundedMask[size_t(dep)])
                continue;
            const double loD = loInternal[size_t(dep)];
            const double hiD = hiInternal[size_t(dep)];
            if (!std::isfinite(loD) && !std::isfinite(hiD))
                continue;

            int nnz = 0;
            int singleJ = -1;
            for (unsigned j = 0; j < d_p; ++j) {
                if (fixedMask[j] || lc.isDependent(int(j)))
                    continue;
                if (std::abs(lc.dep_full_coeffs[m][j]) > 1e-14) {
                    ++nnz;
                    singleJ = int(j);
                }
            }
            if (nnz == 0) {
                if (std::isfinite(loD) && lc.dep_const[m] < loD)
                    lc.dep_const[m] = loD;
                if (std::isfinite(hiD) && lc.dep_const[m] > hiD)
                    lc.dep_const[m] = hiD;
            } else if (nnz == 1 && singleJ >= 0) {
                const size_t jf = size_t(singleJ);
                const double w = lc.dep_full_coeffs[m][jf];
                const double c = lc.dep_const[m];
                double newLo = loInternal[jf];
                double newHi = hiInternal[jf];
                if (w > 0.0) {
                    if (std::isfinite(loD))
                        newLo = std::max(newLo, (loD - c) / w);
                    if (std::isfinite(hiD))
                        newHi = std::min(newHi, (hiD - c) / w);
                } else {
                    if (std::isfinite(loD))
                        newHi = std::min(newHi, (loD - c) / w);
                    if (std::isfinite(hiD))
                        newLo = std::max(newLo, (hiD - c) / w);
                }
                if (std::isfinite(newLo) && std::isfinite(newHi) && newLo > newHi) {
                    const double mid = 0.5 * (newLo + newHi);
                    newLo = mid;
                    newHi = mid;
                }
                loInternal[jf] = newLo;
                hiInternal[jf] = newHi;
                if (std::isfinite(newLo))
                    ctx.base_p[jf] = std::max(ctx.base_p[jf], newLo);
                if (std::isfinite(newHi))
                    ctx.base_p[jf] = std::min(ctx.base_p[jf], newHi);
                if (Fit::isDegenerateBox(newLo, newHi)) {
                    const double fixedVal = 0.5 * (newLo + newHi);
                    ctx.base_p[jf] = fixedVal;
                    fixedMask[jf] = true;
                    for (size_t m2 = 0; m2 < lc.dep_indices.size(); ++m2) {
                        lc.dep_const[m2] += lc.dep_full_coeffs[m2][jf] * fixedVal;
                        lc.dep_full_coeffs[m2][jf] = 0.0;
                    }
                    changed = true;
                } else if (std::isfinite(newLo) || std::isfinite(newHi)) {
                    boundedMask[jf] = true;
                }
            }
        }
    }

    // 2. Project initial free guesses toward feasible polytope for multi-parameter dependent bounds
    for (int iter = 0; iter < 30; ++iter) {
        bool anyViol = false;
        for (size_t m = 0; m < lc.dep_indices.size(); ++m) {
            const int dep = lc.dep_indices[m];
            if (dep < 0 || unsigned(dep) >= d_p || !boundedMask[size_t(dep)])
                continue;
            const double loD = loInternal[size_t(dep)];
            const double hiD = hiInternal[size_t(dep)];
            double val = lc.dep_const[m];
            double norm2 = 0.0;
            for (unsigned j = 0; j < d_p; ++j) {
                if (fixedMask[j] || lc.isDependent(int(j)))
                    continue;
                const double w = lc.dep_full_coeffs[m][j];
                val += w * ctx.base_p[j];
                norm2 += w * w;
            }
            if (norm2 <= 1e-28)
                continue;
            double targetDelta = 0.0;
            if (std::isfinite(loD) && val < loD)
                targetDelta = loD - val;
            else if (std::isfinite(hiD) && val > hiD)
                targetDelta = hiD - val;
            if (std::abs(targetDelta) > 1e-12 * std::max(std::abs(val), std::abs(val + targetDelta))) {
                anyViol = true;
                const double step = targetDelta / norm2;
                for (unsigned j = 0; j < d_p; ++j) {
                    if (fixedMask[j] || lc.isDependent(int(j)))
                        continue;
                    double pj = ctx.base_p[j] + step * lc.dep_full_coeffs[m][j];
                    if (std::isfinite(loInternal[j]))
                        pj = std::max(pj, loInternal[j]);
                    if (std::isfinite(hiInternal[j]))
                        pj = std::min(pj, hiInternal[j]);
                    ctx.base_p[j] = pj;
                }
            }
        }
        if (!anyViol)
            break;
    }
}

static void registerDependentPenaltySlots(unsigned d_p, const CompiledLinearConstraints &lc,
                                          const std::vector<bool> &boundedMask,
                                          const std::vector<double> &loInternal,
                                          const std::vector<double> &hiInternal,
                                          double initResidualNorm, ConstrainedFitContext &ctx)
{
    ctx.dep_penalties.clear();
    if (!lc.valid || lc.dep_indices.empty())
        return;

    // The penalties are measured against the (weighted) data, whatever their size.
    double dataNorm = 0.0;
    for (size_t i = 0; i < ctx.orig_data->n; ++i) {
        const double v = ctx.orig_data->Y[i] / ctx.orig_data->sigma[i];
        if (std::isfinite(v))
            dataNorm = std::hypot(dataNorm, v);
    }
    double baseNorm = (std::isfinite(dataNorm) && dataNorm > 0.0) ? std::min(1.0, dataNorm) : 1.0;
    if (std::isfinite(initResidualNorm))
        baseNorm = std::max(baseNorm, initResidualNorm);
    for (size_t m = 0; m < lc.dep_indices.size(); ++m) {
        const int dep = lc.dep_indices[m];
        if (dep < 0 || unsigned(dep) >= d_p || !boundedMask[size_t(dep)])
            continue;
        const double loD = loInternal[size_t(dep)];
        const double hiD = hiInternal[size_t(dep)];
        if (!std::isfinite(loD) && !std::isfinite(hiD))
            continue;
        const double size = std::max({ std::isfinite(loD) ? std::abs(loD) : 0.0,
                                       std::isfinite(hiD) ? std::abs(hiD) : 0.0,
                                       std::abs(ctx.base_p[size_t(dep)]) });
        const double unit = (size > 0.0) ? std::min(1.0, size) : 1.0;
        double span = 1.0;
        if (std::isfinite(loD) && std::isfinite(hiD))
            span = std::max(1e-6 * unit, hiD - loD);
        else
            span = std::max({ unit, std::isfinite(loD) ? std::abs(loD) : 0.0,
                              std::isfinite(hiD) ? std::abs(hiD) : 0.0 });
        DependentBoundPenalty pen;
        pen.dep_slot = m;
        pen.lo = loD;
        pen.hi = hiD;
        pen.scale = 1e5 * baseNorm / span;
        pen.delta = 1e-9 * span;
        ctx.dep_penalties.push_back(pen);
    }
}

void registerFitJapaneseStrings()
{
    static std::once_flag s_once;
    std::call_once(s_once, []() {
        auto reg = [](const char *en, const char *ja) {
            ToriGraphFullJapaneseTranslator::registerExtraTranslation(QString::fromUtf8(en),
                                                                      QString::fromUtf8(ja));
        };
        reg("Not converged (maximum iterations reached; check the initial values)",
            "未収束(最大反復到達/初期値を確認)");
        reg("Not converged (no further improvement; check the initial values)",
            "未収束(改善が止まった/初期値を確認)");
        reg("Not converged (the data do not determine %1; check the model and the initial values)",
            "未収束(データからは %1 が決まらない/モデルと初期値を確認)");
        reg("The parameters and the curve shown are the last iterate, not a converged result.",
            "表示中のパラメータと曲線は最後の反復値で、収束した結果ではありません。");
        reg("Peak centres that left the X range of the data were confined to it.",
            "データの X 範囲の外へ出たピーク中心を範囲内に制約しました。");
        reg("Convergence", "収束");
        reg("converged", "収束");
        reg("Not converged", "未収束");
        reg("Degrees of freedom", "自由度");
        reg("DOF", "自由度");
        reg("LowerCI95", "95%下限");
        reg("UpperCI95", "95%上限");
        reg("95% CI", "95%信頼区間");
        reg("Pearson's r (x, y)", "ピアソンの r (x, y)");
        reg("%1 of %2 points with non-positive values were excluded from the log-space fit.",
            "%2 点のうち、非正値の %1 点を対数空間のフィットから除外しました。");
        reg("Apparent linear fit: no axis is logarithmic, so an ordinary linear fit was performed.",
            "見かけ線形フィット: 対数軸が無いため、通常の線形フィットを行いました。");
        reg("Apparent linear fit needs at least %1 points with positive values on the logarithmic "
            "axis, but only %2 remain after excluding non-positive values.",
            "見かけ線形フィットには対数軸で正の値をもつ点が %1 点以上必要ですが、非正値を除くと %2 "
            "点しか残りません。");
        reg("Fit Warning", "フィットの警告");
        reg("Fit failed (%1)", "フィット失敗(%1)");
        reg("(area %1)", "(面積 %1)");
        reg("(height %1)", "(ピーク高さ %1)");
    });
}

template <typename ToInternalFn>
static void mapUserBoundsToInternal(ToInternalFn &&toInternal, int j, double lo_u, double hi_u,
                                    double &loOut, double &hiOut)
{
    constexpr double kInf = std::numeric_limits<double>::infinity();
    loOut = -kInf;
    hiOut = kInf;
    if (std::isnan(lo_u))
        lo_u = -kInf;
    if (std::isnan(hi_u))
        hi_u = kInf;
    if (lo_u > hi_u)
        std::swap(lo_u, hi_u);

    const double f0 = toInternal(j, 0.0);
    if (!std::isfinite(f0)) {
        // Reciprocal-style reparameterization with a pole at 0 (e.g. lambda = +-1/t).
        const double f1 = toInternal(j, 1.0);
        if (!std::isfinite(f1) || f1 == 0.0)
            return;
        const bool posPole = (f1 > 0.0);
        if (lo_u > 0.0) {
            const double fLo = toInternal(j, lo_u);
            const double fHi = std::isfinite(hi_u) ? toInternal(j, hi_u) : 0.0;
            if (std::isfinite(fLo) && std::isfinite(fHi)) {
                loOut = std::min(fLo, fHi);
                hiOut = std::max(fLo, fHi);
            }
        } else if (lo_u == 0.0 && hi_u > 0.0) {
            const double fHi = std::isfinite(hi_u) ? toInternal(j, hi_u) : 0.0;
            if (std::isfinite(fHi)) {
                if (posPole) {
                    loOut = fHi;
                    hiOut = kInf;
                } else {
                    loOut = -kInf;
                    hiOut = fHi;
                }
            }
        } else if (hi_u < 0.0) {
            const double fHi = toInternal(j, hi_u);
            const double fLo = std::isfinite(lo_u) ? toInternal(j, lo_u) : 0.0;
            if (std::isfinite(fLo) && std::isfinite(fHi)) {
                loOut = std::min(fLo, fHi);
                hiOut = std::max(fLo, fHi);
            }
        } else if (hi_u == 0.0 && lo_u < 0.0) {
            const double fLo = std::isfinite(lo_u) ? toInternal(j, lo_u) : 0.0;
            if (std::isfinite(fLo)) {
                if (posPole) {
                    loOut = -kInf;
                    hiOut = fLo;
                } else {
                    loOut = fLo;
                    hiOut = kInf;
                }
            }
        }
        // Intervals straddling 0 map to a disconnected set in internal space; leave unbounded
        // rather than inverting into the complement.
        return;
    }

    const double f1 = toInternal(j, 1.0);
    const bool decreasing = std::isfinite(f1) && (f1 < f0);
    if (std::isfinite(lo_u) && std::isfinite(hi_u)) {
        double a = toInternal(j, lo_u);
        double b = toInternal(j, hi_u);
        if (std::isfinite(a) && std::isfinite(b)) {
            if (a > b)
                std::swap(a, b);
            loOut = a;
            hiOut = b;
        }
    } else if (std::isfinite(lo_u)) {
        const double a = toInternal(j, lo_u);
        if (std::isfinite(a)) {
            if (decreasing)
                hiOut = a;
            else
                loOut = a;
        }
    } else if (std::isfinite(hi_u)) {
        const double b = toInternal(j, hi_u);
        if (std::isfinite(b)) {
            if (decreasing)
                loOut = b;
            else
                hiOut = b;
        }
    }
}

} // namespace

void Fit::registerJapaneseStrings()
{
    registerFitJapaneseStrings();
}

void Fit::setStraightLinePearson(const std::vector<double> &x, const std::vector<double> &y)
{
    d_straight_line_fit = true;
    d_line_pearson_r = std::numeric_limits<double>::quiet_NaN();
    const size_t n = std::min(x.size(), y.size());
    if (n < 2)
        return;
    double mx = 0.0, my = 0.0;
    for (size_t i = 0; i < n; ++i) {
        mx += x[i];
        my += y[i];
    }
    mx /= double(n);
    my /= double(n);
    double sxy = 0.0, sxx = 0.0, syy = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const double dx = x[i] - mx;
        const double dy = y[i] - my;
        sxy += dx * dy;
        sxx += dx * dx;
        syy += dy * dy;
    }
    if (!(sxx > 0.0) || !(syy > 0.0) || !std::isfinite(sxy))
        return;
    d_line_pearson_r = qBound(-1.0, sxy / std::sqrt(sxx * syy), 1.0);
}

namespace {

// The Jacobian the LM solver holds at its current point, for the convergence tests below. GSL 1
// exposes it (s->J); GSL 2 only copies it out (gsl_multifit_fdfsolver_jac). The copy goes into a
// buffer kept per thread and reallocated only when n x p changes: the tests run after every
// step, and an n x p allocation on each call (3.2 MB for 100 000 points and 4 parameters) cost
// about as much as the step itself. Returns nullptr when the Jacobian is not available.
const gsl_matrix *lmSolverJacobian(gsl_multifit_fdfsolver *s, size_t n, size_t p)
{
#if GSL_MAJOR_VERSION < 2
    Q_UNUSED(n)
    Q_UNUSED(p)
    return s->J;
#else
    struct Workspace
    {
        gsl_matrix *J = nullptr;
        ~Workspace()
        {
            if (J)
                gsl_matrix_free(J);
        }
    };
    thread_local Workspace ws;
    if (!ws.J || ws.J->size1 != n || ws.J->size2 != p) {
        if (ws.J)
            gsl_matrix_free(ws.J);
        ws.J = gsl_matrix_alloc(n, p);
        if (!ws.J)
            return nullptr;
    }
    if (gsl_multifit_fdfsolver_jac(s, ws.J) != GSL_SUCCESS)
        return nullptr;
    return ws.J;
#endif
}

// Euclidean norm of every column of J and, when f is given, the dot product of every column
// with f, in one pass over the rows (gsl_blas_dnrm2 / ddot on each column walked the n x p
// matrix p times with a stride, and dnrm2 divides on every element). The dot products add the
// same terms in the same order as gsl_blas_ddot. A plain sum of squares can underflow or
// overflow where dnrm2 (which rescales) does not; such a column is measured with dnrm2.
void lmJacobianColumnStats(const gsl_matrix *J, const gsl_vector *f, std::vector<double> &norms,
                           std::vector<double> *dots)
{
    const size_t n = J->size1;
    const size_t p = J->size2;
    std::vector<double> ssq(p, 0.0);
    norms.assign(p, 0.0);
    if (dots)
        dots->assign(p, 0.0);
    for (size_t i = 0; i < n; ++i) {
        const double *row = J->data + i * J->tda;
        const double fi = f ? f->data[i * f->stride] : 0.0;
        for (size_t j = 0; j < p; ++j) {
            const double v = row[j];
            ssq[j] += v * v;
            if (dots)
                (*dots)[j] += v * fi;
        }
    }
    for (size_t j = 0; j < p; ++j) {
        // 1e-290 .. 1e290: no element square underflowed to nothing or overflowed
        if (std::isfinite(ssq[j]) && ssq[j] > 1e-290 && ssq[j] < 1e290) {
            norms[j] = std::sqrt(ssq[j]);
        } else {
            gsl_vector_const_view col = gsl_matrix_const_column(J, j);
            norms[j] = gsl_blas_dnrm2(&col.vector);
        }
    }
}

} // namespace

bool Fit::lmGradientIsStationary(gsl_multifit_fdfsolver *s, double gtol,
                                 const std::vector<int> *kktSigns)
{
    // MINPACK-style scale-invariant gradient test: the cosine of the angle between the residual
    // vector f and every column of the Jacobian must be small at a stationary point.
    if (!s || !s->f || !s->x)
        return false;
    const size_t n = s->f->size;
    const size_t p = s->x->size;
    const double fnorm = gsl_blas_dnrm2(s->f);
    if (!std::isfinite(fnorm))
        return false;
    if (fnorm == 0.0)
        return true;
    const gsl_matrix *J = lmSolverJacobian(s, n, p);
    if (!J)
        return false;
    std::vector<double> colNorm, colDot;
    lmJacobianColumnStats(J, s->f, colNorm, &colDot);
    bool stationary = true;
    for (size_t j = 0; j < p && stationary; ++j) {
        const double cnorm = colNorm[j];
        if (!(cnorm > 0.0))
            continue; // a parameter without influence cannot move the fit any further
        const double dot = colDot[j];
        const double cosAngle = std::abs(dot) / (cnorm * fnorm);
        if (!std::isfinite(cosAngle)) {
            stationary = false;
        } else if (cosAngle > gtol) {
            // A variable held at a bound is stationary when the descent direction (-dot)
            // points out of the box: the bound, not the gradient, stops it (KKT condition).
            const int sgn = (kktSigns && j < kktSigns->size()) ? (*kktSigns)[j] : 0;
            if (!(sgn != 0 && double(sgn) * dot >= 0.0))
                stationary = false;
        }
    }
    return stationary;
}

bool Fit::lmStepConverged(gsl_multifit_fdfsolver *s, const gsl_vector *dx, const gsl_vector *x,
                          double tol, const std::vector<int> *kktSigns)
{
    if (!dx || !x)
        return false;
    // Relative step test: the same for data of any size.
    if (gsl_multifit_test_delta(dx, x, 0.0, tol) == GSL_SUCCESS)
        return true;
    // The absolute part (GSL's epsabs) lets a parameter that sits at 0 converge, but on its own
    // it also accepts any step of parameters far below tol. Such a step must also be small
    // against the whole parameter vector, measured by what each parameter does to the model
    // (MINPACK's xtol test ||D dx|| <= tol ||D x||, D_j = norm of Jacobian column j): this does
    // not depend on the units or the size of the data.
    if (gsl_multifit_test_delta(dx, x, tol, tol) != GSL_SUCCESS)
        return false;
    if (!s || !s->f || dx->size != x->size || x->size != s->x->size)
        return false;
    const size_t n = s->f->size;
    const size_t p = x->size;
    const gsl_matrix *J = lmSolverJacobian(s, n, p);
    if (!J)
        return false;
    std::vector<double> colNorm;
    lmJacobianColumnStats(J, nullptr, colNorm, nullptr);
    double dxNorm2 = 0.0, xNorm2 = 0.0;
    for (size_t j = 0; j < p; ++j) {
        const double d = colNorm[j];
        const double dd = d * gsl_vector_get(dx, j);
        const double dxj = d * gsl_vector_get(x, j);
        dxNorm2 += dd * dd;
        xNorm2 += dxj * dxj;
    }
    if (!std::isfinite(dxNorm2) || !std::isfinite(xNorm2))
        return false;
    if (xNorm2 > 0.0)
        return std::sqrt(dxNorm2) <= tol * std::sqrt(xNorm2);
    // every parameter is 0 or has no influence: the gradient decides
    return lmGradientIsStationary(s, 1e-4, kktSigns);
}

double Fit::snapToBound(double p, double lo, double hi, double refScale)
{
    const bool hasLo = std::isfinite(lo);
    const bool hasHi = std::isfinite(hi);
    if (hasLo && hasHi) {
        const double span = std::max(0.0, hi - lo);
        if (p <= lo + 1e-6 * span)
            return lo;
        if (p >= hi - 1e-6 * span)
            return hi;
        return std::max(lo, std::min(hi, p));
    }
    const double zeroBase =
            (std::isfinite(refScale) && std::abs(refScale) > 0.0) ? std::abs(refScale) : 1.0;
    if (hasLo) {
        const double tol = (std::abs(lo) > 0.0) ? (1e-7 * std::abs(lo)) : (1e-10 * zeroBase);
        if (p <= lo + tol)
            return lo;
        return std::max(lo, p);
    }
    if (hasHi) {
        const double tol = (std::abs(hi) > 0.0) ? (1e-7 * std::abs(hi)) : (1e-10 * zeroBase);
        if (p >= hi - tol)
            return hi;
        return std::min(hi, p);
    }
    return p;
}

int Fit::boundSide(double p, double lo, double hi, double refScale)
{
    const double snapped = snapToBound(p, lo, hi, refScale);
    if (std::isfinite(lo) && snapped == lo)
        return -1;
    if (std::isfinite(hi) && snapped == hi)
        return 1;
    return 0;
}

int Fit::kktSignForBound(int side, double dPdU)
{
    // A step -g_u in u moves p by -g_u * dPdU; the bound blocks it when it points out of the
    // box: at the lower bound when g_u * dPdU >= 0, at the upper bound when g_u * dPdU <= 0.
    if (side == 0 || dPdU == 0.0 || !std::isfinite(dPdU))
        return 0;
    return (dPdU > 0.0 ? 1 : -1) * (side < 0 ? 1 : -1);
}

namespace {
// Range of the solver variable u of a box [lo, hi]: e^(-2 u) stays a normal number, so values
// down to 1e-304 of the width from a bound can be reached.
const double kMaxBoxSolver = 350.0;

// Inverse of Fit::boxedParameter.
double boxToSolver(double p, double lo, double hi)
{
    const double half = 0.5 * hi - 0.5 * lo;
    const double fromMid = (p - 0.5 * (lo + hi)) / half;
    const double u = (std::abs(fromMid) < 0.5) ? std::atanh(fromMid)
                                               : 0.5 * std::log((p - lo) / (hi - p));
    return std::max(-kMaxBoxSolver, std::min(kMaxBoxSolver, u));
}
} // namespace

double Fit::boxedParameter(double u, double lo, double hi)
{
    const double uc = std::max(-kMaxBoxSolver, std::min(kMaxBoxSolver, u));
    const double half = 0.5 * hi - 0.5 * lo;
    if (std::abs(uc) < 0.5493) // tanh(u) < 0.5
        return 0.5 * (lo + hi) + half * std::tanh(uc);
    return (uc < 0.0) ? lo + half * (2.0 / (1.0 + std::exp(-2.0 * uc)))
                      : hi - half * (2.0 / (1.0 + std::exp(2.0 * uc)));
}

double Fit::boxedParameterSlope(double u, double lo, double hi)
{
    const double uc = std::max(-kMaxBoxSolver, std::min(kMaxBoxSolver, u));
    const double t = 1.0 / (1.0 + std::exp(2.0 * std::abs(uc))); // distance from the bound / width
    return std::max(1e-290, (0.5 * hi - 0.5 * lo) * (4.0 * t * (1.0 - t)));
}

bool Fit::isDegenerateBox(double lo, double hi)
{
    return std::isfinite(lo) && std::isfinite(hi)
            && std::abs(hi - lo) <= 1e-15 * std::max(std::abs(lo), std::abs(hi));
}

double Fit::boxedStartValue(double p, double lo, double hi)
{
    if (p > lo && p < hi)
        return boxToSolver(p, lo, hi);
    const double margin = 1e-4 * (hi - lo);
    return boxToSolver((p <= lo) ? lo + margin : hi - margin, lo, hi);
}

std::vector<int> Fit::settleAtBounds(gsl_multifit_fdfsolver *s, gsl_multifit_function_fdf *fdf,
                                     const std::vector<BoxedVariable> &box, int maxIterations,
                                     int *iterations)
{
    const size_t n = fdf->n;
    const size_t p = fdf->p;
    std::vector<int> sides(p, 0);
    std::vector<double> par(p);
    bool nearBound = false;
    for (size_t k = 0; k < p; ++k) {
        par[k] = box[k].toParameter(gsl_vector_get(s->x, k));
        sides[k] = boundSide(par[k], box[k].lo, box[k].hi, box[k].refScale);
        // An LM that stopped short may be stuck where the transform is almost flat (started at
        // 1e-12 with the bound 0).
        nearBound = nearBound || sides[k] != 0
                || (d_convergence == NoProgress
                    && (std::isfinite(box[k].lo) || std::isfinite(box[k].hi)));
    }
    if (!nearBound)
        return sides;

    std::vector<double> uCur(p), uTry(p), fCur(n), fTry(n), jac(n * p), colNorm, colDot;
    gsl_vector_view uCurV = gsl_vector_view_array(uCur.data(), p);
    gsl_vector_view uTryV = gsl_vector_view_array(uTry.data(), p);
    gsl_vector_view fCurV = gsl_vector_view_array(fCur.data(), n);
    gsl_vector_view fTryV = gsl_vector_view_array(fTry.data(), n);
    gsl_matrix_view jacV = gsl_matrix_view_array(jac.data(), n, p);
    gsl_vector_memcpy(&uCurV.vector, s->x);
    gsl_vector_memcpy(&fCurV.vector, s->f);
    double ss = 0.0;
    gsl_blas_ddot(&fCurV.vector, &fCurV.vector, &ss);

    auto boundValue = [&](size_t k, int side) { return side < 0 ? box[k].lo : box[k].hi; };
    auto toSolver = [&](size_t k, double val) {
        const bool hasLo = std::isfinite(box[k].lo);
        const bool hasHi = std::isfinite(box[k].hi);
        if (hasLo && hasHi)
            return boxToSolver(val, box[k].lo, box[k].hi);
        if (hasLo)
            return std::sqrt(std::max(0.0, val - box[k].lo));
        if (hasHi)
            return std::sqrt(std::max(0.0, box[k].hi - val));
        return val;
    };
    auto trialSumOfSquares = [&]() {
        double v = 0.0;
        if (fdf->f(&uTryV.vector, fdf->params, &fTryV.vector) != GSL_SUCCESS)
            return std::numeric_limits<double>::infinity();
        gsl_blas_ddot(&fTryV.vector, &fTryV.vector, &v);
        return std::isfinite(v) ? v : std::numeric_limits<double>::infinity();
    };
    // Jacobian with respect to the parameters (not the solver variables) at uCur.
    double modelSq = 0.0;
    auto updateJacobian = [&]() {
        if (fdf->df(&uCurV.vector, fdf->params, &jacV.matrix) != GSL_SUCCESS)
            return false;
        for (size_t k = 0; k < p; ++k) {
            const double d = box[k].dPdU(uCur[k]);
            for (size_t i = 0; i < n; ++i)
                jac[i * p + k] /= d;
        }
        lmJacobianColumnStats(&jacV.matrix, &fCurV.vector, colNorm, &colDot);
        modelSq = 0.0;
        for (size_t k = 0; k < p; ++k) {
            if (!std::isfinite(colNorm[k]) || !std::isfinite(colDot[k]))
                return false;
            modelSq += colNorm[k] * colNorm[k] * par[k] * par[k];
        }
        return true;
    };
    // The parameters near a bound go to the bound unless that makes the fit worse.
    bool changed = false;
    auto snapNearBounds = [&]() {
        bool allHeld = true;
        for (size_t k = 0; k < p; ++k) {
            const int side = boundSide(par[k], box[k].lo, box[k].hi, box[k].refScale);
            if (side == 0 || par[k] == boundValue(k, side))
                continue;
            uTry = uCur;
            uTry[k] = toSolver(k, boundValue(k, side));
            const double v = trialSumOfSquares();
            if (v <= ss * (1.0 + 1e-9) + 1e-26 * modelSq) {
                par[k] = boundValue(k, side);
                uCur = uTry;
                fCur = fTry;
                ss = v;
                changed = true;
            } else {
                allHeld = false;
            }
        }
        return allHeld;
    };

    if (!updateJacobian())
        return sides;
    const bool allHeld = snapNearBounds();
    bool refine = false;
    bool moved = false;
    bool settled = false;
    double lambda = 0.0;
    double lastStep = std::numeric_limits<double>::infinity();
    for (int iter = 0;; ++iter) {
        if (!updateJacobian())
            break;
        // Variables that may move: all but those at a bound with the descent pointing outwards.
        std::vector<size_t> freeVars;
        double cosMax = 0.0;
        for (size_t k = 0; k < p; ++k) {
            if (!(colNorm[k] > 0.0) || (par[k] == box[k].lo && colDot[k] >= 0.0)
                || (par[k] == box[k].hi && colDot[k] <= 0.0))
                continue;
            freeVars.push_back(k);
            if (ss > 0.0)
                cosMax = std::max(cosMax, std::abs(colDot[k]) / (colNorm[k] * std::sqrt(ss)));
        }
        if (freeVars.empty() || cosMax <= 1e-12 || sumOfSquaresNegligible(ss, modelSq)) {
            settled = true;
            break;
        }
        if (iter == 0) {
            refine = !allHeld || cosMax > 1e-4;
            if (!refine)
                break;
        }
        if (iter >= maxIterations) {
            if (cosMax > 1e-4 && d_convergence == Converged)
                d_convergence = MaxIterationsReached;
            refine = false;
            break;
        }
        if (iterations)
            ++*iterations;

        // Normal equations in the variables q = |J_k| dp_k (unit diagonal).
        const size_t m = freeVars.size();
        std::vector<double> gram(m * m, 0.0);
        for (size_t i = 0; i < n; ++i) {
            const double *row = jac.data() + i * p;
            for (size_t a = 0; a < m; ++a) {
                const double va = row[freeVars[a]] / colNorm[freeVars[a]];
                for (size_t b = a; b < m; ++b)
                    gram[a * m + b] += va * (row[freeVars[b]] / colNorm[freeVars[b]]);
            }
        }
        for (size_t a = 0; a < m; ++a) {
            for (size_t b = 0; b < a; ++b)
                gram[a * m + b] = gram[b * m + a];
        }

        bool accepted = false;
        std::vector<double> parTry;
        for (;; lambda = (lambda > 0.0) ? 10.0 * lambda : 1e-8) {
            if (lambda > 1e12)
                break;
            // Damped step; a variable that would leave the box stops at the bound and the
            // others are solved for again.
            std::vector<double> q(m, 0.0);
            std::vector<int> stop(m, 0);
            bool solved = true;
            for (bool again = true; again && solved;) {
                again = false;
                std::vector<size_t> act;
                for (size_t a = 0; a < m; ++a) {
                    if (stop[a] == 0)
                        act.push_back(a);
                }
                if (act.empty())
                    break;
                const size_t r = act.size();
                std::vector<double> mat(r * r), rhs(r), sol(r);
                for (size_t a = 0; a < r; ++a) {
                    const size_t ka = freeVars[act[a]];
                    rhs[a] = -colDot[ka] / colNorm[ka];
                    for (size_t b = 0; b < m; ++b) {
                        if (stop[b] != 0)
                            rhs[a] -= gram[act[a] * m + b] * q[b];
                    }
                    for (size_t b = 0; b < r; ++b)
                        mat[a * r + b] = gram[act[a] * m + act[b]] + (a == b ? lambda : 0.0);
                }
                gsl_matrix_view matV = gsl_matrix_view_array(mat.data(), r, r);
                gsl_vector_view rhsV = gsl_vector_view_array(rhs.data(), r);
                gsl_vector_view solV = gsl_vector_view_array(sol.data(), r);
                std::vector<size_t> permData(r);
                gsl_permutation perm = { r, permData.data() };
                int signum = 0;
                solved = gsl_linalg_LU_decomp(&matV.matrix, &perm, &signum) == GSL_SUCCESS;
                for (size_t a = 0; a < r && solved; ++a)
                    solved = std::abs(mat[a * r + a]) > 0.0; // singular: more damping
                solved = solved
                        && gsl_linalg_LU_solve(&matV.matrix, &perm, &rhsV.vector, &solV.vector)
                                == GSL_SUCCESS;
                for (size_t a = 0; a < r && solved; ++a) {
                    const size_t k = freeVars[act[a]];
                    const double next = par[k] + sol[a] / colNorm[k];
                    solved = std::isfinite(next);
                    q[act[a]] = sol[a];
                    if (solved && (next < box[k].lo || next > box[k].hi)) {
                        stop[act[a]] = (next < box[k].lo) ? -1 : 1;
                        q[act[a]] = (boundValue(k, stop[act[a]]) - par[k]) * colNorm[k];
                        again = true;
                    }
                }
            }
            if (!solved)
                continue;
            parTry = par;
            uTry = uCur;
            for (size_t a = 0; a < m; ++a) {
                const size_t k = freeVars[a];
                parTry[k] = (stop[a] != 0) ? boundValue(k, stop[a])
                                           : (par[k] + q[a] / colNorm[k]);
                uTry[k] = toSolver(k, parTry[k]);
            }
            const double v = trialSumOfSquares();
            if (v < ss) {
                ss = v;
                accepted = true;
                break;
            }
        }
        if (!accepted) {
            settled = cosMax <= 1e-4 || lastStep <= 1e-4;
            break;
        }
        double step2 = 0.0;
        double size2 = 0.0;
        for (size_t k = 0; k < p; ++k) {
            const double d = colNorm[k] * (parTry[k] - par[k]);
            step2 += d * d;
            size2 += colNorm[k] * colNorm[k] * parTry[k] * parTry[k];
        }
        lastStep = (size2 > 0.0) ? std::sqrt(step2 / size2) : 0.0;
        par = parTry;
        uCur = uTry;
        fCur = fTry;
        moved = true;
        changed = true;
        lambda = (lambda > 1e-8) ? 0.1 * lambda : 0.0;
        if (lastStep <= 1e-8) {
            settled = true;
            break;
        }
    }
    // Without a single accepted step an earlier "converged" does not hold either, except at the
    // rounding of an exact fit.
    if (refine && (moved || (!settled && ss > 1e-20 * modelSq)))
        d_convergence = settled ? Converged : NoProgress;
    snapNearBounds();

    if (changed)
        gsl_multifit_fdfsolver_set(s, fdf, &uCurV.vector);
    for (size_t k = 0; k < p; ++k)
        sides[k] = (par[k] == box[k].lo) ? -1 : ((par[k] == box[k].hi) ? 1 : 0);
    return sides;
}

void Fit::addBoundNote(const QString &name, double value)
{
    const QString note = tr("%1 = %2 is at a bound of its allowed range.")
                                 .arg(name)
                                 .arg(QLocale().toString(value, 'g', d_prec));
    if (!d_fit_notes.contains(note))
        d_fit_notes << note;
}

QString Fit::convergenceMessage() const
{
    switch (d_convergence) {
    case MaxIterationsReached:
        return tr("Not converged (maximum iterations reached; check the initial values)");
    case NoProgress:
        return tr("Not converged (no further improvement; check the initial values)");
    case Undetermined:
        return tr("Not converged (the data do not determine %1; check the model and the initial "
                  "values)")
                .arg(d_undetermined_names.join(QStringLiteral(", ")));
    case TooFewPoints:
        return tooFewPointsMessage(d_points_needed);
    case Failed:
        return tr("Not converged (the fit failed: the model gave no finite values at the "
                  "parameters the solver reached; check the initial values)");
    case Converged:
        break;
    }
    return QString();
}

QString Fit::tooFewPointsMessage(int needed)
{
    return tr("You need at least %1 points in order to perform this operation!").arg(needed);
}

void Fit::markUndeterminedFlags(const std::vector<bool> &flags)
{
    for (size_t j = 0; j < flags.size() && j < size_t(d_param_names.size()); ++j) {
        if (flags[j] && !isParameterFixed(int(j)))
            markUndetermined(int(j), d_param_names[int(j)]);
    }
}

void Fit::clearUndetermined()
{
    d_undetermined.clear();
    d_undetermined_names.clear();
}

void Fit::markUndetermined(int index, const QString &name)
{
    if (index >= 0) {
        if (size_t(index) >= d_undetermined.size())
            d_undetermined.resize(size_t(index) + 1, false);
        d_undetermined[size_t(index)] = true;
    }
    if (!d_undetermined_names.contains(name))
        d_undetermined_names << name;
    if (d_convergence == Converged)
        d_convergence = Undetermined;
}

bool Fit::isUndetermined(int index) const
{
    return index >= 0 && size_t(index) < d_undetermined.size() && d_undetermined[size_t(index)];
}

std::vector<bool> Fit::undeterminedColumns(const gsl_matrix *J, double relTol)
{
    const size_t n = J->size1;
    std::vector<bool> flags(J->size2, false);
    std::vector<double> norm(J->size2, 0.0);
    std::vector<size_t> cols;
    for (size_t c = 0; c < J->size2; ++c) {
        gsl_vector_const_view col = gsl_matrix_const_column(J, c);
        norm[c] = gsl_blas_dnrm2(&col.vector);
        if (norm[c] > 0.0 && std::isfinite(norm[c]))
            cols.push_back(c);
        else
            flags[c] = true;
    }
    const size_t m = cols.size();
    if (m < 2)
        return flags;
    if (n < m) {
        flags.assign(J->size2, true);
        return flags;
    }

    // Columns of unit length: their size depends on the units of the parameters only. The square
    // root of sum_k (V_jk / s_k)^2 is 1 over the part of column j that the others leave.
    std::vector<double> qr(n * m), tau(m), r(m * m, 0.0), v(m * m), sv(m), work(m);
    for (size_t i = 0; i < n; ++i) {
        for (size_t c = 0; c < m; ++c)
            qr[i * m + c] = gsl_matrix_get(J, i, cols[c]) / norm[cols[c]];
    }
    gsl_matrix_view qrView = gsl_matrix_view_array(qr.data(), n, m);
    gsl_vector_view tauView = gsl_vector_view_array(tau.data(), m);
    gsl_matrix_view rView = gsl_matrix_view_array(r.data(), m, m);
    gsl_matrix_view vView = gsl_matrix_view_array(v.data(), m, m);
    gsl_vector_view svView = gsl_vector_view_array(sv.data(), m);
    gsl_vector_view workView = gsl_vector_view_array(work.data(), m);
    if (gsl_linalg_QR_decomp(&qrView.matrix, &tauView.vector) != GSL_SUCCESS)
        return flags;
    for (size_t a = 0; a < m; ++a) {
        for (size_t b = a; b < m; ++b)
            r[a * m + b] = qr[a * m + b];
    }
    if (gsl_linalg_SV_decomp(&rView.matrix, &vView.matrix, &svView.vector, &workView.vector)
        != GSL_SUCCESS)
        return flags;
    const double floor = 4.0 * std::numeric_limits<double>::epsilon() * sv[0];
    for (size_t a = 0; a < m; ++a) {
        double sum = 0.0;
        for (size_t k = 0; k < m; ++k) {
            const double q = v[a * m + k] / std::max(sv[k], floor);
            sum += q * q;
        }
        if (!(sum * relTol * relTol < 1.0))
            flags[cols[a]] = true;
    }
    return flags;
}

double Fit::limitedStep(double h,
                        const std::function<bool(double, double &, double &, double &)> &probe)
{
    double step = h;
    for (int i = 0; i < 16; ++i) {
        double change = 0.0, bend = 0.0, size = 0.0;
        if (probe(step, change, bend, size) && std::isfinite(change) && std::isfinite(bend)) {
            // lost in the rounding of the values: the last longer step was better
            if (!(change > 1e4 * std::numeric_limits<double>::epsilon() * size))
                return (i == 0) ? h : 10.0 * step;
            if (bend <= 1e-2 * change)
                return step;
        }
        step *= 0.1;
    }
    return h;
}

QStringList Fit::fitNotes() const
{
    QStringList notes = d_fit_notes;
    if (!d_weighting_note.isEmpty() && !notes.contains(d_weighting_note))
        notes << d_weighting_note;
    return notes;
}

int Fit::degreesOfFreedom() const
{
    return effectivePointCount() - effectiveFreeParameters();
}

double Fit::parameterStdError(int i) const
{
    if (i < 0 || unsigned(i) >= d_p || !covar)
        return std::numeric_limits<double>::quiet_NaN();
    if (!std::isfinite(chi_2) || chi_2 < 0.0)
        return std::numeric_limits<double>::quiet_NaN();
    if (isParameterFixed(i))
        return 0.0;
    if (isUndetermined(i))
        return std::numeric_limits<double>::quiet_NaN();
    const bool scaled = (d_y_error_source == UnknownErrors || d_scale_errors);
    if (scaled && degreesOfFreedom() <= 0)
        return std::numeric_limits<double>::quiet_NaN();
    const double v = effectiveCovarScale() * gsl_matrix_get(covar, size_t(i), size_t(i));
    if (!std::isfinite(v))
        return std::numeric_limits<double>::quiet_NaN();
    return std::sqrt(std::max(0.0, v));
}

double Fit::studentTQuantile(double p, int dof)
{
    if (dof <= 0 || !(p > 0.0) || !(p < 1.0))
        return std::numeric_limits<double>::quiet_NaN();
    return gsl_cdf_tdist_Pinv(p, double(dof));
}

bool Fit::parameterConfidenceInterval(int i, double level, double *lo, double *hi) const
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    if (lo)
        *lo = nan;
    if (hi)
        *hi = nan;
    if (i < 0 || size_t(i) >= d_results.size() || !std::isfinite(d_results[size_t(i)]))
        return false;
    const int dof = degreesOfFreedom();
    const double se = parameterStdError(i);
    if (dof <= 0 || !std::isfinite(se))
        return false;
    const double t = studentTQuantile(0.5 + 0.5 * std::clamp(level, 0.0, 0.999999), dof);
    if (!std::isfinite(t))
        return false;
    if (lo)
        *lo = d_results[size_t(i)] - t * se;
    if (hi)
        *hi = d_results[size_t(i)] + t * se;
    return true;
}

Fit::Fit(ApplicationWindow *parent, Graph *g, QString name)
    : Filter(parent, g, name), scripted(ScriptingLangManager::newEnv("muParser", parent))
{
    registerFitJapaneseStrings();
    d_p = 0;
    d_curveColor = ColorButton::color(1);
    d_solver = ScaledLevenbergMarquardt;
    // 1e-4 (the old SciDAVis default) stopped LM while parameters still moved in the 4th digit;
    // 1e-6 costs a few extra iterations near the minimum, where LM converges quadratically.
    d_tolerance = 1e-6;
    d_gen_function = true;
    d_points = 100;
    d_max_iterations = 1000;
    d_curve = 0;
    d_formula = QString();
    d_explanation = QString();
    d_y_error_source = UnknownErrors;
    d_y_error_dataset = QString();
    d_prec = parent->fit_output_precision;
    d_init_err = false;
    chi_2 = -1;
    d_scale_errors = false;
    d_sort_data = true;
    d_initial_guesses_set = false;
}

vector<double> Fit::fitGslMultifit(int &iterations, int &status)
{
    vector<double> result(d_p);
    d_convergence = Converged;
    clearUndetermined();
    d_last_iterations = 0;
    d_covar_scaled = false;
    if (covar)
        gsl_matrix_set_zero(covar);

    const std::vector<double> weightsVec = computeWeightsVector();
    applyWeightsToErrorVector(weightsVec);

    auto populateYFit = [this](const gsl_vector *f_vec, const std::vector<double> &solverPar) {
        bool anyExcluded = false;
        d_y_fit.resize(d_x.size());
        for (size_t i = 0; i < d_x.size(); ++i) {
            if (std::isfinite(d_y_errors[i]) && d_y_errors[i] > 0.0) {
                d_y_fit[i] = d_y[i] + gsl_vector_get(f_vec, i) * d_y_errors[i];
            } else {
                d_y_fit[i] = std::numeric_limits<double>::quiet_NaN();
                anyExcluded = true;
            }
        }
        if (anyExcluded && !solverPar.empty()) {
            const bool oldGen = d_gen_function;
            const int oldPts = d_points;
            d_gen_function = false;
            d_points = int(d_x.size());
            std::vector<double> X_tmp(d_x.size()), Y_tmp(d_x.size());
            if (evaluateModelCurve(solverPar, X_tmp, Y_tmp) && Y_tmp.size() == d_x.size()) {
                for (size_t i = 0; i < d_x.size(); ++i) {
                    if (!std::isfinite(d_y_fit[i]))
                        d_y_fit[i] = Y_tmp[i];
                }
            }
            d_gen_function = oldGen;
            d_points = oldPts;
        }
    };

    // declare input data
    struct FitData data = { d_x.size(), size_t(d_p), d_x.data(), d_y.data(), d_y_errors.data(),
                            this };

    // See d_stop_when_stalled: chi^2 came down by less than 0.1 % in the last 25 iterations. The
    // limit rises by as much every 25 iterations: a Gaussian on a decay moves its centre away
    // without end, with less and less gain.
    double chi2Before = std::numeric_limits<double>::infinity();
    auto stalled = [&](const gsl_vector *residuals) {
        if (!d_stop_when_stalled || iterations % 25 != 0)
            return false;
        double chi2 = 0.0;
        gsl_blas_ddot(residuals, residuals, &chi2);
        const bool noGain = std::isfinite(chi2Before)
                && chi2 > (1.0 - 1e-3 * (iterations / 25)) * chi2Before;
        chi2Before = chi2;
        return noGain;
    };

    const gsl_multifit_fdfsolver_type *T = nullptr;
    switch (d_solver) {
    case ScaledLevenbergMarquardt:
        T = gsl_multifit_fdfsolver_lmsder;
        break;
    case UnscaledLevenbergMarquardt:
        T = gsl_multifit_fdfsolver_lmder;
        break;
    default:
        T = gsl_multifit_fdfsolver_lmsder;
        break;
    }

    if (hasActiveConstraints()) {
        ConstrainedFitContext ctx;
        ctx.orig_data = &data;
        ctx.orig_f = d_f;
        ctx.orig_df = d_df;
        ctx.orig_fdf = d_fdf;
        ctx.orig_fsimplex = d_fsimplex;
        ctx.n_pts = d_x.size();
        ctx.p_full = d_p;
        ctx.base_p.resize(d_p, 0.0);
        ctx.x_full_buf = gsl_vector_alloc(d_p);
        ctx.J_full_buf = gsl_matrix_alloc(d_x.size(), d_p);
        if (!ctx.x_full_buf || !ctx.J_full_buf) {
            if (ctx.x_full_buf) {
                gsl_vector_free(ctx.x_full_buf);
                ctx.x_full_buf = nullptr;
            }
            if (ctx.J_full_buf) {
                gsl_matrix_free(ctx.J_full_buf);
                ctx.J_full_buf = nullptr;
            }
            iterations = 0;
            chi_2 = -1.0;
            status = GSL_ENOMEM;
            result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
            return result;
        }

        std::vector<bool> fixedMask(d_p, false);
        std::vector<bool> boundedMask(d_p, false);
        std::vector<double> loInternal(d_p, -std::numeric_limits<double>::infinity());
        std::vector<double> hiInternal(d_p, std::numeric_limits<double>::infinity());
        std::vector<double> slopeToUser(d_p, 1.0);
        std::vector<double> offsetToUser(d_p, 0.0);

        for (unsigned j = 0; j < d_p; ++j) {
            double p0 = gsl_vector_get(d_param_init, j);
            double u0 = fromInternalParameter(int(j), 0.0);
            double u1 = fromInternalParameter(int(j), 1.0);
            if (std::isfinite(u0) && std::isfinite(u1) && u1 != u0) {
                slopeToUser[j] = u1 - u0;
                offsetToUser[j] = u0;
            } else {
                slopeToUser[j] = 1.0;
                offsetToUser[j] = 0.0;
            }

            double lo_u = -std::numeric_limits<double>::infinity();
            double hi_u = std::numeric_limits<double>::infinity();
            bool bounded = hasParameterBounds(int(j), &lo_u, &hi_u);
            double lo = lo_u, hi = hi_u;
            if (bounded) {
                mapUserBoundsToInternal(
                        [this](int idx, double val) { return toInternalParameter(idx, val); },
                        int(j), lo_u, hi_u, lo, hi);
            }
            loInternal[j] = lo;
            hiInternal[j] = hi;

            if (isParameterFixed(int(j))
                || (bounded && isDegenerateBox(lo, hi))) {
                if (!isParameterFixed(int(j)) && bounded)
                    p0 = 0.5 * (lo + hi);
                fixedMask[j] = true;
            } else if (bounded && (std::isfinite(lo) || std::isfinite(hi))) {
                boundedMask[j] = true;
            }
            ctx.base_p[j] = p0;
        }

        CompiledLinearConstraints lc = compileLinearConstraintsForFit(
                d_linear_constraint_expr, d_p, d_param_names, fixedMask, boundedMask, ctx.base_p,
                slopeToUser, offsetToUser);
        enforceDependentParameterBounds(d_p, lc, fixedMask, boundedMask, loInternal, hiInternal,
                                        ctx);

        std::vector<double> u0_vals;
        for (unsigned j = 0; j < d_p; ++j) {
            if (fixedMask[j] || (lc.valid && lc.isDependent(int(j))))
                continue;

            double p0 = ctx.base_p[j];
            double lo = loInternal[j];
            double hi = hiInternal[j];
            bool bounded = boundedMask[j];
            ctx.free_to_full.push_back(int(j));
            if (!bounded || (!std::isfinite(lo) && !std::isfinite(hi))) {
                ctx.modes.push_back(BoundNone);
                ctx.lo.push_back(lo);
                ctx.hi.push_back(hi);
                ctx.ref_scale.push_back(std::abs(p0));
                u0_vals.push_back(p0);
            } else if (std::isfinite(lo) && std::isfinite(hi)) {
                ctx.modes.push_back(BoundBoth);
                ctx.lo.push_back(lo);
                ctx.hi.push_back(hi);
                ctx.ref_scale.push_back(std::abs(hi - lo));
                u0_vals.push_back(boxedStartValue(p0, lo, hi));
            } else if (std::isfinite(lo)) {
                ctx.modes.push_back(BoundLower);
                ctx.lo.push_back(lo);
                ctx.hi.push_back(hi);
                const double nudge = (std::abs(lo) > 0.0)
                        ? (1e-3 * std::abs(lo))
                        : (std::abs(p0) > 0.0 ? 1e-3 * std::abs(p0) : 1e-3);
                const double d0 = (p0 > lo) ? (p0 - lo) : nudge;
                ctx.ref_scale.push_back((std::abs(p0) > 0.0) ? std::abs(p0) : nudge);
                u0_vals.push_back(std::sqrt(d0));
            } else {
                ctx.modes.push_back(BoundUpper);
                ctx.lo.push_back(lo);
                ctx.hi.push_back(hi);
                const double nudge = (std::abs(hi) > 0.0)
                        ? (1e-3 * std::abs(hi))
                        : (std::abs(p0) > 0.0 ? 1e-3 * std::abs(p0) : 1e-3);
                const double d0 = (hi > p0) ? (hi - p0) : nudge;
                ctx.ref_scale.push_back((std::abs(p0) > 0.0) ? std::abs(p0) : nudge);
                u0_vals.push_back(std::sqrt(d0));
            }
        }

        if (lc.valid && !lc.dep_indices.empty()) {
            ctx.dep_indices = lc.dep_indices;
            ctx.dep_const = lc.dep_const;
            ctx.dep_weights.assign(lc.dep_indices.size(),
                                   std::vector<double>(ctx.free_to_full.size(), 0.0));
            for (size_t m = 0; m < lc.dep_indices.size(); ++m) {
                for (size_t k = 0; k < ctx.free_to_full.size(); ++k)
                    ctx.dep_weights[m][k] = lc.dep_full_coeffs[m][size_t(ctx.free_to_full[k])];
            }
            ctx.applyDependentParams(ctx.base_p);
        }

        const size_t p_free = ctx.free_to_full.size();
        if (p_free == 0) {
            result = ctx.base_p;
            ctx.applyDependentParams(result);
            for (unsigned j = 0; j < d_p; ++j)
                gsl_vector_set(ctx.x_full_buf, j, result[j]);
            gsl_vector *f_vec = gsl_vector_alloc(d_x.size());
            if (!f_vec) {
                chi_2 = -1.0;
                iterations = 0;
                status = GSL_ENOMEM;
                result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
                return result;
            }
            int evalSt = d_f(ctx.x_full_buf, &data, f_vec);
            if (evalSt != GSL_SUCCESS) {
                gsl_vector_free(f_vec);
                chi_2 = -1.0;
                iterations = 0;
                status = evalSt;
                result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
                return result;
            }
            gsl_blas_ddot(f_vec, f_vec, &chi_2);
            populateYFit(f_vec, result);
            gsl_vector_free(f_vec);
            gsl_matrix_set_zero(covar);
            iterations = 0;
            status = GSL_SUCCESS;
            return result;
        }

        double initResNorm = 0.0;
        {
            for (unsigned j = 0; j < d_p; ++j)
                gsl_vector_set(ctx.x_full_buf, j, ctx.base_p[j]);
            gsl_vector *f_init = gsl_vector_alloc(d_x.size());
            if (f_init) {
                if (d_f(ctx.x_full_buf, &data, f_init) == GSL_SUCCESS) {
                    double nrm = gsl_blas_dnrm2(f_init);
                    if (std::isfinite(nrm))
                        initResNorm = nrm;
                }
                gsl_vector_free(f_init);
            }
        }
        registerDependentPenaltySlots(d_p, lc, boundedMask, loInternal, hiInternal, initResNorm,
                                      ctx);

        gsl_vector *u_init = gsl_vector_alloc(p_free);
        if (!u_init) {
            chi_2 = -1.0;
            status = GSL_ENOMEM;
            result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
            return result;
        }
        for (size_t k = 0; k < p_free; ++k)
            gsl_vector_set(u_init, k, u0_vals[k]);

        const size_t n_solver = d_x.size() + ctx.dep_penalties.size();
        gsl_multifit_function_fdf f;
        f.f = &ConstrainedFitContext::eval_f;
        f.df = &ConstrainedFitContext::eval_df;
        f.fdf = &ConstrainedFitContext::eval_fdf;
        f.n = n_solver;
        f.p = p_free;
        f.params = &ctx;

        gsl_multifit_fdfsolver *s = gsl_multifit_fdfsolver_alloc(T, n_solver, p_free);
        if (!s) {
            gsl_vector_free(u_init);
            chi_2 = -1.0;
            status = GSL_ENOMEM;
            result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
            return result;
        }
        status = gsl_multifit_fdfsolver_set(s, &f, u_init);
        if (status) {
            gsl_multifit_fdfsolver_free(s);
            gsl_vector_free(u_init);
            chi_2 = -1.0;
            result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
            return result;
        }

        std::vector<double> prev_phys(p_free);
        for (size_t k = 0; k < p_free; ++k)
            prev_phys[k] = ctx.mapUtoP(k, u0_vals[k]);

        for (iterations = 0; iterations < d_max_iterations; iterations++) {
            status = gsl_multifit_fdfsolver_iterate(s);
            if (status) {
                // ETOL*: the requested tolerance is below machine precision, i.e. the solver
                // sits at the minimum. ENOPROG is only accepted when the gradient vanishes.
                if (status == GSL_ETOLF || status == GSL_ETOLX || status == GSL_ETOLG) {
                    status = GSL_SUCCESS;
                } else if (status == GSL_ENOPROG) {
                    // A parameter held at a bound keeps a gradient that points out of the box;
                    // that is a constrained minimum, not a stall (the tanh / square transforms
                    // flatten its column, so the solver cannot move any further).
                    std::vector<int> kkt(p_free, 0);
                    for (size_t k = 0; k < p_free; ++k)
                        kkt[k] = ctx.kktSign(k, gsl_vector_get(s->x, k));
                    if (!lmGradientIsStationary(s, 1e-4, &kkt))
                        d_convergence = NoProgress;
                    status = GSL_SUCCESS;
                }
                break;
            }
            std::vector<int> kkt(p_free, 0);
            for (size_t k = 0; k < p_free; ++k)
                kkt[k] = ctx.kktSign(k, gsl_vector_get(s->x, k));
            const bool step_converged =
                    lmStepConverged(s, s->dx, s->x, d_tolerance, &kkt);

            // The same in the parameters themselves: relative, or the absolute floor tol^2 (a
            // parameter on a bound at 0) confirmed by the gradient, since a floor alone accepts
            // any step of tiny parameters. The gradient bound is the tolerance itself (1e-4 let
            // a*x+b on data of size 1e-22 stop 2e-5 away from the solution).
            bool phys_rel = (iterations >= 2);
            double dx_norm = gsl_blas_dnrm2(s->dx);
            if (dx_norm == 0.0)
                phys_rel = false;
            bool phys_abs = phys_rel;
            for (size_t k = 0; k < p_free; ++k) {
                double pj_new = ctx.mapUtoP(k, gsl_vector_get(s->x, k));
                const double dp = std::abs(pj_new - prev_phys[k]);
                if (dp > d_tolerance * (d_tolerance + std::abs(pj_new)))
                    phys_abs = false;
                if (!(dp < d_tolerance * std::abs(pj_new)))
                    phys_rel = false;
                prev_phys[k] = pj_new;
            }
            const bool phys_converged = phys_rel
                    || (phys_abs && !step_converged
                        && lmGradientIsStationary(s, std::min(1e-4, d_tolerance), &kkt));

            if (step_converged || phys_converged) {
                status = GSL_SUCCESS;
                break;
            }
            if (stalled(s->f)) {
                d_convergence = NoProgress;
                status = GSL_SUCCESS;
                break;
            }
            status = GSL_CONTINUE;
        }
        if (status == GSL_CONTINUE) {
            // Iteration budget exhausted: keep the last iterate but flag it as not converged.
            d_convergence = MaxIterationsReached;
            status = GSL_SUCCESS;
        }
        d_last_iterations = iterations;

        if (status != GSL_SUCCESS) {
            gsl_multifit_fdfsolver_free(s);
            gsl_vector_free(u_init);
            chi_2 = -1.0;
            d_y_fit.clear();
            result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
            return result;
        }

        std::vector<BoxedVariable> box;
        for (size_t k = 0; k < p_free; ++k) {
            box.push_back({ ctx.lo[k], ctx.hi[k], ctx.ref_scale[k],
                            [&ctx, k](double u) { return ctx.mapUtoP(k, u); },
                            [&ctx, k](double u) { return ctx.dPdU(k, u); } });
        }
        const std::vector<int> sides =
                settleAtBounds(s, &f, box, d_max_iterations - iterations, &iterations);
        d_last_iterations = iterations;

        result = ctx.base_p;
        for (size_t k = 0; k < p_free; ++k) {
            const double p_val = (sides[k] < 0) ? ctx.lo[k]
                    : (sides[k] > 0)            ? ctx.hi[k]
                                                : ctx.mapUtoP(k, gsl_vector_get(s->x, k));
            result[ctx.free_to_full[k]] = p_val;
            if (sides[k] != 0) {
                const int j = ctx.free_to_full[k];
                addBoundNote(d_param_names[j], fromInternalParameter(j, p_val));
            }
        }
        ctx.applyDependentParams(result);
        for (unsigned j = 0; j < d_p; ++j)
            gsl_vector_set(ctx.x_full_buf, j, result[j]);

        gsl_vector *f_final = gsl_vector_alloc(d_x.size());
        if (f_final && d_f(ctx.x_full_buf, &data, f_final) == GSL_SUCCESS) {
            gsl_blas_ddot(f_final, f_final, &chi_2);
            populateYFit(f_final, result);
        } else {
            gsl_vector_view fDataView = gsl_vector_subvector(s->f, 0, d_x.size());
            gsl_blas_ddot(&fDataView.vector, &fDataView.vector, &chi_2);
            populateYFit(s->f, result);
        }
        if (f_final)
            gsl_vector_free(f_final);

        gsl_matrix_set_zero(covar);
        if (d_df(ctx.x_full_buf, &data, ctx.J_full_buf) == GSL_SUCCESS) {
            std::vector<bool> undetermined;
            ctx.populateFullCovariance(covar, d_jacobian_accuracy, undetermined);
            markUndeterminedFlags(undetermined);
        }

        gsl_multifit_fdfsolver_free(s);
        gsl_vector_free(u_init);
        return result;
    }

    gsl_multifit_function_fdf f;
    f.f = d_f;
    f.df = d_df;
    f.fdf = d_fdf;
    f.n = d_x.size();
    f.p = d_p;
    f.params = &data;

    gsl_multifit_fdfsolver *s = gsl_multifit_fdfsolver_alloc(T, d_x.size(), d_p);
    if (!s) {
        chi_2 = -1.0;
        status = GSL_ENOMEM;
        result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
        return result;
    }
    status = gsl_multifit_fdfsolver_set(s, &f, d_param_init);
    if (status) {
        gsl_multifit_fdfsolver_free(s);
        chi_2 = -1.0;
        result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
        return result;
    }

    // iterate solver algorithm
    for (iterations = 0; iterations < d_max_iterations; iterations++) {
        status = gsl_multifit_fdfsolver_iterate(s);
        if (status) {
            if (status == GSL_ETOLF || status == GSL_ETOLX || status == GSL_ETOLG) {
                status = GSL_SUCCESS;
                break;
            }
            if (status == GSL_ENOPROG) {
                if (!lmGradientIsStationary(s))
                    d_convergence = NoProgress;
                status = GSL_SUCCESS;
                break;
            }
            // If an aggressive unconstrained LM trial step crossed out of domain while s->x is
            // valid, try damped Marquardt backtracking inside the domain before aborting.
            bool recovered = false;
            if ((status == GSL_EINVAL || status == GSL_EDOM) && d_f && d_df && d_p > 0) {
                gsl_matrix *J_bt = gsl_matrix_alloc(d_x.size(), d_p);
                gsl_vector *f_cur = gsl_vector_alloc(d_x.size());
                if (J_bt && f_cur && d_f(s->x, &data, f_cur) == GSL_SUCCESS
                    && d_df(s->x, &data, J_bt) == GSL_SUCCESS) {
                    double curNorm2 = 0.0;
                    double dataNorm2 = 0.0;
                    for (size_t i = 0; i < d_y.size(); ++i) {
                        const double v = d_y[i] / d_y_errors[i];
                        if (std::isfinite(v))
                            dataNorm2 += v * v;
                    }
                    gsl_blas_ddot(f_cur, f_cur, &curNorm2);
                    std::vector<double> jtj(size_t(d_p) * size_t(d_p), 0.0);
                    std::vector<double> gvec(size_t(d_p), 0.0);
                    double maxGradCos = 0.0; // see lmGradientIsStationary
                    for (unsigned r = 0; r < d_x.size(); ++r) {
                        const double fr = gsl_vector_get(f_cur, r);
                        for (unsigned c1 = 0; c1 < d_p; ++c1) {
                            const double j1 = gsl_matrix_get(J_bt, r, c1);
                            gvec[c1] += j1 * fr;
                            for (unsigned c2 = c1; c2 < d_p; ++c2)
                                jtj[size_t(c1) * size_t(d_p) + c2] += j1 * gsl_matrix_get(J_bt, r, c2);
                        }
                    }
                    for (unsigned c1 = 0; c1 < d_p; ++c1) {
                        const double cc = jtj[size_t(c1) * size_t(d_p) + c1];
                        if (cc > 0.0 && curNorm2 > 0.0)
                            maxGradCos = std::max(maxGradCos, std::abs(gvec[c1])
                                                          / (std::sqrt(cc) * std::sqrt(curNorm2)));
                        for (unsigned c2 = 0; c2 < c1; ++c2)
                            jtj[size_t(c1) * size_t(d_p) + c2] = jtj[size_t(c2) * size_t(d_p) + c1];
                    }

                    gsl_vector *x_try = gsl_vector_alloc(d_p);
                    gsl_vector *f_try = gsl_vector_alloc(d_x.size());
                    gsl_vector *dx_try = gsl_vector_alloc(d_p);
                    if (x_try && f_try && dx_try)
                    for (int dampPow = -2; dampPow <= 10 && !recovered; ++dampPow) {
                        const double lam = std::pow(10.0, double(dampPow));
                        std::vector<double> A = jtj;
                        std::vector<double> rhs(size_t(d_p), 0.0);
                        for (unsigned c = 0; c < d_p; ++c) {
                            rhs[c] = -gvec[c];
                            const double diag = A[size_t(c) * size_t(d_p) + c];
                            A[size_t(c) * size_t(d_p) + c] +=
                                    lam * ((diag > 0.0) ? diag + std::min(1.0, diag) : 1.0);
                        }
                        // Gaussian elimination with partial pivoting
                        bool nonsingular = true;
                        for (unsigned k = 0; k < d_p; ++k) {
                            unsigned piv = k;
                            double maxA = std::abs(A[size_t(k) * size_t(d_p) + k]);
                            for (unsigned r = k + 1; r < d_p; ++r) {
                                const double v = std::abs(A[size_t(r) * size_t(d_p) + k]);
                                if (v > maxA) {
                                    maxA = v;
                                    piv = r;
                                }
                            }
                            if (!(maxA > 0.0)) {
                                nonsingular = false;
                                break;
                            }
                            if (piv != k) {
                                for (unsigned c = k; c < d_p; ++c)
                                    std::swap(A[size_t(k) * size_t(d_p) + c],
                                              A[size_t(piv) * size_t(d_p) + c]);
                                std::swap(rhs[k], rhs[piv]);
                            }
                            const double akk = A[size_t(k) * size_t(d_p) + k];
                            for (unsigned r = k + 1; r < d_p; ++r) {
                                const double factor = A[size_t(r) * size_t(d_p) + k] / akk;
                                for (unsigned c = k + 1; c < d_p; ++c)
                                    A[size_t(r) * size_t(d_p) + c] -=
                                            factor * A[size_t(k) * size_t(d_p) + c];
                                rhs[r] -= factor * rhs[k];
                            }
                        }
                        if (!nonsingular)
                            continue;
                        std::vector<double> step(size_t(d_p), 0.0);
                        for (int k = int(d_p) - 1; k >= 0; --k) {
                            double sum = rhs[size_t(k)];
                            for (unsigned c = unsigned(k) + 1; c < d_p; ++c)
                                sum -= A[size_t(k) * size_t(d_p) + c] * step[c];
                            step[size_t(k)] = sum / A[size_t(k) * size_t(d_p) + size_t(k)];
                        }

                        for (int bt = 0; bt < 16; ++bt) {
                            const double alpha = std::ldexp(1.0, -bt);
                            for (unsigned c = 0; c < d_p; ++c) {
                                const double dxc = alpha * step[c];
                                gsl_vector_set(dx_try, c, dxc);
                                gsl_vector_set(x_try, c, gsl_vector_get(s->x, c) + dxc);
                            }
                            if (d_f(x_try, &data, f_try) == GSL_SUCCESS) {
                                double tryNorm2 = 0.0;
                                gsl_blas_ddot(f_try, f_try, &tryNorm2);
                                if (std::isfinite(tryNorm2) && tryNorm2 < curNorm2) {
                                    if (gsl_multifit_fdfsolver_set(s, &f, x_try) == GSL_SUCCESS) {
                                        recovered = true;
                                        if (lmStepConverged(s, dx_try, x_try, d_tolerance)) {
                                            status = GSL_SUCCESS;
                                        } else {
                                            status = GSL_CONTINUE;
                                        }
                                        break;
                                    }
                                }
                            }
                        }
                    }
                    gsl_vector_free(dx_try);
                    gsl_vector_free(f_try);
                    gsl_vector_free(x_try);

                    if (!recovered && std::isfinite(curNorm2)
                        && (maxGradCos <= 1e-7 || curNorm2 <= 1e-20 * dataNorm2)) {
                        status = GSL_SUCCESS;
                    }
                }
                gsl_vector_free(f_cur);
                gsl_matrix_free(J_bt);
            }
            if (recovered && status == GSL_CONTINUE)
                continue;
            break;
        }
        if (lmStepConverged(s, s->dx, s->x, d_tolerance)) {
            status = GSL_SUCCESS;
            break;
        }
        if (stalled(s->f)) {
            d_convergence = NoProgress;
            status = GSL_SUCCESS;
            break;
        }
        status = GSL_CONTINUE;
    }
    if (status == GSL_CONTINUE) {
        d_convergence = MaxIterationsReached;
        status = GSL_SUCCESS;
    }
    d_last_iterations = iterations;

    if (status != GSL_SUCCESS) {
        gsl_multifit_fdfsolver_free(s);
        chi_2 = -1.0;
        d_y_fit.clear();
        result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
        return result;
    }

    // grab results
    bool allFinite = true;
    for (unsigned i = 0; i < d_p; i++) {
        result[i] = gsl_vector_get(s->x, i);
        if (!std::isfinite(result[i]))
            allFinite = false;
    }
    gsl_blas_ddot(s->f, s->f, &chi_2);
    if (!allFinite || !std::isfinite(chi_2) || chi_2 < 0.0) {
        gsl_multifit_fdfsolver_free(s);
        status = GSL_EDOM;
        chi_2 = -1.0;
        d_y_fit.clear();
        result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
        return result;
    }
    populateYFit(s->f, result);
#if GSL_MAJOR_VERSION < 2
    gsl_multifit_covar(s->J, 0.0, covar);
    markUndeterminedFlags(undeterminedColumns(s->J, d_jacobian_accuracy));
#else
    {
        gsl_matrix *J = gsl_matrix_alloc(d_x.size(), d_p);
        if (!J) {
            if (covar)
                gsl_matrix_set_zero(covar);
            gsl_multifit_fdfsolver_free(s);
            chi_2 = -1.0;
            d_y_fit.clear();
            status = GSL_ENOMEM;
            result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
            return result;
        }
        if (gsl_multifit_fdfsolver_jac(s, J) == GSL_SUCCESS) {
            if (covar)
                gsl_multifit_covar(J, 0.0, covar);
            markUndeterminedFlags(undeterminedColumns(J, d_jacobian_accuracy));
        } else if (covar) {
            gsl_matrix_set_zero(covar);
        }
        gsl_matrix_free(J);
    }
#endif

    // free memory allocated for fitting
    gsl_multifit_fdfsolver_free(s);

    return result;
}

namespace {

// Nelder-Mead again from the minimum it stopped at, with steps of a tenth of every variable
// (zeroStep for a variable at 0) and a size test relative to them. The first run takes steps of 10
// and stops at an absolute size, which says nothing about parameters far from 1 (an amplitude of
// 1e-12). Its result x is replaced only when chi^2 becomes clearly smaller.
struct ScaledSimplex
{
    gsl_multimin_function *f;
    std::vector<double> unit;
    gsl_vector *buf;
    static double eval(const gsl_vector *v, void *params)
    {
        auto *self = static_cast<ScaledSimplex *>(params);
        for (size_t k = 0; k < self->unit.size(); ++k)
            gsl_vector_set(self->buf, k, gsl_vector_get(v, k) * self->unit[k]);
        return self->f->f(self->buf, self->f->params);
    }
};

void refineSimplex(gsl_multimin_function *f, double zeroStep, double tolerance, int maxIterations,
                   int &iterations, int &status, gsl_vector *x, double &fval)
{
    const size_t n = f->n;
    gsl_vector *buf = gsl_vector_alloc(n);
    gsl_vector *start = gsl_vector_alloc(n);
    gsl_vector *step = gsl_vector_alloc(n);
    gsl_multimin_fminimizer *s =
            gsl_multimin_fminimizer_alloc(gsl_multimin_fminimizer_nmsimplex, n);
    int used = 0;
    for (int run = 0; run < 10 && maxIterations > 0 && buf && start && step && s; ++run) {
        ScaledSimplex scaled = { f, std::vector<double>(n, 1.0), buf };
        for (size_t k = 0; k < n; ++k) {
            const double v = gsl_vector_get(x, k);
            scaled.unit[k] = (v != 0.0) ? std::abs(v) : zeroStep;
            gsl_vector_set(start, k, v / scaled.unit[k]);
        }
        gsl_vector_set_all(step, 0.1);
        gsl_multimin_function g = { &ScaledSimplex::eval, n, &scaled };
        if (gsl_multimin_fminimizer_set(s, &g, start, step) != GSL_SUCCESS)
            break;
        int st = GSL_CONTINUE;
        while (st == GSL_CONTINUE && used < maxIterations) {
            ++used;
            st = gsl_multimin_fminimizer_iterate(s);
            if (st == GSL_SUCCESS)
                st = gsl_multimin_test_size(gsl_multimin_fminimizer_size(s), tolerance);
        }
        const bool better = std::isfinite(s->fval) && s->fval < fval * (1.0 - 1e-6);
        if (!better) {
            if (st == GSL_SUCCESS && status == GSL_CONTINUE)
                status = GSL_SUCCESS; // the first run was at the minimum when it ran out
            break;
        }
        const bool settled = s->fval >= fval * (1.0 - 1e-4) && st == GSL_SUCCESS;
        fval = s->fval;
        for (size_t k = 0; k < n; ++k)
            gsl_vector_set(x, k, gsl_vector_get(s->x, k) * scaled.unit[k]);
        iterations += used;
        maxIterations -= used;
        used = 0;
        status = (st == GSL_SUCCESS) ? GSL_SUCCESS : GSL_CONTINUE;
        if (settled || st != GSL_SUCCESS)
            break;
    }
    if (s)
        gsl_multimin_fminimizer_free(s);
    if (step)
        gsl_vector_free(step);
    if (start)
        gsl_vector_free(start);
    if (buf)
        gsl_vector_free(buf);
}

} // namespace

vector<double> Fit::fitGslMultimin(int &iterations, int &status)
{
    vector<double> result(d_p);
    d_convergence = Converged;
    clearUndetermined();
    d_last_iterations = 0;
    d_covar_scaled = false;
    if (covar)
        gsl_matrix_set_zero(covar);

    const std::vector<double> weightsVec = computeWeightsVector();
    applyWeightsToErrorVector(weightsVec);

    double yScale = 0.0; // start step of refineSimplex for a parameter at 0
    for (double y : d_y) {
        if (std::isfinite(y))
            yScale = std::max(yScale, std::abs(y));
    }
    if (!(yScale > 0.0))
        yScale = 1.0;
    // half of the iterations are kept for refineSimplex
    const int firstRunLimit = (d_max_iterations + 1) / 2;

    auto populateYFit = [this](const gsl_vector *f_vec, const std::vector<double> &solverPar) {
        bool anyExcluded = false;
        d_y_fit.resize(d_x.size());
        for (size_t i = 0; i < d_x.size(); ++i) {
            if (std::isfinite(d_y_errors[i]) && d_y_errors[i] > 0.0) {
                d_y_fit[i] = d_y[i] + gsl_vector_get(f_vec, i) * d_y_errors[i];
            } else {
                d_y_fit[i] = std::numeric_limits<double>::quiet_NaN();
                anyExcluded = true;
            }
        }
        if (anyExcluded && !solverPar.empty()) {
            const bool oldGen = d_gen_function;
            const int oldPts = d_points;
            d_gen_function = false;
            d_points = int(d_x.size());
            std::vector<double> X_tmp(d_x.size()), Y_tmp(d_x.size());
            if (evaluateModelCurve(solverPar, X_tmp, Y_tmp) && Y_tmp.size() == d_x.size()) {
                for (size_t i = 0; i < d_x.size(); ++i) {
                    if (!std::isfinite(d_y_fit[i]))
                        d_y_fit[i] = Y_tmp[i];
                }
            }
            d_gen_function = oldGen;
            d_points = oldPts;
        }
    };

    // declare input data
    struct FitData data = { d_x.size(), size_t(d_p), d_x.data(), d_y.data(), d_y_errors.data(),
                            this };

    if (hasActiveConstraints()) {
        ConstrainedFitContext ctx;
        ctx.orig_data = &data;
        ctx.orig_f = d_f;
        ctx.orig_df = d_df;
        ctx.orig_fdf = d_fdf;
        ctx.orig_fsimplex = d_fsimplex;
        ctx.n_pts = d_x.size();
        ctx.p_full = d_p;
        ctx.base_p.resize(d_p, 0.0);
        ctx.x_full_buf = gsl_vector_alloc(d_p);
        ctx.J_full_buf = gsl_matrix_alloc(d_x.size(), d_p);
        if (!ctx.x_full_buf || !ctx.J_full_buf) {
            if (ctx.x_full_buf) {
                gsl_vector_free(ctx.x_full_buf);
                ctx.x_full_buf = nullptr;
            }
            if (ctx.J_full_buf) {
                gsl_matrix_free(ctx.J_full_buf);
                ctx.J_full_buf = nullptr;
            }
            iterations = 0;
            chi_2 = -1.0;
            status = GSL_ENOMEM;
            result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
            return result;
        }

        std::vector<bool> fixedMask(d_p, false);
        std::vector<bool> boundedMask(d_p, false);
        std::vector<double> loInternal(d_p, -std::numeric_limits<double>::infinity());
        std::vector<double> hiInternal(d_p, std::numeric_limits<double>::infinity());
        std::vector<double> slopeToUser(d_p, 1.0);
        std::vector<double> offsetToUser(d_p, 0.0);

        for (unsigned j = 0; j < d_p; ++j) {
            double p0 = gsl_vector_get(d_param_init, j);
            double u0 = fromInternalParameter(int(j), 0.0);
            double u1 = fromInternalParameter(int(j), 1.0);
            if (std::isfinite(u0) && std::isfinite(u1) && u1 != u0) {
                slopeToUser[j] = u1 - u0;
                offsetToUser[j] = u0;
            } else {
                slopeToUser[j] = 1.0;
                offsetToUser[j] = 0.0;
            }

            double lo_u = -std::numeric_limits<double>::infinity();
            double hi_u = std::numeric_limits<double>::infinity();
            bool bounded = hasParameterBounds(int(j), &lo_u, &hi_u);
            double lo = lo_u, hi = hi_u;
            if (bounded) {
                mapUserBoundsToInternal(
                        [this](int idx, double val) { return toInternalParameter(idx, val); },
                        int(j), lo_u, hi_u, lo, hi);
            }
            loInternal[j] = lo;
            hiInternal[j] = hi;

            if (isParameterFixed(int(j))
                || (bounded && isDegenerateBox(lo, hi))) {
                if (!isParameterFixed(int(j)) && bounded)
                    p0 = 0.5 * (lo + hi);
                fixedMask[j] = true;
            } else if (bounded && (std::isfinite(lo) || std::isfinite(hi))) {
                boundedMask[j] = true;
            }
            ctx.base_p[j] = p0;
        }

        CompiledLinearConstraints lc = compileLinearConstraintsForFit(
                d_linear_constraint_expr, d_p, d_param_names, fixedMask, boundedMask, ctx.base_p,
                slopeToUser, offsetToUser);
        enforceDependentParameterBounds(d_p, lc, fixedMask, boundedMask, loInternal, hiInternal,
                                        ctx);

        std::vector<double> u0_vals;
        for (unsigned j = 0; j < d_p; ++j) {
            if (fixedMask[j] || (lc.valid && lc.isDependent(int(j))))
                continue;

            double p0 = ctx.base_p[j];
            double lo = loInternal[j];
            double hi = hiInternal[j];
            bool bounded = boundedMask[j];
            ctx.free_to_full.push_back(int(j));
            if (!bounded || (!std::isfinite(lo) && !std::isfinite(hi))) {
                ctx.modes.push_back(BoundNone);
                ctx.lo.push_back(lo);
                ctx.hi.push_back(hi);
                ctx.ref_scale.push_back(std::abs(p0));
                u0_vals.push_back(p0);
            } else if (std::isfinite(lo) && std::isfinite(hi)) {
                ctx.modes.push_back(BoundBoth);
                ctx.lo.push_back(lo);
                ctx.hi.push_back(hi);
                ctx.ref_scale.push_back(std::abs(hi - lo));
                u0_vals.push_back(boxedStartValue(p0, lo, hi));
            } else if (std::isfinite(lo)) {
                ctx.modes.push_back(BoundLower);
                ctx.lo.push_back(lo);
                ctx.hi.push_back(hi);
                const double nudge = (std::abs(lo) > 0.0)
                        ? (1e-3 * std::abs(lo))
                        : (std::abs(p0) > 0.0 ? 1e-3 * std::abs(p0) : 1e-3);
                const double d0 = (p0 > lo) ? (p0 - lo) : nudge;
                ctx.ref_scale.push_back((std::abs(p0) > 0.0) ? std::abs(p0) : nudge);
                u0_vals.push_back(std::sqrt(d0));
            } else {
                ctx.modes.push_back(BoundUpper);
                ctx.lo.push_back(lo);
                ctx.hi.push_back(hi);
                const double nudge = (std::abs(hi) > 0.0)
                        ? (1e-3 * std::abs(hi))
                        : (std::abs(p0) > 0.0 ? 1e-3 * std::abs(p0) : 1e-3);
                const double d0 = (hi > p0) ? (hi - p0) : nudge;
                ctx.ref_scale.push_back((std::abs(p0) > 0.0) ? std::abs(p0) : nudge);
                u0_vals.push_back(std::sqrt(d0));
            }
        }

        if (lc.valid && !lc.dep_indices.empty()) {
            ctx.dep_indices = lc.dep_indices;
            ctx.dep_const = lc.dep_const;
            ctx.dep_weights.assign(lc.dep_indices.size(),
                                   std::vector<double>(ctx.free_to_full.size(), 0.0));
            for (size_t m = 0; m < lc.dep_indices.size(); ++m) {
                for (size_t k = 0; k < ctx.free_to_full.size(); ++k)
                    ctx.dep_weights[m][k] = lc.dep_full_coeffs[m][size_t(ctx.free_to_full[k])];
            }
            ctx.applyDependentParams(ctx.base_p);
        }

        const size_t p_free = ctx.free_to_full.size();
        if (p_free == 0) {
            result = ctx.base_p;
            ctx.applyDependentParams(result);
            for (unsigned j = 0; j < d_p; ++j)
                gsl_vector_set(ctx.x_full_buf, j, result[j]);
            chi_2 = d_fsimplex(ctx.x_full_buf, &data);
            if (!std::isfinite(chi_2) || chi_2 < 0.0) {
                chi_2 = -1.0;
                iterations = 0;
                status = GSL_EINVAL;
                result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
                return result;
            }
            if (d_f) {
                gsl_vector *f_vec = gsl_vector_alloc(d_x.size());
                if (f_vec) {
                    if (d_f(ctx.x_full_buf, &data, f_vec) == GSL_SUCCESS)
                        populateYFit(f_vec, result);
                    gsl_vector_free(f_vec);
                }
            }
            gsl_matrix_set_zero(covar);
            iterations = 0;
            status = GSL_SUCCESS;
            return result;
        }

        double initResNorm = 0.0;
        {
            for (unsigned j = 0; j < d_p; ++j)
                gsl_vector_set(ctx.x_full_buf, j, ctx.base_p[j]);
            double cInit = d_fsimplex ? d_fsimplex(ctx.x_full_buf, &data) : 1.0;
            if (!std::isfinite(cInit)) {
                chi_2 = -1.0;
                iterations = 0;
                status = GSL_EINVAL;
                result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
                return result;
            }
            if (cInit > 0.0)
                initResNorm = std::sqrt(cInit);
        }
        registerDependentPenaltySlots(d_p, lc, boundedMask, loInternal, hiInternal, initResNorm,
                                      ctx);

        gsl_vector *u_init = gsl_vector_alloc(p_free);
        gsl_vector *ss = gsl_vector_alloc(p_free);
        if (!u_init || !ss) {
            if (u_init)
                gsl_vector_free(u_init);
            if (ss)
                gsl_vector_free(ss);
            chi_2 = -1.0;
            status = GSL_ENOMEM;
            result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
            return result;
        }
        for (size_t k = 0; k < p_free; ++k) {
            gsl_vector_set(u_init, k, u0_vals[k]);
            gsl_vector_set(ss, k, (ctx.modes[k] == BoundNone) ? 1.0 : 0.5);
        }

        gsl_multimin_function f;
        f.f = &ConstrainedFitContext::eval_simplex;
        f.n = p_free;
        f.params = &ctx;

        const gsl_multimin_fminimizer_type *T = gsl_multimin_fminimizer_nmsimplex;
        gsl_multimin_fminimizer *s_min = gsl_multimin_fminimizer_alloc(T, f.n);
        if (!s_min) {
            gsl_vector_free(ss);
            gsl_vector_free(u_init);
            chi_2 = -1.0;
            status = GSL_ENOMEM;
            result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
            return result;
        }
        status = gsl_multimin_fminimizer_set(s_min, &f, u_init, ss);
        if (status) {
            gsl_multimin_fminimizer_free(s_min);
            gsl_vector_free(ss);
            gsl_vector_free(u_init);
            chi_2 = -1.0;
            result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
            return result;
        }

        for (iterations = 0; iterations < firstRunLimit; iterations++) {
            status = gsl_multimin_fminimizer_iterate(s_min);
            if (status)
                break;
            double size = gsl_multimin_fminimizer_size(s_min);
            status = gsl_multimin_test_size(size, d_tolerance);
            if (status != GSL_CONTINUE)
                break;
        }
        refineSimplex(&f, yScale, d_tolerance, d_max_iterations - iterations, iterations, status,
                      s_min->x, s_min->fval);
        if (status == GSL_CONTINUE) {
            d_convergence = MaxIterationsReached;
            status = GSL_SUCCESS;
        }
        d_last_iterations = iterations;

        result = ctx.base_p;
        for (size_t k = 0; k < p_free; ++k)
            result[ctx.free_to_full[k]] = ctx.mapUtoP(k, gsl_vector_get(s_min->x, k));
        ctx.applyDependentParams(result);
        // A parameter near a bound is reported as the bound unless that makes the fit worse
        // (near on the scale of a wide box can be far from the bound for the model).
        auto costAt = [&](const std::vector<double> &par) {
            for (unsigned j = 0; j < d_p; ++j)
                gsl_vector_set(ctx.x_full_buf, j, par[j]);
            return d_fsimplex(ctx.x_full_buf, &data);
        };
        double dataSq = 0.0;
        for (size_t i = 0; i < d_x.size(); ++i) {
            const double v = d_y[i] / d_y_errors[i];
            if (std::isfinite(v))
                dataSq += v * v;
        }
        for (size_t k = 0; k < p_free; ++k) {
            const double raw = result[ctx.free_to_full[k]];
            const double snapped = ctx.snapP(k, raw);
            if (snapped == raw)
                continue;
            std::vector<double> trial = result;
            trial[ctx.free_to_full[k]] = snapped;
            ctx.applyDependentParams(trial);
            if (costAt(trial) <= costAt(result) * (1.0 + 1e-9) + 1e-26 * dataSq)
                result = trial;
        }
        for (unsigned j = 0; j < d_p; ++j)
            gsl_vector_set(ctx.x_full_buf, j, result[j]);

        double pureCost = d_fsimplex ? d_fsimplex(ctx.x_full_buf, &data) : s_min->fval;
        chi_2 = std::isfinite(pureCost) ? pureCost : s_min->fval;
        if (!std::isfinite(chi_2) || chi_2 < 0.0) {
            chi_2 = -1.0;
            status = GSL_EINVAL;
            result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
        } else if (d_f) {
            gsl_vector *f_vec = gsl_vector_alloc(d_x.size());
            if (f_vec) {
                if (d_f(ctx.x_full_buf, &data, f_vec) == GSL_SUCCESS) {
                    gsl_blas_ddot(f_vec, f_vec, &chi_2);
                    populateYFit(f_vec, result);
                }
                gsl_vector_free(f_vec);
            }
        }
        gsl_matrix_set_zero(covar);
        if (status == GSL_SUCCESS && d_df
            && d_df(ctx.x_full_buf, &data, ctx.J_full_buf) == GSL_SUCCESS) {
            std::vector<bool> undetermined;
            ctx.populateFullCovariance(covar, d_jacobian_accuracy, undetermined);
            markUndeterminedFlags(undetermined);
        }

        gsl_multimin_fminimizer_free(s_min);
        gsl_vector_free(ss);
        gsl_vector_free(u_init);
        return result;
    }

    if (d_fsimplex) {
        double cInit = d_fsimplex(d_param_init, &data);
        if (!std::isfinite(cInit)) {
            chi_2 = -1.0;
            iterations = 0;
            status = GSL_EINVAL;
            result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
            return result;
        }
    }

    gsl_multimin_function f;
    f.f = d_fsimplex;
    f.n = d_p;
    f.params = &data;

    // step size (size of the simplex)
    // can be increased for faster convergence
    gsl_vector *ss = gsl_vector_alloc(f.n);
    if (!ss) {
        iterations = 0;
        chi_2 = -1.0;
        status = GSL_ENOMEM;
        result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
        return result;
    }
    gsl_vector_set_all(ss, 10.0);

    // initialize minimizer
    const gsl_multimin_fminimizer_type *T = gsl_multimin_fminimizer_nmsimplex;
    gsl_multimin_fminimizer *s_min = gsl_multimin_fminimizer_alloc(T, f.n);
    if (!s_min) {
        gsl_vector_free(ss);
        iterations = 0;
        chi_2 = -1.0;
        status = GSL_ENOMEM;
        result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
        return result;
    }
    status = gsl_multimin_fminimizer_set(s_min, &f, d_param_init, ss);
    if (status) {
        gsl_multimin_fminimizer_free(s_min);
        gsl_vector_free(ss);
        iterations = 0;
        chi_2 = -1.0;
        result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
        return result;
    }

    // iterate minimization algorithm
    for (iterations = 0; iterations < firstRunLimit; iterations++) {
        status = gsl_multimin_fminimizer_iterate(s_min);
        if (status)
            break;

        double size = gsl_multimin_fminimizer_size(s_min);
        status = gsl_multimin_test_size(size, d_tolerance);
        if (status != GSL_CONTINUE)
            break;
    }
    refineSimplex(&f, yScale, d_tolerance, d_max_iterations - iterations, iterations, status,
                  s_min->x, s_min->fval);
    if (status == GSL_CONTINUE) {
        d_convergence = MaxIterationsReached;
        status = GSL_SUCCESS;
    }
    d_last_iterations = iterations;

    // grab results
    for (unsigned i = 0; i < d_p; i++)
        result[i] = gsl_vector_get(s_min->x, i);
    chi_2 = s_min->fval;
    if (!std::isfinite(chi_2) || chi_2 < 0.0) {
        chi_2 = -1.0;
        status = GSL_EINVAL;
        result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
    } else {
        if (d_f) {
            gsl_vector *f_vec = gsl_vector_alloc(d_x.size());
            if (!f_vec) {
                chi_2 = -1.0;
                status = GSL_ENOMEM;
                d_y_fit.clear();
                result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
                gsl_multimin_fminimizer_free(s_min);
                gsl_vector_free(ss);
                return result;
            }
            if (d_f(s_min->x, (void *)f.params, f_vec) == GSL_SUCCESS)
                populateYFit(f_vec, result);
            gsl_vector_free(f_vec);
        }
        if (d_df) {
            gsl_matrix *J = gsl_matrix_alloc(d_x.size(), d_p);
            if (!J) {
                if (covar)
                    gsl_matrix_set_zero(covar);
                chi_2 = -1.0;
                status = GSL_ENOMEM;
                d_y_fit.clear();
                result.assign(d_p, std::numeric_limits<double>::quiet_NaN());
                gsl_multimin_fminimizer_free(s_min);
                gsl_vector_free(ss);
                return result;
            }
            if (covar && d_df(s_min->x, (void *)f.params, J) == GSL_SUCCESS) {
                gsl_multifit_covar(J, 0.0, covar);
                markUndeterminedFlags(undeterminedColumns(J, d_jacobian_accuracy));
            } else if (covar) {
                gsl_matrix_set_zero(covar);
            }
            gsl_matrix_free(J);
        } else if (covar) {
            gsl_matrix_set_zero(covar);
        }
    }

    // free previously allocated memory
    gsl_multimin_fminimizer_free(s_min);
    gsl_vector_free(ss);

    return result;
}

void Fit::setDataCurve(int curve, double start, double end)
{
    Filter::setDataCurve(curve, start, end);
    d_source_x_col.clear();
    d_source_y_col.clear();

    if (d_explicit_weighting) {
        if (!setWeightingMethod(d_weighting_method, d_weighting_col)) {
            d_explicit_weighting = false;
            if (!setYErrorSource(AssociatedErrors, QString(), true))
                setYErrorSource(UnknownErrors);
        }
    } else {
        if (!setYErrorSource(AssociatedErrors, QString(), true))
            setYErrorSource(UnknownErrors);
    }
}

bool Fit::setDataFromTable(Table *t, const QString &xColName, const QString &yColName, int startRow,
                           int endRow, double xFrom, double xTo)
{
    d_init_err = false;
    d_x.clear();
    d_y.clear();
    d_indices.clear();
    d_table = t;
    d_curve = nullptr;
    d_source_x_col = xColName;
    d_source_y_col = yColName;

    if (!t || t->numRows() <= 0) {
        d_init_err = true;
        return false;
    }

    const int yi = t->colIndex(yColName);
    Column *yCol = (yi >= 0) ? t->column(yi) : t->column(yColName);
    if (!yCol) {
        d_init_err = true;
        return false;
    }

    Column *xCol = nullptr;
    if (!xColName.isEmpty()) {
        const int xi = t->colIndex(xColName);
        xCol = (xi >= 0) ? t->column(xi) : t->column(xColName);
        if (!xCol && xColName != RecalcManager::rowIndexColumn()) {
            const int autoXi = t->colX(yi >= 0 ? yi : t->colIndex(yCol->name()));
            if (autoXi >= 0)
                xCol = t->column(autoXi);
        }
    } else {
        const int autoXi = t->colX(yi >= 0 ? yi : t->colIndex(yCol->name()));
        if (autoXi >= 0)
            xCol = t->column(autoXi);
    }
    if (xCol)
        d_source_x_col = xCol->name();

    const int r0 = qMax(0, startRow);
    const int r1 = (endRow < 0) ? (t->numRows() - 1) : qMin(endRow, t->numRows() - 1);
    if (xFrom > xTo)
        std::swap(xFrom, xTo);

    auto readColScalar = [](Column *col, int row, double &out) -> bool {
        if (!col || row < 0 || row >= col->rowCount() || col->isInvalid(row) || col->isMasked(row))
            return false;
        switch (col->columnMode()) {
        case SciDAVis::ColumnMode::Numeric:
            out = col->valueAt(row);
            return std::isfinite(out);
        case SciDAVis::ColumnMode::DateTime: {
            const QDateTime dt = col->dateTimeAt(row);
            if (!dt.isValid())
                return false;
            out = NumericDateTimeBaseFilter::axisValue(dt);
            return std::isfinite(out);
        }
        case SciDAVis::ColumnMode::Month:
            out = double(col->dateAt(row).month());
            return std::isfinite(out);
        case SciDAVis::ColumnMode::Day:
            out = double(col->dateAt(row).dayOfWeek());
            return std::isfinite(out);
        default: {
            double v = 0.0;
            if (Table::numberInText(col->textAt(row), v) && std::isfinite(v)) {
                out = v;
                return true;
            }
            return false;
        }
        }
    };

    std::vector<std::tuple<double, double, size_t>> pts;
    pts.reserve(size_t(qMax(0, r1 - r0 + 1)));
    for (int r = r0; r <= r1; ++r) {
        double yv = 0.0;
        if (!readColScalar(yCol, r, yv))
            continue;
        double xv = double(r + 1);
        if (xCol && !readColScalar(xCol, r, xv))
            continue;
        if (xv < xFrom || xv > xTo)
            continue;
        pts.emplace_back(xv, yv, size_t(r));
    }

    if (d_sort_data) {
        std::stable_sort(pts.begin(), pts.end(),
                         [](const auto &a, const auto &b) { return std::get<0>(a) < std::get<0>(b); });
    }

    d_x.reserve(pts.size());
    d_y.reserve(pts.size());
    d_indices.reserve(pts.size());
    for (const auto &pt : pts) {
        d_x.push_back(std::get<0>(pt));
        d_y.push_back(std::get<1>(pt));
        d_indices.push_back(std::get<2>(pt));
    }

    if (!isDataAcceptable()) {
        d_init_err = true;
        return false;
    }

    auto minMax = std::minmax_element(d_x.cbegin(), d_x.cend());
    d_from = *minMax.first;
    d_to = *minMax.second;

    if (d_explicit_weighting) {
        if (!setWeightingMethod(d_weighting_method, d_weighting_col)) {
            d_explicit_weighting = false;
            setYErrorSource(UnknownErrors);
        }
    } else {
        setYErrorSource(UnknownErrors);
    }
    return !d_init_err;
}

QString Fit::sourceDatasetLabel() const
{
    if (d_curve && d_graph && d_graph->curveIndex(d_curve) >= 0)
        return d_curve->title().text();
    if (d_table && !d_source_y_col.isEmpty())
        return d_table->name() + QLatin1Char('_') + d_source_y_col;
    if (d_table)
        return d_table->name();
    return objectName();
}

void Fit::setInitialGuesses(double *x_init)
{
    d_explicit_init_vals.clear();
    for (unsigned i = 0; i < d_p; i++)
        gsl_vector_set(d_param_init, i, x_init[i]);
    d_initial_guesses_set = true;
    d_all_guesses_set = true;
}

bool Fit::dataLooksLikeDip(const std::vector<double> &y)
{
    std::vector<double> v;
    v.reserve(y.size());
    for (double yi : y) {
        if (std::isfinite(yi))
            v.push_back(yi);
    }
    const size_t n = v.size();
    if (n < 3)
        return false;
    std::vector<double> sorted = v;
    std::sort(sorted.begin(), sorted.end());

    // Baseline 1: the end points (mean of the first and last 5 %, at least one point each).
    const size_t k = std::max<size_t>(1, n / 20);
    double endSum = 0.0;
    for (size_t i = 0; i < k; ++i)
        endSum += v[i] + v[n - 1 - i];
    const double endBase = endSum / double(2 * k);

    // Baseline 2: the median.
    const double median = sorted[n / 2];

    // The extremes. One or two outliers (dropped readings at 0 under a peak of +400 on a
    // baseline of 1000) must not turn an upward peak into a dip, so the k-th smallest / largest
    // values are used (k = 3 .. 5, growing with the point count, at most a quarter of the
    // points): a peak or dip several points wide keeps most of its depth there. But a peak or
    // dip only 1-2 points wide has no depth left at the k-th value, and the decision fell to the
    // noise ([10]*9 + [2, 3] + [10]*9 and [10, 9, 2, 9, 10] were not dips; at n = 5-7 k reached
    // the median; an upward peak of FWHM 1 point among 20 was a dip in 9.5 % of noisy cases).
    // So the k-th values are used only when they still show a feature clearly above the noise
    // (5 sigma, sigma from the median absolute difference of neighbours); otherwise the feature
    // is that narrow one and the true lowest / highest values decide.
    const size_t kExt = std::min<size_t>(std::max<size_t>(3, n / 50), 5);
    const size_t kIdx = std::min(kExt - 1, (n - 1) / 4);
    std::vector<double> absDiff;
    absDiff.reserve(n - 1);
    for (size_t i = 0; i + 1 < n; ++i)
        absDiff.push_back(std::fabs(v[i + 1] - v[i]));
    std::nth_element(absDiff.begin(), absDiff.begin() + (n - 1) / 2, absDiff.end());
    // Median |difference| of two independent normal samples is 0.954 sigma.
    const double sigma = absDiff[(n - 1) / 2] / 0.954;
    const double yMinK = sorted[kIdx];
    const double yMaxK = sorted[n - 1 - kIdx];
    const bool useK = kIdx > 0 && std::max(median - yMinK, yMaxK - median) > 5.0 * sigma;
    const double yMin = useK ? yMinK : sorted.front();
    const double yMax = useK ? yMaxK : sorted.back();

    // A dip only when both baselines agree, so that a broad peak whose median lies high on
    // the peak (end points still low) keeps the usual upward guess.
    return (median - yMin) > (yMax - median) && (endBase - yMin) > (yMax - endBase);
}

QVariantMap Fit::settings(bool userChoices) const
{
    QVariantMap s{ { QStringLiteral("algorithm"), int(d_solver) },
                   { QStringLiteral("tolerance"), d_tolerance },
                   { QStringLiteral("maxIterations"), d_max_iterations },
                   { QStringLiteral("scaleErrors"), d_scale_errors },
                   { QStringLiteral("generateFunction"), d_gen_function },
                   { QStringLiteral("points"), d_points } };
    if (!userChoices)
        return s;

    QVariantList start, fixed, lower, upper;
    for (unsigned i = 0; i < d_p; ++i) {
        const double v = d_param_init ? gsl_vector_get(d_param_init, i)
                                      : std::numeric_limits<double>::quiet_NaN();
        if (std::isfinite(v))
            start << v;
        fixed << isParameterFixed(int(i));
        // as text: JSON has no infinite numbers
        double lo = 0.0, hi = 0.0;
        const bool bounded = hasParameterBounds(int(i), &lo, &hi);
        lower << (bounded ? QString::number(lo, 'g', 17) : QString());
        upper << (bounded ? QString::number(hi, 'g', 17) : QString());
    }
    if (start.size() == int(d_p)
        && (d_all_guesses_set || unsigned(d_explicit_init_vals.size()) >= d_p))
        s.insert(QStringLiteral("start"), start);
    s.insert(QStringLiteral("fixed"), fixed);
    s.insert(QStringLiteral("lower"), lower);
    s.insert(QStringLiteral("upper"), upper);
    s.insert(QStringLiteral("constraint"), d_linear_constraint_expr);
    if (d_explicit_weighting) {
        s.insert(QStringLiteral("weighting"), int(d_weighting_method));
        s.insert(QStringLiteral("weightColumn"), d_weighting_col);
    } else {
        s.insert(QStringLiteral("errorSource"), int(d_y_error_source));
        if (d_y_error_source == CustomErrors)
            s.insert(QStringLiteral("weightColumn"), d_y_error_dataset);
    }
    return s;
}

bool Fit::applySettings(const QVariantMap &s, bool freshStart)
{
    d_solver = static_cast<Algorithm>(s.value(QStringLiteral("algorithm"), int(d_solver)).toInt());
    d_tolerance = s.value(QStringLiteral("tolerance"), d_tolerance).toDouble();
    d_max_iterations = s.value(QStringLiteral("maxIterations"), d_max_iterations).toInt();
    scaleErrors(s.value(QStringLiteral("scaleErrors"), d_scale_errors).toBool());
    generateFunction(s.value(QStringLiteral("generateFunction"), d_gen_function).toBool(),
                     s.value(QStringLiteral("points"), d_points).toInt());

    const QVariantList start = s.value(QStringLiteral("start")).toList();
    const QVariantList fixed = s.value(QStringLiteral("fixed")).toList();
    const QStringList lower = s.value(QStringLiteral("lower")).toStringList();
    const QStringList upper = s.value(QStringLiteral("upper")).toStringList();
    const bool hasStart = d_param_init && start.size() == int(d_p);
    if (hasStart && !freshStart) {
        std::vector<double> values;
        for (const QVariant &v : start)
            values.push_back(v.toDouble());
        setInitialGuesses(values.data());
    } else {
        guessInitialValues();
    }
    for (int i = 0; i < int(d_p); ++i) {
        if (i < fixed.size() && fixed[i].toBool()) {
            setParameterFixed(i);
            if (hasStart && freshStart)
                setInitialGuess(i, fromInternalParameter(i, start[i].toDouble()));
        }
        if (i < lower.size() && i < upper.size() && !(lower[i].isEmpty() && upper[i].isEmpty()))
            setParameterBounds(i, lower[i].toDouble(), upper[i].toDouble());
    }

    const QString column = s.value(QStringLiteral("weightColumn")).toString();
    if (s.contains(QStringLiteral("weighting"))) {
        if (!setWeightingMethod(
                    static_cast<WeightingMethod>(s.value(QStringLiteral("weighting")).toInt()),
                    column))
            return false;
    } else if (s.contains(QStringLiteral("errorSource"))) {
        if (!setYErrorSource(
                    static_cast<ErrorSource>(s.value(QStringLiteral("errorSource")).toInt()),
                    column, true))
            return false;
    }
    return setLinearConstraintExpr(s.value(QStringLiteral("constraint")).toString());
}

void Fit::generateFunction(bool yes, int points)
{
    d_gen_function = yes;
    if (d_gen_function)
        d_points = points < 2 ? 2 : std::min(points, 1000000);
}

QString Fit::logFitInfo(const vector<double> &par, int iterations, int status,
                        const QString &plotName)
{
    QDateTime dt = QDateTime::currentDateTime();
    const QString curveTitle = sourceDatasetLabel();
    QString info = QStringLiteral("[%1\t%2: \"%3\"]\n")
                           .arg(QLocale().toString(dt), tr("Plot"), plotName);
    info += d_explanation + " " + tr("fit of dataset") + ": " + curveTitle;
    if (!d_formula.isEmpty())
        info += ", " + tr("using function") + ": " + d_formula + "\n";
    else
        info += "\n";

    info += tr("Y standard errors") + ": ";
    switch (d_y_error_source) {
    case UnknownErrors:
        info += tr("Unknown");
        break;
    case AssociatedErrors:
        info += tr("Associated dataset (%1)").arg(d_y_error_dataset);
        break;
    case PoissonErrors:
        info += tr("Statistical (assuming Poisson distribution)");
        break;
    case CustomErrors:
        info += tr("Arbitrary Dataset") + ": " + d_y_error_dataset;
        break;
    }
    info += "\n";

    if (is_non_linear) {
        if (d_solver == NelderMeadSimplex)
            info += tr("Nelder-Mead Simplex");
        else if (d_solver == UnscaledLevenbergMarquardt)
            info += tr("Unscaled Levenberg-Marquardt");
        else
            info += tr("Scaled Levenberg-Marquardt");

        info += tr(" algorithm with tolerance = ") + QLocale().toString(d_tolerance) + "\n";
    }

    if (!d_x.empty()) {
        const int rangePrec = qBound(4, d_prec, 7);
        info += tr("From x") + " = " + QLocale().toString(d_x[0], 'g', rangePrec) + " "
                + tr("to x") + " = " + QLocale().toString(d_x.back(), 'g', rangePrec) + "\n";
    }
    if (!converged() && status == GSL_SUCCESS) {
        info += "*** " + convergenceMessage() + " ***\n";
        info += tr("The parameters and the curve shown are the last iterate, not a converged "
                   "result.")
                + "\n";
    }
    for (const QString &note : fitNotes())
        info += note + "\n";

    auto fmtNum = [this](double v) -> QString {
        return std::isfinite(v) ? QLocale().toString(v, 'g', d_prec) : QString::fromUtf8("—");
    };
    double chi_2_dof = reducedChiSquare();
    const int dof = degreesOfFreedom();
    for (unsigned i = 0; i < d_p; i++) {
        const double se = parameterStdError(int(i));
        info += d_param_names[i] + " " + d_param_explain[i] + " = "
                + parameterText(int(i), par[i], d_prec) + " +/- " + fmtNum(se);
        double lo = 0.0, hi = 0.0;
        if (!isParameterFixed(int(i)) && parameterConfidenceInterval(int(i), 0.95, &lo, &hi))
            info += "   " + tr("95% CI") + " ["
                    + QLocale().toString(lo, 'g', digitsForError(lo, se, d_prec)) + ", "
                    + QLocale().toString(hi, 'g', digitsForError(hi, se, d_prec)) + "]";
        info += "\n";
    }
    info += "--------------------------------------------------------------------------------------"
            "\n";
    info += "Chi^2 = " + fmtNum(chi_2) + "\n";
    info += tr("Reduced Chi^2") + " (Chi^2/doF) = " + fmtNum(chi_2_dof) + "\n";
    info += tr("Degrees of freedom") + " = " + QString::number(std::max(0, dof)) + "\n";
    info += tr("RSS") + " = " + fmtNum(rss()) + "\n";
    info += tr("R^2") + " (COD) = " + fmtNum(rSquare()) + "\n";
    info += tr("Adjusted R^2") + " = " + fmtNum(adjustedRSquare()) + "\n";
    if (d_straight_line_fit)
        info += tr("Pearson's r (x, y)") + " = " + fmtNum(pearsonR()) + "\n";
    info += "--------------------------------------------------------------------------------------"
            "-\n";
    if (is_non_linear) {
        info += tr("Iterations") + " = " + QString::number(iterations) + "\n";
        if (status == GSL_SUCCESS && !converged())
            info += tr("Status") + " = " + convergenceMessage() + "\n";
        else if (status == GSL_SUCCESS)
            info += tr("Status") + " = " + tr("success") + "\n";
        else
            info += tr("Status") + " = " + gsl_strerror(status) + "\n";
        info += "----------------------------------------------------------------------------------"
                "-----\n";
    }
    return info;
}

double Fit::effectiveCovarScale() const
{
    if (d_y_error_source == UnknownErrors || d_scale_errors) {
        const int dof = degreesOfFreedom();
        if (dof > 0 && std::isfinite(chi_2) && chi_2 >= 0.0)
            return chi_2 / double(dof);
        return std::numeric_limits<double>::quiet_NaN();
    }
    return 1.0;
}

double Fit::reducedChiSquare() const
{
    if (!std::isfinite(chi_2) || chi_2 < 0.0)
        return std::numeric_limits<double>::quiet_NaN();
    const int dof = degreesOfFreedom();
    if (dof <= 0)
        return std::numeric_limits<double>::quiet_NaN();
    return chi_2 / double(dof);
}

namespace {

bool isCollinearLinearFit(const Fit *fit, const std::vector<double> &x)
{
    if (!dynamic_cast<const LinearFit *>(fit) || x.size() < 2)
        return false;
    double xMin = x[0];
    double xMax = x[0];
    double maxAbsX = 0.0;
    for (double xv : x) {
        if (!std::isfinite(xv))
            return true;
        if (xv < xMin)
            xMin = xv;
        if (xv > xMax)
            xMax = xv;
        const double ax = std::abs(xv);
        if (ax > maxAbsX)
            maxAbsX = ax;
    }
    const double xSpan = xMax - xMin;
    if (!std::isfinite(xSpan))
        return false;
    if (xSpan <= 0.0)
        return true;
    return (maxAbsX > 0.0 && xSpan <= 1e-14 * maxAbsX);
}

bool hasValidFitMetrics(const Fit *fit, const std::vector<double> &results, double chi2,
                        bool initErr, const std::vector<double> &x, const std::vector<double> &y)
{
    if (initErr || x.empty() || y.empty() || !std::isfinite(chi2) || chi2 < 0.0)
        return false;
    if (results.empty())
        return false;
    for (double v : results) {
        if (!std::isfinite(v))
            return false;
    }
    if (isCollinearLinearFit(fit, x))
        return false;
    return true;
}

} // namespace

double Fit::rss() const
{
    if (!hasValidFitMetrics(this, d_results, chi_2, d_init_err, d_x, d_y))
        return std::numeric_limits<double>::quiet_NaN();
    if (d_has_custom_rss) {
        return (std::isfinite(d_custom_rss) && d_custom_rss >= 0.0)
                ? d_custom_rss
                : std::numeric_limits<double>::quiet_NaN();
    }
    if (d_y_fit.size() == d_y.size() && !d_y.empty()) {
        const std::vector<double> w = computeWeightsVector();
        double sum = 0.0;
        size_t activeCount = 0;
        for (size_t i = 0; i < d_y.size(); ++i) {
            if (i < w.size() && !(w[i] > 0.0))
                continue;
            if (!std::isfinite(d_y[i]) || !std::isfinite(d_y_fit[i]))
                return std::numeric_limits<double>::quiet_NaN();
            double r = d_y[i] - d_y_fit[i];
            sum += r * r;
            ++activeCount;
        }
        if (activeCount == 0)
            return std::numeric_limits<double>::quiet_NaN();
        return std::isfinite(sum) ? sum : std::numeric_limits<double>::quiet_NaN();
    }
    return (std::isfinite(chi_2) && chi_2 >= 0.0)
            ? chi_2
            : std::numeric_limits<double>::quiet_NaN();
}

double Fit::rSquare() const
{
    if (d_has_custom_r2) {
        if (d_init_err || !std::isfinite(d_custom_r2))
            return std::numeric_limits<double>::quiet_NaN();
        return d_custom_r2;
    }

    // A failed or degenerate fit (e.g. collinear linear fit) has no valid R^2.
    if (!hasValidFitMetrics(this, d_results, chi_2, d_init_err, d_x, d_y))
        return std::numeric_limits<double>::quiet_NaN();

    double mean = 0.0, tss = 0.0, weights_sum = 0.0, sumSqY = 0.0;

    if (d_y_error_source == UnknownErrors && d_weighting_method == WeightNone) {
        mean = std::accumulate(d_y.cbegin(), d_y.cend(), 0.0) / double(d_y.size());
        for (auto it = d_y.cbegin(); d_y.cend() != it; ++it) {
            tss += (*it - mean) * (*it - mean);
            sumSqY += (*it) * (*it);
        }
    } else {
        const std::vector<double> w = computeWeightsVector();
        const size_t n = std::min(d_y.size(), w.size());
        for (size_t i = 0; i < n; ++i) {
            if (!(w[i] > 0.0) || !std::isfinite(w[i]))
                continue;
            mean += d_y[i] * w[i];
            weights_sum += w[i];
        }
        if (!(weights_sum > 0.0))
            return std::numeric_limits<double>::quiet_NaN();
        mean /= weights_sum;
        for (size_t i = 0; i < n; ++i) {
            if (!(w[i] > 0.0) || !std::isfinite(w[i]))
                continue;
            tss += (d_y[i] - mean) * (d_y[i] - mean) * w[i];
            sumSqY += d_y[i] * d_y[i] * w[i];
        }
    }
    if (tss <= 0.0 || Fit::sumOfSquaresNegligible(tss, sumSqY)) {
        if (chi_2 <= 0.0 || Fit::sumOfSquaresNegligible(chi_2, sumSqY))
            return 1.0;
        return std::numeric_limits<double>::quiet_NaN();
    }
    return 1.0 - chi_2 / tss;
}

double Fit::adjustedRSquare() const
{
    const double r2 = rSquare();
    if (!std::isfinite(r2))
        return std::numeric_limits<double>::quiet_NaN();
    const int nEff = effectivePointCount();
    const int dof = degreesOfFreedom();
    if (dof <= 0 || nEff <= 1)
        return std::numeric_limits<double>::quiet_NaN();
    return 1.0 - (1.0 - r2) * double(nEff - 1) / double(dof);
}

double Fit::pearsonR() const
{
    // Pearson's r is the signed x-y correlation of a straight-line regression. For any other
    // model "r" is ambiguous (the old corr(y, y_fit) was always >= 0 even for falling data),
    // so it is not reported.
    if (!d_straight_line_fit || !std::isfinite(chi_2) || chi_2 < 0.0)
        return std::numeric_limits<double>::quiet_NaN();
    return d_line_pearson_r;
}

int Fit::digitsForError(double value, double error, int minDigits, int maxDigits)
{
    value = std::fabs(value);
    if (!std::isfinite(value) || !std::isfinite(error) || !(value > 0.0) || !(error > 0.0))
        return minDigits;
    const double digits = std::floor(std::log10(value)) - std::floor(std::log10(error)) + 2.0;
    return std::max(minDigits, int(std::min(digits, double(maxDigits))));
}

QString Fit::parameterText(int i, double value, int minDigits) const
{
    // A fixed value is exact.
    const int digits = isParameterFixed(i) ? std::max(minDigits, 12)
                                           : digitsForError(value, parameterStdError(i), minDigits);
    return QLocale().toString(value, 'g', digits);
}

QString Fit::legendInfo()
{
    const QString curveTitle =
            (d_curve && d_graph && d_graph->curveIndex(d_curve) >= 0) ? d_curve->title().text()
                                                                      : objectName();
    QString info;
    if (!converged())
        info += convergenceMessage() + "\n";
    info += tr("Dataset") + ": " + curveTitle + "\n";
    info += tr("Function") + ": " + d_formula + "\n\n";

    const int dispPrec = qBound(3, d_prec, 5);
    auto fmtNum = [dispPrec](double v) -> QString {
        return std::isfinite(v) ? QLocale().toString(v, 'g', dispPrec) : QString::fromUtf8("—");
    };
    double chi_2_dof = reducedChiSquare();
    info += "Chi^2/doF = " + fmtNum(chi_2_dof) + "\n";
    info += tr("R^2") + " (COD) = " + fmtNum(rSquare()) + "\n";
    info += tr("Adj. R^2") + " = " + fmtNum(adjustedRSquare()) + "\n";

    for (unsigned i = 0; i < d_p; i++) {
        const double se = parameterStdError(int(i));
        info += d_param_names[i] + " = " + parameterText(int(i), d_results[i], dispPrec) + " +/- "
                + (std::isfinite(se) ? QLocale().toString(se, 'g', dispPrec)
                                     : QString::fromUtf8("—"))
                + "\n";
    }
    return info;
}

void Fit::applyWeightsToErrorVector(const std::vector<double> &weightsVec)
{
    d_y_errors.resize(d_x.size(), 1.0);
    const double inf = std::numeric_limits<double>::infinity();
    for (size_t i = 0; i < d_x.size(); ++i) {
        const double wi =
                (i < weightsVec.size() && std::isfinite(weightsVec[i]) && weightsVec[i] > 0.0)
                        ? weightsVec[i]
                        : 0.0;
        if (wi > 0.0) {
            const double sig = 1.0 / std::sqrt(wi);
            d_y_errors[i] = std::isfinite(sig) ? sig : inf;
        } else {
            // Excluded point (weight == 0): infinite sigma yields zero residual and zero Jacobian row.
            d_y_errors[i] = inf;
        }
    }
}

bool Fit::readAlignedColumnValues(const QString &colName, std::vector<double> &valsOut,
                                  bool failSilently) const
{
    if (colName.isEmpty())
        return false;
    ApplicationWindow *app = dynamic_cast<ApplicationWindow *>(parent());
    Table *t = app ? app->table(colName) : nullptr;
    if (!t)
        return false;
    const int col = t->colIndex(colName);
    if (col < 0)
        return false;
    if (unsigned(t->numRows()) < d_x.size()) {
        if (!failSilently && !isNonInteractiveFit(app, d_silent))
            SafeModal::critical(app, tr("Error"),
                                tr("The column %1 has less points than the fitted data set. "
                                   "Please choose another column!")
                                        .arg(colName));
        return false;
    }

    Column *colPtr = t->column(col);
    const double nan = std::numeric_limits<double>::quiet_NaN();
    valsOut.assign(d_x.size(), nan);
    DataCurve *dc = (d_curve && d_graph && d_graph->curveIndex(d_curve) >= 0)
            ? dynamic_cast<DataCurve *>(d_curve)
            : nullptr;
    for (size_t i = 0; i < d_x.size(); ++i) {
        int row = (i < d_indices.size()) ? int(d_indices[i]) : int(i);
        if (dc && dc->table() == t && i < d_indices.size()) {
            int trRow = dc->tableRow(int(d_indices[i]));
            if (trRow >= 0)
                row = trRow;
        }
        if (row < 0 || row >= t->numRows()) {
            if (!failSilently && !isNonInteractiveFit(app, d_silent))
                SafeModal::critical(app, tr("Error"),
                                    tr("The column %1 has less points than the fitted data set. "
                                       "Please choose another column!")
                                            .arg(colName));
            return false;
        }
        // A masked weight or error is no value, just like an empty cell.
        if (!colPtr || colPtr->isInvalid(row) || colPtr->isMasked(row))
            valsOut[i] = nan;
        else
            valsOut[i] = t->cell(row, col);
    }
    return true;
}

bool Fit::setYErrorSource(ErrorSource err, const QString &colName, bool fail_silently)
{
    try
    {
        d_y_errors.resize(d_x.size());
    }
    catch (const std::bad_alloc& e)
    {
        if (!fail_silently && !isNonInteractiveFit(parent(), d_silent)) {
            QPointer<Fit> self(this);
            SafeModal::critical((ApplicationWindow *)parent(), tr("ToriGraph") + " - " + tr("Error"),
                                tr("Could not allocate memory, operation aborted!\n")
                                        + tr("Allocator returned: ") + e.what());
            if (!self)
                return false;
        }
        d_init_err = true;
        return false;
    }

    auto updateExclusionNote = [this](const std::vector<double> &w, const QString &reason) {
        int excluded = 0;
        for (double wi : w) {
            if (!std::isfinite(wi) || !(wi > 0.0))
                ++excluded;
        }
        if (excluded > 0) {
            d_weighting_note = tr("Warning: %1 of %2 point(s) excluded with weight 0 (%3); "
                                  "degrees of freedom adjusted.")
                                       .arg(excluded)
                                       .arg(int(w.size()))
                                       .arg(reason);
        } else {
            d_weighting_note.clear();
        }
    };

    d_y_error_source = err;
    d_weighting_note.clear();
    switch (d_y_error_source) {
    case UnknownErrors: {
        d_y_error_dataset = QString();
        d_weighting_method = WeightNone;
        d_raw_weights.clear();
        d_raw_y_errors.clear();
        // using 1.0 here is important for correct error estimates,
        // cmp. Fit::fitGslMultifit and Fit::fitGslMultimin
        std::fill(d_y_errors.begin(), d_y_errors.end(), 1.0);
        break;
    }
    case AssociatedErrors: {
        bool error = true;
        std::vector<double> rawErrs;
        const bool curveAlive = (d_curve && d_graph && d_graph->curveIndex(d_curve) >= 0);
        if (curveAlive) {
            if (DataCurve *dc = dynamic_cast<DataCurve *>(d_curve)) {
                QList<DataCurve *> lst = dc->errorBarsList();
                foreach (DataCurve *c, lst) {
                    QwtErrorPlotCurve *er = dynamic_cast<QwtErrorPlotCurve *>(c);
                    if (!er || er->xErrors())
                        continue;
                    // A Y error bar curve without a single usable error (it is kept with NaN
                    // errors when e.g. its column is empty for the plotted rows) counts as no
                    // error bars: it would give every point weight 0. Same criterion as
                    // computeWeightsVector().
                    std::vector<double> vals(d_x.size(), std::numeric_limits<double>::quiet_NaN());
                    bool usable = false;
                    for (size_t j = 0; j < vals.size() && j < d_indices.size(); j++) {
                        vals[j] = er->errorValue(int(d_indices[j]));
                        if (std::isfinite(vals[j]) && vals[j] > 0.0 && vals[j] < 1e140)
                            usable = true;
                    }
                    if (!usable)
                        continue;
                    rawErrs = std::move(vals);
                    d_y_error_dataset = er->title().text();
                    error = false;
                    break;
                }
            }
        }
        if (error) {
            if (!fail_silently && !isNonInteractiveFit(parent(), d_silent))
                SafeModal::critical((ApplicationWindow *)parent(), tr("Error"),
                                    tr("The curve %1 has no associated Y error bars.")
                                            .arg(curveAlive ? d_curve->title().text() : QString()));
            return false;
        }
        d_raw_weights.clear();
        d_raw_y_errors = std::move(rawErrs);
        d_weighting_method = WeightInstrumental;
        const std::vector<double> w = computeWeightsVector();
        applyWeightsToErrorVector(w);
        updateExclusionNote(w, tr("non-positive or invalid associated Y error"));
        break;
    }
    case PoissonErrors: {
        const bool curveAlive = (d_curve && d_graph && d_graph->curveIndex(d_curve) >= 0);
        d_y_error_dataset = curveAlive ? d_curve->title().text() : QString();
        d_raw_weights.clear();
        d_raw_y_errors.clear();
        d_weighting_method = WeightStatistical;
        const std::vector<double> w = computeWeightsVector();
        applyWeightsToErrorVector(w);
        updateExclusionNote(w, tr("non-finite Y value"));
    } break;
    case CustomErrors: { // d_y_errors are equal to the values of the arbitrary dataset
        std::vector<double> rawErrs;
        if (!readAlignedColumnValues(colName, rawErrs, fail_silently))
            return false;

        d_y_error_dataset = colName;
        d_raw_weights.clear();
        d_raw_y_errors = std::move(rawErrs);
        d_weighting_method = WeightArbitraryDataset;
        const std::vector<double> w = computeWeightsVector();
        applyWeightsToErrorVector(w);
        updateExclusionNote(w, tr("non-positive or invalid custom Y error"));
    } break;
    }
    return true;
}

bool Fit::setWeightingMethod(WeightingMethod m, const QString &colName)
{
    auto updateExclusionNote = [this](const std::vector<double> &w, const QString &reason) {
        int excluded = 0;
        for (double wi : w) {
            if (!std::isfinite(wi) || !(wi > 0.0))
                ++excluded;
        }
        if (excluded > 0) {
            d_weighting_note = tr("Warning: %1 of %2 point(s) excluded with weight 0 (%3); "
                                  "degrees of freedom adjusted.")
                                       .arg(excluded)
                                       .arg(int(w.size()))
                                       .arg(reason);
        } else {
            d_weighting_note.clear();
        }
    };

    switch (m) {
    case WeightNone:
        if (!setYErrorSource(UnknownErrors, QString(), true))
            return false;
        d_weighting_method = WeightNone;
        d_explicit_weighting = false;
        d_weighting_col.clear();
        d_raw_weights.clear();
        d_raw_y_errors.clear();
        d_weighting_note.clear();
        return true;

    case WeightInstrumental: {
        bool ok = colName.isEmpty() ? setYErrorSource(AssociatedErrors, QString(), d_silent)
                                    : setYErrorSource(CustomErrors, colName, d_silent);
        if (ok) {
            d_weighting_method = WeightInstrumental;
            d_explicit_weighting = true;
            d_weighting_col = colName;
            d_raw_weights.clear();
        }
        return ok;
    }

    case WeightArbitraryDataset: {
        bool ok = setYErrorSource(CustomErrors, colName, d_silent);
        if (ok) {
            d_weighting_method = WeightArbitraryDataset;
            d_explicit_weighting = true;
            d_weighting_col = colName;
            d_raw_weights.clear();
        }
        return ok;
    }

    case WeightDirect: {
        std::vector<double> rawW;
        if (!readAlignedColumnValues(colName, rawW, d_silent))
            return false;
        d_raw_weights = std::move(rawW);
        d_raw_y_errors.clear();
        d_y_error_source = CustomErrors;
        d_y_error_dataset = colName;
        d_weighting_method = WeightDirect;
        d_explicit_weighting = true;
        d_weighting_col = colName;
        const std::vector<double> w = computeWeightsVector();
        applyWeightsToErrorVector(w);
        updateExclusionNote(w, tr("zero, negative, or invalid direct weight"));
        return true;
    }

    case WeightStatistical: {
        d_raw_weights.clear();
        d_raw_y_errors.clear();
        d_y_error_source = PoissonErrors;
        d_y_error_dataset = (d_curve && d_graph && d_graph->curveIndex(d_curve) >= 0)
                ? d_curve->title().text()
                : QString();
        d_weighting_method = WeightStatistical;
        d_explicit_weighting = true;
        d_weighting_col.clear();
        const std::vector<double> w = computeWeightsVector();
        applyWeightsToErrorVector(w);
        updateExclusionNote(w, tr("non-finite Y value"));
        return true;
    }

    case WeightProportional: {
        d_raw_weights.clear();
        d_raw_y_errors.clear();
        d_y_error_source = CustomErrors;
        d_y_error_dataset = (d_curve && d_graph && d_graph->curveIndex(d_curve) >= 0)
                ? d_curve->title().text()
                : QString();
        d_weighting_method = WeightProportional;
        d_explicit_weighting = true;
        d_weighting_col.clear();
        const std::vector<double> w = computeWeightsVector();
        applyWeightsToErrorVector(w);
        updateExclusionNote(w, tr("Y = 0 or non-finite Y in proportional 1/Y^2 weighting"));
        return true;
    }

    case WeightVariance: {
        std::vector<double> rawVar;
        if (!readAlignedColumnValues(colName, rawVar, d_silent))
            return false;
        d_raw_weights = std::move(rawVar);
        d_raw_y_errors.clear();
        d_y_error_source = CustomErrors;
        d_y_error_dataset = colName;
        d_weighting_method = WeightVariance;
        d_explicit_weighting = true;
        d_weighting_col = colName;
        const std::vector<double> w = computeWeightsVector();
        applyWeightsToErrorVector(w);
        updateExclusionNote(w, tr("zero, negative, or invalid variance"));
        return true;
    }
    }
    return false;
}

// The smallest |Y| that is not zero (up to rounding). Statistical weighting uses it for Y = 0, where
// 1/|Y| does not exist: 1 for counts, and in proportion to Y for any other unit.
static double smallestAbsY(const std::vector<double> &y)
{
    double maxAbs = 0.0;
    for (double v : y) {
        if (std::isfinite(v))
            maxAbs = std::max(maxAbs, std::abs(v));
    }
    if (!(maxAbs > 0.0))
        return 1.0;
    double smallest = maxAbs;
    for (double v : y) {
        if (std::isfinite(v) && std::abs(v) > 1e-9 * maxAbs)
            smallest = std::min(smallest, std::abs(v));
    }
    return smallest;
}

std::vector<double> Fit::computeWeightsVector() const
{
    const size_t n = d_x.size();
    std::vector<double> w(n, 1.0);
    if (n == 0)
        return w;

    // Never fabricate a minimum-positive fallback for <=0 or non-finite errors:
    // invalid points receive weight 0 (excluded from the objective and DOF).
    auto errorsToWeights = [&](const std::vector<double> &errs) {
        for (size_t i = 0; i < n; ++i) {
            if (i < errs.size() && std::isfinite(errs[i]) && errs[i] > 0.0 && errs[i] < 1e140) {
                const double s = errs[i];
                const double wi = 1.0 / (s * s);
                w[i] = (std::isfinite(wi) && wi > 0.0) ? wi : 0.0;
            } else {
                w[i] = 0.0;
            }
        }
    };

    if (d_in_bootstrap && d_y_errors.size() == n) {
        if (d_y_error_source == UnknownErrors && d_weighting_method == WeightNone)
            return w;
        errorsToWeights(d_y_errors);
        return w;
    }

    switch (d_weighting_method) {
    case WeightNone:
        if (d_y_error_source != UnknownErrors) {
            if (d_raw_y_errors.size() == n)
                errorsToWeights(d_raw_y_errors);
            else if (!d_y_errors.empty())
                errorsToWeights(d_y_errors);
        }
        return w;

    case WeightInstrumental:
    case WeightArbitraryDataset:
        errorsToWeights((d_raw_y_errors.size() == n) ? d_raw_y_errors : d_y_errors);
        return w;

    case WeightStatistical: {
        const double floorVal = smallestAbsY(d_y);
        for (size_t i = 0; i < n; ++i) {
            if (i < d_y.size() && std::isfinite(d_y[i]))
                w[i] = 1.0 / std::max(std::abs(d_y[i]), floorVal);
            else
                w[i] = 0.0;
        }
        return w;
    }

    case WeightProportional: {
        // w_i = 1 / y_i^2; points with y_i == 0 or non-finite y_i are excluded (w_i = 0)
        // rather than assigned an artificially tiny sigma that dominates the fit.
        for (size_t i = 0; i < n; ++i) {
            if (i < d_y.size() && std::isfinite(d_y[i]) && std::abs(d_y[i]) > 0.0) {
                const double ay = std::abs(d_y[i]);
                const double wi = 1.0 / (ay * ay);
                w[i] = (std::isfinite(wi) && wi > 0.0) ? wi : 0.0;
            } else {
                w[i] = 0.0;
            }
        }
        return w;
    }

    case WeightDirect: {
        if (d_raw_weights.size() == n) {
            for (size_t i = 0; i < n; ++i) {
                const double wi = d_raw_weights[i];
                w[i] = (std::isfinite(wi) && wi > 0.0) ? wi : 0.0;
            }
        } else {
            errorsToWeights(d_y_errors);
        }
        return w;
    }

    case WeightVariance: {
        if (d_raw_weights.size() == n) {
            for (size_t i = 0; i < n; ++i) {
                const double vi = d_raw_weights[i];
                if (std::isfinite(vi) && vi > 0.0) {
                    const double wi = 1.0 / vi;
                    w[i] = (std::isfinite(wi) && wi > 0.0) ? wi : 0.0;
                } else {
                    w[i] = 0.0;
                }
            }
        } else {
            errorsToWeights(d_y_errors);
        }
        return w;
    }
    }

    return w;
}

Table *Fit::parametersTable(const QString &tableName)
{
    ApplicationWindow *app = (ApplicationWindow *)parent();
    const ScopedProjectUndoStep oneStep(app ? app->project() : nullptr);
    // Parameter | Value | Error | LowerCI95 | UpperCI95 | DOF. The interval uses Student's t with
    // the residual degrees of freedom (same as OriginPro's "LCL/UCL"). Undefined cells (e.g. a
    // standard error with zero degrees of freedom) are left empty rather than filled with 0.
    Table *t = app->newTable(tableName, d_p, 6);
    t->setHeader(QStringList() << QStringLiteral("Parameter") << QStringLiteral("Value")
                               << QStringLiteral("Error") << QStringLiteral("LowerCI95")
                               << QStringLiteral("UpperCI95") << QStringLiteral("DOF"));
    const QStringList paramLongNames = { tr("Parameter"), tr("Value"),
                                         QCoreApplication::translate("FitResultTable", "Error"),
                                         tr("LowerCI95"), tr("UpperCI95"), tr("DOF") };
    t->column(0)->setColumnMode(SciDAVis::ColumnMode::Text);
    for (int c = 1; c < 6; ++c)
        t->column(c)->setColumnMode(SciDAVis::ColumnMode::Numeric);
    for (int c = 0; c < 6; ++c)
        t->column(c)->setLongName(paramLongNames[c]);
    const int dof = degreesOfFreedom();
    for (unsigned i = 0; i < d_p; i++) {
        t->column(0)->setTextAt(i, d_param_names[i]);
        t->column(1)->setValueAt(i, d_results[i]);
        const double se = parameterStdError(int(i));
        if (std::isfinite(se))
            t->column(2)->setValueAt(i, se);
        else
            t->column(2)->setInvalid(int(i), true);
        double lo = 0.0, hi = 0.0;
        if (!isParameterFixed(int(i)) && parameterConfidenceInterval(int(i), 0.95, &lo, &hi)) {
            t->column(3)->setValueAt(i, lo);
            t->column(4)->setValueAt(i, hi);
        } else {
            t->column(3)->setInvalid(int(i), true);
            t->column(4)->setInvalid(int(i), true);
        }
        t->column(5)->setValueAt(i, std::max(0, dof));
    }

    t->column(2)->setPlotDesignation(SciDAVis::yErr);
// TODO: replace or remove this
#if 0
	for (int j=0; j<3; j++)
		t->table()->adjustColumn(j);
#endif
    t->showNormal();
    return t;
}

Matrix *Fit::covarianceMatrix(const QString &matrixName)
{
    ApplicationWindow *app = (ApplicationWindow *)parent();
    const ScopedProjectUndoStep oneStep(app ? app->project() : nullptr);
    Matrix *m = app->newMatrix(matrixName, d_p, d_p);
    const double covScale = effectiveCovarScale();
    const bool undefined = !covar || !std::isfinite(covScale);
    const double nan = std::numeric_limits<double>::quiet_NaN();
    for (unsigned i = 0; i < d_p; i++) {
        for (unsigned j = 0; j < d_p; j++) {
            if (undefined) {
                m->setCell(i, j, nan);
            } else {
                const double val = covScale * gsl_matrix_get(covar, i, j);
                m->setCell(i, j, std::isfinite(val) ? val : nan);
            }
        }
    }
    m->showNormal();
    return m;
}

namespace {

// Fills yPlus / yMinus with the model at p + h and p - h (evalPair) and returns h: 1e-5 of the
// parameter, but not more than its standard error (a peak centre of 1e9 is known much better), or
// 1e-5 of its standard error when it is 0. The step grows while the change of the model
// drowns in the rounding of y (an offset fitted as 1e-17 next to y of order 1). h = 0: failed.
template<typename EvalPair>
double symmetricDifference(double p, double stdErr, const std::vector<double> &yPlus,
                           const std::vector<double> &yMinus, EvalPair evalPair)
{
    double h = 1e-5 * std::abs(p);
    if (!(h > 0.0))
        h = (std::isfinite(stdErr) && stdErr > 0.0) ? 1e-5 * stdErr : 1e-12;
    else if (std::isfinite(stdErr) && stdErr > 0.0)
        h = std::min(h, stdErr);
    double lastGood = 0.0;
    for (int i = 0;; ++i) {
        if (!evalPair(h))
            return (lastGood > 0.0 && evalPair(lastGood)) ? lastGood : 0.0;
        double yMax = 0.0, change = 0.0;
        for (size_t k = 0; k < yPlus.size(); ++k) {
            if (!std::isfinite(yPlus[k]) || !std::isfinite(yMinus[k]))
                continue;
            yMax = std::max({ yMax, std::abs(yPlus[k]), std::abs(yMinus[k]) });
            change = std::max(change, std::abs(yPlus[k] - yMinus[k]));
        }
        if (change >= 1e-12 * yMax || i >= 12)
            return h;
        lastGood = h;
        h *= (change > 1e-14 * yMax) ? 1e-10 * yMax / change : 1e4;
    }
}

} // namespace

Table *Fit::createResidualsTable(const QString &tableName)
{
    ApplicationWindow *app = (ApplicationWindow *)parent();
    const ScopedProjectUndoStep oneStep(app ? app->project() : nullptr);
    if (!app || d_init_err || d_x.empty() || d_y.size() != d_x.size())
        return nullptr;

    bool createdTempScript = false;
    if (!d_script && !d_formula.isEmpty() && scriptEnv) {
        d_script.reset(scriptEnv->newScript(d_formula, this, metaObject()->className()));
        createdTempScript = true;
    }

    if (d_y_fit.size() != d_x.size() && !d_results.empty()) {
        bool old_gen = d_gen_function;
        int old_pts = d_points;
        d_gen_function = false;
        d_points = int(d_x.size());
        std::vector<double> X_tmp(d_x.size()), Y_tmp(d_x.size());
        if (calculateFitCurveData(d_results, X_tmp, Y_tmp)) {
            d_y_fit = Y_tmp;
        }
        d_gen_function = old_gen;
        d_points = old_pts;
    }

    if (d_y_fit.size() != d_x.size()) {
        if (createdTempScript)
            d_script.reset();
        return nullptr;
    }

    const int rows = int(d_x.size());
    const std::vector<double> weightsVec = computeWeightsVector();
    std::vector<double> sqrtW(size_t(rows), 0.0);
    std::vector<bool> isActiveRow(size_t(rows), false);
    int activeRows = 0;
    for (int i = 0; i < rows; ++i) {
        const double wi = (size_t(i) < weightsVec.size() && std::isfinite(weightsVec[size_t(i)])
                           && weightsVec[size_t(i)] > 0.0)
                                  ? weightsVec[size_t(i)]
                                  : 0.0;
        if (wi > 0.0)
            sqrtW[size_t(i)] = std::sqrt(wi);
        isActiveRow[size_t(i)] = (sqrtW[size_t(i)] > 0.0 && std::isfinite(d_y[size_t(i)])
                                  && std::isfinite(d_y_fit[size_t(i)]));
        if (isActiveRow[size_t(i)])
            ++activeRows;
    }

    // Compute hat-matrix diagonal Leverage h_ii, Standardized Residuals, and Cook's Distance
    std::vector<double> leverage(size_t(rows), 0.0);
    int p_eff = std::max(1, effectiveFreeParameters());

    if (d_p > 0 && d_results.size() >= d_p) {
        std::vector<bool> fixedMask(d_p, false);
        std::vector<bool> boundedMask(d_p, false);
        std::vector<double> onesSlope(d_p, 1.0);
        std::vector<double> zeroOffset(d_p, 0.0);
        for (unsigned j = 0; j < d_p; ++j) {
            fixedMask[j] = isParameterFixed(int(j));
            boundedMask[j] = hasParameterBounds(int(j));
        }
        CompiledLinearConstraints lcUser = compileLinearConstraintsForFit(
                d_linear_constraint_expr, d_p, d_param_names, fixedMask, boundedMask, d_results,
                onesSlope, zeroOffset);

        std::vector<int> freeCols;
        for (unsigned j = 0; j < d_p; ++j) {
            if (!fixedMask[j] && !(lcUser.valid && lcUser.isDependent(int(j))))
                freeCols.push_back(int(j));
        }

        const size_t pFree = freeCols.size();
        if (pFree > 0) {
            p_eff = int(pFree);
            bool old_gen = d_gen_function;
            int old_pts = d_points;
            d_gen_function = false;
            d_points = rows;

            gsl_matrix *Jw = gsl_matrix_calloc(static_cast<size_t>(rows), pFree);
            std::vector<double> X_tmp(static_cast<size_t>(rows)),
                    Y_plus(static_cast<size_t>(rows)),
                    Y_minus(static_cast<size_t>(rows));
            bool jacOk = true;
            const double covScale = effectiveCovarScale();
            for (size_t k = 0; k < pFree; ++k) {
                const int j = freeCols[k];
                const double pj = d_results[size_t(j)];
                const double h = symmetricDifference(
                        pj, covar ? std::sqrt(covScale * gsl_matrix_get(covar, size_t(j), size_t(j))) : 0.0,
                        Y_plus, Y_minus, [&](double step) {
                            std::vector<double> pPlus = d_results;
                            std::vector<double> pMinus = d_results;
                            pPlus[size_t(j)] = pj + step;
                            pMinus[size_t(j)] = pj - step;
                            if (lcUser.valid) {
                                for (size_t m = 0; m < lcUser.dep_indices.size(); ++m) {
                                    double vp = lcUser.dep_const[m];
                                    double vm = lcUser.dep_const[m];
                                    for (int fj : freeCols) {
                                        const double c = lcUser.dep_full_coeffs[m][size_t(fj)];
                                        vp += c * pPlus[size_t(fj)];
                                        vm += c * pMinus[size_t(fj)];
                                    }
                                    pPlus[size_t(lcUser.dep_indices[m])] = vp;
                                    pMinus[size_t(lcUser.dep_indices[m])] = vm;
                                }
                            }
                            return calculateFitCurveData(pPlus, X_tmp, Y_plus)
                                    && calculateFitCurveData(pMinus, X_tmp, Y_minus);
                        });
                if (h > 0.0) {
                    for (int i = 0; i < rows; ++i) {
                        if (!isActiveRow[size_t(i)]) {
                            gsl_matrix_set(Jw, size_t(i), k, 0.0);
                            continue;
                        }
                        double dy_dp = (Y_plus[size_t(i)] - Y_minus[size_t(i)]) / (2.0 * h);
                        const double sw = sqrtW[size_t(i)];
                        gsl_matrix_set(Jw, size_t(i), k,
                                       (sw > 0.0 && std::isfinite(dy_dp)) ? (dy_dp * sw) : 0.0);
                    }
                } else {
                    jacOk = false;
                }
            }
            d_gen_function = old_gen;
            d_points = old_pts;

            if (jacOk) {
                gsl_matrix *invJTJ = gsl_matrix_calloc(pFree, pFree);
                gsl_multifit_covar(Jw, 0.0, invJTJ);
                for (int i = 0; i < rows; ++i) {
                    double hii = 0.0;
                    for (size_t a = 0; a < pFree; ++a) {
                        const double ja = gsl_matrix_get(Jw, size_t(i), a);
                        if (ja == 0.0)
                            continue;
                        for (size_t b = 0; b < pFree; ++b) {
                            hii += ja * gsl_matrix_get(invJTJ, a, b)
                                   * gsl_matrix_get(Jw, size_t(i), b);
                        }
                    }
                    if (std::isfinite(hii))
                        leverage[size_t(i)] = std::max(0.0, std::min(0.999999, hii));
                }
                gsl_matrix_free(invJTJ);
            }
            gsl_matrix_free(Jw);
        }
    }

    if (createdTempScript)
        d_script.reset();

    double weightedSse = 0.0;
    for (int i = 0; i < rows; ++i) {
        if (!isActiveRow[size_t(i)])
            continue;
        double rw = (d_y[size_t(i)] - d_y_fit[size_t(i)]) * sqrtW[size_t(i)];
        weightedSse += rw * rw;
    }
    const int dofInt = activeRows - p_eff;
    const bool validDof = (dofInt > 0);
    const double s2_w = validDof ? (weightedSse / double(dofInt))
                                 : std::numeric_limits<double>::quiet_NaN();

    QString name = tableName.isEmpty() ? app->generateUniqueName(tr("Residuals"))
                                       : app->generateUniqueName(tableName, false);
    Table *t = app->newTable(name, rows, 7);
    if (!t)
        return nullptr;

    t->setHeader(QStringList() << QStringLiteral("X") << QStringLiteral("Y_Obs")
                               << QStringLiteral("Y_Fit") << QStringLiteral("Residual")
                               << QStringLiteral("Standardized_Residual")
                               << QStringLiteral("Leverage_hii")
                               << QStringLiteral("Cooks_Distance"));
    const QStringList residLongNames = {
        tr("X"),
        tr("Y_Obs"),
        tr("Y_Fit"),
        tr("Residual"),
        tr("Standardized_Residual"),
        tr("Leverage_hii"),
        tr("Cooks_Distance")
    };
    for (int col = 0; col < 7; ++col) {
        t->column(col)->setColumnMode(SciDAVis::ColumnMode::Numeric);
        t->column(col)->setLongName(residLongNames[col]);
    }
    t->column(0)->setPlotDesignation(SciDAVis::X);
    for (int col = 1; col < 7; ++col)
        t->column(col)->setPlotDesignation(SciDAVis::Y);

    // Every write to a Column is a command of its own (milliseconds): collect the columns and
    // write each one once. A value that stays NaN becomes an empty cell.
    std::vector<QVector<qreal>> out(7, QVector<qreal>(rows, std::numeric_limits<double>::quiet_NaN()));
    for (int i = 0; i < rows; ++i) {
        const size_t idx = size_t(i);
        const double xVal = d_x[idx];
        const double yVal = d_y[idx];
        const double yFitVal = d_y_fit[idx];
        const double sw = sqrtW[idx];
        const double hii = leverage[idx];
        out[0][i] = xVal;
        out[1][i] = yVal;
        if (!std::isfinite(yFitVal))
            continue;
        const double rawRes = yVal - yFitVal;
        out[2][i] = yFitVal;
        out[3][i] = rawRes;
        out[5][i] = hii;
        if (validDof && isActiveRow[idx]) {
            const double wRes = rawRes * sw;
            const double oneMinusH = std::max(1e-6, 1.0 - hii);
            double stdRes = std::numeric_limits<double>::quiet_NaN();
            double cooksD = std::numeric_limits<double>::quiet_NaN();
            if (std::isfinite(s2_w)) {
                if (s2_w > 0.0) {
                    stdRes = wRes / std::sqrt(s2_w * oneMinusH);
                    cooksD = (stdRes * stdRes / double(std::max(1, p_eff))) * (hii / oneMinusH);
                } else {
                    stdRes = 0.0;
                    cooksD = 0.0;
                }
            }
            out[4][i] = stdRes;
            out[6][i] = cooksD;
        }
    }
    for (int col = 0; col < 7; ++col) {
        QVector<qreal> &vals = out[size_t(col)];
        QList<Interval<int>> empty;
        for (int i = 0; i < rows; ++i) {
            if (std::isfinite(vals[i]))
                continue;
            vals[i] = 0.0;
            if (!empty.isEmpty() && empty.last().end() == i - 1)
                empty.last() = Interval<int>(empty.last().start(), i);
            else
                empty << Interval<int>(i, i);
        }
        t->column(col)->replaceValues(0, vals);
        t->column(col)->setInvalid(empty);
    }

    if (!d_silent)
        t->showNormal();
    return t;
}

const vector<double> &Fit::errors()
{
    if (d_result_errors.empty()) {
        d_result_errors.resize(d_p, 0.0);
        if (covar) {
            const double covScale = effectiveCovarScale();
            // Residual-scaled errors are undefined without residual degrees of freedom
            const bool undefined = !std::isfinite(covScale)
                    || ((d_y_error_source == UnknownErrors || d_scale_errors)
                        && degreesOfFreedom() <= 0);
            for (unsigned i = 0; i < d_p; i++) {
                if (isParameterFixed(int(i)))
                    d_result_errors[i] = 0.0;
                else if (undefined || isUndetermined(int(i)))
                    d_result_errors[i] = std::numeric_limits<double>::quiet_NaN();
                else {
                    const double v = covScale * gsl_matrix_get(covar, i, i);
                    d_result_errors[i] = std::isfinite(v)
                            ? std::sqrt(std::max(0.0, v))
                            : std::numeric_limits<double>::quiet_NaN();
                }
            }
        }
    }
    return d_result_errors;
}

void Fit::fit()
{
    d_convergence = Failed; // until the solver runs
    d_formula_error_shown = false;
    if ((!d_graph && !d_table) || d_init_err)
        return;
    if (d_curve && (!d_graph || d_graph->curveIndex(d_curve) < 0)) {
        d_curve = nullptr;
        d_init_err = true;
        return;
    }

    if (d_x.empty()) {
        if (!isNonInteractiveFit(parent(), d_silent))
            SafeModal::critical((ApplicationWindow *)parent(), tr("Fit Error"),
                                tr("You didn't specify a valid data set for this fit operation. "
                                   "Operation aborted!"));
        return;
    }
    if (!d_p) {
        if (!isNonInteractiveFit(parent(), d_silent))
            SafeModal::critical(
                    (ApplicationWindow *)parent(), tr("Fit Error"),
                    tr("There are no parameters specified for this fit operation. Operation aborted!"));
        return;
    }
    d_has_custom_dof = false;
    d_has_custom_rss = false;
    const int minNeeded = std::max(1, effectiveFreeParameters());
    const int nActive = effectivePointCount();
    if (minNeeded > nActive) {
        d_convergence = TooFewPoints;
        d_points_needed = minNeeded;
        if (!isNonInteractiveFit(parent(), d_silent))
            SafeModal::critical(
                    (ApplicationWindow *)parent(), tr("Fit Error"),
                    tr("You need at least %1 valid data points (with positive weight) for this fit operation. "
                       "Operation aborted!")
                            .arg(minNeeded));
        return;
    }
    if (d_formula.isEmpty()) {
        if (!isNonInteractiveFit(parent(), d_silent))
            SafeModal::critical(
                    (ApplicationWindow *)parent(), tr("Fit Error"),
                    tr("You must specify a valid fit function first. Operation aborted!"));
        return;
    }

    d_has_custom_r2 = false;
    d_straight_line_fit = false;
    d_convergence = Converged;
    clearUndetermined();
    d_last_iterations = 0;
    d_fit_notes.clear();
    chi_2 = -1.0;
    d_y_fit.clear();
    d_covar_scaled = false;
    if (covar)
        gsl_matrix_set_zero(covar);
    if (!d_all_guesses_set && unsigned(d_explicit_init_vals.size()) < d_p) {
        guessInitialValues();
        applyExplicitInitialGuesses();
    } else if (!d_initial_guesses_set) {
        guessInitialValues();
    } else {
        applyExplicitInitialGuesses();
    }

    d_result_errors.clear();

    QApplication::setOverrideCursor(Qt::WaitCursor);

    QPointer<Fit> self(this);
    QPointer<Table> tblGuard(d_table);
    int status = GSL_EINVAL, iterations = 0;
    vector<double> par;
    d_script.reset(scriptEnv->newScript(d_formula, this, metaObject()->className()));
    connect(d_script.get(), SIGNAL(error(const QString &, const QString &, int)), this,
            SLOT(scriptError(const QString &, const QString &, int)));

    if (d_solver == NelderMeadSimplex)
        par = fitGslMultimin(iterations, status);
    else
        par = fitGslMultifit(iterations, status);

    if (!self) {
        QApplication::restoreOverrideCursor();
        return;
    }
    if (d_table && !tblGuard)
        d_table = nullptr;

    if (status == GSL_SUCCESS && std::isfinite(chi_2) && chi_2 >= 0.0)
        refineSolverResult(par, iterations, status);

    if (!self) {
        QApplication::restoreOverrideCursor();
        return;
    }
    if (d_table && !tblGuard)
        d_table = nullptr;

    if (status != GSL_SUCCESS || !std::isfinite(chi_2) || chi_2 < 0.0) {
        chi_2 = -1.0;
        d_y_fit.clear();
        if (status == GSL_SUCCESS)
            status = GSL_EINVAL;
        par.assign(d_p, std::numeric_limits<double>::quiet_NaN());
        d_convergence = Failed;
        const QString reason = failureReason();
        if (!reason.isEmpty())
            d_fit_notes << reason;
    }

    storeCustomFitResults(par);
    if (!self) {
        QApplication::restoreOverrideCursor();
        return;
    }
    if (status == GSL_SUCCESS && chi_2 >= 0.0) {
        // A curve further from the data than their mean usually means a wrong minimum (a model
        // with an offset can always do better); say so even when the solver stopped regularly.
        const double r2 = rSquare();
        if (std::isfinite(r2) && r2 < 0.0)
            d_fit_notes << tr("R^2 is negative: the fitted curve is further from the data than "
                              "their mean. The fit may have stopped away from the best "
                              "solution; check the initial values.");
    }
    if (status == GSL_SUCCESS && chi_2 >= 0.0 && !d_suppress_curve_output && d_graph) {
        const ScopedMultiLayerUndoStep graphStep(d_graph->multiLayerParent(), tr("Fit Curve"));
        generateFitCurve(par);
        if (!self) {
            QApplication::restoreOverrideCursor();
            return;
        }
        if ((d_conf_band || d_pred_band) && d_graph)
            addConfidenceAndPredictionBands(par);
        if (!self) {
            QApplication::restoreOverrideCursor();
            return;
        }
    }
    if (d_table && !tblGuard)
        d_table = nullptr;

    ApplicationWindow *app = qobject_cast<ApplicationWindow *>(parent());
    if (app && app->writeFitResultsToLog && !d_silent) {
        const QString targetName =
                d_graph ? d_graph->parentPlotName() : (tblGuard ? tblGuard->name() : objectName());
        app->updateLog(logFitInfo(d_results, iterations, status, targetName));
    }
    if (self && d_script)
        disconnect(d_script.get(), SIGNAL(error(const QString &, const QString &, int)), this,
                   SLOT(scriptError(const QString &, const QString &, int)));
    QApplication::restoreOverrideCursor();
}

void Fit::scriptError(const QString &message, const QString &script_name, int line_number)
{
    if (isNonInteractiveFit(parent(), d_silent))
        return;
    d_formula_error_shown = true;
    SafeModal::critical(qobject_cast<QWidget *>(parent()), tr("Input function error"),
                        QString("%1:%2\n").arg(script_name).arg(line_number) + message);
}

int Fit::evaluate_f(const gsl_vector *x, gsl_vector *f)
{
    QPointer<Fit> self(this);
    for (unsigned i = 0; i < d_p; i++) {
        d_script->setDouble(gsl_vector_get(x, i), d_param_names[i].toUtf8());
    }
    for (unsigned j = 0; j < d_x.size(); j++) {
        if (j >= d_y_errors.size() || !std::isfinite(d_y_errors[j]) || !(d_y_errors[j] > 0.0)) {
            gsl_vector_set(f, j, 0.0);
            continue;
        }
        if (!d_script->setDouble(d_x[j], "x"))
            return GSL_EINVAL;
        bool success;
        auto y = d_script->eval();
        if (!self)
            return GSL_EINVAL;
        if (y.isNull())
            return GSL_EINVAL;
        double yVal = y.toDouble(&success);
        if (!success || !std::isfinite(yVal))
            return GSL_EINVAL;
        gsl_vector_set(f, j, (yVal - d_y[j]) / d_y_errors[j]);
    }
    return GSL_SUCCESS;
}

double Fit::evaluate_d(const gsl_vector *x)
{
    QPointer<Fit> self(this);
    double result = 0.0;
    for (unsigned i = 0; i < d_p; i++)
        d_script->setDouble(gsl_vector_get(x, i), d_param_names[i].toUtf8());
    for (unsigned j = 0; j < d_x.size(); j++) {
        if (j >= d_y_errors.size() || !std::isfinite(d_y_errors[j]) || !(d_y_errors[j] > 0.0))
            continue;
        if (!d_script->setDouble(d_x[j], "x"))
            return std::numeric_limits<double>::quiet_NaN();
        bool success = false;
        auto y = d_script->eval();
        if (!self)
            return std::numeric_limits<double>::quiet_NaN();
        if (y.isNull())
            return std::numeric_limits<double>::quiet_NaN();
        double yVal = y.toDouble(&success);
        if (!success || !std::isfinite(yVal))
            return std::numeric_limits<double>::quiet_NaN();
        double r = (yVal - d_y[j]) / d_y_errors[j];
        result += r * r;
    }
    return result;
}

typedef struct
{
    Script *script;
    QByteArray param;
    bool success;
} DiffData;

double Fit::evaluate_df_helper(double x, void *params)
{
    DiffData *data = static_cast<DiffData *>(params);
    QPointer<Script> scriptGuard(data->script);
    if (!scriptGuard || !scriptGuard->setDouble(x, data->param)) {
        if (scriptGuard)
            scriptGuard->disconnect(SIGNAL(error(const QString &, const QString &, int)));
        data->success = false;
        return std::numeric_limits<double>::quiet_NaN();
    }
    bool success = false;
    QVariant v = scriptGuard->eval();
    if (!scriptGuard) {
        data->success = false;
        return std::numeric_limits<double>::quiet_NaN();
    }
    if (v.isNull()) {
        scriptGuard->disconnect(SIGNAL(error(const QString &, const QString &, int)));
        data->success = false;
        return std::numeric_limits<double>::quiet_NaN();
    }
    double result = v.toDouble(&success);
    if (!success || !std::isfinite(result)) {
        scriptGuard->disconnect(SIGNAL(error(const QString &, const QString &, int)));
        data->success = false;
        return std::numeric_limits<double>::quiet_NaN();
    }
    return result;
}

int Fit::evaluate_df(const gsl_vector *x, gsl_matrix *J)
{
    QPointer<Fit> self(this);
    double result, abserr;
    gsl_function F;
    F.function = &evaluate_df_helper;
    DiffData data;
    F.params = &data;
    data.script = d_script.get();
    data.success = true;
    for (unsigned i = 0; i < d_p; i++)
        d_script->setDouble(gsl_vector_get(x, i), d_param_names[i].toUtf8());

    // Difference step for each parameter: relative to the parameter's own size, never an
    // absolute floor. A fixed floor of 1e-8 is larger than parameters such as xc = 2e-9 (nm
    // written in metres) or t = 2e-9 (ns written in seconds) and made their derivatives wrong.
    // When the current value is close to 0, 1 % of the initial value sets the scale.
    // A parameter that also starts at 0 has no size of its own, and its unit is unknown: it
    // may be in x units (a peak centre xc, whose step must stay far below the peak width) or
    // in y units (an offset y0, whose step must not drown in the rounding of y). Both 1 % of
    // the x range and 1 % of the y range are tried, and the derivative with the smaller error
    // estimate of gsl_deriv_central is kept, until |p| outgrows them. (The largest |x| or |y|
    // as the single scale made the step of xc = 0 in a rocking curve, x = -0.05..0.05 deg,
    // y up to 1e6 counts, ten times the peak width.)
    double xMin = std::numeric_limits<double>::infinity(), xMax = -xMin;
    double yMin = xMin, yMax = -xMin, absMax = 0.0;
    for (size_t i = 0; i < d_x.size(); ++i) {
        if (std::isfinite(d_x[i])) {
            xMin = std::min(xMin, d_x[i]);
            xMax = std::max(xMax, d_x[i]);
            absMax = std::max(absMax, std::abs(d_x[i]));
        }
        if (i < d_y.size() && std::isfinite(d_y[i])) {
            yMin = std::min(yMin, d_y[i]);
            yMax = std::max(yMax, d_y[i]);
            absMax = std::max(absMax, std::abs(d_y[i]));
        }
    }
    if (!(absMax > 0.0) || !std::isfinite(absMax))
        absMax = 1.0;
    auto rangeScale = [absMax](double lo, double hi) {
        const double r = hi - lo;
        return (r > 0.0 && std::isfinite(r)) ? 0.01 * r : 0.01 * absMax;
    };
    const double xStepScale = rangeScale(xMin, xMax);
    const double yStepScale = rangeScale(yMin, yMax);
    // stepScale[j] > 0: the parameter's own scale; 0: started at 0, x / y range candidates
    std::vector<double> stepScale(d_p, 0.0);
    for (unsigned j = 0; j < d_p; ++j) {
        const double init = d_param_init ? std::abs(gsl_vector_get(d_param_init, j)) : 0.0;
        if (init > 0.0 && std::isfinite(init))
            stepScale[j] = 0.01 * init;
    }

    // central difference with step h, one-sided when a side is outside the model's domain;
    // false when no finite derivative could be formed
    auto derivAt = [&](double xj, double h, double &res, double &err) {
        data.success = true;
        gsl_deriv_central(&F, xj, h, &res, &err);
        if (data.success && std::isfinite(res) && std::isfinite(err))
            return true;
        if (data.success && std::isfinite(res)) {
            err = std::numeric_limits<double>::max();
            return true;
        }
        err = std::numeric_limits<double>::max();
        res = std::numeric_limits<double>::quiet_NaN();
        data.success = true;
        const double f0 = evaluate_df_helper(xj, &data);
        if (data.success && std::isfinite(f0)) {
            data.success = true;
            const double fPlus = evaluate_df_helper(xj + h, &data);
            if (data.success && std::isfinite(fPlus)) {
                res = (fPlus - f0) / h;
            } else {
                data.success = true;
                const double fMinus = evaluate_df_helper(xj - h, &data);
                if (data.success && std::isfinite(fMinus))
                    res = (f0 - fMinus) / h;
            }
        }
        return data.success && std::isfinite(res);
    };

    // The unit of a parameter that started at 0 can also be neither that of x nor that of y (the
    // coefficient c of c*x^2). A range step is usable when it changes the model by a small part of
    // the range of y. The result is 0 when both are usable, the usable one, or else a step found
    // by a search (0 again when there is none).
    const double yRangeSize = 100.0 * yStepScale;
    double yAbsMax = 0.0;
    for (double y : d_y) {
        if (std::isfinite(y))
            yAbsMax = std::max(yAbsMax, std::abs(y));
    }
    const double minChange = std::max(1e-10 * yRangeSize,
                                      1e2 * std::numeric_limits<double>::epsilon() * yAbsMax);
    const double maxChange = std::max(1e-2 * yRangeSize, 1e2 * minChange);
    auto modelChange = [&](double xj, double h) {
        double change = 0.0;
        for (double xi : d_x) {
            d_script->setDouble(xi, "x");
            data.success = true;
            const double f0 = evaluate_df_helper(xj, &data);
            const double f1 = evaluate_df_helper(xj + h, &data);
            if (!self)
                return 0.0;
            if (!data.success || !std::isfinite(f0) || !std::isfinite(f1))
                return std::numeric_limits<double>::infinity();
            change = std::max(change, std::abs(f1 - f0));
        }
        return change;
    };
    auto searchStep = [&](double xj) {
        const double hy = 1e-6 * std::max(std::abs(xj), yStepScale);
        const double yChange = modelChange(xj, hy);
        const bool yUsable = yChange >= minChange && yChange <= maxChange;
        double h = 1e-6 * std::max(std::abs(xj), xStepScale);
        for (int k = 0; k < 40 && self && h > 1e-250 && h < 1e250; ++k) {
            const double change = modelChange(xj, h);
            const bool usable = change >= minChange && change <= maxChange;
            if (k == 0 && yUsable)
                return usable ? 0.0 : hy;
            if (usable)
                return h;
            const double wanted = 0.1 * std::sqrt(minChange * maxChange);
            if (change > maxChange)
                h *= std::isfinite(change) ? std::max(wanted / change, 1e-30) : 1e-3;
            else
                h *= (change > 0.0) ? std::min(wanted / change, 1e30) : 1e6;
        }
        return 0.0;
    };

    // derivative at xj from the steps given by the x and y range, the more accurate one
    std::vector<double> searchedStep(d_p, 0.0);
    auto rangeDeriv = [&](double xj, const QByteArray &name, double searched, double &res,
                          double &err) {
        if (searched > 0.0)
            return derivAt(xj, searched, res, err);
        const double hx = 1e-6 * std::max(std::abs(xj), xStepScale);
        const double hy = 1e-6 * std::max(std::abs(xj), yStepScale);
        bool ok = derivAt(xj, hx, res, err);
        if (self && hy != hx) {
            d_script->setDouble(xj, name);
            double resY = 0.0, errY = 0.0;
            if (derivAt(xj, hy, resY, errY) && (!ok || errY < err)) {
                res = resY;
                err = errY;
                ok = true;
            }
        }
        return ok;
    };

    for (unsigned j = 0; j < d_p && self; ++j) {
        if (stepScale[j] > 0.0 || isParameterFixed(int(j)))
            continue;
        const double xj = gsl_vector_get(x, j);
        data.param = d_param_names[j].toUtf8();
        searchedStep[j] = searchStep(xj);
        if (self)
            d_script->setDouble(xj, d_param_names[j].toUtf8());
    }
    if (!self)
        return GSL_EINVAL;
    data.success = true;

    // The step of a position far from x = 0 must stay far below the width of what is there.
    std::vector<double> stepLimit(d_p, std::numeric_limits<double>::infinity());
    for (unsigned j = 0; j < d_p && self && xMax > xMin; ++j) {
        const double xj = gsl_vector_get(x, j);
        if (isParameterFixed(int(j)) || !(std::abs(xj) > 10.0 * (xMax - xMin)))
            continue;
        const double h = 1e-6 * std::max(std::abs(xj), stepScale[j]);
        data.param = d_param_names[j].toUtf8();
        const double limited = limitedStep(h, [&](double step, double &change, double &bend,
                                                  double &size) {
            for (size_t i = 0; i < d_x.size() && self; ++i) {
                if (i >= d_y_errors.size() || !std::isfinite(d_y_errors[i])
                    || !(d_y_errors[i] > 0.0))
                    continue;
                d_script->setDouble(d_x[i], "x");
                data.success = true;
                const double f0 = evaluate_df_helper(xj, &data);
                const double up = evaluate_df_helper(xj + step, &data) - f0;
                const double down = evaluate_df_helper(xj - step, &data) - f0;
                if (!data.success || !std::isfinite(up) || !std::isfinite(down))
                    return false;
                change = std::max({ change, std::abs(up), std::abs(down) });
                bend = std::max(bend, std::abs(up + down));
                size = std::max(size, std::abs(f0));
            }
            return true;
        });
        if (self) {
            d_script->setDouble(xj, d_param_names[j].toUtf8());
            if (limited < h)
                stepLimit[j] = limited;
        }
    }
    if (!self)
        return GSL_EINVAL;
    data.success = true;

    // Column sums of the squared derivatives and of their squared errors.
    std::vector<double> derivSq(d_p, 0.0), errorSq(d_p, 0.0);
    // One-sided differences come without an error estimate: use the rounding of y.
    auto errorOf = [&](unsigned i, double err, double h) {
        return (err < std::numeric_limits<double>::max())
                ? err
                : std::numeric_limits<double>::epsilon() * std::abs(d_y[i]) / h;
    };

    for (unsigned i = 0; i < d_x.size(); i++) {
        if (i >= d_y_errors.size() || !std::isfinite(d_y_errors[i]) || !(d_y_errors[i] > 0.0)) {
            for (unsigned j = 0; j < d_p; j++)
                gsl_matrix_set(J, i, j, 0.0);
            continue;
        }
        if (!d_script->setDouble(d_x[i], "x"))
            return GSL_EINVAL;
        double s = d_y_errors[i];
        for (unsigned j = 0; j < d_p; j++) {
            if (isParameterFixed(int(j))) {
                gsl_matrix_set(J, i, j, 0.0);
                continue;
            }
            const double xj = gsl_vector_get(x, j);
            data.param = d_param_names[j].toUtf8();
            bool ok = false;
            if (stepScale[j] > 0.0 || std::isfinite(stepLimit[j])) {
                const double h = std::min(stepLimit[j],
                                          1e-6 * std::max(std::abs(xj), stepScale[j]));
                ok = derivAt(xj, h, result, abserr);
                if (ok) {
                    derivSq[j] += (result / s) * (result / s);
                    const double e = errorOf(i, abserr, h) / s;
                    errorSq[j] += e * e;
                }
            } else {
                ok = rangeDeriv(xj, d_param_names[j].toUtf8(), searchedStep[j], result, abserr);
            }
            if (!self)
                return GSL_EINVAL;
            d_script->setDouble(xj, d_param_names[j].toUtf8());
            if (!ok)
                return GSL_EDOM;
            gsl_matrix_set(J, i, j, result / s);
        }
    }

    // An initial value far below the scale of the parameter (an offset started at 1e-8 with
    // y = 2..90) gives a step that drowns in the rounding of y: the column is noise, and the
    // tests for a minimum or an active bound that use it are chance. Such a column is computed
    // again with the x / y range steps and replaced when those are more accurate.
    for (unsigned j = 0; j < d_p; j++) {
        if (!(errorSq[j] > 1e-8 * derivSq[j]) || std::isfinite(stepLimit[j]))
            continue;
        const double xj = gsl_vector_get(x, j);
        const QByteArray name = d_param_names[j].toUtf8();
        const double h = 1e-6 * std::max(std::abs(xj), std::min(xStepScale, yStepScale));
        data.param = d_param_names[j].toUtf8();
        std::vector<double> column(d_x.size(), 0.0);
        double newErrorSq = 0.0;
        bool ok = true;
        for (unsigned i = 0; i < d_x.size() && ok; i++) {
            const double s = (i < d_y_errors.size()) ? d_y_errors[i] : 0.0;
            if (!std::isfinite(s) || !(s > 0.0))
                continue;
            if (!d_script->setDouble(d_x[i], "x"))
                return GSL_EINVAL;
            ok = rangeDeriv(xj, name, 0.0, result, abserr);
            if (!self)
                return GSL_EINVAL;
            d_script->setDouble(xj, name);
            column[i] = result / s;
            const double e = errorOf(i, abserr, h) / s;
            newErrorSq += e * e;
        }
        if (!ok || !(newErrorSq < errorSq[j]))
            continue;
        for (unsigned i = 0; i < d_x.size(); i++)
            gsl_matrix_set(J, i, j, column[i]);
    }
    return GSL_SUCCESS;
}

void Fit::generateFitCurve(const vector<double> &par)
{
    if (d_suppress_curve_output)
        return;

    if (!hasValidFitMetrics(this, par, chi_2, d_init_err, d_x, d_y))
        return;

    if (!d_gen_function)
        d_points = d_x.size();
    else
        d_points = d_points < 2 ? 2 : std::min(d_points, 1000000);
    if (d_points <= 0)
        return;
    const int requestedPoints = d_points;
    if (d_gen_function)
        d_points = pointsToDraw(par);

    std::vector<double> X(d_points);
    std::vector<double> Y(d_points);

    if (!evaluateModelCurve(par, X, Y)) {
        d_points = requestedPoints;
        if (!isNonInteractiveFit(parent(), d_silent))
            SafeModal::critical(0, tr("Fit failed"), tr("An error occurred during fit!"));
        return;
    }

    MultiLayer *ml = d_graph ? d_graph->multiLayerParent() : nullptr;
    const QString beforeSnap = ml ? ml->captureUndoSnapshot() : QString();

    if (d_gen_function) {
        QString baseName = objectName().trimmed();
        while (!baseName.isEmpty() && baseName.back().isDigit())
            baseName.chop(1);
        baseName = baseName.trimmed();
        if (baseName.endsWith(QStringLiteral("実行")))
            baseName.chop(2);
        baseName = baseName.trimmed();
        if (baseName.endsWith(QLatin1String("Fit")) && baseName.size() > 3
            && baseName.at(baseName.size() - 4).isLower()) {
            baseName.insert(baseName.size() - 3, QLatin1Char(' '));
        }
        if (baseName.isEmpty()) {
            baseName = tr("Fit").trimmed();
            if (baseName.endsWith(QStringLiteral("実行")))
                baseName.chop(2);
            baseName = baseName.trimmed();
            if (baseName.isEmpty())
                baseName = QStringLiteral("Fit");
        } else if (!baseName.contains(QLatin1String("Fit"), Qt::CaseInsensitive)
                   && !baseName.contains(QStringLiteral("フィット"))
                   && !baseName.contains(QStringLiteral("フィッティング"))) {
            QString fitSuffix = tr("Fit").trimmed();
            if (fitSuffix.endsWith(QStringLiteral("実行")))
                fitSuffix.chop(2);
            fitSuffix = fitSuffix.trimmed();
            if (fitSuffix.isEmpty())
                fitSuffix = QStringLiteral("Fit");
            const bool cjkJoin = (!baseName.isEmpty() && baseName.back().unicode() > 0x007F)
                    || (!fitSuffix.isEmpty() && fitSuffix.at(0).unicode() > 0x007F);
            baseName += cjkJoin ? fitSuffix : (QLatin1Char(' ') + fitSuffix);
        }
        insertFitFunctionCurve(baseName, X, Y);
        d_graph->replot();
    } else {
        QwtPlotCurve *rc = addResultCurve(X, Y);
        const int axesLw =
                (d_graph && d_graph->plotWidget()) ? d_graph->plotWidget()->axesLinewidth() : 1;
        if (rc && rc->pen().width() <= 1 && axesLw > 1) {
            QPen p = rc->pen();
            p.setWidth(qMax(1, axesLw));
            rc->setPen(p);
        }
        d_graph->addFitCurve(rc);
        if (d_graph)
            d_graph->replot();
    }
    d_points = requestedPoints;
    if (ml && !beforeSnap.isEmpty())
        ml->pushUndoSnapshot(tr("Fit Curve"), beforeSnap);
}

int Fit::pointsToDraw(int points, const std::vector<double> &dataX, double x0, double x1, bool logX,
                      const ModelParts &model)
{
    constexpr int kMaxPoints = 100000;
    if (points < 2 || points > kMaxPoints / 2 || !(x1 > x0))
        return points;
    const bool ratio = logX && x0 > 0.0;

    std::vector<double> data;
    for (size_t i = 0; i < dataX.size(); i += 1 + dataX.size() / kMaxPoints) {
        if (dataX[i] >= x0 && dataX[i] <= x1)
            data.push_back(dataX[i]);
    }
    std::sort(data.begin(), data.end());
    std::vector<double> at;
    for (size_t i = 0; i < data.size(); ++i) {
        if (i > 0 && data[i] > data[i - 1])
            at.push_back(ratio ? std::sqrt(data[i - 1]) * std::sqrt(data[i])
                               : data[i - 1] + 0.5 * (data[i] - data[i - 1]));
        at.push_back(data[i]);
    }
    std::vector<std::vector<double>> want, drawn;
    if (at.empty() || !model(at, want))
        return points;
    std::vector<double> tolerance;
    for (const std::vector<double> &part : want) {
        double lo = std::numeric_limits<double>::infinity(), hi = -lo;
        for (double v : part) {
            if (std::isfinite(v)) {
                lo = std::min(lo, v);
                hi = std::max(hi, v);
            }
        }
        // (and more than the rounding errors of a flat part)
        tolerance.push_back(0.01 * (hi - lo) + 1e-12 * std::max(std::abs(lo), std::abs(hi)));
    }

    // Each step halves the spacing, so the points of the coarser curve stay.
    for (int n = points;; n = 2 * n - 1) {
        std::vector<double> x(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i)
            x[size_t(i)] = FunctionCurve::sampleX(x0, x1, i, n, ratio);
        if (!model(x, drawn) || drawn.size() != want.size())
            return points;
        bool follows = true;
        size_t k = 0;
        for (size_t i = 0; i < at.size() && follows; ++i) {
            while (k + 2 < x.size() && x[k + 1] < at[i])
                ++k;
            const double t = ratio ? std::log(at[i] / x[k]) / std::log(x[k + 1] / x[k])
                                   : (at[i] - x[k]) / (x[k + 1] - x[k]);
            for (size_t p = 0; p < want.size() && follows; ++p) {
                const double miss =
                        drawn[p][k] + t * (drawn[p][k + 1] - drawn[p][k]) - want[p][i];
                follows = !(std::abs(miss) > tolerance[p]); // NaN: no value to compare with
            }
        }
        if (follows || n > kMaxPoints / 2)
            return n;
    }
}

int Fit::pointsToDraw(const std::vector<double> &solverPar)
{
    return pointsToDraw(d_points, d_x, d_x.front(), d_x.back(),
                        logSpacedX(d_x.front(), d_x.back()),
                        [&](const std::vector<double> &x, std::vector<std::vector<double>> &y) {
                            return evaluateModelParts(solverPar, x, y);
                        });
}

bool Fit::evaluateModelAt(const std::vector<double> &par, bool solverPar,
                          const std::vector<double> &x, std::vector<double> &y)
{
    // The curve functions of the models take X from the data when no uniform X is generated.
    std::vector<double> X(x.size()), at = x;
    y.assign(x.size(), 0.0);
    const bool oldGen = d_gen_function;
    const int oldPoints = d_points;
    d_x.swap(at);
    d_gen_function = false;
    d_points = int(x.size());
    const bool ok = solverPar ? evaluateModelCurve(par, X, y) : calculateFitCurveData(par, X, y);
    d_x.swap(at);
    d_gen_function = oldGen;
    d_points = oldPoints;
    return ok;
}

bool Fit::evaluateModelParts(const std::vector<double> &solverPar, const std::vector<double> &x,
                             std::vector<std::vector<double>> &y)
{
    y.resize(1);
    return evaluateModelAt(solverPar, true, x, y[0]);
}

void Fit::insertFitFunctionCurve(const QString &name, std::vector<double> &x,
                                 std::vector<double> &y, int penWidth)
{
    if (!d_graph)
        return;
    QString cleanBase = name.trimmed();
    cleanBase.replace(QStringLiteral("フィット実行"), QStringLiteral("フィット"));
    QString title = cleanBase;
    if (d_graph && (title.isEmpty() || d_graph->curvesList().contains(title))) {
        title = d_graph->generateFunctionName(
                cleanBase.isEmpty() ? QStringLiteral("Fit") : (cleanBase + QLatin1Char(' ')));
    }
    const int axesLw =
            (d_graph && d_graph->plotWidget()) ? d_graph->plotWidget()->axesLinewidth() : 1;
    const int effWidth = (penWidth <= 1) ? qMax(penWidth, axesLw) : penWidth;
    FunctionCurve *c =
            new FunctionCurve((ApplicationWindow *)parent(), FunctionCurve::Normal, title);
    c->setPen(QPen(d_curveColor, effWidth));
    // "Set data by copying x- and y-values from specified memory blocks."
    c->setData(x.data(), y.data(), d_points);
    c->setRange(d_x.front(), d_x.back());
    c->setLogSpacing(logSpacedX(d_x.front(), d_x.back()));

    QString formula;
    // Exact values: the curve is calculated again from this text by undo and on reopening.
    for (unsigned j = 0; j < d_p; j++)
        formula += QString("%1=%2\n").arg(
                d_param_names[j],
                QString::number(d_results[j], 'g', QLocale::FloatingPointShortest));
    formula += "\n";
    formula += d_formula;
    c->setFormula(formula);
    // フィットした曲線と同じ軸に付ける（「データと同じ X」の addResultCurve と同じ扱い）。
    attachToSourceAxes(c);
    d_graph->insertPlotItem(c, Graph::Line);
    d_graph->addFitCurve(c);
}

Fit::~Fit()
{
    if (!d_p)
        return;

    if (is_non_linear)
        gsl_vector_free(d_param_init);

    gsl_matrix_free(covar);
}

bool Fit::logSpacedX(double x0, double x1, const QwtPlotCurve *source) const
{
    if (!source)
        source = d_curve;
    if (!source || !d_graph || !d_graph->plotWidget() || !(x0 > 0.0) || !(x1 > 0.0)
        || d_graph->curveIndex(const_cast<QwtPlotCurve *>(source)) < 0)
        return false;
    return Plot::isLog10ScaleEngine(d_graph->plotWidget()->axisScaleEngine(source->xAxis()));
}

void Fit::generateX(std::vector<double> &X) const
{
    if (d_gen_function) {
        const bool logSpacing = logSpacedX(d_x.front(), d_x.back());
        for (int i = 0; i < d_points; i++)
            X[i] = FunctionCurve::sampleX(d_x.front(), d_x.back(), i, d_points, logSpacing);
    } else
        for (int i = 0; i < d_points; i++)
            X[i] = d_x[i];
}

void Fit::ensureConstraintCapacity(int index)
{
    if (index < 0)
        return;
    size_t req = std::max<size_t>(size_t(d_p), size_t(index + 1));
    if (d_param_fixed.size() < req)
        d_param_fixed.resize(req, false);
    if (d_param_bounded.size() < req)
        d_param_bounded.resize(req, false);
    if (d_param_min.size() < req)
        d_param_min.resize(req, -std::numeric_limits<double>::infinity());
    if (d_param_max.size() < req)
        d_param_max.resize(req, std::numeric_limits<double>::infinity());
}

void Fit::applyExplicitInitialGuesses()
{
    if (!d_param_init)
        return;
    for (auto it = d_explicit_init_vals.constBegin(); it != d_explicit_init_vals.constEnd(); ++it) {
        int idx = it.key();
        if (idx >= 0 && unsigned(idx) < d_p)
            gsl_vector_set(d_param_init, idx, toInternalParameter(idx, it.value()));
    }
}

void Fit::setParameterFixed(int index, bool fixed)
{
    if (index < 0)
        return;
    ensureConstraintCapacity(index);
    d_param_fixed[size_t(index)] = fixed;
}

bool Fit::isParameterFixed(int index) const
{
    if (index < 0 || size_t(index) >= d_param_fixed.size())
        return false;
    return d_param_fixed[size_t(index)];
}

void Fit::setParameterBounds(int index, double minVal, double maxVal)
{
    if (index < 0)
        return;
    ensureConstraintCapacity(index);
    if (std::isnan(minVal))
        minVal = -std::numeric_limits<double>::infinity();
    if (std::isnan(maxVal))
        maxVal = std::numeric_limits<double>::infinity();
    if (minVal > maxVal)
        std::swap(minVal, maxVal);
    d_param_bounded[size_t(index)] = true;
    d_param_min[size_t(index)] = minVal;
    d_param_max[size_t(index)] = maxVal;
}

void Fit::clearParameterBounds(int index)
{
    if (index < 0 || size_t(index) >= d_param_bounded.size())
        return;
    d_param_bounded[size_t(index)] = false;
    d_param_min[size_t(index)] = -std::numeric_limits<double>::infinity();
    d_param_max[size_t(index)] = std::numeric_limits<double>::infinity();
}

bool Fit::hasParameterBounds(int index, double *minOut, double *maxOut) const
{
    if (index < 0 || size_t(index) >= d_param_bounded.size() || !d_param_bounded[size_t(index)])
        return false;
    if (minOut)
        *minOut = d_param_min[size_t(index)];
    if (maxOut)
        *maxOut = d_param_max[size_t(index)];
    return true;
}

bool Fit::setLinearConstraintExpr(const QString &exprList)
{
    QString trimmed = exprList.trimmed();
    if (trimmed.isEmpty()) {
        d_linear_constraint_expr.clear();
        return true;
    }

    std::vector<ParsedLinearEquation> parsed;
    if (!parseLinearConstraintList(trimmed, parsed))
        return false;

    if (d_p > 0 && !d_param_names.isEmpty()) {
        std::vector<bool> fixedMask(d_p, false);
        std::vector<bool> boundedMask(d_p, false);
        std::vector<double> baseVals(d_p, 0.0);
        std::vector<double> slopeToUser(d_p, 1.0);
        std::vector<double> offsetToUser(d_p, 0.0);
        for (unsigned j = 0; j < d_p; ++j) {
            fixedMask[j] = isParameterFixed(int(j));
            boundedMask[j] = hasParameterBounds(int(j));
            if (d_param_init)
                baseVals[j] = gsl_vector_get(d_param_init, j);
            double u0 = fromInternalParameter(int(j), 0.0);
            double u1 = fromInternalParameter(int(j), 1.0);
            if (std::isfinite(u0) && std::isfinite(u1) && u1 != u0) {
                slopeToUser[j] = u1 - u0;
                offsetToUser[j] = u0;
            } else {
                slopeToUser[j] = 1.0;
                offsetToUser[j] = 0.0;
            }
        }
        CompiledLinearConstraints lc = compileLinearConstraintsForFit(
                trimmed, d_p, d_param_names, fixedMask, boundedMask, baseVals, slopeToUser,
                offsetToUser);
        if (!lc.valid)
            return false;
    }

    d_linear_constraint_expr = trimmed;
    return true;
}

int Fit::effectivePointCount() const
{
    if (d_has_custom_dof)
        return std::max(0, d_custom_n_points);
    if (d_x.empty())
        return 0;
    if (d_y_error_source == UnknownErrors && d_weighting_method == WeightNone)
        return int(d_x.size());
    const std::vector<double> w = computeWeightsVector();
    int active = 0;
    for (double wi : w) {
        if (std::isfinite(wi) && wi > 0.0)
            ++active;
    }
    return active;
}

int Fit::effectiveFreeParameters() const
{
    if (d_has_custom_dof)
        return std::max(0, d_custom_p_free);
    int count = 0;
    std::vector<bool> fixedMask(d_p, false);
    std::vector<bool> boundedMask(d_p, false);
    std::vector<double> baseVals(d_p, 0.0);
    std::vector<double> slopeToUser(d_p, 1.0);
    std::vector<double> offsetToUser(d_p, 0.0);

    for (unsigned j = 0; j < d_p; ++j) {
        bool fixed = isParameterFixed(int(j));
        fixedMask[j] = fixed;
        boundedMask[j] = hasParameterBounds(int(j));
        if (d_param_init)
            baseVals[j] = gsl_vector_get(d_param_init, j);
        double u0 = fromInternalParameter(int(j), 0.0);
        double u1 = fromInternalParameter(int(j), 1.0);
        if (std::isfinite(u0) && std::isfinite(u1) && u1 != u0) {
            slopeToUser[j] = u1 - u0;
            offsetToUser[j] = u0;
        } else {
            slopeToUser[j] = 1.0;
            offsetToUser[j] = 0.0;
        }
        if (!fixed)
            ++count;
    }

    if (!d_linear_constraint_expr.trimmed().isEmpty() && d_p > 0) {
        CompiledLinearConstraints lc = compileLinearConstraintsForFit(
                d_linear_constraint_expr, d_p, d_param_names, fixedMask, boundedMask, baseVals,
                slopeToUser, offsetToUser);
        if (lc.valid)
            count = std::max(0, count - int(lc.dep_indices.size()));
    }
    return count;
}

bool Fit::hasActiveConstraints() const
{
    if (!d_linear_constraint_expr.trimmed().isEmpty())
        return true;
    for (unsigned j = 0; j < d_p; ++j) {
        if (isParameterFixed(int(j)) || hasParameterBounds(int(j)))
            return true;
    }
    return false;
}

bool Fit::evaluatePreviewCurve(std::vector<double> &X, std::vector<double> &Y, int nPoints)
{
    if (d_init_err || d_x.size() < 2 || d_p == 0)
        return false;

    bool createdScript = false;
    if (!d_script && !d_formula.isEmpty() && scriptEnv) {
        d_script.reset(scriptEnv->newScript(d_formula, this, metaObject()->className()));
        createdScript = true;
    }

    std::vector<double> userGuess(d_p, 0.0);
    for (unsigned j = 0; j < d_p; ++j)
        userGuess[j] = initialGuess(int(j));

    if (!d_linear_constraint_expr.trimmed().isEmpty()) {
        std::vector<bool> fixedMask(d_p, false);
        std::vector<bool> boundedMask(d_p, false);
        std::vector<double> onesSlope(d_p, 1.0);
        std::vector<double> zeroOffset(d_p, 0.0);
        for (unsigned j = 0; j < d_p; ++j) {
            fixedMask[j] = isParameterFixed(int(j));
            boundedMask[j] = hasParameterBounds(int(j));
        }
        CompiledLinearConstraints lc = compileLinearConstraintsForFit(
                d_linear_constraint_expr, d_p, d_param_names, fixedMask, boundedMask, userGuess,
                onesSlope, zeroOffset);
        if (lc.valid && !lc.dep_indices.empty()) {
            for (size_t m = 0; m < lc.dep_indices.size(); ++m) {
                double val = lc.dep_const[m];
                for (unsigned j = 0; j < d_p; ++j) {
                    if (!fixedMask[j] && !lc.isDependent(int(j)))
                        val += lc.dep_full_coeffs[m][j] * userGuess[j];
                }
                userGuess[size_t(lc.dep_indices[m])] = val;
            }
        }
    }

    const int pts = pointsToDraw(
            std::max(2, nPoints), d_x, d_x.front(), d_x.back(),
            logSpacedX(d_x.front(), d_x.back()),
            [&](const std::vector<double> &x, std::vector<std::vector<double>> &y) {
                y.resize(1);
                return evaluateModelAt(userGuess, false, x, y[0]);
            });
    const bool oldGen = d_gen_function;
    const int oldPoints = d_points;
    d_gen_function = true;
    d_points = pts;
    X.resize(size_t(pts));
    Y.resize(size_t(pts));
    const bool ok = calculateFitCurveData(userGuess, X, Y);
    d_gen_function = oldGen;
    d_points = oldPoints;

    if (createdScript)
        d_script.reset();

    if (!ok)
        return false;
    for (double yv : Y) {
        if (!std::isfinite(yv))
            return false;
    }
    return true;
}

Fit::BootstrapResult Fit::runBootstrapCI(int nSamples, double confLevel, int mode)
{
    BootstrapResult out;
    if (d_init_err || d_x.empty() || d_y.size() != d_x.size() || d_p == 0 || nSamples < 2)
        return out;

    const double cl = std::max(0.50, std::min(0.9999, confLevel));
    const bool origSilent = d_silent;
    const bool origSuppress = d_suppress_curve_output;

    // Ensure baseline fit and d_y_fit exist
    if (d_results.size() < d_p) {
        d_silent = true;
        d_suppress_curve_output = true;
        fit();
        d_silent = origSilent;
        d_suppress_curve_output = origSuppress;
    }
    if (d_results.size() < d_p)
        return out;

    if (d_y_fit.size() != d_x.size()) {
        bool createdTmp = false;
        if (!d_script && !d_formula.isEmpty() && scriptEnv) {
            d_script.reset(scriptEnv->newScript(d_formula, this, metaObject()->className()));
            createdTmp = true;
        }
        bool oldGen = d_gen_function;
        int oldPts = d_points;
        d_gen_function = false;
        d_points = int(d_x.size());
        std::vector<double> X_tmp(d_x.size()), Y_tmp(d_x.size());
        if (calculateFitCurveData(d_results, X_tmp, Y_tmp))
            d_y_fit = Y_tmp;
        d_gen_function = oldGen;
        d_points = oldPts;
        if (createdTmp)
            d_script.reset();
    }
    if (d_y_fit.size() != d_x.size()) {
        d_silent = true;
        d_suppress_curve_output = true;
        fit();
        d_silent = origSilent;
        d_suppress_curve_output = origSuppress;
        if (d_y_fit.size() != d_x.size())
            return out;
    }

    // Snapshot full fitter state so caller sees baseline fit untouched
    const std::vector<double> savedY = d_y;
    const std::vector<double> savedYFit = d_y_fit;
    const std::vector<double> savedYErrors = d_y_errors;
    const std::vector<double> savedRawYErrors = d_raw_y_errors;
    const QString savedWeightingNote = d_weighting_note;
    const std::vector<double> savedResults = d_results;
    const std::vector<double> savedResultErrors = d_result_errors;
    const double savedChi2 = chi_2;
    const int savedMaxIter = d_max_iterations;
    const ConvergenceState savedConvergence = d_convergence;
    const std::vector<bool> savedUndetermined = d_undetermined;
    const QStringList savedUndeterminedNames = d_undetermined_names;
    const int savedIterations = d_last_iterations;
    const QStringList savedNotes = d_fit_notes;
    const bool savedStraightLine = d_straight_line_fit;
    const double savedLineR = d_line_pearson_r;
    const bool savedCovarScaled = d_covar_scaled;
    const bool savedHasCustomDof = d_has_custom_dof;
    const int savedCustomN = d_custom_n_points;
    const int savedCustomP = d_custom_p_free;
    const bool savedHasCustomR2 = d_has_custom_r2;
    const double savedCustomR2 = d_custom_r2;
    const bool savedHasCustomRss = d_has_custom_rss;
    const double savedCustomRss = d_custom_rss;

    std::vector<double> savedParamInit(d_p, 0.0);
    if (d_param_init) {
        for (unsigned j = 0; j < d_p; ++j)
            savedParamInit[j] = gsl_vector_get(d_param_init, j);
    }
    std::vector<double> savedCovar(size_t(d_p) * size_t(d_p), 0.0);
    if (covar) {
        for (unsigned r = 0; r < d_p; ++r)
            for (unsigned c = 0; c < d_p; ++c)
                savedCovar[size_t(r) * size_t(d_p) + size_t(c)] = gsl_matrix_get(covar, r, c);
    }

    const size_t n = d_x.size();
    const std::vector<double> baseWeights = computeWeightsVector();
    std::vector<size_t> activeIdx;
    activeIdx.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        if (i < baseWeights.size() && std::isfinite(baseWeights[i]) && baseWeights[i] > 0.0
            && i < savedY.size() && std::isfinite(savedY[i]) && i < savedYFit.size()
            && std::isfinite(savedYFit[i])) {
            activeIdx.push_back(i);
        }
    }
    if (activeIdx.empty())
        return out;

    const int pEff = std::max(0, effectiveFreeParameters());
    const double dofScale =
            std::sqrt(double(activeIdx.size()) / std::max(1.0, double(int(activeIdx.size()) - pEff)));

    std::vector<double> sigmaVec(n, std::numeric_limits<double>::infinity());
    std::vector<double> activeNormRes;
    activeNormRes.reserve(activeIdx.size());
    double meanNormRes = 0.0;
    for (size_t idx : activeIdx) {
        sigmaVec[idx] = 1.0 / std::sqrt(baseWeights[idx]);
        const double nr = (savedY[idx] - savedYFit[idx]) / sigmaVec[idx];
        activeNormRes.push_back(nr);
        meanNormRes += nr;
    }
    meanNormRes /= double(activeIdx.size());
    std::vector<double> centeredScaledNormRes(activeIdx.size(), 0.0);
    for (size_t k = 0; k < activeIdx.size(); ++k)
        centeredScaledNormRes[k] = dofScale * (activeNormRes[k] - meanNormRes);

    bool createdBootScript = false;
    if (is_non_linear && !d_script && !d_formula.isEmpty() && scriptEnv) {
        d_script.reset(scriptEnv->newScript(d_formula, this, metaObject()->className()));
        createdBootScript = true;
    }

    std::vector<double> warmInternal(d_p, 0.0);
    for (unsigned j = 0; j < d_p; ++j)
        warmInternal[j] = toInternalParameter(int(j), savedResults[j]);

    std::vector<std::vector<double>> replicates(d_p);
    for (unsigned j = 0; j < d_p; ++j)
        replicates[j].reserve(size_t(nSamples));

    std::mt19937_64 rng(0x5EED2026ULL);
    std::uniform_int_distribution<size_t> idxDist(0, activeIdx.size() - 1);
    std::bernoulli_distribution rademacher(0.5);

    d_silent = true;
    d_suppress_curve_output = true;
    d_in_bootstrap = true;
    d_max_iterations = std::min(savedMaxIter, 250);

    for (int b = 0; b < nSamples; ++b) {
        d_y = savedY;
        for (size_t idx : activeIdx) {
            if (mode == 1) {
                // Wild Bootstrap (Rademacher sign flip for heteroscedastic errors)
                const double sign = rademacher(rng) ? 1.0 : -1.0;
                d_y[idx] = savedYFit[idx] + sign * dofScale * (savedY[idx] - savedYFit[idx]);
            } else {
                // Nonparametric Residual Bootstrap
                const size_t u = idxDist(rng);
                d_y[idx] = savedYFit[idx] + sigmaVec[idx] * centeredScaledNormRes[u];
            }
        }
        d_y_errors = savedYErrors;

        bool repOk = false;
        if (is_non_linear && d_param_init && (d_f || d_fsimplex)) {
            for (unsigned j = 0; j < d_p; ++j)
                gsl_vector_set(d_param_init, j, warmInternal[j]);
            int iter = 0;
            int st = GSL_FAILURE;
            std::vector<double> par = (d_solver == NelderMeadSimplex) ? fitGslMultimin(iter, st)
                                                                      : fitGslMultifit(iter, st);
            // Exclude non-converged replicates rather than polluting the bootstrap distribution.
            if (st == GSL_SUCCESS && converged() && std::isfinite(chi_2) && chi_2 >= 0.0
                && par.size() == d_p) {
                storeCustomFitResults(par);
                repOk = (d_results.size() >= d_p);
            }
        } else {
            fit();
            repOk = (converged() && std::isfinite(chi_2) && chi_2 >= 0.0 && d_results.size() >= d_p);
        }

        if (repOk) {
            bool allFinite = true;
            for (unsigned j = 0; j < d_p; ++j) {
                if (!std::isfinite(d_results[j])) {
                    allFinite = false;
                    break;
                }
            }
            if (allFinite) {
                for (unsigned j = 0; j < d_p; ++j)
                    replicates[j].push_back(d_results[j]);
                ++out.nSuccess;
            }
        }
    }

    if (createdBootScript)
        d_script.reset();

    // Restore full baseline fitter state
    d_y = savedY;
    d_y_fit = savedYFit;
    d_y_errors = savedYErrors;
    d_raw_y_errors = savedRawYErrors;
    d_weighting_note = savedWeightingNote;
    d_results = savedResults;
    d_result_errors = savedResultErrors;
    chi_2 = savedChi2;
    d_max_iterations = savedMaxIter;
    d_convergence = savedConvergence;
    d_undetermined = savedUndetermined;
    d_undetermined_names = savedUndeterminedNames;
    d_last_iterations = savedIterations;
    d_fit_notes = savedNotes;
    d_straight_line_fit = savedStraightLine;
    d_line_pearson_r = savedLineR;
    d_has_custom_dof = savedHasCustomDof;
    d_custom_n_points = savedCustomN;
    d_custom_p_free = savedCustomP;
    d_has_custom_r2 = savedHasCustomR2;
    d_custom_r2 = savedCustomR2;
    d_has_custom_rss = savedHasCustomRss;
    d_custom_rss = savedCustomRss;
    d_in_bootstrap = false;
    d_silent = origSilent;
    d_suppress_curve_output = origSuppress;
    if (d_param_init) {
        for (unsigned j = 0; j < d_p; ++j)
            gsl_vector_set(d_param_init, j, savedParamInit[j]);
    }
    if (covar) {
        for (unsigned r = 0; r < d_p; ++r)
            for (unsigned c = 0; c < d_p; ++c)
                gsl_matrix_set(covar, r, c, savedCovar[size_t(r) * size_t(d_p) + size_t(c)]);
    }
    d_covar_scaled = savedCovarScaled;

    if (out.nSuccess < 2)
        return out;

    out.valid = true;
    out.meanParams.resize(int(d_p));
    out.sdParams.resize(int(d_p));
    out.ciLow.resize(int(d_p));
    out.ciHigh.resize(int(d_p));

    const double qLow = 0.5 * (1.0 - cl);
    const double qHigh = 1.0 - qLow;
    auto quantileInterp = [](const std::vector<double> &sortedVals, double q) -> double {
        if (sortedVals.empty())
            return 0.0;
        if (sortedVals.size() == 1)
            return sortedVals.front();
        const double pos = std::max(0.0, std::min(1.0, q)) * double(sortedVals.size() - 1);
        const size_t loIdx = size_t(std::floor(pos));
        const double frac = pos - double(loIdx);
        if (loIdx + 1 < sortedVals.size())
            return sortedVals[loIdx] * (1.0 - frac) + sortedVals[loIdx + 1] * frac;
        return sortedVals.back();
    };

    for (unsigned j = 0; j < d_p; ++j) {
        std::vector<double> &vec = replicates[j];
        const double m = std::accumulate(vec.begin(), vec.end(), 0.0) / double(vec.size());
        double ss = 0.0;
        for (double v : vec) {
            double d = v - m;
            ss += d * d;
        }
        const double sd = (vec.size() > 1) ? std::sqrt(ss / double(vec.size() - 1)) : 0.0;
        std::sort(vec.begin(), vec.end());
        out.meanParams[int(j)] = m;
        out.sdParams[int(j)] = sd;
        out.ciLow[int(j)] = quantileInterp(vec, qLow);
        out.ciHigh[int(j)] = quantileInterp(vec, qHigh);
    }

    ApplicationWindow *app = dynamic_cast<ApplicationWindow *>(parent());
    const ScopedProjectUndoStep oneStep(app ? app->project() : nullptr);
    if (app) {
        QString tblName = app->generateUniqueName(tr("BootstrapCI"));
        Table *tbl = app->newTable(tblName, int(d_p), 6);
        if (tbl) {
            tbl->setHeader(QStringList() << QStringLiteral("Parameter") << QStringLiteral("Estimate")
                                         << QStringLiteral("Boot_Mean") << QStringLiteral("Boot_SE")
                                         << QStringLiteral("CI_Low") << QStringLiteral("CI_High"));
            const QStringList bootLongNames = { tr("Parameter"), tr("Estimate"),
                                                tr("Boot_Mean"), tr("Boot_SE"),
                                                tr("CI_Low"),    tr("CI_High") };
            tbl->column(0)->setColumnMode(SciDAVis::ColumnMode::Text);
            for (int c = 1; c < 6; ++c)
                tbl->column(c)->setColumnMode(SciDAVis::ColumnMode::Numeric);
            for (int c = 0; c < 6; ++c)
                tbl->column(c)->setLongName(bootLongNames[c]);

            for (unsigned j = 0; j < d_p; ++j) {
                QString pName = (int(j) < d_param_names.size()) ? d_param_names[int(j)]
                                                                : QString("p%1").arg(j + 1);
                tbl->column(0)->setTextAt(int(j), pName);
                tbl->column(1)->setValueAt(int(j), savedResults[j]);
                tbl->column(2)->setValueAt(int(j), out.meanParams[int(j)]);
                tbl->column(3)->setValueAt(int(j), out.sdParams[int(j)]);
                tbl->column(4)->setValueAt(int(j), out.ciLow[int(j)]);
                tbl->column(5)->setValueAt(int(j), out.ciHigh[int(j)]);
            }
            if (!origSilent)
                tbl->showNormal();
            out.reportTable = tbl;
        }
    }

    return out;
}

void Fit::enableConfidenceBand(bool on, double confLevel)
{
    d_conf_band = on;
    if (confLevel > 0.0 && confLevel < 1.0)
        d_conf_level = confLevel;
}

void Fit::enablePredictionBand(bool on, double confLevel)
{
    d_pred_band = on;
    if (confLevel > 0.0 && confLevel < 1.0)
        d_pred_level = confLevel;
}

void Fit::addConfidenceAndPredictionBands(const std::vector<double> &solverPar)
{
    if ((!d_conf_band && !d_pred_band) || !d_graph || d_suppress_curve_output || d_x.empty()
        || !covar || solverPar.size() < d_p)
        return;

    const int dofInt = degreesOfFreedom();
    const double covScale = effectiveCovarScale();
    if (dofInt <= 0 || !std::isfinite(covScale)) {
        d_fit_notes << tr("Confidence/prediction bands skipped: residual degrees of freedom <= 0.");
        return;
    }

    int savedPoints = d_points;
    int nPts = d_gen_function ? std::max(2, pointsToDraw(solverPar)) : int(d_x.size());
    d_points = nPts;

    std::vector<double> X_band(nPts), Y_hat(nPts);
    if (!evaluateModelCurve(solverPar, X_band, Y_hat)) {
        d_points = savedPoints;
        return;
    }

    std::vector<std::vector<double>> G(nPts, std::vector<double>(d_p, 0.0));
    std::vector<double> X_tmp(nPts), Y_plus(nPts), Y_minus(nPts);
    for (unsigned j = 0; j < d_p; ++j) {
        if (isParameterFixed(int(j)))
            continue;
        double pj = solverPar[j];
        const double h = symmetricDifference(
                pj, std::sqrt(covScale * gsl_matrix_get(covar, j, j)), Y_plus, Y_minus,
                [&](double step) {
                    std::vector<double> p_plus = solverPar;
                    std::vector<double> p_minus = solverPar;
                    p_plus[j] = pj + step;
                    p_minus[j] = pj - step;
                    return evaluateModelCurve(p_plus, X_tmp, Y_plus)
                            && evaluateModelCurve(p_minus, X_tmp, Y_minus);
                });
        if (h > 0.0) {
            const double scale = covarSolverToStoredScale(int(j), pj);
            if (std::isfinite(scale)) {
                const double denom = 2.0 * h * ((std::abs(scale) > 1e-300) ? scale : 1.0);
                for (int k = 0; k < nPts; ++k)
                    G[k][j] = (Y_plus[k] - Y_minus[k]) / denom;
            }
        }
    }
    d_points = savedPoints;

    const double dof = double(dofInt);
    const double rawRss = rss();
    const double s2Unweighted = (std::isfinite(rawRss) && rawRss >= 0.0) ? (rawRss / dof) : 0.0;
    const bool isWeighted = (d_y_error_source != UnknownErrors || d_weighting_method != WeightNone);

    // Build local observation variance sigma^2(x) for weighted prediction bands
    std::vector<std::pair<double, double>> activeXVar;
    double medianVar = s2Unweighted;
    double statFloor = 1.0;
    if (isWeighted) {
        const std::vector<double> w = computeWeightsVector();
        std::vector<double> varList;
        for (size_t i = 0; i < d_x.size(); ++i) {
            if (i < w.size() && std::isfinite(w[i]) && w[i] > 0.0) {
                const double v = 1.0 / w[i];
                if (std::isfinite(v)) {
                    activeXVar.emplace_back(d_x[i], v);
                    varList.push_back(v);
                }
            }
        }
        statFloor = smallestAbsY(d_y);
        std::sort(activeXVar.begin(), activeXVar.end(),
                  [](const auto &a, const auto &b) { return a.first < b.first; });
        if (!varList.empty()) {
            std::sort(varList.begin(), varList.end());
            medianVar = varList[varList.size() / 2];
        }
    }

    auto localObsVariance = [&](double xq, double yHat) -> double {
        if (!isWeighted)
            return s2Unweighted;
        double baseVar = medianVar;
        if (d_weighting_method == WeightStatistical) {
            baseVar = std::max(std::abs(yHat), statFloor);
        } else if (d_weighting_method == WeightProportional) {
            baseVar = (std::isfinite(yHat) && std::abs(yHat) > 0.0) ? (yHat * yHat) : medianVar;
        } else if (!activeXVar.empty()) {
            if (xq <= activeXVar.front().first) {
                baseVar = activeXVar.front().second;
            } else if (xq >= activeXVar.back().first) {
                baseVar = activeXVar.back().second;
            } else {
                auto it = std::lower_bound(
                        activeXVar.begin(), activeXVar.end(), xq,
                        [](const std::pair<double, double> &p, double val) { return p.first < val; });
                if (it == activeXVar.begin()) {
                    baseVar = it->second;
                } else {
                    const auto &p1 = *it;
                    const auto &p0 = *(it - 1);
                    const double dx = p1.first - p0.first;
                    const double t = (dx > 0.0) ? ((xq - p0.first) / dx) : 0.0;
                    baseVar = p0.second + t * (p1.second - p0.second);
                }
            }
        }
        return std::max(0.0, (d_scale_errors ? covScale : 1.0) * baseVar);
    };

    double confAlpha = std::max(0.50, std::min(0.9999, d_conf_level));
    double predAlpha = std::max(0.50, std::min(0.9999, d_pred_level));
    double t_conf = gsl_cdf_tdist_Pinv(0.5 * (1.0 + confAlpha), dof);
    double t_pred = gsl_cdf_tdist_Pinv(0.5 * (1.0 + predAlpha), dof);

    std::vector<double> confUpper(nPts), confLower(nPts), predUpper(nPts), predLower(nPts);
    for (int k = 0; k < nPts; ++k) {
        double var_mean = 0.0;
        for (unsigned a = 0; a < d_p; ++a) {
            if (G[k][a] == 0.0)
                continue;
            for (unsigned b = 0; b < d_p; ++b)
                var_mean += G[k][a] * (covScale * gsl_matrix_get(covar, a, b)) * G[k][b];
        }
        var_mean = std::max(0.0, var_mean);
        const double obsVar = localObsVariance(X_band[k], Y_hat[k]);
        double var_pred = std::max(0.0, obsVar + var_mean);

        confUpper[k] = Y_hat[k] + t_conf * std::sqrt(var_mean);
        confLower[k] = Y_hat[k] - t_conf * std::sqrt(var_mean);
        predUpper[k] = Y_hat[k] + t_pred * std::sqrt(var_pred);
        predLower[k] = Y_hat[k] - t_pred * std::sqrt(var_pred);
    }

    auto insertBandCurve = [this](const QString &exactTitle, const std::vector<double> &Xb,
                                  const std::vector<double> &Yb, const QColor &col,
                                  Qt::PenStyle penStyle) {
        if (d_graph->curveIndex(exactTitle) >= 0)
            d_graph->removeCurve(exactTitle);
        FunctionCurve *c = new FunctionCurve((ApplicationWindow *)parent(), FunctionCurve::Normal,
                                             exactTitle);
        c->setPen(QPen(col, 1, penStyle));
        c->setItemAttribute(QwtPlotItem::Legend, false);
        c->setData(Xb.data(), Yb.data(), int(Xb.size()));
        if (!Xb.empty()) {
            c->setRange(Xb.front(), Xb.back());
            c->setLogSpacing(logSpacedX(Xb.front(), Xb.back()));
        }
        attachToSourceAxes(c);
        d_graph->insertPlotItem(c, Graph::Line);
        d_graph->addFitCurve(c);
    };

    QString baseName =
            (d_curve && d_graph && d_graph->curveIndex(d_curve) >= 0) ? d_curve->title().text()
                                                                      : objectName();
    // The filled bands are plain items: they get the place where the curve is shown.
    const QwtPlotCurve *shownWith =
            (d_curve && d_graph->curveIndex(d_curve) >= 0) ? d_curve : nullptr;
    QVector<double> qX(nPts);
    for (int k = 0; k < nPts; ++k)
        qX[k] = PlotCurve::shownPoint(shownWith, X_band[k], 0.0).x();

    if (d_pred_band) {
        QVector<double> qLo(nPts), qHi(nPts);
        for (int k = 0; k < nPts; ++k) {
            qLo[k] = PlotCurve::shownPoint(shownWith, X_band[k], predLower[k]).y();
            qHi[k] = PlotCurve::shownPoint(shownWith, X_band[k], predUpper[k]).y();
        }
        const QString predBandTitle = baseName + QStringLiteral("_PredBand");
        d_graph->removeShadedBandByTitle(predBandTitle);
        if (QwtPlotItem *band = d_graph->addShadedBand(qX, qLo, qHi, QColor(255, 140, 0, 30),
                                                       predBandTitle)) {
            attachToSourceAxes(band);
            band->setZ(0.8);
            band->setItemAttribute(QwtPlotItem::Legend, false);
        }
        insertBandCurve(baseName + "_PredUpper", X_band, predUpper, QColor(230, 125, 0, 130),
                        Qt::DotLine);
        insertBandCurve(baseName + "_PredLower", X_band, predLower, QColor(230, 125, 0, 130),
                        Qt::DotLine);
    }
    if (d_conf_band) {
        QVector<double> qLo(nPts), qHi(nPts);
        for (int k = 0; k < nPts; ++k) {
            qLo[k] = PlotCurve::shownPoint(shownWith, X_band[k], confLower[k]).y();
            qHi[k] = PlotCurve::shownPoint(shownWith, X_band[k], confUpper[k]).y();
        }
        const QString confBandTitle = baseName + QStringLiteral("_ConfBand");
        d_graph->removeShadedBandByTitle(confBandTitle);
        if (QwtPlotItem *band = d_graph->addShadedBand(qX, qLo, qHi, QColor(205, 35, 45, 42),
                                                       confBandTitle)) {
            attachToSourceAxes(band);
            band->setZ(1.0);
            band->setItemAttribute(QwtPlotItem::Legend, false);
        }
        insertBandCurve(baseName + "_ConfUpper", X_band, confUpper, QColor(205, 35, 45, 135),
                        Qt::DashLine);
        insertBandCurve(baseName + "_ConfLower", X_band, confLower, QColor(205, 35, 45, 135),
                        Qt::DashLine);
    }

    d_graph->replot();
}

double Fit::aic() const
{
    int n = effectivePointCount();
    if (n <= 0 || !hasValidFitMetrics(this, d_results, chi_2, d_init_err, d_x, d_y))
        return std::numeric_limits<double>::quiet_NaN();
    const bool isWeighted = (d_y_error_source != UnknownErrors || d_weighting_method != WeightNone);
    const double rawObj = isWeighted ? chi_2 : rss();
    if (!std::isfinite(rawObj) || rawObj < 0.0)
        return std::numeric_limits<double>::quiet_NaN();
    int k = std::max(1, effectiveFreeParameters()) + 1;
    double objVal = std::max(1e-300, rawObj);
    return double(n) * std::log(objVal / double(n)) + 2.0 * double(k);
}

double Fit::aicc() const
{
    int n = effectivePointCount();
    if (n <= 0 || !hasValidFitMetrics(this, d_results, chi_2, d_init_err, d_x, d_y))
        return std::numeric_limits<double>::quiet_NaN();
    int k = std::max(1, effectiveFreeParameters()) + 1;
    if (n <= k + 1)
        return std::numeric_limits<double>::quiet_NaN();
    double baseAic = aic();
    if (!std::isfinite(baseAic))
        return std::numeric_limits<double>::quiet_NaN();
    return baseAic + (2.0 * double(k) * double(k + 1)) / double(n - k - 1);
}

double Fit::bic() const
{
    int n = effectivePointCount();
    if (n <= 0 || !hasValidFitMetrics(this, d_results, chi_2, d_init_err, d_x, d_y))
        return std::numeric_limits<double>::quiet_NaN();
    const bool isWeighted = (d_y_error_source != UnknownErrors || d_weighting_method != WeightNone);
    const double rawObj = isWeighted ? chi_2 : rss();
    if (!std::isfinite(rawObj) || rawObj < 0.0)
        return std::numeric_limits<double>::quiet_NaN();
    int k = std::max(1, effectiveFreeParameters()) + 1;
    double objVal = std::max(1e-300, rawObj);
    return double(n) * std::log(objVal / double(n)) + double(k) * std::log(std::max(1.0, double(n)));
}

double Fit::anovaFValue() const
{
    const int n = effectivePointCount();
    const int p_free = std::max(1, effectiveFreeParameters());
    const int df_err = n - p_free;
    if (n <= 1 || df_err <= 0 || d_y.empty()
        || !hasValidFitMetrics(this, d_results, chi_2, d_init_err, d_x, d_y))
        return std::numeric_limits<double>::quiet_NaN();
    const double rawRss = rss();
    if (!std::isfinite(rawRss) || rawRss < 0.0)
        return std::numeric_limits<double>::quiet_NaN();

    const std::vector<double> w = computeWeightsVector();
    auto skipAnovaRow = [&](size_t i) {
        return (i < w.size() && !(w[i] > 0.0))
                || (i < d_y_fit.size() && !std::isfinite(d_y_fit[i])) || !std::isfinite(d_y[i]);
    };
    double mean = 0.0;
    int activeCnt = 0;
    for (size_t i = 0; i < d_y.size(); ++i) {
        if (skipAnovaRow(i))
            continue;
        mean += d_y[i];
        ++activeCnt;
    }
    if (activeCnt <= 1)
        return std::numeric_limits<double>::quiet_NaN();
    mean /= double(activeCnt);
    double tss = 0.0;
    for (size_t i = 0; i < d_y.size(); ++i) {
        if (skipAnovaRow(i))
            continue;
        double d = d_y[i] - mean;
        tss += d * d;
    }
    double rssVal = std::max(0.0, rawRss);
    double mss = std::max(0.0, tss - rssVal);

    int df_model = (p_free > 1) ? (p_free - 1) : 1;

    double ms_model = mss / double(df_model);
    double ms_err = rssVal / double(df_err);
    if (ms_err <= 1e-300)
        return (ms_model > 0.0) ? 1e15 : 0.0;
    return ms_model / ms_err;
}

double Fit::anovaPValue() const
{
    const int n = effectivePointCount();
    const int p_free = std::max(1, effectiveFreeParameters());
    const int df_err = n - p_free;
    if (n <= 1 || df_err <= 0 || d_y.empty())
        return std::numeric_limits<double>::quiet_NaN();

    int df_model = (p_free > 1) ? (p_free - 1) : 1;

    double F = anovaFValue();
    if (!std::isfinite(F))
        return std::numeric_limits<double>::quiet_NaN();
    if (F <= 0.0)
        return 1.0;
    if (F >= 1e14)
        return 0.0;
    double p = gsl_cdf_fdist_Q(F, double(df_model), double(df_err));
    return std::max(0.0, std::min(1.0, p));
}

namespace {

int effectiveSummaryCanvasWidth(const Graph *g)
{
    if (!g)
        return 400;
    if (const Plot *pw = g->plotWidget()) {
        if (const QWidget *cv = pw->canvas()) {
            if (cv->rect().width() >= 120)
                return cv->rect().width();
        }
    }
    const QRect frame = MultiLayer::layerFrameRect(const_cast<Graph *>(g));
    if (frame.width() >= 120)
        return qRound(0.65 * double(frame.width()));
    if (g->width() >= 120)
        return qRound(0.65 * double(g->width()));
    return 400;
}

QStringList wrapSummaryLine(const QString &line, const QFontMetricsF &fm, double maxWidthPx,
                            int maxLines, bool mathBreaks, bool allowPlusMinusBreak)
{
    if (maxWidthPx <= 0.0 || fm.horizontalAdvance(line) <= maxWidthPx)
        return QStringList{ line };

    if (allowPlusMinusBreak) {
        const QString pmTok = QStringLiteral(" \u00B1 ");
        const int pmIdx = line.indexOf(pmTok);
        if (pmIdx > 0) {
            const QString left = line.left(pmIdx);
            const QString right = QStringLiteral("  ") + line.mid(pmIdx + 1);
            if (fm.horizontalAdvance(left) <= maxWidthPx
                && fm.horizontalAdvance(right) <= maxWidthPx) {
                return QStringList{ left, right };
            }
        }
    }

    QStringList out;
    QString rem = line;
    const int minFirstSplit = line.startsWith(QLatin1String("y = ")) ? 5 : 3;
    while (!rem.isEmpty()) {
        const QString indent = out.isEmpty() ? QString() : QStringLiteral("  ");
        if (fm.horizontalAdvance(indent + rem) <= maxWidthPx) {
            out << (indent + rem);
            break;
        }
        if (maxLines > 0 && out.size() + 1 >= maxLines) {
            const QString ell = QStringLiteral(" ...");
            int take = rem.length();
            while (take > 1 && fm.horizontalAdvance(indent + rem.left(take) + ell) > maxWidthPx)
                --take;
            out << (indent + rem.left(take).trimmed() + ell);
            break;
        }
        int fitLen = 1;
        while (fitLen < rem.length()
               && fm.horizontalAdvance(indent + rem.left(fitLen + 1)) <= maxWidthPx) {
            ++fitLen;
        }
        const int floorPos = out.isEmpty() ? std::min(fitLen, minFirstSplit) : 2;
        int splitPos = -1;
        for (int i = fitLen; i >= floorPos; --i) {
            const QChar ch = rem.at(i);
            const QChar prev = (i > 0) ? rem.at(i - 1) : QChar();
            if (mathBreaks) {
                const bool isSign = (ch == QLatin1Char('+') || ch == QLatin1Char('-'));
                const bool afterExp =
                        (prev == QLatin1Char('e') || prev == QLatin1Char('E')) && isSign;
                const bool afterOpen = (prev == QLatin1Char('(')) && isSign;
                if ((isSign && !afterExp && !afterOpen) || ch == QLatin1Char('*')
                    || ch == QLatin1Char('/')) {
                    splitPos = i;
                    break;
                }
                if (prev == QLatin1Char(',') || prev == QLatin1Char(')') || prev.isSpace()) {
                    splitPos = i;
                    break;
                }
            } else {
                if (ch.isSpace() || prev == QLatin1Char('/') || prev == QLatin1Char('_')
                    || prev == QLatin1Char(',') || prev == QLatin1Char('-')
                    || prev == QLatin1Char(')')) {
                    splitPos = i;
                    break;
                }
            }
        }
        if (splitPos <= 0)
            splitPos = std::max(1, fitLen);

        QString chunk = rem.left(splitPos);
        while (!chunk.isEmpty() && chunk.back().isSpace())
            chunk.chop(1);
        if (chunk.isEmpty()) {
            splitPos = std::max(1, fitLen);
            chunk = rem.left(splitPos);
        }
        out << (indent + chunk);
        rem = rem.mid(splitPos);
        while (!rem.isEmpty() && rem.front().isSpace())
            rem.remove(0, 1);
    }
    return out.isEmpty() ? QStringList{ line } : out;
}

//! The Y axis is not widened beyond maxYHigh to make room for the box, or lastYHigh when even the
//! smallest font does not keep the data clear.
void ensureFitSummaryBoxFits(Graph *g, Legend *mrk, double maxYHigh, double lastYHigh,
                             bool keepAxes)
{
    if (!g || !mrk || !g->plotWidget() || !g->plotWidget()->canvas())
        return;
    Plot *pw = g->plotWidget();
    const CanvasPaintPause noPaint(pw);
    const QRect cRect = pw->canvas()->rect();
    if (cRect.width() < 40 || cRect.height() < 40)
        return;

    Legend *mainLeg =
            (g->isLegendVisible() && g->legend() && g->legend() != mrk) ? g->legend() : nullptr;
    auto needsFrameOrLegendFix = [&]() -> bool {
        const QRect bRect = mrk->rect();
        if (!cRect.contains(bRect))
            return true;
        if (mainLeg
            && bRect.adjusted(1, 1, -1, -1).intersects(mainLeg->rect().adjusted(1, 1, -1, -1))) {
            return true;
        }
        return false;
    };
    auto hasCurveOverlap = [&]() -> bool {
        return g->countRectCurveOverlapSamples(mrk->rect(), 2) > 0;
    };

    if (needsFrameOrLegendFix() || hasCurveOverlap()) {
        const QFont savedFont = mrk->font();
        const double savedX = mrk->xValue();
        const double savedY = mrk->yValue();

        CurveMathTools::placeCalloutAutoAvoid(g, mrk, 6, !keepAxes, true, maxYHigh);
        g->replot();

        QFont fnt = mrk->font();
        double curPt = (fnt.pointSizeF() > 0.0) ? fnt.pointSizeF() : double(fnt.pointSize());
        const double minPt = needsFrameOrLegendFix() ? 5.5 : 6.0;
        while ((needsFrameOrLegendFix() || hasCurveOverlap()) && curPt > minPt + 0.05) {
            curPt = std::max(minPt, curPt - 0.5);
            fnt.setPointSizeF(curPt);
            fnt.setHintingPreference(QFont::PreferNoHinting);
            mrk->setFont(fnt);
            CurveMathTools::placeCalloutAutoAvoid(g, mrk, 6, !keepAxes, true, maxYHigh);
            g->replot();
        }
        if (!keepAxes && hasCurveOverlap()) {
            CurveMathTools::placeCalloutAutoAvoid(g, mrk, 6, true, true, lastYHigh);
            g->replot();
        }

        // If frame & legend were already clean before shrinking for curve overlap, and shrinking
        // still couldn't clear curve overlap, restore the more legible original font & placement.
        if (!needsFrameOrLegendFix() && hasCurveOverlap()) {
            const int shrunkHits = g->countRectCurveOverlapSamples(mrk->rect(), 2);
            mrk->setFont(savedFont);
            mrk->setOriginCoord(savedX, savedY);
            g->replot();
            if (needsFrameOrLegendFix()
                || g->countRectCurveOverlapSamples(mrk->rect(), 2) > shrunkHits) {
                mrk->setFont(fnt);
                CurveMathTools::placeCalloutAutoAvoid(g, mrk, 6, !keepAxes, true, lastYHigh);
                g->replot();
            }
        }
    }

    const QRect finalRect = mrk->rect();
    if (!cRect.contains(finalRect)) {
        const int clampedL =
                qBound(cRect.left() + 2, finalRect.left(),
                       std::max(cRect.left() + 2, cRect.right() - finalRect.width() - 2));
        const int clampedT =
                qBound(cRect.top() + 2, finalRect.top(),
                       std::max(cRect.top() + 2, cRect.bottom() - finalRect.height() - 2));
        mrk->setOrigin(QPoint(clampedL, clampedT));
        g->replot();
    }
}

} // namespace

QString Fit::formatFitSummaryBoxText() const
{
    if (!d_graph)
        return QString();

    QString curveLabel;
    if (d_curve) {
        const int cIdx = d_graph->curveIndex(d_curve);
        if (cIdx >= 0) {
            curveLabel = d_graph->resolvedAutoCurveLabel(cIdx).trimmed();
            if (curveLabel.isEmpty()) {
                curveLabel = d_curve->title().text().trimmed();
                if (DataCurve *dc = dynamic_cast<DataCurve *>(d_curve)) {
                    if (Table *tbl = dc->table()) {
                        const QString pfx = tbl->objectName() + QLatin1Char('_');
                        if (curveLabel.startsWith(pfx))
                            curveLabel = curveLabel.mid(pfx.length());
                    }
                } else {
                    const int us = curveLabel.indexOf(QLatin1Char('_'));
                    if (us > 0
                        && curveLabel.left(us).startsWith(QStringLiteral("Table"),
                                                          Qt::CaseInsensitive))
                        curveLabel = curveLabel.mid(us + 1);
                }
            }
        }
    }

    double lineMaxW = 0.0;
    double formulaMaxW = 0.0;
    int effCanvasW = 400;
    QFontMetricsF refFm(QFont(QStringLiteral("Arial"), 8));
    if (Plot *pw = d_graph->plotWidget()) {
        const double zScale = (pw->displayFontScale() > 0.0) ? pw->displayFontScale() : 1.0;
        effCanvasW = effectiveSummaryCanvasWidth(d_graph);
        const int refPt = qBound(7, d_graph->legendFont().pointSize(), 8);
        QFont refFont(QStringLiteral("Arial"), refPt, QFont::Normal);
        refFont.setHintingPreference(QFont::PreferNoHinting);
        refFm = QFontMetricsF(pw->displayFont(refFont));
        const double outerPadPx = std::round(14.0 * zScale);
        const double boxOverheadPx = std::round((2.0 * 9.0 + 4.0 + 10.0) * zScale);
        lineMaxW = std::max(72.0, double(effCanvasW) - 2.0 * outerPadPx - boxOverheadPx);
        formulaMaxW = std::min(lineMaxW, std::max(110.0, 0.60 * double(effCanvasW)));
    }

    QStringList lines;
    const QString header = !curveLabel.isEmpty()
            ? QStringLiteral("%1 (%2)").arg(objectName(), curveLabel)
            : objectName();
    lines << wrapSummaryLine(header, refFm, lineMaxW, 2, false, false);
    if (!d_formula.trimmed().isEmpty()) {
        const QString formulaLine = QStringLiteral("y = %1").arg(d_formula.trimmed());
        const bool isCompactGraph = (effCanvasW <= 380);
        const bool isNamedBuiltIn = (dynamic_cast<const NonLinearFit *>(this) == nullptr)
                || !objectName().isEmpty();
        const bool omitRedundantLongFormula = isCompactGraph && isNamedBuiltIn
                && formulaMaxW > 0.0 && refFm.horizontalAdvance(formulaLine) > formulaMaxW
                && !objectName().startsWith(QLatin1String("user"), Qt::CaseInsensitive)
                && objectName() != QLatin1String("NonLinear");
        if (!omitRedundantLongFormula)
            lines << wrapSummaryLine(formulaLine, refFm, formulaMaxW, 4, true, false);
    }
    if (!converged())
        lines << wrapSummaryLine(convergenceMessage(), refFm, lineMaxW, 3, false, false);

    const double r2Val = rSquare();
    const QString r2Line = QStringLiteral("%1 = %2")
                                   .arg(tr("R\u00B2"),
                                        std::isfinite(r2Val) ? QLocale().toString(r2Val, 'f', 4)
                                                             : QString::fromUtf8("—"));
    lines << wrapSummaryLine(r2Line, refFm, lineMaxW, 2, false, false);

    const int valPrec = qBound(3, d_prec, 5);
    const int errPrec = qBound(2, d_prec - 1, 3);
    for (unsigned i = 0; i < d_p && i < d_results.size(); ++i) {
        const QString pName = (int(i) < d_param_names.size())
                ? d_param_names[int(i)]
                : QStringLiteral("p%1").arg(i);
        QString pLine = pName + QStringLiteral(" = ")
                + parameterText(int(i), d_results[i], valPrec);
        if (isParameterFixed(int(i))) {
            pLine += QStringLiteral(" (") + tr("fixed") + QStringLiteral(")");
        } else if (covar) {
            const double err = parameterStdError(int(i));
            if (std::isfinite(err))
                pLine += QStringLiteral(" \u00B1 ") + QLocale().toString(err, 'g', errPrec);
            else
                pLine += QStringLiteral(" \u00B1 \u2014");
        }
        lines << wrapSummaryLine(pLine, refFm, lineMaxW, 2, false, true);
    }

    return lines.join(QLatin1Char('\n'));
}

Legend *Fit::insertFitSummaryBoxOnGraph(const QString &ownText, bool keepAxes)
{
    if (!d_graph)
        return nullptr;

    const QString text = ownText.isEmpty() ? formatFitSummaryBoxText() : ownText;

    Legend *mrk = d_graph->newLegend(text);
    if (mrk) {
        const int fontPt = qBound(8, d_graph->legendFont().pointSize(), 11);
        QFont calloutFont(QStringLiteral("Arial"), fontPt, QFont::Normal);
        calloutFont.setHintingPreference(QFont::PreferNoHinting);
        mrk->setFont(calloutFont);
        mrk->setFrameStyle(Legend::Line);
        mrk->setBackgroundColor(QColor(255, 255, 255, 255));
        const QwtScaleDiv *yd =
                d_graph->plotWidget() ? d_graph->plotWidget()->axisScaleDiv(QwtPlot::yLeft) : nullptr;
        // Every try to place the box starts from the range that the one before has widened: without
        // a limit the data end up in a fifth of the frame.
        const double yLow = yd ? yd->lowerBound() : 0.0;
        const double ySpan = yd ? yd->upperBound() - yLow : std::numeric_limits<double>::infinity();
        const double maxYHigh = yLow + 2.6 * ySpan;
        CurveMathTools::placeCalloutAutoAvoid(d_graph, mrk, 14, !keepAxes, true, maxYHigh);
        ensureFitSummaryBoxFits(d_graph, mrk, maxYHigh, yLow + 3.25 * ySpan, keepAxes);
    }
    d_graph->replot();
    return mrk;
}

MultiLayer *Fit::createResidualPlotWindow()
{
    ApplicationWindow *app = (ApplicationWindow *)parent();
    if (!app)
        return nullptr;

    Table *resTable = createResidualsTable();
    if (!resTable || resTable->numRows() <= 0)
        return nullptr;

    QStringList plotCols;
    plotCols << resTable->colName(3);
    MultiLayer *ml = app->multilayerPlot(resTable, plotCols, Graph::Scatter, 0,
                                         resTable->numRows() - 1);
    if (!ml)
        return nullptr;

    ml->setFonts(QFont("Arial", 11, QFont::Normal), QFont("Arial", 10, QFont::Normal),
                 QFont("Arial", 9, QFont::Normal), QFont("Arial", 9, QFont::Normal));
    Graph *rg = ml->activeGraph();
    if (rg) {
        QString srcTitle = (d_curve && d_graph && d_graph->curveIndex(d_curve) >= 0)
                ? d_curve->title().text()
                : objectName();
        rg->setTitle(tr("Residuals of %1 (%2)").arg(srcTitle, objectName()));
        rg->setTitleFont(QFont("Arial", 11, QFont::Normal));
        rg->setXAxisTitle(tr("X"));
        rg->setYAxisTitle(tr("Residual (Y - Y_Fit)"));
        rg->initFonts(QFont("Arial", 10, QFont::Normal), QFont("Arial", 9, QFont::Normal));
        if (rg->legend())
            rg->legend()->setFont(QFont("Arial", 9, QFont::Normal));
        if (!d_x.empty()) {
            double xMin = *std::min_element(d_x.begin(), d_x.end());
            double xMax = *std::max_element(d_x.begin(), d_x.end());
            if (xMax > xMin) {
                FunctionCurve *zeroLine =
                        new FunctionCurve(app, FunctionCurve::Normal, tr("ZeroResidualLine"));
                zeroLine->setPen(QPen(Qt::darkGray, 1, Qt::DashLine));
                double zx[2] = { xMin, xMax };
                double zy[2] = { 0.0, 0.0 };
                zeroLine->setData(zx, zy, 2);
                zeroLine->setRange(xMin, xMax);
                zeroLine->setFormula("0");
                rg->insertPlotItem(zeroLine, Graph::Line);
            }
        }
        rg->replot();
    }
    return ml;
}

Table *Fit::compareModels(ApplicationWindow *app, Graph *g, const QString &curveTitle,
                          const QStringList &modelNames, int maxIterations,
                          QStringList *unknownModels)
{
    const ScopedProjectUndoStep oneStep(app ? app->project() : nullptr);
    if (!app || !g || curveTitle.isEmpty() || modelNames.isEmpty())
        return nullptr;
    if (g->curveIndex(curveTitle) < 0)
        return nullptr;

    struct ModelEvalRow
    {
        QString name;
        int numParams = 0;
        double rssVal = 0.0;
        double r2Val = 0.0;
        double adjR2Val = 0.0;
        double aicVal = 0.0;
        double aiccVal = 0.0;
        double bicVal = 0.0;
        double deltaAic = 0.0;
        double akaikeWeight = 0.0;
        bool converged = true;
        QString convergenceNote;
    };

    std::vector<ModelEvalRow> evalRows;
    evalRows.reserve(size_t(modelNames.size()));
    std::vector<ModelEvalRow> tooFewRows; // models with more parameters than points

    for (const QString &rawName : modelNames) {
        QString mName = rawName.trimmed();
        if (mName.isEmpty())
            continue;

        std::unique_ptr<Fit> fitter;
        QRegExp polyRx("^(?:poly(?:nomial)?)[_\\s]*(\\d+)$", Qt::CaseInsensitive);
        if (mName.compare("Linear", Qt::CaseInsensitive) == 0
            || mName.compare("Line", Qt::CaseInsensitive) == 0
            || mName.compare("Poly1", Qt::CaseInsensitive) == 0) {
            fitter.reset(new LinearFit(app, g));
        } else if (mName.compare("Quadratic", Qt::CaseInsensitive) == 0
                   || mName.compare("Parabola", Qt::CaseInsensitive) == 0) {
            fitter.reset(new PolynomialFit(app, g, 2, false));
        } else if (mName.compare("Cubic", Qt::CaseInsensitive) == 0) {
            fitter.reset(new PolynomialFit(app, g, 3, false));
        } else if (mName.compare("Quartic", Qt::CaseInsensitive) == 0) {
            fitter.reset(new PolynomialFit(app, g, 4, false));
        } else if (polyRx.exactMatch(mName)) {
            bool ok = false;
            int ord = polyRx.cap(1).toInt(&ok);
            if (!ok || ord < 1 || ord > 99) {
                if (unknownModels)
                    *unknownModels << rawName;
                continue;
            }
            if (ord == 1)
                fitter.reset(new LinearFit(app, g));
            else
                fitter.reset(new PolynomialFit(app, g, ord, false));
        } else {
            std::unique_ptr<NonLinearFit> nlf(new NonLinearFit(app, g));
            if (nlf->setBuiltInModel(mName)) {
                fitter = std::move(nlf);
            } else if (mName.compare("Gauss", Qt::CaseInsensitive) == 0) {
                fitter.reset(new GaussFit(app, g));
            } else if (mName.compare("Lorentz", Qt::CaseInsensitive) == 0) {
                fitter.reset(new LorentzFit(app, g));
            } else if (mName.compare("GaussAmp", Qt::CaseInsensitive) == 0) {
                fitter.reset(new GaussAmpFit(app, g));
            } else if (mName.compare("PseudoVoigt", Qt::CaseInsensitive) == 0) {
                fitter.reset(new MultiPeakFit(app, g, MultiPeakFit::PseudoVoigt, 1));
            } else if (mName.compare("PearsonVII", Qt::CaseInsensitive) == 0) {
                fitter.reset(new MultiPeakFit(app, g, MultiPeakFit::PearsonVII, 1));
            } else if (mName.compare("Voigt", Qt::CaseInsensitive) == 0) {
                fitter.reset(new MultiPeakFit(app, g, MultiPeakFit::Voigt, 1));
            } else if (mName.compare("BiGaussian", Qt::CaseInsensitive) == 0) {
                fitter.reset(new MultiPeakFit(app, g, MultiPeakFit::BiGaussian, 1));
            } else if (mName.compare("EMG", Qt::CaseInsensitive) == 0) {
                fitter.reset(new MultiPeakFit(app, g, MultiPeakFit::EMG, 1));
            } else if (mName.compare("LogNormal", Qt::CaseInsensitive) == 0) {
                fitter.reset(new MultiPeakFit(app, g, MultiPeakFit::LogNormal, 1));
            } else if (mName.compare("Asym2Sig", Qt::CaseInsensitive) == 0) {
                fitter.reset(new MultiPeakFit(app, g, MultiPeakFit::Asym2Sig, 1));
            } else if (mName.compare("DoniachSunjic", Qt::CaseInsensitive) == 0) {
                fitter.reset(new MultiPeakFit(app, g, MultiPeakFit::DoniachSunjic, 1));
            } else if (mName.compare("Boltzmann", Qt::CaseInsensitive) == 0
                       || mName.compare("Sigmoidal", Qt::CaseInsensitive) == 0) {
                fitter.reset(new SigmoidalFit(app, g));
            } else if (mName.compare("ExpDecay", Qt::CaseInsensitive) == 0
                       || mName.compare("ExpDecay1", Qt::CaseInsensitive) == 0) {
                fitter.reset(new ExponentialFit(app, g, false));
            } else if (mName.compare("ExpDecay2", Qt::CaseInsensitive) == 0) {
                fitter.reset(new TwoExpFit(app, g));
            } else if (mName.compare("ExpDecay3", Qt::CaseInsensitive) == 0) {
                fitter.reset(new ThreeExpFit(app, g));
            } else if (mName.compare("ExpGrowth", Qt::CaseInsensitive) == 0) {
                fitter.reset(new ExponentialFit(app, g, true));
            } else {
                if (unknownModels)
                    *unknownModels << rawName;
                continue;
            }
        }

        fitter->d_silent = true;
        fitter->d_suppress_curve_output = true;
        if (!fitter->setDataFromCurve(curveTitle, g) || fitter->error()) {
            if (g->curve(curveTitle)->dataSize() < fitter->d_min_points) {
                const double nan = std::numeric_limits<double>::quiet_NaN();
                ModelEvalRow row;
                row.name = rawName;
                row.numParams = fitter->effectiveFreeParameters();
                row.rssVal = row.r2Val = row.adjR2Val = nan;
                row.aicVal = row.aiccVal = row.bicVal = nan;
                row.converged = false;
                row.convergenceNote = tooFewPointsMessage(fitter->d_min_points);
                tooFewRows.push_back(row);
            }
            continue;
        }
        if (maxIterations > 0)
            fitter->setMaximumIterations(maxIterations);
        fitter->d_stop_when_stalled = fitter->d_x.size() >= 1000;

        fitter->fit();
        if (fitter->results().empty() || !std::isfinite(fitter->rss()))
            continue;

        ModelEvalRow row;
        row.name = rawName;
        row.numParams = fitter->effectiveFreeParameters();
        row.rssVal = fitter->rss();
        row.r2Val = fitter->rSquare();
        row.adjR2Val = fitter->adjustedRSquare();
        row.aicVal = fitter->aic();
        row.aiccVal = fitter->aicc();
        row.bicVal = fitter->bic();
        row.converged = fitter->converged();
        row.convergenceNote = fitter->convergenceMessage();
        evalRows.push_back(row);
    }

    if (evalRows.empty() || (unknownModels && !unknownModels->isEmpty()))
        return nullptr;

    // A non-converged fit is the last iterate, not a minimum: its AIC says nothing about the
    // model. Rank only the converged fits; list the others after them with no ΔAIC, weight or
    // rank and a note in the Convergence column.
    std::stable_sort(evalRows.begin(), evalRows.end(),
                     [](const ModelEvalRow &a, const ModelEvalRow &b) {
                         if (a.converged != b.converged)
                             return a.converged;
                         return a.aicVal < b.aicVal;
                     });
    evalRows.insert(evalRows.end(), tooFewRows.begin(), tooFewRows.end());

    double minAic = std::numeric_limits<double>::infinity();
    for (const auto &r : evalRows) {
        if (r.converged)
            minAic = std::min(minAic, r.aicVal);
    }
    double weightSum = 0.0;
    for (auto &r : evalRows) {
        if (!r.converged)
            continue;
        r.deltaAic = r.aicVal - minAic;
        r.akaikeWeight = std::exp(-0.5 * std::min(700.0, r.deltaAic));
        weightSum += r.akaikeWeight;
    }
    if (weightSum > 0.0) {
        for (auto &r : evalRows) {
            if (r.converged)
                r.akaikeWeight /= weightSum;
        }
    }

    registerFitJapaneseStrings();
    QString tblName = app->generateUniqueName(tr("ModelComparison"));
    int nRows = int(evalRows.size());
    Table *tbl = app->newTable(tblName, nRows, 12);
    if (!tbl)
        return nullptr;

    tbl->setHeader(QStringList() << QStringLiteral("Model") << QStringLiteral("NumParams")
                                 << QStringLiteral("RSS") << QStringLiteral("R2")
                                 << QStringLiteral("AdjR2") << QStringLiteral("AIC")
                                 << QStringLiteral("AICc") << QStringLiteral("BIC")
                                 << QStringLiteral("DeltaAIC") << QStringLiteral("AkaikeWeight")
                                 << QStringLiteral("Rank") << QStringLiteral("Convergence"));
    const QStringList cmpLongNames = {
        tr("Model"),        tr("NumParams"), tr("RSS"),     tr("R2"),
        tr("AdjR2"),        tr("AIC"),       tr("AICc"),    tr("BIC"),
        tr("DeltaAIC"),     tr("AkaikeWeight"), tr("Rank"), tr("Convergence")
    };
    tbl->column(0)->setColumnMode(SciDAVis::ColumnMode::Text);
    for (int c = 1; c < 11; ++c)
        tbl->column(c)->setColumnMode(SciDAVis::ColumnMode::Numeric);
    tbl->column(11)->setColumnMode(SciDAVis::ColumnMode::Text);
    for (int c = 0; c < 12; ++c)
        tbl->column(c)->setLongName(cmpLongNames[c]);

    for (int i = 0; i < nRows; ++i) {
        const auto &r = evalRows[size_t(i)];
        tbl->column(0)->setTextAt(i, r.name);
        tbl->column(1)->setValueAt(i, r.numParams);
        if (std::isfinite(r.rssVal))
            tbl->column(2)->setValueAt(i, r.rssVal);
        else
            tbl->column(2)->setInvalid(i);
        if (std::isfinite(r.r2Val))
            tbl->column(3)->setValueAt(i, r.r2Val);
        else
            tbl->column(3)->setInvalid(i);
        if (std::isfinite(r.adjR2Val))
            tbl->column(4)->setValueAt(i, r.adjR2Val);
        else
            tbl->column(4)->setInvalid(i);
        if (std::isfinite(r.aicVal))
            tbl->column(5)->setValueAt(i, r.aicVal);
        else
            tbl->column(5)->setInvalid(i);
        if (std::isfinite(r.aiccVal))
            tbl->column(6)->setValueAt(i, r.aiccVal);
        else
            tbl->column(6)->setInvalid(i);
        if (std::isfinite(r.bicVal))
            tbl->column(7)->setValueAt(i, r.bicVal);
        else
            tbl->column(7)->setInvalid(i);
        if (r.converged) {
            tbl->column(8)->setValueAt(i, r.deltaAic);
            tbl->column(9)->setValueAt(i, r.akaikeWeight);
            tbl->column(10)->setValueAt(i, i + 1); // converged rows come first
            tbl->column(11)->setTextAt(i, tr("converged"));
        } else {
            tbl->column(8)->setInvalid(i);
            tbl->column(9)->setInvalid(i);
            tbl->column(10)->setInvalid(i);
            tbl->column(11)->setTextAt(i, r.convergenceNote.isEmpty() ? tr("Not converged")
                                                                     : r.convergenceNote);
        }
    }

    tbl->showNormal();
    return tbl;
}
