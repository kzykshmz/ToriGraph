/***************************************************************************
    File                 : FunctionCurve.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Function curve class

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
#include "FunctionCurve.h"
#include "ApplicationWindow.h"

#include "SafeModalDialog.h"
#include <qwt_plot.h>
#include <QApplication>
#include <QMessageBox>
#include <QPointer>
#include <QScopedPointer>
#include <cmath>
#include <limits>

// FIXME: While FunctionCurve itself supports arbitrary scripting
// interpreters now, fit curves assume muParser in many formulas (using
// "^" as power operator). Thus, simply having FunctionCurve honour the
// application-wide scripting environment would break fit curve plotting.
FunctionCurve::FunctionCurve(ApplicationWindow *parent, QString name)
    : PlotCurve(name),
      scripted(ScriptingLangManager::newEnv("muParser", parent)),
      d_function_type(Normal),
      d_from(0.0),
      d_to(0.0)
{
    d_variable = "x";
    setType(Graph::Function);
}

FunctionCurve::FunctionCurve(ApplicationWindow *parent, const FunctionType &t, QString name)
    : PlotCurve(name),
      scripted(ScriptingLangManager::newEnv("muParser", parent)),
      d_function_type(t),
      d_from(0.0),
      d_to(0.0)
{
    d_variable = "x";
    setType(Graph::Function);
}

void FunctionCurve::setRange(double from, double to)
{
    d_from = from;
    d_to = to;
}

double FunctionCurve::sampleX(double from, double to, int i, int n, bool logSpacing)
{
    if (n < 2)
        return from;
    if (!logSpacing || !(from > 0.0) || !(to > 0.0))
        return from + i * ((to - from) / (n - 1));
    if (i == 0 || i == n - 1)
        return i == 0 ? from : to;
    const double l0 = std::log10(from), l1 = std::log10(to);
    return std::pow(10.0, l0 + (l1 - l0) * i / (n - 1));
}

void FunctionCurve::copy(FunctionCurve *f)
{
    d_function_type = f->functionType();
    d_variable = f->variable();
    d_formulas = f->formulas();
    d_from = f->startRange();
    d_to = f->endRange();
    d_log_spacing = f->logSpacing();
}

QString FunctionCurve::legend() const
{
    if (d_function_type == Normal) {
        const QString f0 = d_formulas.value(0).trimmed();
        return f0.isEmpty() ? title().text() : (title().text() + ": " + d_formulas.value(0));
    }
    QString label = title().text() + ": ";
    if (d_function_type == Parametric) {
        label += "X(" + d_variable + ")=" + d_formulas.value(0);
        label += ", Y(" + d_variable + ")=" + d_formulas.value(1);
    } else if (d_function_type == Polar) {
        label += "R(" + d_variable + ")=" + d_formulas.value(0);
        label += ", Theta(" + d_variable + ")=" + d_formulas.value(1);
    }
    return label;
}

bool FunctionCurve::loadData(int points)
{
    if (!points)
        points = dataSize();
    if (points <= 0)
        points = 100;
    constexpr int kMaxFuncPoints = 1000000;
    if (points < 2 || points > kMaxFuncPoints)
        return false;

    if (!scriptEnv)
        return dataSize() > 0;

    if (d_function_type == Normal) {
        if (d_formulas.isEmpty() || d_formulas.at(0).trimmed().isEmpty())
            return dataSize() > 0;
    } else if (d_function_type == Parametric || d_function_type == Polar) {
        if (d_formulas.size() < 2 || d_formulas.at(0).trimmed().isEmpty()
            || d_formulas.at(1).trimmed().isEmpty())
            return dataSize() > 0;
    }

    QPointer<FunctionCurve> self(this);
    struct LoadDataErrorGuard
    {
        QPointer<FunctionCurve> curve;
        bool prevInLoad = false;
        bool prevErrShown = false;
        explicit LoadDataErrorGuard(FunctionCurve *c) : curve(c)
        {
            if (curve) {
                prevInLoad = curve->property("_tg_in_load_data").toBool();
                prevErrShown = curve->property("_tg_load_data_err_shown").toBool();
                curve->setProperty("_tg_in_load_data", true);
                if (!prevInLoad)
                    curve->setProperty("_tg_load_data_err_shown", false);
            }
        }
        ~LoadDataErrorGuard()
        {
            if (curve) {
                curve->setProperty("_tg_in_load_data", prevInLoad);
                curve->setProperty("_tg_load_data_err_shown", prevErrShown);
            }
        }
    } errGuard(this);

    double *X = new double[points];
    double *Y = new double[points];
    double step = (points > 1) ? ((d_to - d_from) / (double)(points - 1)) : 0.0;
    const QByteArray varName = d_variable.toUtf8();

    switch (d_function_type) {
    case Normal: {
        QScopedPointer<Script> script(scriptEnv->newScript(d_formulas[0], 0, title().text()));
        if (!script) {
            delete[] X;
            delete[] Y;
            return dataSize() > 0;
        }
        QObject::connect(script.data(), SIGNAL(error(const QString &, const QString &, int)), this,
                         SLOT(scriptError(const QString &, const QString &, int)));
        // x = from + i * step, as Fit::generateX makes the points of a fit curve: adding the step
        // up gathered rounding errors, so a fit curve reopened from its formula was sampled at
        // slightly other x than the curve that was saved.
        const double kNaN = std::numeric_limits<double>::quiet_NaN();
        for (int i = 0; i < points; i++) {
            const double x = sampleX(d_from, d_to, i, points, d_log_spacing);
            X[i] = std::isfinite(x) ? x : kNaN;
            if (!script->setDouble(x, varName.constData()) || !self) {
                delete[] X;
                delete[] Y;
                return false;
            }
            QVariant result = script->eval();
            if (!self || result.type() != QVariant::Double) {
                delete[] X;
                delete[] Y;
                return false;
            }
            const double yVal = result.toDouble();
            Y[i] = std::isfinite(yVal) ? yVal : kNaN;
        }
        break;
    }
    case Parametric:
    case Polar: {
        QScopedPointer<Script> script_x(scriptEnv->newScript(d_formulas[0], 0, title().text()));
        QScopedPointer<Script> script_y(scriptEnv->newScript(d_formulas[1], 0, title().text()));
        if (!script_x || !script_y) {
            delete[] X;
            delete[] Y;
            return dataSize() > 0;
        }
        const double kNaN = std::numeric_limits<double>::quiet_NaN();
        for (int i = 0; i < points; i++) {
            const double par = d_from + i * step;
            if (!script_x->setDouble(par, varName.constData())
                || !script_y->setDouble(par, varName.constData()) || !self) {
                delete[] X;
                delete[] Y;
                return false;
            }
            QVariant result_x = script_x->eval();
            if (!self) {
                delete[] X;
                delete[] Y;
                return false;
            }
            QVariant result_y = script_y->eval();
            if (!self || result_x.type() != QVariant::Double
                || result_y.type() != QVariant::Double) {
                delete[] X;
                delete[] Y;
                return false;
            }
            if (d_function_type == Polar) {
                const double r = result_x.toDouble();
                const double theta = result_y.toDouble();
                X[i] = r * cos(theta);
                Y[i] = r * sin(theta);
            } else {
                X[i] = result_x.toDouble();
                Y[i] = result_y.toDouble();
            }
            if (!std::isfinite(X[i]))
                X[i] = kNaN;
            if (!std::isfinite(Y[i]))
                Y[i] = kNaN;
        }
        break;
    }
    }
    if (!self) {
        delete[] X;
        delete[] Y;
        return false;
    }
    d_applied_dx = 0.0;
    d_applied_dy = 0.0;
    d_raw_y_backup.clear();
    setData(X, Y, points);
    if (d_norm01 || d_stack_dx != 0.0 || d_stack_dy != 0.0)
        applyStackTransformToCurrentData();
    delete[] X;
    delete[] Y;
    return true;
}

QwtDoubleRect FunctionCurve::boundingRect() const
{
    const int n = dataSize();
    if (n <= 0)
        return QwtDoubleRect(1.0, 1.0, -2.0, -2.0); // invalid

    bool any = false;
    double minX = 0.0, maxX = 0.0, minY = 0.0, maxY = 0.0;
    for (int i = 0; i < n; ++i) {
        const double vx = x(i);
        const double vy = y(i);
        if (!std::isfinite(vx) || !std::isfinite(vy))
            continue;
        if (!any) {
            minX = maxX = vx;
            minY = maxY = vy;
            any = true;
        } else {
            if (vx < minX)
                minX = vx;
            if (vx > maxX)
                maxX = vx;
            if (vy < minY)
                minY = vy;
            if (vy > maxY)
                maxY = vy;
        }
    }
    if (!any)
        return QwtDoubleRect(1.0, 1.0, -2.0, -2.0); // invalid
    return QwtDoubleRect(minX, minY, maxX - minX, maxY - minY);
}

void FunctionCurve::drawCurve(QPainter *p, int style, const QwtScaleMap &xMap,
                              const QwtScaleMap &yMap, int from, int to) const
{
    if (!p || dataSize() <= 0)
        return;

    const int n = dataSize();
    const int startIdx = qMax(0, from);
    const int endIdx = (to < 0) ? (n - 1) : qMin(to, n - 1);
    if (startIdx > endIdx)
        return;

    int segStart = -1;
    for (int i = startIdx; i <= endIdx + 1; ++i) {
        const bool invalid = (i > endIdx) || !std::isfinite(x(i)) || !std::isfinite(y(i));
        if (!invalid && segStart < 0) {
            segStart = i;
        } else if (invalid && segStart >= 0) {
            PlotCurve::drawCurve(p, style, xMap, yMap, segStart, i - 1);
            segStart = -1;
        }
    }
}

void FunctionCurve::setSuppressScriptErrors(bool suppress)
{
    setProperty("_tg_suppress_script_err", suppress);
}

void FunctionCurve::scriptError(const QString &message, const QString &scriptName, int lineNumber)
{
    if (property("_tg_suppress_script_err").toBool())
        return;
    const bool inLoad = property("_tg_in_load_data").toBool();
    if (inLoad && property("_tg_load_data_err_shown").toBool())
        return;
    QWidget *fallbackApp = nullptr;
    for (QWidget *tlw : QApplication::topLevelWidgets()) {
        if (ApplicationWindow *aw = qobject_cast<ApplicationWindow *>(tlw)) {
            if (aw->isNonInteractive())
                return;
            if (!fallbackApp)
                fallbackApp = aw;
        }
    }
    if (inLoad)
        setProperty("_tg_load_data_err_shown", true);
    QWidget *parentWidget = qobject_cast<QWidget *>(plot());
    if (!parentWidget)
        parentWidget = QApplication::activeWindow();
    if (!parentWidget)
        parentWidget = fallbackApp;
    SafeModal::critical(parentWidget, tr("Input function error"),
                        QString("%1:%2\n\n%3").arg(scriptName).arg(lineNumber).arg(message));
}
