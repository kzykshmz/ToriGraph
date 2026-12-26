/***************************************************************************
   File                 : fitRational0.cpp
   Project              : SciDAVis
   Description          : Fit plugin for "(b + c*x)/(1 + a*x)"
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

#include <cmath>
#include <limits>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <stddef.h>

#include <gsl/gsl_errno.h>
#include <gsl/gsl_vector.h>
#include <gsl/gsl_blas.h>

#if defined(_MSC_VER) // MSVC Compiler
#define MY_EXPORT __declspec(dllexport)
#else
#define MY_EXPORT
#endif

struct data
{
    size_t n;
    size_t p;
    double *X;
    double *Y;
    double *sigma; // weighting data
};

extern "C" MY_EXPORT const char *name()
{
    return "Rational0";
}

extern "C" MY_EXPORT const char *function()
{
    return "(b + c*x)/(1 + a*x)";
}

extern "C" MY_EXPORT const char *parameters()
{
    return "a,b,c";
}

extern "C" MY_EXPORT double function_eval(double x, double *params)
{
    double denom = 1.0 + x * params[0];
    if (!std::isfinite(denom) || std::fabs(denom) < 1e-15)
        return std::numeric_limits<double>::quiet_NaN();
    double val = (params[1] + x * params[2]) / denom;
    return std::isfinite(val) ? val : std::numeric_limits<double>::quiet_NaN();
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
    size_t n = ((struct data *)params)->n;
    double *X = ((struct data *)params)->X;
    double *Y = ((struct data *)params)->Y;
    double *sigma = ((struct data *)params)->sigma;

    double a = gsl_vector_get(x, 0);
    double b = gsl_vector_get(x, 1);
    double c = gsl_vector_get(x, 2);

    size_t i;
    for (i = 0; i < n; i++) {
        if (invalid_sigma(sigma, i)) {
            gsl_vector_set(f, i, 0.0);
            continue;
        }
        double s = sigma ? sigma[i] : 1.0;
        double denom = 1.0 + a * X[i];
        if (!std::isfinite(denom) || std::fabs(denom) < 1e-15)
            return GSL_EDOM;
        double Yi = (b + c * X[i]) / denom;
        double res = (Yi - Y[i]) / s;
        if (!std::isfinite(res))
            return GSL_EDOM;
        gsl_vector_set(f, i, res);
    }

    return GSL_SUCCESS;
}
extern "C" MY_EXPORT double function_d(const gsl_vector *x, void *params)
{
    size_t n = ((struct data *)params)->n;
    double *X = ((struct data *)params)->X;
    double *Y = ((struct data *)params)->Y;
    double *sigma = ((struct data *)params)->sigma;

    double a = gsl_vector_get(x, 0);
    double b = gsl_vector_get(x, 1);
    double c = gsl_vector_get(x, 2);

    size_t i;
    double val = 0;
    for (i = 0; i < n; i++) {
        if (invalid_sigma(sigma, i))
            continue;
        double s = sigma ? sigma[i] : 1.0;
        double denom = 1.0 + a * X[i];
        if (!std::isfinite(denom) || std::fabs(denom) < 1e-15)
            return std::numeric_limits<double>::quiet_NaN();
        double dYi = (((b + c * X[i]) / denom) - Y[i]) / s;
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
    size_t n = ((struct data *)params)->n;
    double *X = ((struct data *)params)->X;
    double *sigma = ((struct data *)params)->sigma;

    double a = gsl_vector_get(x, 0);
    double b = gsl_vector_get(x, 1);
    double c = gsl_vector_get(x, 2);

    size_t i;
    for (i = 0; i < n; i++) {
        if (invalid_sigma(sigma, i)) {
            gsl_matrix_set(J, i, 0, 0.0);
            gsl_matrix_set(J, i, 1, 0.0);
            gsl_matrix_set(J, i, 2, 0.0);
            continue;
        }
        /* Jacobian matrix J(i,j) = dfi / dxj,
           where fi = (Yi - Y[i])/sigma[i],
           Yi = (b + c*X[i])/(1 + a*X[i])
           and the xj are the parameters (a, b, c) */

        double s = sigma ? sigma[i] : 1.0;
        double t = X[i];
        double denom = 1.0 + a * t;
        if (!std::isfinite(denom) || std::fabs(denom) < 1e-15)
            return GSL_EDOM;
        double e = 1.0 / denom;
        double j0 = -e * e * t * (b + c * t) / s;
        double j1 = e / s;
        double j2 = e * t / s;
        if (!std::isfinite(j0) || !std::isfinite(j1) || !std::isfinite(j2))
            return GSL_EDOM;
        gsl_matrix_set(J, i, 0, j0);
        gsl_matrix_set(J, i, 1, j1);
        gsl_matrix_set(J, i, 2, j2);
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
