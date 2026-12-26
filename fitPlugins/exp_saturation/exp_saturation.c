/***************************************************************************
   File                 : exp_saturation.c
   Project              : SciDAVis
   Description          : Fit plugin for "b1*(1-exp(-b2*x))"
   --------------------------------------------------------------------
   Copyright            : (C) 2008 Knut Franke (knut.franke*gmx.de)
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

#include <gsl/gsl_errno.h>
#include <gsl/gsl_vector.h>
#include <gsl/gsl_matrix.h>
#include <math.h>

#if defined(_MSC_VER)
#define MY_EXPORT __declspec(dllexport)
#else
#define MY_EXPORT
#endif

struct data {
	size_t n;
	size_t p;
	double * X;
	double * Y;
	double * sigma;
};

MY_EXPORT char * name() { return "ExponentialSaturation"; }

MY_EXPORT char * function() { return "b1*(1-exp(-b2*x))"; }

MY_EXPORT char * parameters() { return "b1,b2"; }

MY_EXPORT double function_eval(double x, double * params)
{
	double arg = -params[1] * x;
	if (!isfinite(params[0]) || !isfinite(arg) || arg > 700.0)
		return NAN;
	double val = params[0] * (1.0 - exp(arg));
	return isfinite(val) ? val : NAN;
}

static int invalid_sigma(const double *sigma, size_t i)
{
	if (!sigma)
		return 0;
	double s = sigma[i];
	return !isfinite(s) || s <= 0.0 || s >= 1e140;
}

MY_EXPORT int function_f(const gsl_vector * params, void * void_data, gsl_vector * f)
{
	struct data * d = (struct data*) void_data;
	if (!d || d->p < 2)
		return GSL_EDOM;
	double b1 = gsl_vector_get(params, 0);
	double b2 = gsl_vector_get(params, 1);
	size_t i;
	for (i=0; i<d->n; i++) {
		if (invalid_sigma(d->sigma, i)) {
			gsl_vector_set(f, i, 0.0);
			continue;
		}
		double s = d->sigma ? d->sigma[i] : 1.0;
		double arg = -b2 * d->X[i];
		if (!isfinite(b1) || !isfinite(arg) || arg > 700.0)
			return GSL_EDOM;
		double res = (b1 * (1.0 - exp(arg)) - d->Y[i]) / s;
		if (!isfinite(res))
			return GSL_EDOM;
		gsl_vector_set(f, i, res);
	}
	return GSL_SUCCESS;
}

MY_EXPORT int function_df(const gsl_vector * params, void * void_data, gsl_matrix *J)
{
	struct data * d = (struct data*) void_data;
	if (!d || d->p < 2)
		return GSL_EDOM;
	double b1 = gsl_vector_get(params, 0);
	double b2 = gsl_vector_get(params, 1);
	size_t i;
	for (i=0; i<d->n; i++) {
		if (invalid_sigma(d->sigma, i)) {
			gsl_matrix_set(J, i, 0, 0.0);
			gsl_matrix_set(J, i, 1, 0.0);
			continue;
		}
		double x = d->X[i];
		double s = d->sigma ? d->sigma[i] : 1.0;
		double arg = -b2 * x;
		if (!isfinite(b1) || !isfinite(arg) || arg > 700.0)
			return GSL_EDOM;
		double e = exp(arg);
		double j0 = (1.0 - e) / s;
		double j1 = b1 * x * e / s;
		if (!isfinite(j0) || !isfinite(j1))
			return GSL_EDOM;
		gsl_matrix_set(J, i, 0, j0);
		gsl_matrix_set(J, i, 1, j1);
	}
	return GSL_SUCCESS;
}

MY_EXPORT int function_fdf(const gsl_vector * params, void * void_data, gsl_vector * f, gsl_matrix * J)
{
	int st = function_f(params, void_data, f);
	if (st != GSL_SUCCESS)
		return st;
	return function_df(params, void_data, J);
}

MY_EXPORT double function_d(const gsl_vector * params, void * void_data)
{
	struct data * d = (struct data*) void_data;
	if (!d || d->n == 0)
		return 0.0;
	gsl_vector * f = gsl_vector_alloc(d->n);
	if (!f)
		return NAN;
	double result = 0;
	size_t i;

	if (function_f(params, void_data, f) != GSL_SUCCESS) {
		gsl_vector_free(f);
		return NAN;
	}
	for (i=0; i<d->n; i++)
		result += pow(gsl_vector_get(f, i), 2);

	gsl_vector_free(f);
	return result;
}

