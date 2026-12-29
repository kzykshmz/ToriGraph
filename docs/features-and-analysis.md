# Features and analysis

**English** | [日本語](features-and-analysis.ja.md)

The graphs ToriGraph can draw and the analyses it can do. Look here to find out whether something exists and where to start it. Settings are explained in the [cheat sheet](cheatsheet.md), Python arguments in the [Python API reference](../python/API.md).

[← Documentation](README.md) · [Settings cheat sheet](cheatsheet.md) · [Getting started](getting-started.md)

- [1. Graph types](#1-graph-types)
- [2. Tables and column formulas](#2-tables-and-column-formulas)
- [3. Fitting](#3-fitting)
- [4. Separating peaks](#4-separating-peaks)
- [5. Materials analysis](#5-materials-analysis)
- [6. Signal processing and curve maths](#6-signal-processing-and-curve-maths)
- [7. Statistics](#7-statistics)
- [8. Gadgets and digitizer](#8-gadgets-and-digitizer)
- [9. Sample data](#9-sample-data)

## 1. Graph types

Select columns and use the **2D Graphs** toolbar, or right-click a column header. In Python, put `app.` before the name.

| Graph | Python | Notes |
|---|---|---|
| Line, scatter, line + symbol, spline, area, steps, drop lines | `plot_xy` | a text column as X gives an axis with category names; [dates need one more step in Python](../python/API.md#what-tables-accept) |
| Bars (vertical, horizontal) | `plot_bars` | |
| Stacked bars, 100 % stacked bars | `plot_stacked_bars` | |
| Two Y axes | `plot_double_y` | an axis can take the colour of its curve |
| Curves shifted vertically (XRD, spectra) | `plot_waterfall` | |
| Box, violin | `plot_box`, `plot_violin` | choose what the whiskers mean; the raw points can be shown |
| Histogram, also with cumulative % | `plot_histogram`, `plot_histogram_cumulative` | a normal curve can be added |
| Pareto, normal Q-Q, pie | `plot_pareto`, `plot_qq`, `plot_pie` | |
| Ternary, polar, vectors | `plot_ternary`, `plot_polar`, `plot_vectors` | |
| Scatter coloured by Z | `plot_color_scatter` | |
| 2D histogram | `plot_density2d` | for scatter data with many points |
| Heat map, contours, grey scale | `plot_matrix` | drawn from a matrix |
| XRD pole figure | `plot_pole_figure` | |
| Graph of a formula | `plot_function`, `plot_3d_function` | |
| 3D surface, bars, scatter, trajectory, ribbon | `plot_3d_matrix`, `plot_3d_xyz` | |

You can add error bars, error bands, reference lines, shaded bands, text, arrows, images, a zoomed inset and axis breaks. See [sections 4 and 5 of the cheat sheet](cheatsheet.md#4-legend-and-annotations).

**3D graphs**: double-click the graph to open its settings.

- On the **Scale** page, a range that you type stays when the data change. Leave **From** and **To** empty to follow the data.
- The axis type **10^n (data are log10)** only numbers the axis with powers of ten. For a logarithmic axis, first calculate the logarithm in a column, for example with `log(col("Z"))`.

## 2. Tables and column formulas

Double-click the `F(x)=` row of a column header, or press `Ctrl+Q`, and type a formula.

| Write | Meaning |
|---|---|
| `col("Stress") * 2` | a column of the same table |
| `col("Data/Stress")` | a column of another table (Data) |
| `cell("Data/Stress", i)` | row i of another table |
| `log(x)`, `ln(x)` | base 10 and natural logarithm |

- If you move or rename a column that a formula uses, the formula is corrected.
- A formula can use the rows above in its own column. `if(i==1, col("A"), cell("Sum", i-1) + col("A"))` in the column `Sum` gives a running sum. Any other reference to itself shows "Circular reference" and leaves the values unchanged.
- You can put text such as `ND` in a numeric column. The column stays numeric and calculations skip that cell.
- **Convert to Matrix** turns empty cells and text into missing values, not into 0. A 3D surface has a hole there. Contour and heat maps fill a small gap with the mean of the neighbouring cells, and leave only the inside of a larger gap (3 × 3 cells or more) blank.
- A value you type or paste into a cell, or write from Python, replaces the formula of that cell. The other rows keep it.
- Fits, smoothing, interpolation and integration started from the menus are calculated again when the data changes, with the settings of the first time. Choose automatic, manual or off under **Analysis → Recalculation**. Fits and average curves made from Python are not; run them again.
- The worksheets a fit makes for residuals, peak integration and parameters are not recalculated. When the data have changed, their label shows `[Stale]`. Run the fit again.
- A fit in a project saved by 1.1.0 or earlier is recalculated without its weights and limits. Make it again once.

## 3. Fitting

Use **Analysis → Fitting**, or `Ctrl+Y` for the nonlinear curve fit. Weights and other settings are in [section 8 of the cheat sheet](cheatsheet.md#8-fitting).

| To do this | Python |
|---|---|
| Line, polynomial | `fit_linear`, `fit_polynomial` |
| A built-in function or your own formula | `fit_nonlinear` |
| Line with errors in both X and Y (York) | `fit_york` |
| Line that resists outliers, quantile regression | `fit_robust`, `fit_quantile` |
| Broken line (break points are found) | `fit_piecewise` |
| Several curves with shared parameters | `fit_global` |
| Circle, ellipse, any F(x, y) = 0 | `fit_implicit_odr` |
| Surface | `fit_surface_3d` |
| Multiple regression, binary logistic regression | `fit_mlr`, `fit_logistic` |
| Compare models (AICc, BIC, F-test) | `compare_models` |
| Test whether curves share parameters | `compare_datasets` |

- If the data do not determine a parameter, the result says "not converged" and the error of that parameter stays empty. Check the model and the initial values.
- With fewer points than parameters there is no fit, and a message says so.
- For curves shifted or normalised for display, fits and other analyses use the original data.
- Dialogs that take several curves at once leave out fit curves and plotted functions.
- If two curves share a Y column but have different X columns, dialogs list the second one with its X column, as in `Data_Y [X2]`, so that you can tell them apart.

### Built-in fit functions

| Group | Names |
|---|---|
| Peaks | `Gauss`, `GaussAmp`, `Lorentz`, `PseudoVoigt1`, `PseudoVoigt2`, `VoigtApprox`, `PearsonVII`, `BiGaussian`, `EMG`, `LogNormal`, `Asym2Sig`, `DoniachSunjic`, `Extreme`, `GramCharlier` |
| Exponential | `ExpDec1`, `ExpDec2`, `ExpDec3`, `ExpGrow1`, `ExpGrow2`, `ExpAssoc`, `BoxLucas1`, `Strexp (KWW)`, `Chapman` |
| Sigmoidal, growth | `Boltzmann`, `Logistic`, `DoseResp (Hill EC50)`, `Gompertz`, `Hill`, `Richards`, `MMF`, `WeibullGrowth` |
| Materials, physics | `Arrhenius`, `VTF (Vogel-Tammann-Fulcher)`, `Avrami (JMAK)`, `HallPetch`, `Hollomon`, `Ludwik`, `Voce`, `Swift`, `ParisLaw`, `Langmuir`, `Freundlich`, `MichaelisMenten`, `Planck` |
| Waves | `Sine`, `SineDamp`, `SineSq`, `GaussianEnvelopeCosine` |
| Power, logarithm, rational, polynomial | `Allometric1`, `Allometric2`, `Logarithm`, `Hyperbl`, `Rational0`, `Rational1`, `Parabola`, `Cubic`, `Poly4`, `Poly5` |

The fit dialog and `app.list_fit_models()` show the formulas and the parameter names.

## 4. Separating peaks

Use **Analysis → Peaks and Baseline**. In Python use `analyze_peaks`, or `batch_peaks` for many columns.

| Item | Choices |
|---|---|
| Peak shape | `Gauss` (default in Python), `GaussAmp`, `Lorentz`, `PseudoVoigt`, `Voigt`, `PearsonVII`, `BiGaussian`, `EMG`, `LogNormal`, `DoniachSunjic` |
| Baseline | `none`, `constant`, `linear` (default in Python), `als` (a smooth curve below the peaks, found for you), `anchors` (points set by hand). The `y0` of a peak in the results is the height of this baseline under the peak |
| Shape of `PseudoVoigt`, `Voigt`, `PearsonVII` | fitted in Python and in **Batch Peak Analysis** (one value for all peaks). In the Peak Analyzer you enter it (μ = 0.5, m = 2 at first), or tick the box that fits μ |
| Tail of `EMG` (and of `Asym2Sig` in the dialog) | not fitted; in X units (`tail_tau` in Python). "Auto" is half the typical peak width |
| Also | automatic peak finding, spin-orbit doublets for XPS, 2D peaks in a matrix (`m.analyze_2d_peaks()`) |

In spite of its name, `als` is not asymmetric least squares. It lowers each point step by step to the straight line between its neighbours and smooths the result (the SNIP method). Under a wide peak it cannot follow a curved background: a test with a peak of area 30 gave 41 on a background that bulges upwards and 28 on a hollow one. Compare with `anchors` when the area matters.

## 5. Materials analysis

Use **Analysis → Materials Analysis**.

| Analysis | What you get | Python |
|---|---|---|
| Tensile test | Young's modulus, 0.2 % proof stress, tensile strength, fracture point, true stress-strain | `analyze_tensile` |
| Work hardening | hardening rate (Kocks-Mecking), necking (Considère), Hollomon and Voce parameters | `analyze_work_hardening` |
| XRD | Kα2 removal, crystallite size (Scherrer), microstrain (Williamson-Hall), indexing, lattice parameter | `analyze_xrd` |
| Conversion of 2θ, d and q | | `bragg_convert` |
| Thermal desorption (TDS), DSC | Kissinger plot and activation energy | `analyze_kissinger` |
| Arrhenius plot | activation energy | `arrhenius` |
| Tauc plot | band gap | `tauc` |
| Electrochemical impedance | equivalent circuit values, Nyquist and Bode plots | `eis_fit` |
| VASP results | density of states, band structure, band gap | `plot_vasp_dos`, `plot_vasp_bands`, `plot_vasp_band_dos` |
| Weibull analysis, probability plot | Weibull modulus, estimate of the maximum defect size and so on | `weibull`, `probability_plot` |

- The Weibull analysis supports the correction of JIS R 1625 / ISO 20501. With three parameters the threshold always comes from the regression line, also when you choose maximum likelihood (`mle=True`).
- If a tensile curve contains unloading and reloading, those loops are left out of the tensile and work-hardening analysis. A warning tells you how many points were left out.
- Give the stress column a unit, or write it in the column name or the axis title, as in `Stress (ksi)`. It is needed to report Young's modulus in GPa. Without any unit MPa is assumed, usually without a warning; an unknown unit is treated as MPa, with a warning.

### Failed or censored

A specimen that did not break (a run-out, or a test you stopped) is *censored*. Say in a status column which specimens these are.

| Status column | Failed | Censored |
|---|---|---|
| Weibull, as it comes (`censor_coding=0`) | 1 | 0 |
| Weibull, with `censor_coding=1` | 0 | 1 |
| Survival curve (Kaplan-Meier) | 1 | 0 |
| Words, in both | `failed`, `event`, `dead` | `censored`, `suspended`, `right`, `alive` |

```python
S = [210, 250, 270, 300, 310, 330, 325, 345, 400, 410]
t = app.create_table({"S": S, "status": ["failed"] * 6 + ["censored"] * 4})
r = app.weibull(t, "S", censor_col="status", mle=True)
print(r["beta"], r["censored_count"])  # 4.11, 4
```

Check `censored_count`. If you write the same data as 0 = failed and 1 = censored and leave out `censor_coding=1`, the count is 6 and the modulus becomes 13.7 instead of 4.1. Words are safer, but only the English ones above are read. Both analyses leave out rows with an empty or unknown status, and tell you how many had an unknown word.

## 6. Signal processing and curve maths

Use **Analysis → Signal Processing** and **Analysis → Mathematics**.

| To do this | Python |
|---|---|
| Smooth (Savitzky-Golay, FFT, moving average, median, LOWESS and others) | `smooth` |
| Derivative with little noise | `savgol_derivative` |
| FFT, FFT filter, IIR filter | `fft`, `fft_filter`, `iir_filter` |
| Short-time Fourier transform, wavelets | `stft`, `wavelet_cwt`, `wavelet_denoise` |
| Power spectrum, coherence | `welch_psd`, `coherence` |
| Envelope, decimation, peak sharpening | `envelope`, `decimate`, `fsd` |
| Add, subtract, multiply, divide two curves | `curve_eval` |
| Mean with a band of the standard deviation (empty where there is only one curve) | `average_curves` |
| Normalise, subtract a line | `normalize_curve`, `subtract_line` |
| Integrate, differentiate, interpolate | `integrate_curve`, `differentiate_curve`, `interpolate_curve` |
| Intersections, reading values, area of a loop | `intersections`, `lookup_xy`, `polygon_area` |

Frequencies are given in 1/(unit of X): Hz when X is in seconds or has no unit, kHz for ms, 1/d for dates. The unit is read from the unit field of the column.

The cutoff of the IIR filter must lie between one millionth of the sampling rate and just below half of it. Values outside this range are refused.

## 7. Statistics

Use the **Statistics** menu.

| To do this | Python |
|---|---|
| Mean, standard deviation and so on | `tbl.stats()`, `tbl.row_stats()` |
| Normality, outliers | `normality`, `outlier` |
| ANOVA (one-way, two-way) with multiple comparisons | `anova_oneway`, `anova_twoway` |
| Nonparametric tests | `nonparametric` |
| Compare two methods | `bland_altman`, `passing_bablok` |
| Before-after plot of paired samples | `paired_plot` |
| Correlation, principal components, clustering | `correlation`, `pca`, `clustering` |
| Confidence ellipse, ROC curve, survival curve | `confidence_ellipse`, `roc`, `kaplan_meier` |

- **Statistics on Rows** in the menu uses the selected columns, or all numeric columns except X and errors. `tbl.row_stats()` always uses all numeric columns, X included.
- In a two-way ANOVA, a combination of factors without data changes how the main effects are calculated (Type II sums of squares). The heading of the result table then says "empty cells: Type II SS".
- An empty statistic with a note means that it is infinite: the values within each group do not vary.
- Mann-Whitney and Wilcoxon: the p value is always the normal approximation, corrected for ties and continuity. With fewer than about 10 values it can differ from the exact one, for example 0.044 instead of 0.039 for 9 pairs. Say "normal approximation" when you report it.
- Normality: `anderson_darling_a2` is A*², which is A² × (1 + 0.75/n + 2.25/n²). It has no p value below 8 values. `ks_p` is the Lilliefors p value, for a mean and standard deviation taken from the data. It needs 5 values.
- Above 5000 values, the p value of the Shapiro-Wilk test is approximate, and normality is decided by the Anderson-Darling test.
- With only one group, the survival curve has nothing to compare and `log_rank_p` is `None`.
- Passing-Bablok regression takes at most 10,000 rows, because it uses every pair of points; use a part of the rows if you have more.

## 8. Gadgets and digitizer

Choose one from the **Gadgets** menu and a box appears on the graph. Move the box and the result changes at once.

- Available: region statistics, quick fit, quick peaks, integration, derivative, interpolation, FFT, intersections, rise time, 2D integration and others
- Cursors: a vertical cursor that reads the same X in all layers, and a delta cursor for the difference between two points. On a date axis they show the date, and the difference in days (`d`)
- To finish: **Clear Active Gadget / ROI**

**Tools → Digitizer (Extract Data from Image)...** reads numbers from an image of a graph. Mark four points on the axes (or three, or two), and it follows the colour of the curve.

## 9. Sample data

Open them from the Learning Center (`F11`) or with `app.load_sample_dataset("tensile_alznmg")` in Python. There are tensile, fatigue, creep, hardness, TDS, XRD, diffusion, CT strain map and strength (Weibull) data. `app.list_sample_datasets()` shows the list.
