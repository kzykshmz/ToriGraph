# ToriGraph Features & Analysis Reference (v1.1.0)

**English** | [日本語](features-and-analysis.ja.md)

[Documentation Hub](README.md) · [CLI & Automation](cli-and-automation.md) · [Architecture](architecture.md) · [English README](../README.md) · [日本語 README](../README.ja.md)

This reference catalogs the plotting, `1.0.0+` journal styling defaults, `1.1.0` UX enhancements, export formats, curve fitting, peak deconvolution, materials science workbench, signal processing, statistics, worksheet formulas, and per-link dynamic recalculation capabilities of **ToriGraph 1.1.0 (`GUI 1.0.0`)** (2026-12-25).

---

## v1.1.0 UX Enhancements
- **1-Click Direct Graph Editing**: Hovering graph elements highlights them in `#2563EB` with a pointing-hand cursor. One click opens compact popovers for all **4 borders** (scale range, tick step, line width, inward ticks, Log10), **tick numbers** (font, size with 4-axis sync, B/I, color), **axis and plot titles**, **legend rows** (including line + symbol style), and **text annotations** (`x₂`, `x²`, Greek `αβγ`, and typography).
- **Auto-Expanding Object Manager + Live Property Inspector (`290 px`)**: Automatically expands on the right during graph editing for immediate object selection and live property updates.
- **Non-Overlapping `Table | Graph` Side-by-Side Tiling**: Automatically arranges the worksheet and new graph side by side without overlap when plotting from a worksheet, and can also be triggered from the **Window** menu or the **Standard** toolbar split-view button.
- **Non-Wrapping Long Japanese Axis Titles**: Preserves long Japanese axis titles cleanly on a single line without unintended line wrapping.

---

## 1. Plotting & Visualization

### Core 2D Plot Types
- **XY Curves**: Line, Scatter, Line + Symbol (`line_symbol`), Spline, Area, Vertical Bars, Horizontal Bars, Vertical Steps, Horizontal Steps, and Drop Lines / Stem (`drop_lines`).
- **Additive Drop Lines (`DropLineFlags`)**: Enable vertical or horizontal-step drop lines directly in **Plot Details** without overwriting the primary curve style (e.g., keeping `Line + Symbol` intact); persisted in `.sciprj`.
- **Category, Labels & Error Bars**: Automatic discrete category tick labeling when the X column is `Text`, dedicated curve data labels (selecting designated label columns, font, bold, position, and X/Y offsets that stay bound across curve deletion), and X/Y error bars (`plot.add_error_bars` or `y_err_cols`). **Plot Setup** pre-checks `Y` columns only (excluding `yErr`/`xErr`/`None`), and the error bar dialog auto-selects designated error columns cleanly.
- **2D Vector & Pie Charts**: Vector fields in endpoint (`xyxy`) or angle/magnitude (`xyam`) mode (`plot.vectors`), and 2D Pie charts (`plot.pie`).
- **Analytical Function Curves**: Normal $y = f(x)$, parametric $[x(t), y(t)]$, and polar $r(\theta)$ curves (`plot.function`).
- **Stacked Bars (`StackPercent100` & Standard)**: Vertical or horizontal stacked bar charts, including 0–100% normalized stacks (`plot.stacked_bars`). Since `1.0.0+`, `<ToriStackedBars mode="..."/>` persists across `.sciprj` save/reload and graph duplication, and error bars/data labels anchor accurately to stacked bar tops.
- **Zoom Insets (`<ToriInset>`)**: Add magnified zoom inset layers (`addInsetLayer` / `graph.add_inset`). On double-Y plots, inset ROI mapping binds to the matching axis (`yLeft` or `yRight`), persists across save/reload, and automatically places insets avoiding the source legend and data.
- **Image Annotations (`ImageMarker`)**: Paste `QImage` bitmaps directly onto a graph via `Ctrl+V` with Base64 XML persistence inside `.sciprj`.

