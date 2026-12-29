/***************************************************************************
    File                 : Fit.h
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
#ifndef FIT_H
#define FIT_H

#include <QObject>
#include <QMap>
#include <QVariantMap>
#include <QVector>

#include "Filter.h"
#include "Script.h"

#include <gsl/gsl_multifit_nlin.h>
#include <gsl/gsl_multimin.h>

#include <functional>
#include <vector>

class Table;
class Matrix;
class Legend;
class MultiLayer;
class ApplicationWindow;
class Script;

//! Fit base class
class Fit : public Filter, public scripted
{
    Q_OBJECT

public:
    typedef double (*fit_function_simplex)(const gsl_vector *, void *);
    typedef int (*fit_function)(const gsl_vector *, void *, gsl_vector *);
    typedef int (*fit_function_df)(const gsl_vector *, void *, gsl_matrix *);
    typedef int (*fit_function_fdf)(const gsl_vector *, void *, gsl_vector *, gsl_matrix *);

    enum Algorithm { ScaledLevenbergMarquardt, UnscaledLevenbergMarquardt, NelderMeadSimplex };
    enum ErrorSource { UnknownErrors, AssociatedErrors, PoissonErrors, CustomErrors };
    enum WeightingMethod {
        WeightNone = 0,
        WeightInstrumental = 1,
        WeightDirect = 2,
        WeightStatistical = 3,
        WeightProportional = 4,
        WeightVariance = 5,
        WeightArbitraryDataset = 6
    };

    struct BootstrapResult
    {
        bool valid = false;
        int nSuccess = 0;
        QVector<double> meanParams;
        QVector<double> sdParams;
        QVector<double> ciLow;
        QVector<double> ciHigh;
        Table *reportTable = nullptr;
    };

    Fit(ApplicationWindow *parent, Graph *g = 0, QString name = QString());
    virtual ~Fit();

    //! Actually does the fit. Should be reimplemented in derived classes.
    virtual void fit();

    //! Sets the data set to be used as source of Y errors.
    bool setYErrorSource(ErrorSource err, const QString &colName = {}, bool fail_silently = false);
    bool setWeightingMethod(WeightingMethod m, const QString &colName = QString());
    WeightingMethod weightingMethod() const { return d_weighting_method; }
    std::vector<double> computeWeightsVector() const;
    double effectiveCovarScale() const;

    bool setLinearConstraintExpr(const QString &exprList);
    QString linearConstraintExpr() const { return d_linear_constraint_expr; }

    BootstrapResult runBootstrapCI(int nSamples = 300, double confLevel = 0.95,
                                   int mode /*0=Residual,1=Wild*/ = 0);
    bool evaluatePreviewCurve(std::vector<double> &X, std::vector<double> &Y, int nPoints = 200);

    //! Values of a model at the given X: one vector for its curve, or one for each peak of a sum
    using ModelParts = std::function<bool(const std::vector<double> &x,
                                          std::vector<std::vector<double>> &y)>;
    //! The number of points to draw a model with, evenly spaced from x0 to x1 (in log10(x) if
    //! logX): 'points', or more where straight lines between so few miss a part of the model by
    //! more than 1 % of its height at the data points or halfway between them. A peak much
    //! narrower than the range was drawn too low, or fell between two of 100 points.
    static int pointsToDraw(int points, const std::vector<double> &dataX, double x0, double x1,
                            bool logX, const ModelParts &model);

    void setDataCurve(int curve, double start, double end) override;
    //! Populate fit data directly from a worksheet without creating a temporary graph (A-05).
    bool setDataFromTable(Table *t, const QString &xColName, const QString &yColName,
                          int startRow = 0, int endRow = -1,
                          double xFrom = -std::numeric_limits<double>::infinity(),
                          double xTo = std::numeric_limits<double>::infinity());
    QString sourceDatasetLabel() const;
    const QStringList &parameterNames() const { return d_param_names; }
    int maxIterations() const { return d_max_iterations; }
    void suppressCurveOutput(bool on) { d_suppress_curve_output = on; }

    QString formula() { return d_formula; };
    int numParameters() const { return d_p; }

    void setInitialGuess(int parIndex, double val)
    {
        if (parIndex >= 0) {
            d_explicit_init_vals[parIndex] = val;
            if (d_param_init && unsigned(parIndex) < d_p)
                gsl_vector_set(d_param_init, parIndex, toInternalParameter(parIndex, val));
        }
        d_initial_guesses_set = true;
    };
    void setInitialGuesses(double *x_init);
    double initialGuess(int parIndex) const
    {
        if (d_explicit_init_vals.contains(parIndex))
            return d_explicit_init_vals.value(parIndex);
        if (d_param_init && parIndex >= 0 && unsigned(parIndex) < d_p)
            return fromInternalParameter(parIndex, gsl_vector_get(d_param_init, parIndex));
        return 0.0;
    }

    void setParameterFixed(int index, bool fixed = true);
    bool isParameterFixed(int index) const;
    void setParameterBounds(int index, double minVal, double maxVal);
    void clearParameterBounds(int index);
    bool hasParameterBounds(int index, double *minOut = nullptr, double *maxOut = nullptr) const;

    void enableConfidenceBand(bool on = true, double confLevel = 0.95);
    void enablePredictionBand(bool on = true, double confLevel = 0.95);
    bool confidenceBandEnabled() const { return d_conf_band; }
    bool predictionBandEnabled() const { return d_pred_band; }

    double aic() const;
    double aicc() const;
    double bic() const;
    double anovaFValue() const;
    double anovaPValue() const;

    QString formatFitSummaryBoxText() const;
    //! Without a text: formatFitSummaryBoxText(). keepAxes: the Y axis is not widened for the box.
    Legend *insertFitSummaryBoxOnGraph(const QString &ownText = QString(), bool keepAxes = false);
    MultiLayer *createResidualPlotWindow();
    //! Fits every model and ranks the converged fits by AIC. Non-converged fits are listed after
    //! them with no ΔAIC / weight / rank and a note in the "Convergence" column.
    //! maxIterations > 0 caps the iterations of each fit (default: each fitter's own limit).
    //! Names that are no known model are left out; when unknownModels is given they are listed
    //! there instead and no table is made.
    static Table *compareModels(ApplicationWindow *app, Graph *g, const QString &curveTitle,
                                const QStringList &modelNames, int maxIterations = 0,
                                QStringList *unknownModels = nullptr);

    virtual void guessInitialValues() {};

    void setAlgorithm(Algorithm s) { d_solver = s; };

    //! The settings of this fit, to be called before fit(), in a form that can be stored with a
    //! recalculation link. The start values, fixed values, bounds, constraint and weighting are
    //! only contained with userChoices; without them they are found afresh from the data.
    QVariantMap settings(bool userChoices = true) const;
    //! Applies settings() to a fit that has its data. With freshStart the start values of the
    //! free parameters are guessed from the data. false: the weights or the constraint cannot
    //! be used.
    bool applySettings(const QVariantMap &settings, bool freshStart = false);

    //! Specifies weather the result of the fit is a function curve
    void generateFunction(bool yes, int points = 100);

    //! Output string added to the plot as a new legend
    virtual QString legendInfo();

    //! Returns a vector with the fit results
    const std::vector<double> &results() const { return d_results; };

    //! Returns a vector with the standard deviations of the results
    const std::vector<double> &errors();

    //! Returns the sum of squares of the residuals from the best-fit line
    double chiSquare() const { return chi_2; };

    //! Returns the reduced chi-square (Chi^2 / doF)
    double reducedChiSquare() const;

    //! Returns the unweighted residual sum of squares (RSS)
    double rss() const;

    //! Returns the coefficient of determination, R^2 (COD)
    double rSquare() const;

    //! Returns the adjusted R^2: 1 - (1 - R^2)*(n - 1)/(n - p)
    double adjustedRSquare() const;

    //! Returns Pearson's correlation coefficient r between x and y (signed). Only defined for
    //! straight-line regressions; NaN for every other model.
    double pearsonR() const;

    //! Convergence state of the last iterative fit
    //! Undetermined: the solver stopped regularly, but the data do not determine every parameter
    //! TooFewPoints: fewer data points than free parameters, nothing was fitted
    //! Failed: there is no result (the model gave no finite values, or its formula has an error)
    enum ConvergenceState {
        Converged = 0,
        MaxIterationsReached = 1,
        NoProgress = 2,
        Undetermined = 3,
        TooFewPoints = 4,
        Failed = 5
    };
    ConvergenceState convergenceState() const { return d_convergence; }
    bool converged() const { return d_convergence == Converged; }
    //! True when the last fit() has shown a message box about an error of the formula.
    bool formulaErrorShown() const { return d_formula_error_shown; }
    //! Human readable non-convergence message (empty when converged)
    QString convergenceMessage() const;
    int lastIterationCount() const { return d_last_iterations; }
    //! Notes about the data used for the last fit (e.g. excluded non-positive points)
    QStringList fitNotes() const;

    //! Residual degrees of freedom n - p_eff (may be <= 0)
    int degreesOfFreedom() const;
    //! Standard error of parameter i; NaN when it cannot be estimated (e.g. dof <= 0)
    double parameterStdError(int i) const;
    //! Significant digits (at least minDigits) that show a value down to the second digit of its
    //! standard error: a position of 1580.463 +/- 0.011 is not "1580" with 4 digits.
    static int digitsForError(double value, double error, int minDigits, int maxDigits = 12);
    //! Parameter value for a log, box or legend, with the digits its standard error needs
    QString parameterText(int i, double value, int minDigits) const;
    //! Two-sided Student-t confidence interval of parameter i; false when undefined
    bool parameterConfidenceInterval(int i, double level, double *lo, double *hi) const;
    //! Upper quantile of Student's t distribution: t such that P(T <= t) = p
    static double studentTQuantile(double p, int dof);
    //! Columns of a Jacobian whose parameter the data do not determine: a column of zeros, or one
    //! that the other columns replace up to relTol of its size (a and b of a*b*x). relTol goes
    //! with the accuracy of the derivatives.
    static std::vector<bool> undeterminedColumns(const gsl_matrix *J, double relTol);
    //! Limits the difference step h of a parameter p that is a position far from 0 (a peak centre
    //! of 1e9): 1e-6 |p| can be longer than the peak is wide. probe(step, change, bend, size)
    //! gives the largest change of the model over p -+ step, the largest sum of both changes (0
    //! for a linear model) and the largest value; false when the model cannot be evaluated.
    static double limitedStep(double h,
                              const std::function<bool(double, double &, double &, double &)> &probe);
    //! Scale-invariant stationarity test of an LM solver state (used to judge GSL_ENOPROG).
    //! kktSigns (optional, one entry per solver variable) marks variables held at a bound:
    //! +1 / -1 when the bound blocks the descent direction if sign * (J_j . f) >= 0, 0 for a
    //! free variable. Such a variable is stationary (Karush-Kuhn-Tucker) when the gradient
    //! pushes it out of the box, however large the gradient.
    static bool lmGradientIsStationary(gsl_multifit_fdfsolver *s, double gtol = 1e-4,
                                       const std::vector<int> *kktSigns = nullptr);
    //! Convergence test after an accepted LM step dx that led to x (the solver state s is at x).
    //! Converged when every |dx_i| < tol * |x_i| (relative only, independent of the size of the
    //! parameters), or when the step passes gsl_multifit_test_delta(dx, x, tol, tol) only
    //! through its absolute part (a parameter near 0) and is also small against the whole
    //! vector weighted by the Jacobian column norms (MINPACK's xtol test). The absolute part
    //! alone passed any step of parameters far below tol (a*x+b on data of size 1e-22
    //! "converged" at r2 = -54).
    static bool lmStepConverged(gsl_multifit_fdfsolver *s, const gsl_vector *dx,
                                const gsl_vector *x, double tol,
                                const std::vector<int> *kktSigns = nullptr);
    //! True when a sum of squares ss (tss or rss of an R^2) is 0 at the precision of data whose
    //! values square-sum to sumSqY (relative 1e-14 in the values, about the rounding of their
    //! mean), whatever the size of the data. An absolute bound such as 1e-30 made R^2 undefined
    //! (or 1) for every data set of size 1e-22.
    static bool sumOfSquaresNegligible(double ss, double sumSqY)
    {
        return ss >= 0.0 && ss <= 1e-28 * sumSqY;
    }
    //! Value reported for a parameter in the box [lo, hi] (either side may be infinite): within
    //! a small tolerance of a finite bound it is the bound. Shared by the single-curve, global
    //! and implicit fits, so they agree on which parameters sit on a bound.
    static double snapToBound(double p, double lo, double hi, double refScale = 0.0);
    //! -1 / +1 when snapToBound(p, lo, hi, refScale) is the lower / upper bound, 0 otherwise.
    static int boundSide(double p, double lo, double hi, double refScale = 0.0);
    //! Entry of lmGradientIsStationary's kktSigns for a solver variable u that maps to the
    //! parameter by p(u): side from boundSide, dPdU = dp/du at the solver value.
    static int kktSignForBound(int side, double dPdU);
    //! Solver variable u at which a parameter in the finite box [lo, hi] starts. A value inside
    //! the box is kept, however close to a bound on the scale of a wide box (0..1e6 meant as
    //! "positive"); a value on or outside a bound starts 1e-4 of the width inside, because the
    //! transform is flat at the bound itself.
    static double boxedStartValue(double p, double lo, double hi);
    //! Parameter p(u) = lo + (hi - lo) (tanh(u) + 1) / 2 of the solver variable u, and dp/du. The
    //! distance from the nearer bound is computed directly, not as a difference: in a box of
    //! 0..1e15 tanh(u) + 1 has steps of 0.1 and no value below 13 could be reached.
    static double boxedParameter(double u, double lo, double hi);
    static double boxedParameterSlope(double u, double lo, double hi);
    //! True when the bounds leave no room, so the parameter is fixed. Relative to the bounds: a
    //! diffusion coefficient in 0..1e-15 m^2/s is not fixed.
    static bool isDegenerateBox(double lo, double hi);
    //! One solver variable u of a bounded LM fit: the range [lo, hi] of its parameter (either
    //! side may be infinite), the scale used by boundSide, and p(u) with its derivative.
    struct BoxedVariable
    {
        double lo;
        double hi;
        double refScale;
        std::function<double(double)> toParameter;
        std::function<double(double)> dPdU;
    };
    //! Registers the Japanese strings of the fit core (convergence / statistics messages)
    static void registerJapaneseStrings();
    static QString tooFewPointsMessage(int needed);

    //! Specifies wheather the errors must be scaled with sqrt(chi_2/dof)
    void scaleErrors(bool yes = true)
    {
        if (d_scale_errors != yes) {
            d_scale_errors = yes;
            d_result_errors.clear();
        }
    }
    //! Whether the reported parameter errors are scaled with sqrt(chi_2/dof): always without
    //! known Y errors (unweighted fit), otherwise only when scaleErrors(true) was asked for.
    //! Same test as effectiveCovarScale().
    bool errorsScaled() const { return d_y_error_source == UnknownErrors || d_scale_errors; }

    Table *parametersTable(const QString &tableName);
    Matrix *covarianceMatrix(const QString &matrixName);
    Table *createResidualsTable(const QString &tableName = QString());

    double voigtLorentzFraction() const { return d_voigt_mu; }
    double pearsonShapeParameter() const { return d_pearson_m; }
    double peakAsymmetryParameter() const { return d_asym_alpha; }
    double peakTailParameter() const { return d_tail_tau; }

    int evaluate_f(const gsl_vector *x, gsl_vector *f);
    double evaluate_d(const gsl_vector *x);
    int evaluate_df(const gsl_vector *x, gsl_matrix *J);
    static double evaluate_df_helper(double x, void *param);

