/***************************************************************************
   File                 : planck_wavelength.c
   Project              : SciDAVis
   Description          : Fit plugin for "a/(x^5*(exp(b/x)-1))"
   --------------------------------------------------------------------
   Copyright            : (C) 2009 Knut Franke (knut.franke*gmx.de)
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

MY_EXPORT char * name() { return "PlanckWavelength"; }

MY_EXPORT char * function() { return "a/(x^5*(exp(b/x)-1))"; }

MY_EXPORT char * parameters() { return "a,b"; }

MY_EXPORT double function_eval(double x, double * params)
{
	double a = params[0];
	double b = params[1];
	if (!isfinite(a) || !isfinite(b) || b <= 0.0 || !isfinite(x) || x <= 0.0)
		return NAN;
	double u = b / x;
	if (!isfinite(u) || u <= 0.0)
		return NAN;
	if (u > 700.0)
		return 0.0;
	double x5 = pow(x, 5);
	double D = expm1(u);
	if (!isfinite(x5) || x5 == 0.0 || !isfinite(D) || D == 0.0)
		return NAN;
	double val = a / (x5 * D);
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
	double a = gsl_vector_get(params, 0);
	double b = gsl_vector_get(params, 1);
	if (!isfinite(a) || !isfinite(b) || b <= 0.0)
		return GSL_EDOM;
	size_t i;
	for (i=0; i<d->n; i++) {
		if (invalid_sigma(d->sigma, i)) {
			gsl_vector_set(f, i, 0.0);
			continue;
		}
		double s = d->sigma ? d->sigma[i] : 1.0;
		double x = d->X[i];
		if (!isfinite(x) || x <= 0.0)
			return GSL_EDOM;
		double u = b / x;
		if (!isfinite(u) || u <= 0.0)
			return GSL_EDOM;
		double Yi = 0.0;
		if (u <= 700.0) {
			double x5 = pow(x, 5);
			double D = expm1(u);
			if (!isfinite(x5) || x5 == 0.0 || !isfinite(D) || D == 0.0)
				return GSL_EDOM;
			Yi = a / (x5 * D);
		}
		double res = (Yi - d->Y[i]) / s;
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
	double a = gsl_vector_get(params, 0);
	double b = gsl_vector_get(params, 1);
	if (!isfinite(a) || !isfinite(b) || b <= 0.0)
		return GSL_EDOM;
	size_t i;
	for (i=0; i<d->n; i++) {
		if (invalid_sigma(d->sigma, i)) {
			gsl_matrix_set(J, i, 0, 0.0);
			gsl_matrix_set(J, i, 1, 0.0);
			continue;
		}
		double x = d->X[i];
		if (!isfinite(x) || x <= 0.0)
			return GSL_EDOM;
		double s = d->sigma ? d->sigma[i] : 1.0;
		double u = b / x;
		if (!isfinite(u) || u <= 0.0)
			return GSL_EDOM;
		if (u > 700.0) {
			gsl_matrix_set(J, i, 0, 0.0);
			gsl_matrix_set(J, i, 1, 0.0);
			continue;
		}
		double E = exp(u);
		double D = expm1(u);
		double x5 = pow(x, 5);
		if (!isfinite(E) || !isfinite(D) || D == 0.0 || !isfinite(x5) || x5 == 0.0)
			return GSL_EDOM;
		double j0 = (1.0 / (x5 * D)) / s;
		double j1 = (-a * (E / D) / (x5 * x * D)) / s;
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