### Extended 2D, Statistical & Crystallographic Plots
- **Double-Y (`plot.double_y`)**: Dual left/right Y axes with optional axis-to-curve color synchronization (`graph.sync_axis_color`) and clean shared-title prefix trimming at delimiter boundaries.
- **Waterfall / Y-Offset (`plot.waterfall` / `graph.set_stack_offsets`)**: Stacked XRD/spectroscopy waterfall plots with percentage X/Y offsets (`x_offset_pct`, `y_offset_pct`), optional per-curve 0–1 normalization, and top-to-bottom legend order.
- **Box-and-Whisker (`plot.box`)**: Standard and notched box plots with 7 whisker modes (`1.5iqr`, `sd`, `se`, `minmax`, `p5_95`, `p10_90`, `p1_99`) and optional raw jittered points.
- **Violin + Jitter (`plot.violin`)**: Kernel-density distribution violins with optional overlaid data points.
- **Pareto Chart (`plot.pareto`)**: Sorted descending category bars paired with a cumulative percentage curve on the right Y axis.
- **Normal Q-Q Plot (`plot.qq`)**: Quantile-quantile probability diagnostics against the Normal distribution.
- **Ternary Composition Plot (`plot.ternary`)**: 3-component $(A + B + C)$ simplex diagrams.
- **Polar Coordinate Plot (`plot.polar`)**: $(\theta, r)$ plots in degrees or radians with circular radial and angular grids.
- **Color-Mapped Scatter (`plot.color_scatter`)**: Scatter plot coloring markers by a Z column (plus optional 4th size column) with a right-axis colorbar.
- **Histogram & Cumulative Histogram (`plot.histogram`, `plot.histogram_cumulative`)**: Frequency histograms with configurable bin count/width, stacked panels, Normal PDF overlay, and right-axis cumulative percentage (0–100%).
- **Error Bands (`graph.add_error_band`)**: Translucent shaded $\pm\text{error}$ bands around curves (supports asymmetric `err` / `err_minus` columns and `.sciprj` persistence).
- **2D Density / 2D Histogram (`plot.density2d`)**: Fast grid binning of $(X, Y)$ point clouds (100,000+ points) into a count matrix displayed as a linear or log-scale heatmap with colorbar.
- **Lognormal & Gumbel Probability Plots (`stats.probability_plot`)**: Rank plotting positions (`median`, `mean`, `hazen`, `blom`) with least-squares line and optional extreme-value return-period estimation.
- **XRD Pole Figures (`plot.pole_figure`)**: Equal-area (`schmidt`) and equal-angle (`wulff`) projections from $(\alpha, \beta, I)$ columns or an $\alpha \times \beta$ matrix, with Multiple of Random Distribution (`mrd`) normalization, contours, and colorbar.
- **2D Matrix Visualizations (`plot.matrix`)**: Colormap heatmaps, contour maps, grayscale maps, and raw image plots. Double-clicking a spectrogram opens **Plot Details** directly on the **Colors / Contour** tab.

### 3D Plots (`QwtPlot3D`)
- **3D Matrix Plots (`plot.3d_matrix`)**: `surface`, `wireframe`, `hidden_line`, `bars`, and `scatter` modes.
- **3D XYZ Table Plots (`plot.3d_xyz`)**: `scatter`, `trajectory`, `bars`, and `ribbon` plots from 3 table columns.
- **3D Analytical Functions (`plot.3d_function`)**: Parametric surface $z = f(x, y)$ with automatic or explicit $Z$ clipping bounds.

---

## 2. Journal `1.0.0+` Defaults, Style Presets, Palettes & Colormaps

### `1.0.0+` Journal Defaults
- **1 px Square / Box Frame**: New 2D graphs use a 4-sided 1 px box frame (`axesLineWidth = 1`, `drawBackbones = true`, `allAxesOn = true`).
- **4 px / 2 px Inward Ticks**: Major ticks default to **4 px** inward (`ScaleDraw::In`) and minor ticks to **2 px** inward.
- **Transparent Layer & Canvas Backgrounds**: New 2D plot layers and canvases default to transparent white (`QColor(255, 255, 255, 0)`) so the page background shows through and exported EMF/PNG figures composite cleanly over colored slide templates. Zoomed **inset** layers retain an opaque white canvas so underlying curves do not bleed through.
- **Non-Bold Arial Typography**: Non-bold **Arial** is the default across axis titles, tick labels, legends, plot titles, and annotations (`QFont::PreferNoHinting` for crisp export).
- **Snug Graph Windows & Data in Front**: New graph subwindows open sized snugly to their physical page aspect ratio (`preferredSubWindowSizeForPage`), and `Graph::setDataInFront(true)` draws curves and symbols in front of axis frames and ticks.
- **Frame-Based Plot Details**: Layout geometry in `PlotDialog` uses compact, frame-based positioning matching `MultiLayer` physical page coordinates, preserving physical `mm` MDI geometry on Cancel and OK → Undo.

