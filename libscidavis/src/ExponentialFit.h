/***************************************************************************
    File                 : fitclasses.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Exponential fit classes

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
#ifndef EXPONENTIALFIT_H
#define EXPONENTIALFIT_H

#include "Fit.h"

//! Start values for the lifetimes of a sum of exponentials, spread over the X range of the data.
//! (Equal lifetimes cannot separate, and exp(-x/t) of a much too short one is 0 everywhere.)
std::vector<double> guessLifetimes(const std::vector<double> &x, int terms);

class ExponentialFit : public Fit
{
    Q_OBJECT

public:
    ExponentialFit(ApplicationWindow *parent, Graph *g, bool expGrowth = false);
    ExponentialFit(ApplicationWindow *parent, Graph *g, const QString &curveTitle,
                   bool expGrowth = false);
    ExponentialFit(ApplicationWindow *parent, Graph *g, const QString &curveTitle, double start,
                   double end, bool expGrowth = false);
    void guessInitialValues() override;

protected:
    bool evaluateModelCurve(const std::vector<double> &solverPar, std::vector<double> &X,
                            std::vector<double> &Y) override;
    double toInternalParameter(int index, double userVal) const override;
    double fromInternalParameter(int index, double internalVal) const override;
    double covarSolverToStoredScale(int parIndex, double solverVal) const override;

private:
    void init();
    void storeCustomFitResults(const std::vector<double> &) override;
    bool calculateFitCurveData(const std::vector<double> &, std::vector<double> &,
                               std::vector<double> &) override;

    bool is_exp_growth;
};

class TwoExpFit : public Fit
{
    Q_OBJECT

public:
    TwoExpFit(ApplicationWindow *parent, Graph *g);
    TwoExpFit(ApplicationWindow *parent, Graph *g, const QString &curveTitle);
    TwoExpFit(ApplicationWindow *parent, Graph *g, const QString &curveTitle, double start,
              double end);
    void guessInitialValues() override;

protected:
    bool evaluateModelCurve(const std::vector<double> &solverPar, std::vector<double> &X,
                            std::vector<double> &Y) override;
    double toInternalParameter(int index, double userVal) const override;
    double fromInternalParameter(int index, double internalVal) const override;
    double covarSolverToStoredScale(int parIndex, double solverVal) const override;

private:
    void init();
    void storeCustomFitResults(const std::vector<double> &) override;
    bool calculateFitCurveData(const std::vector<double> &, std::vector<double> &,
                               std::vector<double> &) override;
};

class ThreeExpFit : public Fit
{
    Q_OBJECT

public:
    ThreeExpFit(ApplicationWindow *parent, Graph *g);
    ThreeExpFit(ApplicationWindow *parent, Graph *g, const QString &curveTitle);
    ThreeExpFit(ApplicationWindow *parent, Graph *g, const QString &curveTitle, double start,
                double end);
    void guessInitialValues() override;

protected:
    bool evaluateModelCurve(const std::vector<double> &solverPar, std::vector<double> &X,
                            std::vector<double> &Y) override;
    double toInternalParameter(int index, double userVal) const override;
    double fromInternalParameter(int index, double internalVal) const override;
    double covarSolverToStoredScale(int parIndex, double solverVal) const override;

private:
    void init();
    void storeCustomFitResults(const std::vector<double> &par) override;
    bool calculateFitCurveData(const std::vector<double> &, std::vector<double> &,
                               std::vector<double> &) override;
};
#endif