protected slots:
    void scriptError(const QString &message, const QString &script_name, int line_number);

protected:
    //! Adds the fit note "<name> = <value> is at a bound of its allowed range." (once).
    void addBoundNote(const QString &name, double value);

    //! Settles the parameters near a bound after the LM iterations of a bounded fit. Returns -1 /
    //! +1 for every variable held at its lower / upper bound, 0 for the others.
    //! The transforms p(u) are flat at a bound, so an LM step that overshoots to a bound cannot
    //! come back, although the gradient points into the box. From such a point the fit goes on in
    //! the parameters themselves (projected Levenberg-Marquardt, at most maxIterations steps,
    //! added to *iterations) and d_convergence follows the outcome. A parameter that is only
    //! close to a bound on the scale of a wide box is not taken for the bound when that would
    //! make the fit worse. The solver s is left at the final point.
    std::vector<int> settleAtBounds(gsl_multifit_fdfsolver *s, gsl_multifit_function_fdf *fdf,
                                    const std::vector<BoxedVariable> &box, int maxIterations,
                                    int *iterations);

    //! Execute the fit using GSL multidimensional minimization (Nelder-Mead Simplex).
    std::vector<double> fitGslMultimin(int &iterations, int &status);

    //! Execute the fit using GSL non-linear least-squares fitting (Levenberg-Marquardt).
    std::vector<double> fitGslMultifit(int &iterations, int &status);

    //! Customs and stores the fit results according to the derived class specifications. Used by exponential fits.
    virtual void storeCustomFitResults(const std::vector<double> &par) { d_results = par; }

    //! What makes the model unusable with the initial values, as a fit note; empty when unknown.
    virtual QString failureReason() { return QString(); }

    //! Called by fit() after a successful solver run and before the results are stored or
    //! plotted. A subclass may reject the solution and run the solver again (updating par,
    //! iterations and status). The default keeps the solution.
    virtual void refineSolverResult(std::vector<double> &, int &, int &) { }

    //! true when the largest deviation of y from its baseline (both the median and the mean
    //! of the end points) is downward, i.e. the data show a dip rather than a peak.
    static bool dataLooksLikeDip(const std::vector<double> &y);

    //! Generates argument values wrt to d_gen_function
    void generateX(std::vector<double> &X) const;

    //! true when the X axis of the curve (default: the fitted one) is log10 and its range from
    //! x0 to x1 positive: the points of the fit curve are then spaced evenly in log10(x).
    bool logSpacedX(double x0, double x1, const QwtPlotCurve *source = nullptr) const;

    //! Adds the result curve as a FunctionCurve to the plot, if d_gen_function = true
    void insertFitFunctionCurve(const QString &name, std::vector<double> &, std::vector<double> &,
                                int penWidth = 1);

    //! Adds the result curve to the plot
    virtual void generateFitCurve(const std::vector<double> &);

    //! Calculates the data for the output fit curve and store itin the X an Y vectors
    virtual bool calculateFitCurveData(const std::vector<double> &, std::vector<double> &,
                                       std::vector<double> &)
    {
        return false;
    }

    //! Evaluates model curve directly from internal solver parameters (matches covar coordinates)
    virtual bool evaluateModelCurve(const std::vector<double> &solverPar, std::vector<double> &X,
                                    std::vector<double> &Y)
    {
        return calculateFitCurveData(solverPar, X, Y);
    }

    //! The model curve at the given X from solver parameters (or user parameters)
    bool evaluateModelAt(const std::vector<double> &par, bool solverPar,
                         const std::vector<double> &x, std::vector<double> &y);
    //! The parts of the model curve that are drawn, for pointsToDraw()
    virtual bool evaluateModelParts(const std::vector<double> &solverPar,
                                    const std::vector<double> &x,
                                    std::vector<std::vector<double>> &y);
    //! d_points, or more if the generated curve needs them
    int pointsToDraw(const std::vector<double> &solverPar);

    virtual double toInternalParameter(int index, double userVal) const
    {
        Q_UNUSED(index)
        return userVal;
    }

    virtual double fromInternalParameter(int index, double internalVal) const
    {
        Q_UNUSED(index)
        return internalVal;
    }

    virtual double covarSolverToStoredScale(int parIndex, double solverVal) const
    {
        Q_UNUSED(parIndex);
        Q_UNUSED(solverVal);
        return 1.0;
    }

    int effectivePointCount() const;
    int effectiveFreeParameters() const;
    bool readAlignedColumnValues(const QString &colName, std::vector<double> &valsOut,
                                 bool failSilently = true) const;
    void applyWeightsToErrorVector(const std::vector<double> &weightsVec);
    bool hasActiveConstraints() const;
    void ensureConstraintCapacity(int index);
    void applyExplicitInitialGuesses();
    void addConfidenceAndPredictionBands(const std::vector<double> &solverPar);

    //! Output string added to the result log
    virtual QString logFitInfo(const std::vector<double> &par, int iterations, int status,
                               const QString &plotName);

    fit_function d_f = nullptr;
    fit_function_df d_df = nullptr;
    fit_function_fdf d_fdf = nullptr;
    fit_function_simplex d_fsimplex = nullptr;

    //! Number of fit parameters
    unsigned d_p;

    //! Initial guesses for the fit parameters
    gsl_vector *d_param_init = nullptr;

    /*! \brief Tells whether the fitter uses non-linear/simplex fitting
     * with an initial parameters set, that must be freed in the destructor.
     */
    bool is_non_linear = true;

    //! Standard deviations of Y input data.
    std::vector<double> d_y_errors;

    //! Names of the fit parameters
    QStringList d_param_names;

    //! Stores a list of short explanations for the significance of the fit parameters
    QStringList d_param_explain;

    //! Specifies weather the result curve is a FunctionCurve or a normal curve with the same x values as the fit data
    bool d_gen_function;

    //! Algorithm type
    Algorithm d_solver;

    //! The fit formula
    QString d_formula;

    //! Covariance matrix
    gsl_matrix *covar = nullptr;
    bool d_covar_scaled = false;

    //! Where standard errors of the input data are taken from.
    ErrorSource d_y_error_source;

    //! The name of the dataset containing Y standard errors (if applicable).
    QString d_y_error_dataset;

    //! Stores the result parameters
    std::vector<double> d_results;

    //! Stores standard deviations of the result parameters
    std::vector<double> d_result_errors;

    //! The sum of squares of the residuals from the best-fit line
    double chi_2;

    //! Specifies wheather the errors must be scaled with sqrt(chi_2/dof)
    bool d_scale_errors;

    //! Tracks whether initial parameter guesses have been explicitly set
    bool d_initial_guesses_set = false;
    bool d_all_guesses_set = false;
    QMap<int, double> d_explicit_init_vals;

    //! Parameter fixing and box-constraint storage
    std::vector<bool> d_param_fixed;
    std::vector<bool> d_param_bounded;
    std::vector<double> d_param_min;
    std::vector<double> d_param_max;

    //! OriginPro weighting method and linear equality constraint expression
    WeightingMethod d_weighting_method = WeightNone;
    bool d_explicit_weighting = false;
    bool d_in_bootstrap = false;
    QString d_weighting_col;
    std::vector<double> d_raw_weights;
    std::vector<double> d_raw_y_errors;
    QString d_weighting_note;
    QString d_linear_constraint_expr;

    //! Confidence and prediction band flags and confidence levels
    bool d_conf_band = false;
    bool d_pred_band = false;
    double d_conf_level = 0.95;
    double d_pred_level = 0.95;

    //! Optional custom R^2 / global DOF / global RSS overrides (e.g. apparent log-space fit, global fit, implicit ODR)
    bool d_has_custom_r2 = false;
    double d_custom_r2 = 0.0;
    bool d_has_custom_dof = false;
    int d_custom_n_points = 0;
    int d_custom_p_free = 0;
    bool d_has_custom_rss = false;
    double d_custom_rss = 0.0;

    //! Convergence bookkeeping of the last fit (set by fitGslMultifit / fitGslMultimin)
    ConvergenceState d_convergence = Converged;
    bool d_formula_error_shown = false;
    int d_last_iterations = 0;
    int d_points_needed = 0; // for TooFewPoints
    QStringList d_fit_notes;
    //! Parameters the data do not determine: no standard error, and the fit is not converged
    std::vector<bool> d_undetermined;
    QStringList d_undetermined_names;
    //! Relative accuracy of the derivatives, for undeterminedColumns()
    double d_jacobian_accuracy = 1e-14;
    void clearUndetermined();
    void markUndeterminedFlags(const std::vector<bool> &flags);
    void markUndetermined(int index, const QString &name);
    bool isUndetermined(int index) const;

    //! Straight-line regressions store the signed Pearson r of the (possibly log) x-y data here
    bool d_straight_line_fit = false;
    double d_line_pearson_r = 0.0;
    void setStraightLinePearson(const std::vector<double> &x, const std::vector<double> &y);

    //! Suppresses plotting curves onto d_graph during model comparison
    bool d_suppress_curve_output = false;

    //! Fitted Y values corresponding to d_x
    std::vector<double> d_y_fit;

    //! Lorentz fraction mu in [0, 1] for Pseudo-Voigt / Voigt profile (default 0.5)
    double d_voigt_mu = 0.5;

    //! Shape parameter m for Pearson VII profile (default 2.0)
    double d_pearson_m = 2.0;

    //! Asymmetry parameter alpha for BiGaussian / LogNormal / Asym2Sig / DoniachSunjic
    double d_asym_alpha = 1.5;

    //! Exponential tail parameter tau for EMG profile, in X units. Until one is given,
    //! MultiPeakFit takes half the typical width of the detected peaks.
    double d_tail_tau = 1.2;
    bool d_tail_tau_given = false;

    //! Optional worksheet source column names when fitting without a Graph (A-05)
    QString d_source_x_col;
    QString d_source_y_col;

    //! Set by compareModels(): a model that stops improving on a long record is given up as not
    //! converged instead of using up the iterations (100 s for 10000 points).
    bool d_stop_when_stalled = false;

    //! Script used to evaluate user-defined functions.
    std::unique_ptr<Script> d_script;
};

#endif