### Built-In Style Presets (`MultiLayer::defaultBuiltInStylePresets()`)
| Preset ID | Display Name | Page Size | Target DPI | Axis Title / Tick / Legend (pt) | Notes |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `isij_85mm` | ISIJ 1-Column (85×85 mm, 600 DPI) | 85.0 × 85.0 mm | 600 | 11.0 / 10.0 / 9.0 | ISIJ slash unit formatting (`Quantity / unit`), 1 px frame, 4/2 px inward ticks |
| `lab_slide_83mm` | Lab Slide (18 pt on slide, 83.3 mm, paste at 140%) | 83.3 × 83.3 mm | 600 | 12.9 / 12.9 / 11.5 | Auto-placed at **140%** (11.7 cm square) in `to_pptx()` / **Send to PowerPoint (.pptx)…** → **18 pt** on slide |
| `slide_28pt` | Large Slide (28 pt, 185 mm) | 185.0 × 185.0 mm | 300 | 28.0 / 28.0 / 24.0 | Legacy 185 mm full-size slide layout |
| `journal_2col_175mm` | Journal 2-Column (175×85 mm, 600 DPI) | 175.0 × 85.0 mm | 600 | 11.0 / 10.0 / 9.0 | Double-column width with ISIJ slash unit formatting |

### Curve Palettes (11 Built-In + Custom)
From `Graph::builtInPaletteNames()` (default: **`ToriGraph Standard`**):
1. `ToriGraph Standard` *(default: black, vermilion, blue, ...)*
2. `Origin Classic`
3. `Matplotlib (tab10)`
4. `Viridis`
5. `Plasma`
6. `Inferno`
7. `CoolWarm`
8. `Nature (NPG)`
9. `Science (AAAS)`
10. `Okabe-Ito (Colorblind Safe)`
11. `Monochrome / Grayscale`

Custom palettes are stored under `CustomColorPalettes` in settings (or `TORIGRAPH_SETTINGS_INI` in isolated runs). Multi-curve publication series schemes (`graph.apply_series_scheme`) add `okabe_ito`, `bw_hollow_filled`, `blue_red_hollow`, `muted_categorical`, `cool_to_warm`, `viridis`, and `origin_classic`, with symbol shape cycling and paired filled/hollow styles.

### Spectrogram & Color-Scatter Colormaps (10 Built-In + Custom)
1. `Default` (`PresetLegacyDefault`)
2. `Viridis`
3. `Magma`
4. `Inferno`
5. `Plasma`
6. `Cividis`
7. `Cool-Warm` (`PresetCoolWarm`)
8. `Blue-White-Red` (`PresetBlueWhiteRed`)
9. `Jet`
10. `GrayScale` (`PresetGrayScale`)

Supports `Reverse Colormap`, `Log Color Scale`, discrete `Cell Blocks (No Smoothing)`, custom Z range, contour levels, and colorbar title/width customization.

### Frame Presets (4 Built-In)
1. `box_inward` / `box` (`Graph::FrameBoxInwardTicks`): 4-sided 1 px box with 4/2 px inward ticks
2. `box_plain` (`Graph::FrameBoxPlainOpposite`): 4-sided box with plain top/right walls
3. `open_l` / `top_right_off` (`Graph::FrameOpenL`): Open L-axes (bottom + left only)
4. `zero_crossed` (`Graph::FrameZeroCrossed`): Zero-crossed axes

---

## 3. Export Formats

