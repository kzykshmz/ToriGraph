/***************************************************************************
    File                 : NonLinearFit.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : NonLinearFit class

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
#ifndef NONLINEARFIT_H
#define NONLINEARFIT_H

#include "Fit.h"
#include <QVector>

class NonLinearFit : public Fit
{
    Q_OBJECT

public:
    NonLinearFit(ApplicationWindow *parent, Graph *g);
    NonLinearFit(ApplicationWindow *parent, Graph *g, const QString &curveTitle);
    NonLinearFit(ApplicationWindow *parent, Graph *g, const QString &curveTitle, double start,
                 double end);

    void setParametersList(const QStringList &lst);
    void setFormula(const QString &s);

    bool setBuiltInModel(const QString &modelName);
    void guessBuiltInParameters(const QString &modelName = QString());
    void guessInitialValues() override;

    bool fitGlobal(const QStringList &curveTitles, const QVector<bool> &sharedFlags,
                   Table **summaryOut = nullptr);
    bool fitImplicitODR(const QString &implicitExprFxy, const QStringList &paramNames,
                        const QVector<double> &initVals);
    static void showGlobalFitDialog(ApplicationWindow *app, Graph *g);
    static void showImplicitFitDialog(ApplicationWindow *app, Graph *g);
    static void showModelComparisonDialog(ApplicationWindow *app, Graph *g);

    static QStringList builtInModelNames();
    static QString builtInModelFormula(const QString &modelName);
    static QStringList builtInModelParameters(const QString &modelName);
    static QString builtInModelCategory(const QString &modelName);
    static QString builtInModelDescription(const QString &modelName);

private:
    bool calculateFitCurveData(const std::vector<double> &, std::vector<double> &,
                               std::vector<double> &) override;
    QString failureReason() override;
    void init();
    QString d_model_name;
};
#endif
