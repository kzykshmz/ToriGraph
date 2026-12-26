/***************************************************************************
   File                 : fitRational1.cpp
   Project              : SciDAVis
   Description          : Fit plugin for "A*t^2*x/(1+4*PI^2*t^2*x^2)"
   --------------------------------------------------------------------
   Copyright            : (C) 2005 Ion Vasilief (ion_vasilief*yahoo.fr)
                                                  (replace * with @ in the email address)
 ***************************************************************************/

/***************************************************************************
 *                                                                         *
 *  This program is free software; you can redistribute it and/or modify   *
 *  it under the terms of the GNU General Public License as published by   *
 *  the Free Software Foundation; either version 2 of the License, or      *
 *  (at your option) any later version.                                    *
 *                                                                         *
 *  As a special exception, you may omit the above copyright notice when   *
 *  distributing modified copies of this file (for instance, when using it *
 *  as a template for your own fit plugin).                                *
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

#ifndef _USE_MATH_DEFINES
#define _USE_MATH_DEFINES
#endif

#include <cmath>
#include <limits>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <stddef.h>

#include <gsl/gsl_errno.h>
#include <gsl/gsl_vector.h>
#include <gsl/gsl_blas.h>
#include <gsl/gsl_math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#if defined(_MSC_VER) // MSVC Compiler
#define MY_EXPORT __declspec(dllexport)
#else
#define MY_EXPORT
#endif

struct fitData
{
    size_t n;
    size_t p;
    double *X;
    double *Y;
    double *sigma; // weighting data
};

extern "C" MY_EXPORT const char *name()
{
    return "Rational1";
}

extern "C" MY_EXPORT const char *function()
{
    return "A*t^2*x/(1+4*PI^2*t^2*x^2)";
}

extern "C" MY_EXPORT const char *parameters()
{
    return "A,t";
}

static inline bool eval_rational1_scaled(double a, double tau, double t, double *outY,
                                         double *outDa, double *outDtau)
{
    if (!std::isfinite(a) || !std::isfinite(tau) || !std::isfinite(t))
        return false;
    double u = 2.0 * M_PI * tau * t;
    if (!std::isfinite(u))
        return false;
    double h = std::hypot(1.0, u);
    if (!std::isfinite(h) || !(h > 0.0))
        return false;
    double tauOverH = tau / h;
    double tauTOverH = (tau * t) / h;
    double invH = 1.0 / h;
    double unitTerm = tauOverH * tauTOverH;
    if (!std::isfinite(unitTerm))
        return false;
    if (outY) {
        double yi = a * unitTerm;
        if (!std::isfinite(yi))
            return false;
        *outY = yi;
    }
    if (outDa)
        *outDa = unitTerm;
    if (outDtau) {
        double dt = 2.0 * a * tauOverH * (t / h) * (invH * invH);
        if (!std::isfinite(dt))
            return false;
        *outDtau = dt;
    }
    return true;
}

extern "C" MY_EXPORT double function_eval(double x, double *params)
{
    double yi = 0.0;
    if (!eval_rational1_scaled(params[0], params[1], x, &yi, nullptr, nullptr))
        return std::numeric_limits<double>::quiet_NaN();
    return yi;
}

static inline bool invalid_sigma(const double *sigma, size_t i)
{
    if (!sigma)
        return false;
    double s = sigma[i];
    return !std::isfinite(s) || s <= 0.0 || s >= 1e140;
}

extern "C" MY_EXPORT int function_f(const gsl_vector *x, void *params, gsl_vector *f)
{
    size_t n = ((struct fitData *)params)->n;
    double *X = ((struct fitData *)params)->X;
    double *Y = ((struct fitData *)params)->Y;
    double *sigma = ((struct fitData *)params)->sigma;

    double a = gsl_vector_get(x, 0);
    double tau = gsl_vector_get(x, 1);

    size_t i;
    for (i = 0; i < n; i++) {
        if (invalid_sigma(sigma, i)) {
            gsl_vector_set(f, i, 0.0);
            continue;
        }
        double s = sigma ? sigma[i] : 1.0;
        double Yi = 0.0;
        if (!eval_rational1_scaled(a, tau, X[i], &Yi, nullptr, nullptr))
            return GSL_EDOM;
        double res = (Yi - Y[i]) / s;
        if (!std::isfinite(res))
            return GSL_EDOM;
        gsl_vector_set(f, i, res);
    }

    return GSL_SUCCESS;
}

extern "C" MY_EXPORT double function_d(const gsl_vector *x, void *params)
{
    size_t n = ((struct fitData *)params)->n;
    double *X = ((struct fitData *)params)->X;
    double *Y = ((struct fitData *)params)->Y;
    double *sigma = ((struct fitData *)params)->sigma;

    double a = gsl_vector_get(x, 0);
    double tau = gsl_vector_get(x, 1);

    size_t i;
    double val = 0;
    for (i = 0; i < n; i++) {
        if (invalid_sigma(sigma, i))
            continue;
        double s = sigma ? sigma[i] : 1.0;
        double Yi = 0.0;
        if (!eval_rational1_scaled(a, tau, X[i], &Yi, nullptr, nullptr))
            return std::numeric_limits<double>::quiet_NaN();
        double dYi = (Yi - Y[i]) / s;
        if (!std::isfinite(dYi))
            return std::numeric_limits<double>::quiet_NaN();
        val += dYi * dYi;
        if (!std::isfinite(val))
            return std::numeric_limits<double>::quiet_NaN();
    }

    return val;
}

extern "C" MY_EXPORT int function_df(const gsl_vector *x, void *params, gsl_matrix *J)
{
    size_t n = ((struct fitData *)params)->n;
    double *X = ((struct fitData *)params)->X;
    double *sigma = ((struct fitData *)params)->sigma;

    double a = gsl_vector_get(x, 0);
    double tau = gsl_vector_get(x, 1);

    size_t i;
    for (i = 0; i < n; i++) {
        if (invalid_sigma(sigma, i)) {
            gsl_matrix_set(J, i, 0, 0.0);
            gsl_matrix_set(J, i, 1, 0.0);
            continue;
        }
        /* Jacobian matrix J(i,j) = dfi / dxj,
           where fi = (Yi - Y[i])/sigma[i],
           Yi = a*tau^2*t/(1 + 4*PI^2*t*t*tau^2)
           and the xj are the parameters (a, tau) */

        double s = sigma ? sigma[i] : 1.0;
        double da = 0.0, dtau = 0.0;
        if (!eval_rational1_scaled(a, tau, X[i], nullptr, &da, &dtau))
            return GSL_EDOM;
        double j0 = da / s;
        double j1 = dtau / s;
        if (!std::isfinite(j0) || !std::isfinite(j1))
            return GSL_EDOM;
        gsl_matrix_set(J, i, 0, j0);
        gsl_matrix_set(J, i, 1, j1);
    }
    return GSL_SUCCESS;
}

extern "C" MY_EXPORT int function_fdf(const gsl_vector *x, void *params, gsl_vector *f,
                                      gsl_matrix *J)
{
    int st = function_f(x, params, f);
    if (st != GSL_SUCCESS)
        return st;
    return function_df(x, params, J);
}