| Format | Scope | Notes |
| :--- | :--- | :--- |
| **PNG** | 2D / 3D | Configurable DPI and transparent background option (`graph.export`) |
| **TIFF** | 2D / 3D | Lossless LZW compression at configurable DPI |
| **PDF** | 2D / 3D | Vector PDF output |
| **SVG** | 2D | Vector SVG scaled in physical millimeters (`mm`) |
| **EMF** | 2D / 3D (Windows) | 2D exports native Windows GDI/GDI+ vector Enhanced Metafile (`EmfPaintDevice`); 3D (`Graph3D.cpp`) renders a high-DPI OpenGL image wrapped inside EMF (`SciDAVisEmf::renderFromImage`) |
| **`.pptx`** | 2D / 3D | Zero-COM OpenXML presentation embedding editable `ToriGraph.Graph.1` OLE2 CFB objects + vector EMF previews (128 MB per-stream / 256 MB CFB guards) |

> [!WARNING]
> **EPS / PostScript Export Unsupported in Qt 5**: Qt 5 removed `QPrinter::PostScriptFormat`. Calling `graph.export` or saving with an `.eps` or `.ps` extension on Qt 5 builds automatically falls back to exporting a `.pdf` file and returns a warning.

---

## 4. Curve Fitting & Multi-Peak Analysis

### Regression & Specialized Fitting Tools
- **Linear Fit (`analysis.fit_linear`)**: Weighted/unweighted regression returning slope, intercept, standard errors, $R^2$, Pearson $r$, and ANOVA $p$-value. Fit summary callouts automatically avoid overlapping curve data points and keep opaque (`alpha=255`) backgrounds across save/reload.
- **Polynomial Fit (`analysis.fit_polynomial`)**: $N$-th order polynomial regression.
- **Exponential & Sigmoidal Fitters**: Single/multi-phase decay/growth/association and Boltzmann/Logistic/Hill curves.
- **York Regression (`analysis.fit_york`)**: Bivariate errors-in-variables linear fit accounting for both $\sigma_X$ and $\sigma_Y$.
- **Implicit / Orthogonal Distance Regression (`analysis.fit_implicit_odr`)**: Geometric fitting for `circle`, `ellipse`, `superellipse`, or custom $F(x,y)=0$.
- **Global Multi-Curve Fit (`analysis.fit_global`)**: Simultaneous nonlinear fit across multiple curves sharing `shared_params` (e.g., shared activation energy $E_a$).
- **Piecewise Linear Breakpoint Fit (`analysis.fit_piecewise`)**: Continuous multi-segment linear regression with automatic breakpoint optimization.
- **Robust Regression (`analysis.fit_robust`)**: Outlier-resistant linear fitting via `huber`, `bisquare` (Tukey), or `theil_sen`.
- **Quantile Regression (`analysis.fit_quantile`)**: Conditional quantile $\tau \in (0, 1)$ regression.
- **Multiple Linear Regression (`analysis.fit_mlr`)**: Multi-predictor regression with Variance Inflation Factor (VIF) multicollinearity diagnostics.
- **Binary Logistic Regression (`analysis.fit_logistic`)**: Fits $P(Y=1|X)$ returning odds ratios, AUC, and $p$-values.
- **Model & Dataset Comparison (`analysis.compare_models`, `analysis.compare_datasets`)**: Ranks candidate models by AICc, BIC, and $F$-test, or tests parameter invariance across datasets via nested global $F$-tests.
- **3D Surface Fitting (`analysis.fit_surface_3d`)**: 8 models (`GraphStatsAndSurfaceFit::SurfaceModel`): `Plane2D`, `Poly2DQuadratic`, `Gauss2D`, `Lorentz2D`, `PseudoVoigt2D`, `Exponential2D`, `Chebyshev2D`, `Custom2D` (operating on Matrix or XYZ Table data).

### Built-In Nonlinear Fit Models (58 Models across 6 Categories)
Exact model names from `libscidavis/src/NonLinearFit.cpp`:

1. **Peak Functions (14)**:
   `Gauss`, `GaussAmp`, `Lorentz`, `PseudoVoigt1`, `PseudoVoigt2`, `VoigtApprox`, `PearsonVII`, `BiGaussian`, `EMG`, `LogNormal`, `Asym2Sig`, `DoniachSunjic`, `Extreme`, `GramCharlier`
2. **Exponential (9)**:
   `ExpDec1`, `ExpDec2`, `ExpDec3`, `ExpGrow1`, `ExpGrow2`, `ExpAssoc`, `BoxLucas1`, `Strexp (KWW)`, `Chapman`
3. **Sigmoidal / Growth (8)**:
   `Boltzmann`, `Logistic`, `DoseResp (Hill EC50)`, `Gompertz`, `Hill`, `Richards`, `MMF`, `WeibullGrowth`
4. **Materials / Metallurgy / Physics (13)**:
   `Arrhenius`, `VTF (Vogel-Tammann-Fulcher)`, `Avrami (JMAK)`, `HallPetch`, `Hollomon`, `Ludwik`, `Voce`, `Swift`, `ParisLaw`, `Langmuir`, `Freundlich`, `MichaelisMenten`, `Planck`
5. **Waveform / Periodic (4)**:
   `Sine`, `SineDamp`, `SineSq`, `GaussianEnvelopeCosine`
6. **Power / Logarithmic / Rational / Polynomial (10)**:
   `Allometric1`, `Allometric2`, `Logarithm`, `Hyperbl`, `Rational0`, `Rational1`, `Parabola`, `Cubic`, `Poly4`, `Poly5`

*(Normalized key aliases accepted by `normalizeModelKey`: `ExpDecay1` → `ExpDec1`, `ExpDecay2` → `ExpDec2`, `ExpDecay3` → `ExpDec3`, `ExpGrowth` → `ExpGrow1`, `PseudoVoigt` → `PseudoVoigt1`.)*

### GSL Fit Plugins (5 Compiled Plugins in `fitPlugins/`)
- `exp_saturation`
- `explin`
- `fitRational0`
- `fitRational1`
- `planck_wavelength`

### MultiPeakFit & Batch Peak Analysis
- **11 Peak Profiles (`MultiPeakFit::PeakProfile`)**: `Gauss`, `Lorentz`, `GaussAmp`, `PseudoVoigt`, `PearsonVII`, `Voigt`, `BiGaussian`, `EMG`, `LogNormal`, `Asym2Sig`, `DoniachSunjic` (supports per-peak mixed profiles).
- **5 Baseline Modes (`MultiPeakFit::BaselineMode`)**: `BaselineConstant`, `BaselineZero`, `BaselineLinear`, `BaselineALS` (Asymmetric Least Squares), and `BaselineAnchors` (user-placed anchor cubic spline).
- **Spin-Orbit Doublet Constraints**: Link secondary peaks to primary peaks with fixed area ratio, center splitting $\Delta x$, and optional shared FWHM (for XPS/spectroscopy).
- **Auto-Detection, Batch & 2D Peaks**: Automatic prominence-based peak detection (`autoDetectPeaks`), **Batch Peak Analysis (All Curves)** (`analysis.batch_peaks`), and **2D Matrix Peak Analysis** (`matrix.analyze_2d_peaks` fitting 2D Gaussians to matrix maxima).

---

## 5. Materials Science & Spectroscopy Workbench

- **Tensile Test Analyzer (`curvemath.offset_yield`)**: Computes Young's modulus $E$, elastic $R^2$, 0.2% offset proof stress ($\sigma_{0.2}$), UTS, uniform/fracture elongation, automatic toe-region compensation (`toeStrainX0`), dashed offset construction lines, and optional true stress-strain conversion tables.
- **Work-Hardening & Necking (`curvemath.kocks_mecking`)**: Kocks-Mecking work-hardening rate $\theta = d\sigma_t / d\varepsilon_t$, Considère necking criterion ($\theta = \sigma_t$), Hollomon ($K, n$), and Voce saturation stress ($\sigma_s, \sigma_0, \varepsilon_c$).
- **Powder XRD & Crystallography (`curvemath.xrd_analyze`, `curvemath.bragg_convert`, `plot.pole_figure`)**: Rachinger $K\alpha_2$ stripping, Scherrer crystallite size, Williamson-Hall microstrain separation, $(hkl)$ indexing for `fcc`, `bcc`, `sc`, and `hcp` systems, lattice parameter estimation, linked top $d$-spacing axis, coordinate conversion ($2\theta \leftrightarrow d \leftrightarrow q$), and Schmidt/Wulff pole figures.
- **Thermal Desorption & Kinetics (`curvemath.kissinger`, `curvemath.arrhenius`)**: Kissinger DSC/TDS analysis ($\ln(\beta/T_p^2)$ vs. $1000/T_p$ with linked top °C axis and $E_a$ in kJ/mol and eV) and Arrhenius plots ($\ln k$ vs. $1000/T$).
- **Optical & Electrochemical (`curvemath.tauc`, `curvemath.eis_fit`)**: Direct/indirect Tauc optical bandgap ($E_g$ in eV) and Electrochemical Impedance Spectroscopy (Nyquist & Bode equivalent circuit fitting for `Randles` and `Randles_CPE`).
- **VASP Electronic Structure (`curvemath.vasp_dos`, `curvemath.vasp_bands`, `curvemath.vasp_band_dos`)**: Direct `DOSCAR` / `EIGENVAL` or worksheet plotting of spin-resolved DOS, band structures with high-symmetry $k$-point labels ($\Gamma$ formatting, $E - E_F$, bandgap, $d$-band center), and coupled Band + DOS two-panel figures.

### Built-In Sample Datasets (20 Curated Entries in `CurveMathTools::listSampleDatasets()`)
1. **Metallurgy / Mechanical (13)**:
   - `tensile_alznmg` — AA7075-T6 Tensile Stress-Strain Curve
   - `tensile_temper_compare` — Al-Zn-Mg Alloy Tensile Comparison by Temper (T4 / T6 / T73)
   - `tensile_hydrogen_embrittlement` — Hydrogen Embrittlement Tensile Curves (Uncharged vs. H-Charged)
   - `fatigue_sn_curve` — Fatigue S-N Curves: SCM435 Steel vs. AA7075-T6 (Wöhler Diagram)
   - `fatigue_crack_growth_paris` — Fatigue Crack Growth Rate da/dN vs. $\Delta K$ (Paris Law: Air vs. H-Charged)
   - `hall_petch_grain_size` — Hall-Petch Grain Size Strengthening (Ferritic Steel & Al-Mg Alloy)
   - `creep_curve_9cr1mo` — High-Temperature Creep Curves of 9Cr-1Mo Steel (600 °C, 3 Stress Levels)
   - `charpy_dbtt_curve` — Charpy Impact Toughness Transition Curve (DBTT of Ferritic Steel)
   - `vickers_age_hardening` — Isothermal Age-Hardening Curves of Al-Zn-Mg Alloy (Vickers HV, 120 vs. 160 °C)
   - `nanoindentation_load_depth` — Nanoindentation Load-Depth Curves (Oliver-Pharr: Pure Al vs. AA7075-T6)
   - `cyclic_hysteresis_bauschinger` — Low-Cycle Fatigue Hysteresis Loops of SUS316L (Cycle 1 vs. Stabilized N=50)
   - `fracture_toughness_jr_curve` — Fracture Toughness J-R Resistance Curve (ASTM E1820 with Blunting Lines)
   - `strain_rate_flow_stress` — Strain-Rate Dependent Flow Stress of Ti-6Al-4V ($10^{-3}$ to $10^3\text{ s}^{-1}$)
2. **Other Materials Science (5)**:
   - `tds_hydrogen_3rates` — Hydrogen TDS Spectra at 3 Heating Rates (100, 200, 400 °C/h)
   - `xrd_aged_alloy` — Peak-Aged Al-Zn-Mg Alloy XRD Pattern (Cu $K\alpha_1$)
   - `arrhenius_diffusion` — Hydrogen Interstitial Diffusivity in $\alpha$-Fe
   - `ct_local_strain_map` — 3D-XRD / Synchrotron CT Crack-Tip Local Strain Map (128×128 Matrix)
   - `weibull_ceramics` — Sintered $\text{Si}_3\text{N}_4$ 4-Point Flexural Strength (JIS R 1625)
3. **Multi-Window Sample Project Packs (2)**:
   - `project_metal_mechanics_suite` — Metal Mechanical Properties Evaluation Suite (5 datasets + analyses)
   - `project_alznmg_he_research` — Al-Zn-Mg Age-Hardening & Hydrogen Embrittlement Study (5 datasets + Kissinger)

*(Plus `intro_simple_xy`, an introductory 2-series XY dataset generator available via `load_sample_dataset`.)*

---

## 6. Signal Processing, Curve Math & Statistics

### Signal Processing (`AdvancedSignalProc`, `signal.*`)
- **Smoothing & Derivatives**: Savitzky-Golay, FFT, moving average, median, LOWESS, Whittaker, Gaussian smoothing; regularized Savitzky-Golay 1st/2nd/3rd derivatives.
- **Spectral & Time-Frequency**: 1D/2D FFT and IFFT, FFT frequency filters (`lowpass`, `highpass`, `bandpass`, `bandblock`), STFT spectrograms, Welch overlapped PSD, magnitude-squared cross-coherence.
- **Digital IIR Filters**: Butterworth, Chebyshev Type I, and Bessel filters with zero-phase forward-backward (`filtfilt`) execution (`lowpass`, `highpass`, `bandpass`, `bandstop`).
- **Envelopes, Wavelets, Decimation & FSD**: Hilbert analytic and peak envelopes, Morlet/Ricker CWT scalograms, Haar/Daubechies4 DWT VisuShrink denoising, FIR anti-aliased decimation, Fourier Self-Deconvolution (FSD) for overlapping IR/Raman bands, and 2D matrix filters (`gaussian`, `median`, `laplacian`, `sobel`, `planar_tilt`).

### Curve Math (`CurveMathTools`, `curvemath.*`)
- Binary curve arithmetic (`+`, `-`, `*`, `/`) on interpolated grids, multi-curve averaging with $\pm$SD shaded band, 7 normalization modes (`DivideByMax`, `Range0To1`, `RangeMinus1To1`, `ZScore`, `UnitArea`, `SumTo100`, `DivideByRefX`), numerical integration (`linear`, `cubic`, `akima`), central-difference differentiation, interpolation (`linear`, `spline`, `akima`), straight-line baseline subtraction, curve intersections, $X/Y$ root lookup, Shoelace polygon area & arc length, and `fill_between` shading.

### Statistics (`GraphStatsAndSurfaceFit`, `stats.*`)
- **Descriptive & Diagnostics**: Column/row descriptive stats (`n`, `mean`, `sd`, `se`, `min`, `q1`, `median`, `q3`, `iqr`, `max`, `sum`), Normality tests (Shapiro-Wilk, Anderson-Darling, Kolmogorov-Smirnov), Outlier detection (Grubbs, GESD, Dixon Q with optional row masking).
- **Hypothesis Testing & Agreement**: One-way ANOVA (Tukey HSD, Holm, Games-Howell, Dunnett + significance brackets), Two-way ANOVA with interaction plot, Nonparametric tests (Mann-Whitney U, Wilcoxon signed-rank, Kruskal-Wallis + Dunn, Friedman), Gardner-Altman paired plot, Bland-Altman agreement, Passing-Bablok & Deming regression.
- **Reliability, Survival & Multivariate**: 2- and 3-parameter Weibull analysis (Median Rank Regression and right-censored MLE with **JIS R 1625 / ISO 20501** bias correction factor $B_n$), Lognormal/Gumbel probability plots, Kaplan-Meier survival + log-rank test, ROC/AUC + Youden threshold, PCA + biplot, Pearson/Spearman correlation matrix & heatmap, K-Means & Hierarchical clustering (`ward`, `complete`, `average`), and bivariate covariance confidence/prediction ellipses.

---

## 7. Worksheets, Formulas, Per-Link Recalculation & Gadgets

### Worksheet Enhancements (`v1.0.0+`)
- **Default `A, B, C` Columns & Unified Lookup**: New tables default to `A, B, C` short names; CSV/XLSX headers populate **Long Name** and **Units**; `Table::column` resolves names in deterministic order (exact short name → positional index/letter → case-insensitive match).
- **Cross-Table Formulas (`F(x)=`)**: Reference columns across tables using `col("SrcTbl/B")`, `col("SrcTbl/2")`, `tablecol("SrcTbl", "B")`, `tablecol("SrcTbl", 2)`, or `cell("SrcTbl/B", i)`. Inserting, removing, or moving columns in the referenced table automatically rewrites dependent cross-table formulas (restored on Undo, or marked `__deleted_col_...` if removed).
- **Numeric-Column Mixed Text**: Individual non-numeric cells (such as `"BelowDL"`, `"ND"`, or `"<0.01"`) can be typed or pasted into a `Numeric` column without converting the entire column to `Text`. Mixed text cells are stored via `_tg_mixed_texts` and travel cleanly across row insert/delete, `sortColumns`, Undo/Redo, `Table::copy`, and `.sciprj` save/reload.
- **Numeric Formatting Modes**: Distinct **Default**, **Decimal Places**, **Significant Digits**, **Engineering**, and **Thousands separator** formats (`Double2StringFilter`).
- **One-Time `log()` Migration (`FormulaLogBase=10`)**: On first launch in `v1.0.0+`, legacy `UserFunctions` entries in `QSettings` migrate bare natural-log `log(` calls to `ln(` while setting `FormulaLogBase=10`, preserving modern base-10 `log(x)` expressions going forward.

### Per-Link Dynamic Recalculation (`RecalcManager`)
`RecalcManager` tracks input-to-output dependencies on a **per-link** basis (`Auto`, `Manual`, or `Disabled` independently per analysis link)—so adding a `Manual` link never overrides an existing `Auto` link. Supports both **graph-linked** and **worksheet-only** analysis links (persisted inside `.sciprj`), status-bar indicator & lock badges, and deduplicated `[Stale - <op>]` window labels for static outputs when source data changes.

Supported linked operations (`RecalcManager::OpType`, **14 operations**):
1. `OpLinearFit`
2. `OpPolyFit`
3. `OpNonLinearBuiltIn`
4. `OpMultiPeakFit`
5. `OpSmooth`
6. `OpNormalize`
7. `OpDifferentiate`
8. `OpRobustFit`
9. `OpPiecewiseFit`
10. `OpIIRFilter`
11. `OpSavGolDeriv`
12. `OpWaveletDenoise`
13. `OpInterpolate`
14. `OpIntegrate`

Also includes `repeatForAllCurves` to propagate an analysis across all curves on a graph layer.

### 14 ROI Gadget Modes (`RoiGadgetTool::GadgetMode`)
1. `RegionStats` — Live ROI descriptive statistics
2. `QuickFit` — Live ROI fitting (`Linear`, `Poly2`, `Gauss`, `Lorentz`, `ExpDec1`, `Boltzmann`)
3. `QuickPeaks` — Live ROI peak integration & centroid
4. `QuickSigmoidal` — Live sigmoidal transition fitting
5. `Integrate` — Live area integration (`BaseYZero`, `BaseEndpointsLine`, `BaseRoiMin`)
6. `Interpolate` — Live ROI curve interpolation
7. `FFT` — Live ROI spectral preview
8. `RiseTime` — Step/pulse 10%–90% rise-time measurement
9. `Cluster` — ROI point clustering / masking
10. `MaskRegion` — Interactive rectangular point masking
11. `UnmaskRegion` — Interactive rectangular point unmasking
12. `Differentiate` — Live ROI derivative
13. `Intersect` — Live curve intersection readout
14. `Integrate2D` — 2D matrix/spectrogram ROI volume integration

### Cursors & Graph Image Digitizer
- **3 Interactive Cursors**: `VerticalCursorTool` (cross-layer synchronized X readout), `DeltaCursorTool` (dual-crosshair C1–C2 `dx`, `dy`, slope, ratio, area, RMS), and `ImageProfileGadgetTool` (line profile across matrix/spectrogram heatmaps).
- **Graph Image Digitizer (`GraphDigitizer`, `digitizer.extract`)**: Calibrate raster plots (4 axis points, 3 L-axis points `[Origin, X2, Y2]`, or 2 diagonal corners) and extract digitized $(X, Y)$ curves via color auto-tracing or manual picking.
