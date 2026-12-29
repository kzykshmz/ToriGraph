# Changelog — ToriGraph

All notable changes to **ToriGraph** (a derivative of SciDAVis) are documented below.
The historical upstream SciDAVis changelog is preserved at the bottom of this file.

---

## v1.1.1 (2026-12-30)

### English

Corrections of 1.1.0. Each line names what was affected.

**If you use ToriGraph for published work, check these first:**

- **Fit curves after Undo or reopening**: drawn beside the data → [Fits and peaks](#fits-and-peaks)
- **Fits recalculated after a change in the data**, statistical weighting, peak areas and shapes, peaks found with a given number, analyses of shifted or normalised curves → [Fits and peaks](#fits-and-peaks)
- **Your own fit formulas** with `<` or `>`, or in `fit_implicit_odr`; **`curve_eval("add", ...)`** in Python → [Fits and peaks](#fits-and-peaks), [Signals](#signals-curves-and-column-formulas)
- **Analyses of numbers stored as text** from Python; **curves and fits of a part of the rows** when rows were inserted or removed later → [Fits and peaks](#fits-and-peaks)
- **Kissinger and Arrhenius analyses**; **anything done with two separate blocks of rows** selected with `Ctrl` → [Fits and peaks](#fits-and-peaks)
- **Weibull, Kaplan-Meier, two-way ANOVA** with gaps or unread status words; **t = ±1000000, F = 1e12**; normality of more than 5000 values → [Statistics](#statistics)
- **Tensile curves with unloading**; Young's modulus in Python for ksi, psi, kN/mm² or kgf/mm² → [Tensile tests](#tensile-tests)
- **Imported files**: thousands separators (`1,010.0`, `1.010,0`), Excel sheets with text between the rows, first row, decimal commas, two-digit years. **`3,125` typed into a field** became 3125, and `1,5*x` in a formula became `5*x` → [Import and decimal commas](#import-and-decimal-commas)
- **Numbers at the ends of an axis** (101350 shown as 1.014e+05), and numbers of axes with a break → [Figures](#figures)
- **Heat maps and contours from XYZ columns**, fine heat maps, labels at lines or peaks, error bars from text → [Figures](#figures)
- **Frequencies** of data with masked rows or gaps, or when X is not in seconds, FFT over dates, **Hilbert envelopes** → [Signals](#signals-curves-and-column-formulas)
- **Gaussian smoothing with a `sigma` above about 1; values typed into formula columns or sorted with them** → [Signals](#signals-curves-and-column-formulas)
- **3D graphs with a "logarithmic" axis** → [3D graphs](#3d-graphs)
- **Formula columns that use another worksheet**: perhaps empty → [Lost data](#lost-data-and-files-that-did-not-open)

#### Fits and peaks

- **Fit curves after Undo or reopening** were drawn from parameters rounded to 4 digits, so a line near X = 45000 left the data. Confidence limits of a logistic regression turned into the probability curve. Old projects are now drawn correctly; if 1.1.0 had reopened and saved them again, repeat the fit.
- **Fits recalculated after a change in the data** ignored the weights, fixed values, bounds and range of the first fit. In older projects repeat the fit once.
- **Curves shown with an offset, or normalised to 0-1**: nearly all analyses used the values as shown.
- **Printed results** and equations had 4 digits even with a much smaller error (1580 ± 0.0106 for 1580.463).
- **Statistical weighting (1/|Y|)**: all points with |Y| < 1 got the same weight if the largest |Y| was 1 or more. Masked weights and errors were still used.
- **Peak integration** (areas, area percent, centroids) added baseline noise (16.7 instead of 16.0 in one test). Fitted areas are not affected.
- **`PseudoVoigt`, `Voigt`, `PearsonVII`** in `analyze_peaks` and Batch Peak Analysis: the shape was held at μ = 0.5 or m = 2, so widths, heights and areas were wrong for other shapes. It is now fitted.
- **Baseline (y0) of fitted peaks** was about 0 with a linear, ALS or anchor baseline.
- **`EMG` and `Asym2Sig` in the Peak Analyzer**: the tail was 1.2 X units for any peak width. It is now half the typical width.
- **Nonlinear Curve Fit**: Auto Guess gave all peaks the same start values, so centres could be wrong. Themes with `ExpDecay1` or `ExpGrowth` loaded `Boltzmann`.
- **Reported as converged, but wrong**: fits with very wide bounds or a value at a bound; parameters that the data cannot determine (`a*b*x`, a peak on a flat line); global fits without a value at some points (`ln(0)`); logistic regression of separated groups; implicit (ODR) fits with very different X and Y scales, a short arc or poor start values.
- **Standard errors** were wrong or missing for collinear predictors, breakpoints of piecewise fits, 3D surface fits with very small or large X and Y, and peaks beyond X = 5e6 (also the centre). Odds ratios beyond the range of numbers read 1.4e+217.
- **`compare_datasets` and global fits from Python** without `curves` counted fit curves as data.
- **Two curves with the same Y but different X columns**: an analysis of the second used the first.
- **Fit curves of narrow peaks** were drawn with too few points and did not reach the top (54 of 2300 in one test). The fitted values were right. In older projects repeat the fit.
- **Unreadable entries** in the Kissinger, Peak Analyzer and implicit fit dialogs counted as 0 or were skipped.
- **Copies of graphs with a fit** (duplicated, merged or extracted): the data followed the worksheet, the curve and the result box did not. A **deleted fit curve** came back at the next edit, and Undo then Redo of a fit lost the result box.
- **Very small numbers** (below about 1e-9, such as lengths in m) could give wrong values, no peaks or an empty plot in many analyses.
- **Your own formulas in the fit dialog**: text between `<` and `>` was cut out, and another formula was fitted. Parameters named `e` or `E` did not work, and a saved function with `(` in its name was lost.
- **"Fit converged" after a failed fit** in the Nonlinear Curve Fit dialog. It now says "Fit failed" with the reason and keeps your start values. The category **Plugins** was empty in the installed program.
- **`fit_implicit_odr` with your own formula** returned negative parameters named `a`, `b` or `R` without their sign.
- **Undo after a change in the data** showed the fit of the old data, or removed normalised curves.
- **Polynomial and multi-peak fits** ignored the number of points and other settings of the fitting preferences.
- **Kissinger dialog**: heating rates went to the wrong columns if a column had been switched off and on again. Rates and columns must now be equal in number. The dialog and Python find the peak temperature in the same way, so Ea can change slightly.
- **`arrhenius()`** read a column in °C as K (31 instead of 120 kJ/mol in one test), and `analyze_kissinger()` a column in K as °C. Both now use the unit of the column.
- **Two separate blocks of rows** selected with `Ctrl`: the rows between them were analysed and exported too. Fits and analyses now stop with a message, and exports contain only the selected rows. Plots still show the rows between, and say so.
- **Batch peaks** listed peaks of height 0 for columns without a peak. The values are now empty.
- **Numbers stored as text** (a column that also holds `n.d.`, for example): fits, integrals and peak searches from Python used the row numbers instead, and could report R² = 1. They now use the numbers and name the cells left out. A column without any number is refused.
- **Curves and fits of a part of the rows**: after inserting or removing rows in the table, other rows were drawn and fitted. The chosen rows are now followed, also by error bars, histograms, box and pie charts, Row Statistics and **Undo**.
- **Analyses of a worksheet**: *Linear Fit* drew the result against the default X column, and *(Row Index)* used the X column. Links saved earlier with *(Row Index)* keep the old calculation until you make them again.
- **Kissinger and Arrhenius** read a unit in the column name, such as `Tp (K)`. If the unit is not known, a warning says which one was assumed.
- **Fit Sigmoidal**: for some falling curves A1 and A2 were exchanged. *Quick Sigmoidal* called the upper plateau of a falling curve `A1_Bottom`; the names are now `A1_Top` and `A2_Bottom`.
- **Quick Fit with ExpDec1** gave the amplitude at the start of the range, not at x = 0 as in the formula shown.
- **Peak fits** wrote the long formula and all parameters over the graph. The graph now shows a small framed box with the function, the number of peaks and R²; the parameters are in the results log and the result table.
- **Peak analysis with a given number of peaks** could split the strongest line in two and leave out a clear weaker peak, without a message.
- **Areas in the peak integration sheet** were far off when the background was not exactly the chosen baseline: the difference was added up over a wide range. The area is now taken near the peak. On a strongly sloping background choose a linear baseline.
- **The drawn baseline of a peak fit** was an estimate made before the fit. It is now the fitted one.

#### Statistics

- **Weibull analysis** counted rows with an empty, masked or unknown status as failures. **Kaplan-Meier** did not know words such as `Failure` and `Censored` and drew S = 1; it counted any other word as censored. In Weibull graphs with rank regression, ± is only the error of the line, not the larger sampling error.
- **Two-way ANOVA** gave wrong F and p when a combination of factors had no data (now Type II sums of squares).
- **No scatter within the groups**: ANOVA and t tests showed invented statistics (t = ±1000000, F = 1e12). The cell is now empty.
- **Shapiro-Wilk above 5000 values** left out values and could call other distributions normal. The normality table had the standard deviation in the `p_value` column.
- **Two-sample t-test against a difference other than 0**: "Diff − H0" and its confidence interval did not subtract H0. t and p were right.
- **Quantile regression** below 0.01 or above 0.99 used 0.01 or 0.99. **Passing-Bablok** results could differ slightly for data with decimals.
- **Statistics on Rows** (menu) included the X and error columns.
- **Numbers stored in a text column**: `anova_oneway` and box plots left the column out without a word; most other statistics refused it. Text such as `n/a` counted as 0 in multiple and logistic regression, ROC, correlation, Q-Q, Pareto and ternary plots.
- **Kaplan-Meier with one group** gave a log-rank p of 1 (now none).
- **`fit_quantile`** sometimes reported a failure although its line was right.
- **Too few digits** for values with a small spread (101325.4 ± 0.5 shown as 1.0133e+05) in ANOVA, *t* test, normality, ROC, Weibull and other results.
- **Grouped Box Plot** with more than 16 groups drew one box of all values. Up to 100 groups are now separate; beyond that the status bar gives the reason.
- **`anova_oneway(posthoc="bonferroni")`** returned Holm's p values. It now returns Bonferroni's.

#### Tensile tests

- **Curves with unloading**: work-hardening values were wrong (Hollomon n 0.139 instead of 0.068 in one test), or the analysis stopped with "fractured". The loops are now left out.
- **`youngs_modulus_gpa` in Python** was wrong for stress in ksi, psi, kN/mm² or kgf/mm².
- **Stress in N/m², or in an unknown unit named in the column**: Young's modulus was wrong without a word.

#### Signals, curves and column formulas

- **Values written into a formula column** (typed dates and texts, Replace, Delete, graph tools, Python and others) were lost at the next recalculation. Sorting did not move them with their row, and one failing formula emptied the whole column.
- **Gaussian smoothing** with a given `sigma` always used 7 points, so a larger `sigma` changed almost nothing. LOWESS used at least 2 % of the points.
- **Formulas**: `erfz` and other special functions gave empty cells for results near 0. `asinh` and `atanh` were wrong for large negative or very small numbers, `round` beyond 15 decimals. Columns renamed to `e`, `pi`, `i` or `j` were read as the constant or row number. Running sums missed new values.
- **FFT**: wrong phase for descending X; shifted frequencies for a given interval with empty Y cells. FFT, correlation and convolution of columns took empty cells as 0 and used masked ones.
- **Filters**: 2D Gaussian (sigma above 21) and median (radius above 32) smoothed too little, decimation above 32 let false signals through, and IIR cutoffs below 1/2000 or just below half of the sampling rate were changed.
- **Integration between limits that are not data points** stopped at the last points inside (16 instead of 18 in one test).
- **Gadgets**: Quick Sigmoidal gave a wrong EC50 on a logarithmic X axis. Others left out points above or below the box, took empty cells as 0, or read values beyond the end of a curve.
- **Find Y at X** gave a value between the branches of a loop. **Mean of curves** gave SD = 0 where only one curve had data.
- **Convolution** of columns added a false spike at the end. **Translate** moved only the last term of a function, and left X where Y was empty.
- **Move and Remove Bad Data Points** could change the wrong row when a legend or text was selected, or act on another panel after Pointer or Esc. Enter without a chosen point moved data to 0.
- **Convert to Matrix and ternary plots** used the digits shown (usually 6) and 0 for empty cells. Text pasted into a matrix became 0.
- **Matrix coordinates**: Apply rounded them to 10 decimals and cut them at 1e12.
- **Inverse 2D FFT** had frequencies as coordinates. The **line profile of an image** left out the first pixel.
- **XRD peak widths** (FWHM) of neighbouring lines were up to 3 times too large, and with them the Scherrer and Williamson-Hall values wrong. Close or overlapping lines can still read up to about 30 % too wide.
- **`curve_eval("add", a, b)`** in Python subtracted. Analyses called with `table=` and `curve=` ignored `curve` and used the first Y column.
- **Frequencies** were always labelled "Hz". They now have the unit that follows from X: kHz for ms, 1/d for dates, 1/nm for nm. The numbers are the same. **FFT of a worksheet with a date column** used the row numbers; its numbers change.
- **Hilbert envelope** was wrong for data with a mean other than 0. It is now mean ± amplitude.
- **FFT smoothing** did nothing when the first two X values were equal, and was too weak or too strong when they were unusually close or far apart.
- **Interpolation** next to a repeated X at the end of the range gave a flat piece. It now stops at the last usable point and says so in Python.
- **Derivative, STFT and CWT over dates** lost the dates. The slope is now given per day.
- **`fft(table=...)`** ignored `x_col` and `curve`.
- **Rise and fall time, and the centre in Quick Peaks**, were shown as 0 when nothing was found. They are now empty.
- **A decimal comma in a formula**: `1,5*x` was calculated as `5*x`, without a message. It is now an error; write `1.5*x`. A column with such a formula becomes empty when it is recalculated. Inside a function call a comma still separates arguments, so `max(x, 0,5)` has three.
- **Normalize Columns** and **Normalize Selection** used masked cells when they looked for the maximum.
- **Sobel filter**: a missing cell of the matrix was treated as 0 and got a large gradient. It now stays empty.
- **FFT of a worksheet with names in the X column**: if a few names were numbers, only those rows were used. The row number is now X unless every row has a number.
- **Data with masked or missing rows, or with a pause**: FFT, PSD, filters, STFT, wavelets and coherence showed wrong frequencies. The sampling step is now kept and the gap is filled with a straight line; a message tells you so. Result tables have more rows than before.

#### Figures

- **Tick numbers** could be wrong at the ends of an axis (101350 as 1.014e+05) or on a narrow range (60000, 60000, 60001). "Engineering" showed 1500 as 1.5, now 1.5k. Reference-line labels had 4 digits.
- **Date axes**: cursors showed 2.46138e+06 for every point, now the date. In Japan, date-only axes had ticks at 21:00.
- **Automatic axes** stayed 100 times too wide after data became much smaller (nA to A).
- **Not updated after edits**: distribution curves over histograms, and bands of `fill_between` (make them again in older projects); names in pie legends. One of several panels with a shared axis could change its range alone.
- **Changed by reopening**: an error band and X error bars from one column swapped roles, reordered polar curves swapped data, axis breaks on category axes and edited category names were lost.
- **Histograms** could count a value on a bin edge in the bin below, and Plot Details could drop the smallest value.
- **Error bars from a text column** (`±0.5`) showed the row number.
- **From Python**: box, violin and histogram plots of data given in the call left out the first group without `cols`. 100 % stacked bars had an axis up to 136 %.
- **Labels at lines, arrows or peaks** (Bland-Altman, PCA, XRD, 2D peaks, significance) were moved away by presets and Automatic Layout.
- **Axis ranges that you set** were widened by `plot_waterfall` and Automatic Layout.
- **Axis titles** became "X / %" or "Y / MPa" when a mean or smoothed curve was added.
- **Heat maps** were up to 1/8 of a cell out of place, correlation matrices 1/4. Exports of fine matrices lost single cells and small peaks: export them again.
- **Heat maps, contours and 3D surfaces from XYZ columns**: values on a grid were averaged with all others. They are now used as they are. Maps also turned into stripes when X and Y had very different ranges.
- **Masked cells** were used in XYZ maps, Q-Q, Pareto, polar, ternary, grouped box and colour scatter plots. Q-Q and Pareto used only the digits shown.
- **The wrong worksheet** could be drawn (stacked, bubble, scatter matrix, grouped box, polar) with another window active. Multi-panel and bubble plots ignored selected rows.
- **Wrong place**: confidence ellipses of right-axis curves, stacked bars without X, stacked areas not starting at 0, example k-points in VASP bands.
- **Right numbers, wrong shape**: Kaplan-Meier curves had no steps (make them again); fit curves on a logarithmic X axis began with a straight line.
- **FFT graphs** lost the unit of the X axis on reopening; old projects still do.
- **Heat maps of a matrix with descending coordinates** turned upside down after reopening or adding a curve. Contour lines ended before the top and right edge, and without a colour bar the right frame had the ticks, numbers or title of the Z values.
- **Logarithmic colour scale**: giving only one limit, or ticking **Custom Z Range**, gave a wrong range.
- **Plotting other worksheets like this graph** (`batch_clone`, Batch Plotting): the graph showed the fit of the original data, or took a wrong column when a name was missing. `x_col` and `y_cols` changed your worksheet instead of the choice of columns.
- **VASP bands and DOS side by side** could be shifted against each other by different energies. Look at such figures again.
- **Backgrounds and axis titles**: Undo, a new page size or an export removed the fill of all layers; titles written by a preset fell back to the column names.
- **Right and top axes without a curve** lost their own range, step or logarithmic scale on reopening.
- **Box plots** lost their group names when anything on the Tick Labels or Title tab of the axes dialog was applied. OK on its Break tab switched autoscale off.
- **Object Manager**: a click on a curve of another layer could mark a different one, which `Delete` then removed. Opacity removed hatching, and the line added to a scatter curve was gone on reopening.
- **Bars side by side**: a small gap made the bars narrower instead of wider. White symbols were filled with the edge colour. Insets did not move with their layer.
- **`batch_clone`** used the first X column when the right one was missing.
- **Axis breaks and linked axes**: after moving a break, or changing the main axis to logarithmic, the numbers stayed at their old places. A linked layer ignored the break of its main axis.
- **Equal numbers at neighbouring ticks** (2 2 3 3 4) after changing the number format of a logarithmic axis. The chosen format was also lost with every new range.
- **An empty Y column** stopped a plot: the columns after it and all error bars were missing. It is now left out and named.
- **Batch plots, cloned graphs and templates**: calculated curves, histogram bins, titles and pie legends could still belong to the first table; box plots used only as many rows as the first table had. Templates gave all columns to one panel and lost error bars (save old templates again to get them).
- **Paste Format** between lines and bars made the curves invisible.
- **Right and top axes** with their own scale did not move with the mouse wheel or when the graph was dragged.
- **Pages shown below 100 %** gave another layout than at 100 %. **Pixel pages** changed their size when a project was opened on another screen.
- **Reference lines, histogram outlines and polar frames** had the wrong width on screen when zoomed. Exports are the same as before. Fractional widths of `add_arrow` were rounded.
- **Middle bar** of 3 or 5 bars side by side covered its neighbours when the gap was small.
- **Error bars of stacked bars** were left out without a message. Stacked bars over dates or months now have a date axis.
- **Histograms side by side** with automatic bins had different bin widths, so their heights could not be compared. They now share one width; bins set by hand stay.
- **Tilted names** on the bottom axis were cut at the left. The frame now makes room for them, so existing graphs can move a little.
- **Pie charts with many slices**: the legend covered the pie.
- **Columns without values** are named in box, violin and histogram plots and in cloned graphs. **Pareto charts** report negative values, which they leave out.
- **Digits of the axis numbers** chosen by the program did not follow a new range. A number of digits that you set stays.
- **Insets** made on a page shown below 100 % had another size, and cloned graphs kept the old fit line in the inset.
- **SVG**: symbols on the frame were cut in half, and Japanese text could appear in another font than in ToriGraph.
- **An axis limit typed at the right or top axis** changed only that axis, although it mirrors the other one.
- **`fill_color`** without `fill_area`, and the background colour of a legend, had no effect from Python.
- **Texts with `<`** together with formatting, such as `<i>p</i> < 0.05`, `<111>` or `<c+a>`, lost everything after the `<`. They are now drawn as typed, also in older projects.
- **Distribution curves of histograms** had the wrong height after two histograms were given the same bin width, in 1.1.0 projects and in copied graphs. Repeating the normality test adds no second curve and box to the histogram of that column.
- **Legends** follow a renamed column also when the new name is long. A pie with its legend outside on the right is no longer flattened.
- **Symbols on the frame** covered fit curves, later series and legends in front of them.
- **The first label** of the bottom axis was cut at the left. The frame moves a little to make room.
- **Errors of horizontal bars** were drawn vertically.
- **Several result boxes in one small graph**: a style preset, `auto_layout()` or `to_pptx()` could widen the Y axis until the curves were a flat line. The range now grows to at most 3.25 times that of the data. If there is no room, the boxes overlap and `diagnose_layout()` says so.
- **Date axes** could have a single label after a preset. **Minor ticks** of a preset vanished when a cell was edited, and were missing on some axes.
- **Axes with weekdays or months** showed each name twice, also halfway to the next one. With English names, only the one at the wrong place could be left.

#### Import and decimal commas

- **The first data row taken as names**: a row such as `RT,250,300`, or a first line that starts with a date or time.
- **Decimal commas in data**: with Japanese or English number settings, `0,125` became 125 when pasted or converted from text. With German settings, `1,234` became 1234, and analyses read the text `0.125` as 125.
- **Decimal commas in fields**: with German settings, `3,125` typed in the Object Manager or a mini toolbar became 3125, and OK in the arrow dialog could move the arrow.
- **Two-digit years** were put in the 1900s (now 1950 to 2049), and `26/12/24` was always read day first.
- **Headers such as `DSC/(mW/mg)` or `;2θ`** kept the `/` or `;` in the name.
- **Columns named `sigma`, `sigma_y` and the like** were taken as errors and not plotted.
- **CSV, text, Excel**: names or a first record such as `A1, N/A, N/A` could be lost, and `Al 7075` was split. Reading the file again (`Ctrl+4`) turned `007` into 7.
- **Origin files**: missing matrix cells became 0. From `.opju`, sheets were merged, rows of 0 added, names shifted, text columns, matrices and milliseconds lost. Some `.opj` files with foreign letters in their path did not open.
- **VASP `DOSCAR`** (non-collinear): magnetisation was added to the s, p and d densities. **SPEC**: MCA spectra were read as points. **`.uxd`** with counts only: no angles.
- **`DOSCAR` with f electrons**: orbital densities were missing or wrong; f is now read. **VASP files dropped on the window** left out spin down and the Fermi energy.
- **Excel sheets with text between the rows** lost the numbers above it, without a message. The rows are now kept, or the message says how many were left out.
- **Years or numbers as column names** in Excel (`Alloy | 2020 | 2021`) became a data row.
- **Codes such as `_x000D_`** no longer appear in Excel texts.
- **Changing a column from text to date/time or numbers** emptied cells that could not be read, without a message. You now see how many; **Undo** brings them back.
- **Thousands separators** (`1,010.0`): the largest values of a column became empty, or the whole column became text. They are now read as numbers, but not in a file that also has decimal commas such as `0,5`. Cells that cannot be decided stay empty and are named in a warning, or the column stays text.
- **Instrument files with settings above the table** (`Width,12.5,Thickness,1.02`): the settings were taken as data or as column names.
- **A file with two tables**: the first one was left out without a message. A warning now says how many rows.
- **Dates such as 03/13/2026** are read with the month first when a row shows that only this is possible.
- **Exported rows that start with `#`** were lost when the file was read again. Their first field is now quoted.
- **Excel sheets without column names** lost the first row, which was taken as the names.
- **Tables with names, values and errors** are imported from the menu as X, Y and Y error.
- **Points as thousands separators beside decimal commas** (`1.096` and `0,14` in one file): `1.096` was read as 1.096 instead of 1096, or the table was cut into wrong columns. A column in such a `;` file that does not show which one is meant now stays text.

#### Lost data and files that did not open

- **Formula columns that use another worksheet** could be emptied on opening. **Analysis → Recalculation → Recalculate Pending Links Now** (`Ctrl+Shift+U`) brings the values back.
- **Projects that did not open**: with a control character in a column comment, a broken character in a cell, or more than 25,000,000 cells in a worksheet (saving is now refused); QtiPlot `.qti` files after `Ctrl+S`. Files of the first and last kind open again.
- **Old SciDAVis 0.1.x and QtiPlot 0.9.0 files** with the other decimal sign than your PC: numbers became 0 or 1000 times too large. For files with only numbers such as `3,125`, your PC still decides.
- **Undo did not bring back** error bars, histograms, box plots, pie charts, vectors and 3D data after a column became text.
- **Running sums and other formulas that read their own column**: Undo of Delete, Cut or typing left the cell empty or 0.
- **Copy and paste of cells**: `Al 7075` or `Sample 1` was split and overwrote the next column, rows that start with `#N/A` or `#1` were dropped, empty cells at the end left the old values.
- **`to_python_script`** wrote scripts that lost typed values in formula columns, stopped with an error, or rounded time stamps.
- **Overwritten**: read-only projects, a project appended to an untitled one, damaged preset files.
- **Exports**: of `Data` and `data` only one was kept, `fig:2.png` was empty, printed worksheets lost wide columns and long texts, TeX tables everything after `%`.
- **Worksheets**: OK in the properties cut tables at 1,000,000 rows, Fill Down wrote to other columns too, and changing a curve to bars deleted its error bars.
- **From Python**: `True` / `False` became empty cells; one of two DataFrame columns with the same name was lost.
- **Closing a window** with the same name as a folder removed the folder from the list.
- **Preferences**: changed together with the language, other settings were lost. The look of a graph that you only viewed became the default for new graphs.
- **Notes**: Delete Selection, or Undo in a note just opened, deleted all text.
- **After an Origin import**, commands for your `Book1` could act on the imported one.
- **Dialogs and templates**: 3D settings, axis titles, formats, limits and category names could be lost or copied to other axes. Templates changed `_` in names to `-` and lost settings.
- **Date and time columns**: Fill Down, Replace, or `Enter` in an unchanged cell kept only what the cell showed, so hidden parts of the date or time were lost.
- **TeX export** overwrote files without asking, and left out texts in number columns.
- **Import Settings**: preferences changed afterwards were lost on closing. Imported shortcuts worked only after a restart.
- **Masked values** were returned by `get_column(include_masked=False)`, and `paste_tsv` could take a first row of numbers as names.
- **Full disk**: exports reported success, and a good older file was replaced by a broken one. You now get an error and the older file stays.
- **Projects of 1.1.0 with a formula column** in a table from which rows had been removed open again.
- **Line breaks in folder names** made a project unreadable. They are now removed.
- **Two ToriGraph windows saving the same `.sciprj.gz`** at once could break it.

#### 3D graphs

- **The axis type "logarithmic"** only wrote powers of ten and never took the logarithm. The numbers are wrong unless your data are log10 values. It is now called "10^n (data are log10)".
- **Axis ranges that you set** were lost after an edit, as were ticks, smooth lines and projection. Set the range once more in older projects; empty both limits (`"auto"` in Python) to follow the data.
- **From Python**: single peaks could vanish in tables of more than about 1500 rows, and axis ranges were ignored.
- **Saved pictures** above 3200 pixels had the wrong size in mm, slides and copies only the resolution of the screen, and transparent JPEG and BMP a black background.
- **Missing cells** were drawn. **Ribbons** were not at their X values.
- **Wrong pictures**: a needle-thin box (repair: **Graph → Fit frame to window**), nothing for X near 1e-15, too wide bars for Z near 1e6, cut SVG, turned `.eps`.
- **3D settings**: Opacity did nothing, OK on the Colors page removed the colour map, and Cancel kept changes.
- **Matrices with descending X or Y** had their ticks and numbers inside the box. **Orthogonal view** cut off axis titles; it is now as large as the perspective view.
- **Exports at 300 dpi** had hairline axes, and titles over the numbers. The position after moving a graph with the right mouse button is now saved.
- **3D bars** started at the smallest value, so the smallest bar was invisible and negative bars pointed up. They now start at 0.

#### Crashes and long waits

- Crashes after dialogs opened from a menu, on closing the window of an open dialog, and after undoing a result sheet. A damaged worksheet in a folder made opening hang.
- Crashes when a data file was dropped on a graph, an empty file was imported, **Find** had no match, a graph with several layers and a vertical cursor was closed, a new text was still open on closing, or a worksheet was deleted while an analysis dialog was open.
- Waits of 10 seconds to minutes, now mostly seconds: matrix filters, 2D FFT, wavelets, statistics of 100,000 rows, piecewise fits and model comparison of 10,000 points, lines with unsorted X, legends of many long curves.
- **Repeating the XRD analysis** in one graph took five times as long each time, until the program stopped responding. The hkl labels of the previous run also stayed.
- **Plot Wizard**: a click on an *Add* button crashed the program when the worksheet had no columns.
- **Editing a cell** of a long table with names on the X axis took seconds.
- **Copies of a graph with several histograms and their curves**: editing a cell crashed the program.
- **Closing the window** while an image was being read into a matrix crashed the program.

#### Graphs and windows

- **Tick numbers, names and dates** no longer overlap (some are left out or turned). **Legends** no longer cover data; an axis or page can grow for this.
- **A frame with a fixed shape** keeps it when axes, titles or the legend change, and layers placed by hand or linked return to their place. Creating another graph no longer fixes the shape of the one before.
- **Undo** takes back a whole action, not one cell of a result. Result sheets that an edit does not recalculate are marked `[Stale]`.
- **Kept as you set them**: a label angle of 0°, logarithmic axes with a break, right axis colours, the order of objects, contour and column widths.
- **Presets**: OK in the unchanged options gave 85 mm graphs 22 pt text. The ISIJ preset sets 11/10/9 pt, not the 10/9/8 of its button.
- **New graphs with several panels** and graphs from a matrix keep the page of the preset (85 or 170 mm wide). Automatic Layout keeps stacked panels stacked.
- **Room for the result box of a fit**: the Y axis grows to about 3 times at most, not 5.
- On low screens, new graphs are no longer cut off.
- **Project folders**: dragging folders or windows could crash the program or put a window into two folders. A right click on a folder switched the open folder.
- **Renaming a window, and adding, renaming or deleting a folder**, did not count as a change, so closing did not ask to save.
- **Notes** with text such as `<b>` lost it on reopening.
- **Plot Wizard** could take a column from another worksheet than that of the curve. It now says that all columns must come from one worksheet.
- **Some Japanese words** (値, マスク, カスタム) changed after a statistics tool had been used.
- **Changes made by a script or from the *Plot* menu** did not mark the project as changed, so it could be closed without the question whether to save.
- **Fields of the Graph Inspector** lost what you were typing when the graph changed at the same time.
- **After an import or an analysis** another window than the new table or the graph could become the active one.
- **Cut** deleted the cells even when the clipboard was in use by another program. The cells now stay, and a message tells you.

#### Changes that can affect your scripts and files

- **Files**: text angles are now drawn, so old texts can appear turned. Text in PDF has its true size (Arial was 10 % too large). Each Origin sheet becomes a table (`Book1`, `Book1@2`).
- **Unknown parameters give a `UserWarning`**, wrong values, names or file extensions an error. See [Errors](python/API.md#errors).
- **One call is one undo step.**
- **Undetermined parameters**: `converged` is `False` (in `fit_nonlinear` and `fit_surface_3d` also `ok`) and the error of that parameter `None`.
- **`None` with a `notice` or `notes`** stands for infinite statistics, tests of equal values, and odds ratios beyond the range of numbers.
- **`passing_bablok`** takes at most 10,000 rows.
- **`normality`** above 5000 values: `is_normal` follows Anderson-Darling.
- **`n` of `fit_linear`** is the number of points used; `notes` tells which were left out.
- **`fit_global`, `compare_datasets`, `batch_peaks`, `average_curves`** leave out fit curves unless `curves` names them.
- **`analyze_peaks`**: for the old shapes give `voigt_mu=0.5` or `pearson_m=2`; `tail_tau` sets the tail of `EMG`.
- **`compare_models`** can rank differently, because exponential decays now take their start values from the data. It gives up earlier on models that hardly improve.
- **Shifted curves**: `x_min`, `x_max` and the `x` of `lookup_xy` are values of the data. On a logarithmic axis `quick_sigmoidal` names the slope `dx_SlopeWidth_log10X`.
- **`import_csv`** keeps a first row with a date, and `Run,1,2` below names, as data; use `header=True` for names.
- **`import_csv` and `paste_tsv`** take the names from a line `# x,y` right above the numbers.
- **Requests that delete windows** (`close_window`, `new_project`, `undo` ...) give an error while a dialog or menu is open in the window.
- **`spectrograms[].z_min` and `z_max`** in `get_info` and `inspect` are data values also on a logarithmic scale.
- **`batch_clone`** leaves out curves without a matching column, and results of the original data, with a warning.
- **Writing into a table** (`set_cell`, `set_column`, `set_data_dict`, `paste_tsv`) removes the formula from those rows.
- **Titles set from Python** draw `s^{-1}` and `H_{2}O` as superscript and subscript, like axis titles.
- **3D graphs**: `.eps` gives a PDF with a warning, as for 2D graphs. A result with less than the requested dpi has a `warning`.
- **`to_pptx(replace=True)`** updates one copy of a graph for each time you name it, in slide order, and warns about copies left over.
- **`fit_polynomial`** writes the equation only with `show_legend=True`; `legend=False` works in `plot_stacked_bars`; `set_curve_style(y_axis=...)` also moves the error bars.
- **`fit_nonlinear` and `fit_implicit_odr`** give an error for `constraints`, `bounds`, `fixed` or start values that they cannot read; these were ignored. `fixed` takes true or false, not a value.
- **`table=` with `curve=`**: `curve` is a Y column of that table: its name, its number from 0, or the label of its curve.
- **`paste_tsv`** keeps a first row of numbers as data; use `header=True` for names.
- **`color=` in `plot_xy` and `plot_polar`** colours all curves of the call.
- **`bar_gap`** of bars side by side stops where the bars touch (56 for two series).
- **`set_axis` on a pie graph** gives an error when it should show an axis.
- **Unknown `stat_mode`, `algorithm`, `paste_format` scopes** and similar words give an error.
- **`install-python-sdk.ps1`** ends with exit code 1 when it fails, except with `-Silent`.
- **`temp_in_celsius`** of `arrhenius()` and `analyze_kissinger()` is `None` by default: the unit of the column decides.
- **`batch_clone`** gives an error for a graph that has only calculated values, a polar series or a matrix, and a warning if other curves are left.
- **`save_style_preset`** returns the id, and updates your preset of the same name instead of adding a second one.
- **Time zones with summer time**: axis values of summer dates move by one hour. Before, an integral across the change was wrong or refused. Fixed axis ranges and result sheets of older versions are 1 h off there. Japan is not affected.
- **Errors instead of silent replacements**: `conf_level` outside 0 to 1, `weight_col` without `weighting`, an unknown curve in `attach_gadget`, `ref_x` without `mode="ref_x"`, `sigma` ≤ 0, `scherrer_k` outside 0.1 to 2.5, `instr_fwhm` outside 0 to 5, unknown fill colours.
- **`set_column()` and `set_data_dict()`** keep a date/time column. Before, new times turned it into text and the curve disappeared. Use `mode="text"` to get text. These calls, `add_column()`, `set_meta()` and `import_xlsx()` can now warn.
- **Signal results** have the new keys `frequency_unit` and `time_unit`. When X is not in seconds, the result columns are called `Frequency` and `InstFreq`, without `Hz`.
- **With `--headless`**, a file that cannot be opened or an unknown option ends ToriGraph with exit code 2, and the script is not run. The same applies to a pipe name that is in use.
- **`--run-python`**: `input()` no longer waits for ever, a missing Python is reported, and line ends of the output are no longer doubled.
- **Scripts started by ToriGraph** (`-x`, script window) failed in a micromamba environment with pytest: a `py.exe` that cannot start was taken for the Python launcher.
- **`import_csv()`** can now warn (`UserWarning`) about rows or cells that were left out.
- **`fit_label`** names the fitted curve. Before, it could go to one of several peaks, or to the limit of a band when a graph got a second fit.
- **`new_project(force=False)`** refuses in more cases: changes made by a script and renamed windows or folders now count as unsaved.
- **While graphs are sent to PowerPoint** in *PowerPoint size*, calls are refused with the code -32003. Try again when the export has finished. Before, such changes were accepted and then lost.

#### Documentation

- `app.describe_api` was wrong: `anova_oneway` uses Holm's test by default, not Tukey's; `analyze_peaks` uses `Gauss` and `linear`, not `PseudoVoigt` and `als`; `paired_plot` draws standard errors, no confidence interval. Check your description of the method.

### 日本語

1.1.0 の誤りの修正です。影響を受けるデータや設定を 1 行ずつ書きました。

**ToriGraph の結果を論文などに使った方は、まず次の項目を確かめてください。**

- **「元に戻す」や開き直しの後のフィット曲線**：データからずれて描かれていました → [フィットとピーク](#フィットとピーク)
- **データを直した後に計算し直されたフィット**、統計重み、ピークの面積と形、数を指定して求めたピーク、ずらした曲線や正規化した曲線の解析 → [フィットとピーク](#フィットとピーク)
- **自分で書いたフィットの式**で、`<` か `>` を使ったものと、`fit_implicit_odr` に渡したもの。**Python の `curve_eval("add", ...)`** → [フィットとピーク](#フィットとピーク)、[信号処理](#信号処理曲線の計算列の式)
- **文字として入っている数値を Python から解析した結果**、**一部の行だけを使った曲線とフィット**（後で行を挿入、削除したもの） → [フィットとピーク](#フィットとピーク)
- **Kissinger 解析とアレニウス解析**、**`Ctrl` で離れた行を選んで行った解析や書き出し** → [フィットとピーク](#フィットとピーク)
- **ワイブル、Kaplan-Meier、二元配置分散分析**で、データに空きや読めない語があるもの。**t = ±1000000、F = 1e12** という結果。5000 個を超えるデータの正規性 → [統計](#統計)
- **除荷を含む引張試験**と、応力が ksi、psi、kN/mm²、kgf/mm² のときの Python のヤング率 → [引張試験](#引張試験)
- **読み込んだファイル**：桁区切りのある数値（`1,010.0`、`1.010,0`）、途中に文字の行がある Excel のシート、1 行目、小数点のカンマ、2 桁の年。**入力欄に打った `3,125`** が 3125 に、式の `1,5*x` が `5*x` になっていた場合 → [読み込みと小数点のカンマ](#読み込みと小数点のカンマ)
- **軸の端の数字**（101350 が 1.014e+05 と表示）と、省略を入れた軸の数字 → [図](#図)
- **XYZ の列から描いたヒートマップと等高線**、細かいヒートマップ、線やピークを指すラベル、文字の列から付けたエラーバー → [図](#図)
- **途中が抜けたデータや、X が秒でないときの周波数**、日付の列を使った FFT、**ヒルベルト変換の包絡線** → [信号処理](#信号処理曲線の計算列の式)
- **`sigma` を 1 より大きくしたガウシアン平滑化**と、**式の列に手で入れた値や、並べ替えた式の列** → [信号処理](#信号処理曲線の計算列の式)
- **軸の種類を「対数」にした 3D グラフ** → [3D グラフ](#3d-グラフ)
- **別のワークシートを参照する式の列**：空になっていることがあります → [失われたデータ](#失われたデータと開けなかったファイル)

#### フィットとピーク

- **「元に戻す」や開き直しの後のフィット曲線**：4 桁に丸めたパラメータで描かれ、X が 45000 付近の直線などがデータから離れていました。ロジスティック回帰の信頼限界は、確率曲線と同じ線になっていました。以前のプロジェクトも正しく描きます。ただし、1.1.0 で開き直してから保存したものは、フィットをやり直してください。
- **データを直した後に計算し直されたフィット**：最初に指定した重み、固定値、上下限、範囲が使われていませんでした。以前のプロジェクトでは、一度フィットをやり直してください。
- **ずらして並べた曲線、0〜1 に正規化した曲線**：ほとんどの解析が、見えている値を使っていました。
- **結果の表示**と式：誤差がずっと小さくても 4 桁でした（1580.463 が 1580 ± 0.0106）。
- **統計重み（1/|Y|）**：|Y| の最大値が 1 以上だと、|Y| が 1 より小さい点の重みがすべて同じでした。マスクした重みや誤差も使われていました。
- **ピーク積分**（面積、面積の割合、重心）：ベースラインのノイズを足していました（ある試験で 16.0 が 16.7）。フィットで求めた面積には影響ありません。
- **`analyze_peaks` とバッチピーク解析の `PseudoVoigt`、`Voigt`、`PearsonVII`**：形を μ = 0.5、m = 2 に固定していたので、形が違うピークの幅、高さ、面積が誤っていました。今は形もフィットします。
- **フィットしたピークのベースライン（y0）**：ベースラインが線形、ALS、アンカーのとき、ほぼ 0 と出ていました。
- **ピークアナライザの `EMG` と `Asym2Sig`**：尾の長さが、ピークの幅に関係なく 1.2（X の単位）でした。今は代表的な幅の半分です。
- **非線形曲線フィット**：「初期値自動推定」がすべてのピークに同じ値を入れ、中心が誤ることがありました。`ExpDecay1` や `ExpGrowth` のテーマは `Boltzmann` になっていました。
- **誤っているのに「収束」と報告されたフィット**：上下限がとても広い、または値が限界にあるもの。データからパラメータが決まらないもの（`a*b*x`、平らなデータへのピーク）。一部の点で値がないグローバルフィット（`ln(0)`）。2 群が完全に分かれるロジスティック回帰。X と Y の大きさが大きく違う、弧が短い、初期値が悪い陰関数（ODR）フィット。
- **標準誤差**：互いに比例するような説明変数、折れ線フィットの折れ点、X と Y がとても小さいか大きい 3D 曲面フィット、X が 5e6 を超えるピーク（中心も）で、誤っているか出ませんでした。数値で表せないオッズ比は 1.4e+217 と出ていました。
- **Python の `compare_datasets` とグローバルフィット**：`curves` を省くと、フィット曲線もデータに数えていました。
- **Y の列が同じで X の列が違う 2 本の曲線**：2 本目の解析に 1 本目を使っていました。
- **細いピークのフィット曲線**：描く点が足りず、頂上まで届いていませんでした（ある試験で 2300 のところ 54）。フィットの値は正しい値でした。以前のプロジェクトでは、フィットをやり直してください。
- **読めない入力**：Kissinger 解析、ピークアナライザ、陰関数フィットの画面で、0 とみなすか飛ばしていました。
- **フィットのあるグラフを複製、結合、抽出したもの**：データは表に従って変わるのに、曲線と結果の枠は古いままでした。**消したフィット曲線** は次の編集で戻り、フィットを「元に戻す」「やり直し」すると結果の枠が消えていました。
- **とても小さい数値**（およそ 1e-9 以下。m で書いた長さなど）：多くの解析で、値が誤る、ピークが見つからない、図が空になることがありました。
- **自分で書いたフィットの式**：画面では `<` と `>` の間の文字が削られ、別の式でフィットしていました。`e` や `E` という名前のパラメータは使えず、名前に `(` のある保存済みの関数は消えていました。
- **失敗したフィット**が、画面に「収束」と出ることがありました。「失敗」と理由を表示し、入力した初期値を残します。インストール版では、分類「プラグイン」が空でした。
- **`fit_implicit_odr` に自分の式を渡したとき**、`a`、`b`、`R` という名前のパラメータが負になると、符号が消えていました。
- **データを直した後の「元に戻す」** で、古いデータのフィットが表示されたり、正規化した曲線が消えたりしていました。
- **多項式フィットと複数ピークのフィット** が、環境設定にあるフィット曲線の点数などを使っていませんでした。
- **Kissinger の画面**：列の選択を一度外して付け直すと、昇温速度が別の列に割り当てられていました。昇温速度と列の数が違うときは、計算せずに知らせます。ピーク温度の求め方を画面と Python で揃えたため、Ea がわずかに変わることがあります。
- **`arrhenius()`** は °C の列を K として計算し（ある例では 120 kJ/mol が 31）、`analyze_kissinger()` は K の列を °C として計算していました。どちらも列の単位に従います。
- **`Ctrl` で離れた行を選んだとき**、間の行も解析や書き出しに入っていました。フィットと解析は知らせて止まり、書き出しは選んだ行だけになります。グラフには間の行も描かれ、そのことを表示します。
- **ピークの一括解析** が、ピークのない列に高さ 0 のピークを並べていました。値は空になります。
- **文字として入っている数値**（`n.d.` が混じった列など）：Python からのフィット、積分、ピーク検索が、数値の代わりに行番号を使っていました。R² = 1 と返ることもありました。書かれている数値を使い、除いたセルを知らせます。数値が 1 つもない列はエラーになります。
- **一部の行だけを使った曲線とフィット**：表に行を挿入したり削除したりすると、別の行が描かれ、計算されていました。選んだ行に付いて動くようになりました。誤差棒、ヒストグラム、箱ひげ図、円グラフ、行統計量、**元に戻す** も同じです。
- **ワークシートを直接解析するとき**：「線形フィット」の結果の図が、選んだ X 列ではなく既定の X 列で描かれていました。「(行番号)」を選んでも、X 列が使われていました。以前に「(行番号)」で作って保存した再計算リンクは、作り直すまで元の計算のままです。
- **Kissinger 解析とアレニウス解析** は、`Tp (K)` のように列名に書かれた単位も読みます。単位が分からないときは、仮定した単位を警告で知らせます。
- **シグモイドのフィット**：下がる曲線の一部で、A1 と A2 が入れ替わっていました。クイックシグモイドは、下がる曲線の上側の値を `A1_Bottom` と呼んでいました。名前は `A1_Top` と `A2_Bottom` になります。
- **クイックフィットの ExpDec1** の振幅が、表示している式の x = 0 での値ではなく、範囲の始まりでの値でした。
- **ピークのフィット** が、長い式とすべてのパラメータを図の上に書いていました。関数、ピークの数、R² だけの小さな枠になります。パラメータは結果ログと結果の表にあります。
- **ピークの数を指定した解析** で、いちばん強いピークを 2 つに割り、はっきり見える弱いピークを、何も知らせずに落とすことがありました。
- **ピーク積分の表の面積** が、背景が選んだベースラインと少し違うだけで、大きくずれていました。差を広い範囲で足し合わせていたためです。ピークの近くだけを積分します。背景の傾きが大きいときは、線形のベースラインを選んでください。
- **ピークのフィットで描くベースライン** が、フィット前の推定値でした。フィットで求めた線を描きます。

#### 統計

- **ワイブル解析**：破壊か打ち切りかの欄が空、マスク、または読めない語の行を、破壊と数えていました。**Kaplan-Meier** は `Failure` や `Censored` などを読めず、生存率がずっと 1 でした。知らない語は打ち切りに数えていました。順位回帰のワイブルの図の ± は回帰直線だけの誤差で、標本のばらつきによる誤差はもっと大きくなります。
- **二元配置分散分析**：因子の組み合わせにデータのないものがあると、F 値と p 値が誤っていました（今は Type II の平方和）。
- **群内にばらつきのないデータ**：分散分析と t 検定が、t = ±1000000 や F = 1e12 という架空の値を出していました。今は空欄です。
- **5000 個を超えるデータの Shapiro-Wilk 検定**：一部の値を除いて計算し、正規分布でないデータを正規と判定することがありました。正規性の表では、`p_value` の列に標準偏差が入っていました。
- **0 以外の差と比べる 2 標本 t 検定**：「Diff − H0」とその信頼区間から H0 が引かれていませんでした。t 値と p 値は正しい値でした。
- **分位点回帰**：0.01 より小さい、または 0.99 より大きい分位点を、0.01 か 0.99 で計算していました。**Passing-Bablok 回帰**：小数のデータで、結果がわずかに違うことがありました。
- **行の統計**（メニュー）：X と誤差の列まで計算に入っていました。
- **文字の列に入っている数値**：`anova_oneway` と箱ひげ図は、その列を黙って除いていました。ほかの統計の多くはエラーになっていました。重回帰とロジスティック回帰、ROC、相関、Q-Q、パレート図、三角図は、`n/a` のような文字を 0 としていました。
- **1 群だけの Kaplan-Meier**：ログランク検定の p を 1 と出していました（今は値なし）。
- **`fit_quantile`** が、正しい直線を求めたのに失敗と返すことがありました。
- **ばらつきの小さい値の桁数** が足りませんでした（101325.4 ± 0.5 が 1.0133e+05）。分散分析、*t* 検定、正規性、ROC、ワイブルなどの結果で直しました。
- **グループ化箱ひげ図** は、17 グループ以上あると、すべての値を 1 つの箱に描いていました。100 グループまで分けて描き、それを超えるときはステータスバーで理由を知らせます。
- **`anova_oneway(posthoc="bonferroni")`** が、Holm 法の p 値を返していました。Bonferroni 法の値を返します。

#### 引張試験

- **除荷を含むデータ**：加工硬化の値が誤っているか（ある試験で、Hollomon の n が 0.068 のところ 0.139）、「破断」と判断して止まっていました。今は除荷の部分を除きます。
- **Python の `youngs_modulus_gpa`**：応力の単位が ksi、psi、kN/mm²、kgf/mm² のとき誤っていました。
- **応力の単位が N/m² のとき、または列名に知らない単位があるとき**：何の知らせもなく、ヤング率が誤っていました。

#### 信号処理、曲線の計算、列の式

- **式のある列に書き込んだ値**（手で入れた日付や文字、置換、削除、グラフのツール、Python など）：次の再計算で失われていました。並べ替えでは行と一緒に動かず、式の 1 つが計算できないと列全体が空になっていました。
- **ガウシアン平滑化**：`sigma` を指定しても窓がいつも 7 点で、大きくしてもほとんど変わりませんでした。LOWESS は、小さい `span` でも点の 2 % を使っていました。
- **式**：`erfz` などの特殊関数は、結果が 0 に近いと空のセルを返していました。`asinh` と `atanh` は大きい負の数やとても小さい数で、`round` は 15 桁を超える指定で誤っていました。名前を `e`、`pi`、`i`、`j` に変えた列は、定数や行番号として読まれていました。累積和は、新しい値を読めていませんでした。
- **FFT**：X が大きい順のデータでは、位相が誤っていました。間隔を指定し、Y に空のセルがあると、周波数がずれていました。列の FFT、相関、畳み込みでは、空のセルを 0 とし、マスクしたセルも使っていました。
- **フィルタ**：行列のガウシアン（sigma が 21 超）とメディアン（半径が 32 超）は平滑化が弱すぎ、32 分の 1 より粗い間引きでは実際にない信号が混じりました。IIR の遮断周波数は、サンプリング周波数の 1/2000 未満と、半分にごく近い値が変えられていました。
- **測定点と測定点の間を限界にした積分**：内側の点までしか積分していませんでした（ある試験で 18 が 16）。
- **ガジェット**：X が対数軸のとき、クイックシグモイドの EC50 が誤っていました。ほかのガジェットでは、枠の上下の点を除く、空のセルを 0 とする、曲線の外でも値を示す、という誤りがありました。
- **指定 X に対する Y**：ループになった曲線で、行きと帰りの間の値を返していました。**曲線の平均**：曲線が 1 本しかない範囲の標準偏差が 0 でした。
- **列の畳み込み**：最後に、実際にはないピークが付いていました。**曲線移動**：数式の曲線では、最後の項しか動いていませんでした。Y が空の行の X は、動かずに残っていました。
- **データ点の移動と、異常データ点の除去**：凡例や文字を選んだままだと、違う行を書き換えることがありました。ポインタや Esc の後も、別のパネルで働き続けることがありました。点を選ばずに Enter を押すと、データが 0 に動いていました。
- **行列へ変換、三角図**：表示された桁（ふつう 6 桁）の値を使い、空のセルを 0 にしていました。行列に貼り付けた文字も 0 でした。
- **行列の座標**：「適用」で、小数 10 桁に丸め、1e12 で切っていました。
- **2 次元の逆 FFT**：座標が周波数のままでした。**画像の線プロファイル**：最初の画素が抜けていました。
- **XRD のピーク幅（FWHM）**：隣り合うピークで最大 3 倍も広く、Scherrer と Williamson-Hall の値も誤っていました。近すぎるピークや重なったピークでは、今も最大 30 % ほど広く出ることがあります。
- **Python の `curve_eval("add", a, b)`** が引き算をしていました。`table=` と `curve=` を一緒に渡した解析は、`curve` を使わず、最初の Y 列を解析していました。
- **周波数の単位** が、いつも「Hz」と表示されていました。X の単位に合わせ、ms なら kHz、日付なら 1/d、nm なら 1/nm と表示します。数値は変わりません。**日付の列があるワークシートの FFT** は、行番号で計算していたので、数値も変わります。
- **ヒルベルト変換の包絡線** が、平均が 0 でないデータで誤っていました。平均 ± 振幅になります。
- **FFT による平滑化** は、最初の 2 点の X が同じだと何もしていませんでした。この 2 点の間隔がほかと違うときは、効きが弱すぎるか強すぎました。
- **補間** は、範囲の端に同じ X の点が並ぶと、その先が平らになっていました。使える最後の点で止まり、Python では警告で知らせます。
- **日付を X にした微分、STFT、CWT** で、日付が失われていました。傾きは 1 日あたりの値になります。
- **`fft(table=...)`** が `x_col` と `curve` を無視していました。
- **立ち上がりと立ち下がりの時間、クイックピークの中心** は、見つからないときに 0 と表示されていました。空になります。
- **式の小数点にカンマを使ったとき**：`1,5*x` が、何も知らせずに `5*x` と計算されていました。エラーになるので、`1.5*x` と書いてください。このような式の列は、再計算すると空になります。関数のかっこの中のカンマは引数の区切りなので、`max(x, 0,5)` の引数は 3 つになります。
- **「列を正規化」と「選択範囲を正規化」** が、マスクしたセルも最大値に使っていました。
- **Sobel フィルタ** が、行列の欠損セルを 0 とみなし、大きな勾配を作っていました。空のまま残します。
- **X 列が名前のワークシートの FFT** で、名前の一部が数値だと、その行だけを使っていました。すべての行に数値があるときだけ X として使い、それ以外は行番号を使います。
- **マスクした行、抜けた行、記録の中断があるデータ** で、FFT、PSD、フィルタ、STFT、ウェーブレット、コヒーレンスの周波数が誤っていました。元の測定間隔を保ち、抜けた区間を直線で埋めて、そのことを知らせます。結果の表の行数は、以前より増えます。

#### 図

- **目盛りの数字**：軸の端（101350 が 1.014e+05）や、狭い範囲（60000、60000、60001）で、誤った値になることがありました。「工学単位換算」は 1500 を 1.5 と書いていました（今は 1.5k）。参照線のラベルは 4 桁でした。
- **日付の軸**：カーソルがどの点でも 2.46138e+06 を示していました（今は日付）。日付だけの軸では、日本で目盛りが 21:00 にありました。
- **自動の軸範囲**：データがずっと小さくなると（nA から A など）、100 倍も広いままでした。
- **データを直しても変わらなかったもの**：ヒストグラムに重ねた分布の曲線と `fill_between` の帯（以前のプロジェクトでは作り直してください）、円グラフの凡例の名前。軸を共有する複数パネルでは、1 つだけ範囲が変わることがありました。
- **開き直すと変わったもの**：同じ列から付けた誤差帯と X のエラーバーが入れ替わり、並べ替えた極座標の曲線のデータが入れ替わり、項目軸の途中省略と、直した項目名が失われていました。
- **ヒストグラム**：区間の境界の値が 1 つ下の区間に数えられたり、「作図の詳細」で最小の値が外れたりすることがありました。
- **文字の列から付けたエラーバー**（`±0.5`）：行番号を誤差として描いていました。
- **Python から**：データを直接渡した箱ひげ図、バイオリン図、ヒストグラムで `cols` を省くと、最初の群が抜けていました。100 % 積み上げ棒の軸は 136 % まで伸びていました。
- **線、矢印、ピークを指すラベル**（Bland-Altman、主成分分析、XRD、2 次元ピーク、有意差）：プリセットや自動レイアウトで、離れた場所に動いていました。
- **自分で決めた軸の範囲**：`plot_waterfall` と自動レイアウトが広げていました。
- **軸の題**：平均や平滑化の曲線を加えると、「X / %」や「Y / MPa」に変わっていました。
- **ヒートマップ**：最大で 1/8 セル、相関行列では 1/4 セルずれていました。細かい行列の書き出しでは、1 セルだけの点や小さな極大が消えていました。書き出し直してください。
- **XYZ の列から描くヒートマップ、等高線、3D 曲面**：格子状に並んだデータでも、すべての点の平均で値を作り直していたので、値がゆがんでいました。今は測定値をそのまま使います。X と Y の範囲が大きく違うと、縞模様になっていました。
- **マスクしたセル**：XYZ の図、Q-Q、パレート図、極座標、三角図、グループ別の箱ひげ図、色付き散布図で使われていました。Q-Q とパレート図は、表示された桁の値で計算していました。
- **別のワークシート**：ほかの窓が手前にあると、積み上げ、バブル、散布図行列、グループ別の箱ひげ図、極座標で描かれることがありました。複数パネルとバブルチャートは、行の選択を無視していました。
- **位置の誤り**：右軸の曲線の信頼楕円、X のない積み上げ棒、0 から始まらない積み上げ面、VASP のバンド図に残る例の k 点。
- **数値は正しく、形が誤っていたもの**：Kaplan-Meier 曲線が階段になっていませんでした（作り直してください）。X が対数軸のフィット曲線は、始まりが直線でした。
- **FFT のグラフ**：開き直すと、X 軸の単位が消えていました。以前のプロジェクトでは、今も消えます。
- **座標が大きい順の行列のヒートマップ**：開き直したり曲線を加えたりすると、上下が逆になっていました。等高線は上端と右端の手前で切れ、カラーバーがないと、右の枠に Z の値の目盛り、数字、題が残っていました。
- **対数の色スケール**：片方の限界だけを指定したときと、**カスタム Z値範囲を指定** をオンにしたときに、範囲が誤っていました。
- **同じ体裁で別の表を描く機能**（`batch_clone`、一括プロット）：元のデータのフィット曲線が載り、同じ名前の列がないと違う列を描いていました。`x_col` と `y_cols` は、描く列を選ばずに、表の列の役割を書き換えていました。
- **VASP のバンドと状態密度を並べた図**：2 つの図のエネルギーが、別々の値だけずれることがありました。図を見直してください。
- **背景色と軸の題**：「元に戻す」、用紙の変更、書き出しで、レイヤーの背景色が消えていました。プリセットが書いた軸の題は、列名に戻ることがありました。
- **曲線のない右軸と上軸** に付けた範囲、目盛りの間隔、対数目盛りが、開き直すと失われていました。
- **箱ひげ図**：軸の画面の「目盛りラベル」か「タイトル」のタブで何かを適用すると、群の名前が消えていました。「軸の省略」のタブで OK を押すと、自動スケールが切れていました。
- **オブジェクトマネージャ**：別のレイヤーの曲線をクリックすると違う曲線が選ばれ、`Delete` でそちらが消えることがありました。不透明度を変えると塗りの模様が消え、散布図に付けた線は開き直すと消えていました。
- **並べた棒**：間隔を小さくすると、棒が太くならずに細くなっていました。白で塗ったシンボルは、縁の色になっていました。レイヤーを動かしても、挿入図が付いてきませんでした。
- **`batch_clone`** は、対応する X 列がないと、最初の X 列を使っていました。
- **軸の省略と連結した軸**：省略の位置を動かしたり、元の軸を対数にしたりすると、目盛りの数字だけが前の位置に残っていました。連結したレイヤーは、元の軸の省略を無視していました。
- **隣の目盛りと同じ数字**（2 2 3 3 4）が、対数軸の数値の表記を変えると出ていました。選んだ表記は、範囲を変えるたびに失われていました。
- **空の Y 列** があると、その後の列とすべての誤差棒が描かれませんでした。空の列だけを除き、列名を知らせます。
- **一括プロット、グラフの複製、テンプレート**：計算で作った曲線、ヒストグラムの区間、題、円グラフの凡例が、最初の表のまま残ることがありました。箱ひげ図は、最初の表の行数までしか使っていませんでした。テンプレートは全部の列を 1 つのパネルに描き、誤差棒を失っていました（古いテンプレートは、保存し直すと誤差棒が付きます）。
- **書式の貼り付け** を折れ線と棒の間で行うと、曲線が見えなくなっていました。
- **独自の目盛りを持つ右軸と上軸** が、マウスホイールやドラッグでグラフを動かしても、付いてきませんでした。
- **100 % より小さく表示したページ** では、配置が 100 % のときと違っていました。**ピクセル単位のページ** は、別の画面で開くと大きさが変わっていました。
- **参照線、ヒストグラムの輪郭、極座標の枠** の太さが、拡大や縮小をした画面で違っていました。書き出した図は変わりません。`add_arrow` の小数の太さは、整数に丸められていました。
- **3 本か 5 本並べた棒** で間隔を小さくすると、中央の棒が隣に重なっていました。
- **積み上げ棒グラフの誤差棒** が、何も知らせずに省かれていました。X が日付や月のときは、日付の軸になります。
- **並べたヒストグラム** の区間の幅が、自動では列ごとに違い、高さを比べられませんでした。同じ幅にそろえます。自分で決めた区間は変わりません。
- **斜めにした名前** が、下の軸の左端で切れていました。枠を動かして場所を空けるので、既存のグラフの配置が少し変わることがあります。
- **項目の多い円グラフ** で、凡例が円に重なっていました。
- **値のない列** を、箱ひげ図、バイオリン図、ヒストグラム、グラフの複製でも知らせます。**パレート図** は、除いた負の値を知らせます。
- **プログラムが決めた目盛りの桁数** が、範囲を変えても元のままでした。自分で決めた桁数は変わりません。
- **挿入図** を、100 % より小さく表示したページで作ると、大きさが違っていました。グラフを複製すると、挿入図に元のフィット曲線が残っていました。
- **SVG** で、枠の上の記号が半分に切れ、日本語が ToriGraph と違う書体で表示されることがありました。
- **右軸や上軸に打ち込んだ範囲** が、反対側の軸と連動しているのに、その軸だけに入っていました。
- **Python の `fill_color`**（`fill_area` なし）と、凡例の背景色が効いていませんでした。
- **書式と `<` を一緒に使った文字**（`<i>p</i> < 0.05`、`<111>`、`<c+a>` など）で、`<` より後ろが消えていました。入力したとおりに描きます。以前のプロジェクトも同じです。
- **ヒストグラムの分布曲線** の高さが、区間の幅をそろえた後に合っていませんでした（1.1.0 のプロジェクトと、複製したグラフ）。正規性の検定を繰り返しても、その列のヒストグラムに曲線と枠が増えることはなくなりました。
- **凡例** は、列の名前を長いものに変えたときも、その名前になります。凡例を右の外側に置いた円グラフが、つぶれなくなりました。
- **枠の上の記号** が、手前にあるフィット曲線、後の系列、凡例を隠していました。
- **下の軸の最初のラベル** が、左端で切れていました。枠が少し動いて場所を空けます。
- **横棒グラフの誤差棒** が、縦に描かれていました。
- **小さい図に結果の枠が 2 つ以上あるとき**、体裁のプリセット、`auto_layout()`、`to_pptx()` が縦軸の範囲を広げすぎ、曲線が平らな線になることがありました。範囲はデータの 3.25 倍までになります。空きがなければ枠は重なり、`diagnose_layout()` が知らせます。
- **日付の軸** で、プリセットを当てるとラベルが 1 つだけになることがありました。プリセットの **補助目盛り** が、セルを直すと消え、一部の軸では初めから出ていませんでした。
- **曜日や月の軸** で、同じ名前が次の曜日や月との中間にも出て、2 回ずつ並んでいました。英語の名前では、誤った位置のほうだけが残ることがありました。

#### 読み込みと小数点のカンマ

- **列名と間違えた最初のデータ行**：`RT,250,300` のような行と、日付や時刻で始まる 1 行目です。
- **データの小数点のカンマ**：日本語や英語の数値設定では、貼り付けたり文字から変換したりした `0,125` が 125 になっていました。ドイツ語の設定では、`1,234` が 1234 になり、解析が文字の `0.125` を 125 と読んでいました。
- **入力欄の小数点のカンマ**：ドイツ語などの設定では、オブジェクトマネージャやミニツールバーに打った `3,125` が 3125 になり、矢印の設定画面で OK を押すと矢印が動くことがありました。
- **2 桁の年**：1900 年代と読んでいました（今は 1950〜2049 年）。`26/12/24` は、いつも日が先とみなしていました。
- **`DSC/(mW/mg)` や `;2θ` のような見出し**：列名に `/` や `;` が残っていました。
- **`sigma`、`sigma_y` などの名前の列**：誤差とみなされ、描かれませんでした。
- **CSV、テキスト、Excel**：列名や、`A1, N/A, N/A` のような 1 件目のデータが失われることがあり、`Al 7075` は 2 つに分かれていました。元ファイルの読み直し（`Ctrl+4`）では、`007` が 7 になっていました。
- **Origin のファイル**：行列の欠損セルが 0 になっていました。`.opju` では、シートが 1 つにまとまり、0 の行が付き、列名がずれ、文字の列、行列、ミリ秒が失われていました。`.opj` は、パスに Windows の言語にない文字があると開けないことがありました。
- **VASP の `DOSCAR`**（非共線）：磁化を s、p、d の状態密度に足していました。**SPEC** では MCA スペクトルを測定点として読み、強度だけの **`.uxd`** では角度を無視していました。
- **f 電子を含む `DOSCAR`**：軌道ごとの状態密度が抜けるか誤っていました。今は f も読みます。**窓にドロップした VASP のファイル** では、下向きスピンとフェルミ準位が無視されていました。
- **途中に文字の行がある Excel のシート** で、その上にある数値が、何も知らせずに失われていました。残すか、除いた行数を知らせます。
- **年や数値が列名の Excel の表**（`Alloy | 2020 | 2021`）で、列名がデータの行になっていました。
- **`_x000D_` のような記号** が、Excel から読んだ文字に残らなくなりました。
- **列の種類を文字から日付や数値に変えたとき**、読めないセルが、何も知らせずに空になっていました。個数を知らせます。**元に戻す** で戻せます。
- **桁区切りのある数値**（`1,010.0`）で、列の大きな値が空になるか、列全体が文字になっていました。数値として読みます（`0,5` のような小数点のカンマもあるファイルを除く）。判断できないセルは空のまま残して警告で知らせるか、列全体を文字のまま残します。
- **表の上に測定条件がある装置のファイル**（`Width,12.5,Thickness,1.02`）で、条件をデータや列名として読んでいました。
- **表が 2 つあるファイル** で、最初の表が何も知らせずに省かれていました。省いた行数を警告で知らせます。
- **03/13/2026 のような日付** は、月が先としか読めない行があれば、月を先に読みます。
- **`#` で始まる行** が、書き出したファイルを読み直すと失われていました。先頭の欄を引用符で囲みます。
- **列名のない Excel の表** で、最初の行が列名になり、データから消えていました。
- **名前、値、誤差の表** は、メニューから読み込むと、X、Y、Y 誤差になります。
- **小数点がカンマで、桁区切りが点のファイル**（`1.096` と `0,14` が混じるもの）で、`1.096` を 1096 ではなく 1.096 と読むか、表を誤った列に分けていました。このような `;` 区切りのファイルで、どちらか判断できない列は、文字のまま残します。

#### 失われたデータと、開けなかったファイル

- **別のワークシートを参照する式の列**：開いたときに空になることがありました。**解析 → 再計算 → 保留中の再計算リンクを今すぐ更新**（`Ctrl+Shift+U`）で値が戻ります。
- **開けなかったプロジェクト**：列のコメントに制御文字、セルに壊れた文字があるもの、25,000,000 セルを超えるワークシートがあるもの（今は保存を断ります）、`Ctrl+S` で上書きした QtiPlot の `.qti`。最初と最後のものは、開けるようになりました。
- **小数点の記号が PC と違う、古い SciDAVis 0.1.x と QtiPlot 0.9.0 のファイル**：数値が 0 や 1000 倍になっていました。`3,125` のような数値しかないファイルでは、今も PC の設定に従います。
- **「元に戻す」で戻らなかったもの**：列を文字に変えたときのエラーバー、ヒストグラム、箱ひげ図、円グラフ、ベクトル図、3D のデータ。
- **累積和など、自分の列を参照する式**：削除、切り取り、入力を「元に戻す」と、セルが空か 0 になっていました。
- **セルのコピーと貼り付け**：`Al 7075` や `Sample 1` が分かれて隣の列を上書きし、`#N/A` や `#1` で始まる行が抜け、末尾の空のセルの場所には古い値が残っていました。
- **`to_python_script`**：式の列に手で入れた値が失われる、エラーで止まる、時刻が丸められる、というスクリプトを書いていました。
- **上書きされたもの**：読み取り専用のプロジェクト、無題のプロジェクトに追加した元のファイル、壊れたプリセットのファイル。
- **書き出し**：`Data` と `data` は片方しか残らず、`fig:2.png` は空でした。ワークシートの印刷では幅に入らない列と長い文字が、TeX の表では `%` から後ろが失われていました。
- **ワークシート**：プロパティの OK で 100 万行を超えた行が消え、下方向へのコピーは選んでいない列にも書き込み、曲線を棒に変えるとエラーバーが消えていました。
- **Python から**：`True` / `False` が空のセルになり、DataFrame の同じ名前の 2 列は片方しか残りませんでした。
- **フォルダと同じ名前の窓**：閉じると、一覧からフォルダが消えていました。
- **環境設定**：言語と一緒に変えた設定が失われていました。見ただけのグラフの体裁が、新しいグラフの既定になっていました。
- **ノート**：**選択範囲を削除** と、開いた直後の「元に戻す」で、本文がすべて消えていました。
- **Origin のファイルを取り込んだ後**：自分の `Book1` への操作が、取り込んだ `Book1` に向くことがありました。
- **設定画面とテンプレート**：3D の設定、軸の題、書式、範囲、項目名が、失われたり、ほかの軸に写ったりしていました。テンプレートでは、名前の `_` が `-` に変わり、設定の一部が失われていました。
- **日付と時刻の列**：フィルダウン、置換、何も変えずに `Enter` を押す操作で、セルに表示していない日付や時刻の部分が失われていました。
- **TeX への書き出し** が、確認せずにファイルを上書きし、数値の列にある文字を省いていました。
- **設定のインポート** の後に変えた環境設定が、終了すると失われていました。取り込んだショートカットは、再起動するまで効きませんでした。
- **`get_column(include_masked=False)`** がマスクした値も返していました。`paste_tsv` は、数値だけの 1 行目を列名にすることがありました。
- **ディスクがいっぱいのとき**、書き出しが成功と表示され、前からあった正しいファイルが壊れたものに置き換わっていました。エラーを出し、前のファイルを残します。
- **数式の列がある表から行を減らし、1.1.0 で保存したプロジェクト** が、また開けます。
- **フォルダ名に改行** が入ると、プロジェクトが開けなくなっていました。改行は取り除きます。
- **2 つの ToriGraph で同じ `.sciprj.gz` を同時に保存** すると、壊れることがありました。

#### 3D グラフ

- **軸の種類の「対数 (Log10)」**：10 のべき乗で書くだけで、対数を計算していませんでした。データが log10 の値でなければ、軸の数字は誤りです。名前を「10^n(データは log10)」に変えました。
- **自分で決めた軸の範囲**：データを直すと失われていました。目盛り、線の滑らかさ、投影も同じです。以前のプロジェクトでは、範囲をもう一度指定してください。両端を空欄にすると（Python では `"auto"`）、データに合わせます。
- **Python から**：約 1500 行を超える表で 1 点だけのピークが消えることがあり、軸の範囲の指定が効いていませんでした。
- **保存した画像**：3200 画素を超えると mm の寸法が誤っていました。スライドとコピーは画面の細かさしかなく、背景を透明にした JPEG と BMP は黒くなっていました。
- **欠損セル** まで描いていました。**リボン** は X の値の位置にありませんでした。
- **図の誤り**：針のように細い箱（**グラフ → 枠をウィンドウに合わせる** で直ります）、X が 1e-15 程度のときの空の図、Z が 1e6 程度のときの太すぎる棒、端の切れた SVG、回った `.eps`。
- **3D の設定画面**：不透明度が効かず、「カラー」のページで OK を押すとカラーマップが消え、キャンセルしても変更が残っていました。
- **X か Y が降順の行列** で、目盛りと数字が箱の内側に描かれていました。**平行投影** では軸の題が切れていました。大きさは透視投影と同じになります。
- **300 dpi の書き出し** で、軸の線が細くなりすぎ、題が数字に重なっていました。右ボタンで動かした位置も、保存されるようになりました。
- **3D の棒** が最小の値から始まっていたので、最小の棒が見えず、負の棒が上を向いていました。0 から描きます。

#### 異常終了と長い待ち時間

- メニューから開いた画面を閉じた後、ダイアログの元の窓を閉じたとき、結果のワークシートを「元に戻す」で消した後に、落ちることがありました。フォルダの中のワークシートが壊れていると、開くときに止まっていました。
- 次の操作でも落ちていました。グラフへのデータファイルのドロップ、空のファイルの読み込み、**検索** で見つからないとき、垂直カーソルを付けた複数レイヤーのグラフを閉じたとき、書きかけの文字があるまま閉じたとき、解析の画面を開いたままワークシートを消したとき。
- 10 秒から数分待たされた次の処理が、ほぼ数秒で終わります。行列のフィルタ、2 次元 FFT、ウェーブレット、10 万行の統計、1 万点の折れ線フィットとモデル比較、X が並んでいない折れ線、点の多い曲線を何本も描いたグラフの凡例。
- **XRD 解析の繰り返し**：同じグラフで行うたびに約 5 倍の時間がかかり、最後は応答しなくなっていました。前回の hkl のラベルも残っていました。
- **プロットウィザード**：列のないワークシートで追加のボタンを押すと、異常終了していました。
- **X が名前の長い表** で、セルを 1 つ直すたびに数秒かかっていました。
- **ヒストグラムと分布曲線が複数あるグラフを複製したとき**、セルを直すと異常終了していました。
- **画像を行列に読み込んでいる間に** ウィンドウを閉じると、異常終了していました。

#### グラフと画面

- **目盛りの数字、項目名、日付** が重ならなくなりました（一部を省くか傾けます）。**凡例** がデータに重ならなくなり、そのために軸やページが広がることがあります。
- **縦横比を固定した枠** は、軸、題、凡例を変えても形を保ちます。手で置いたレイヤーと、軸を連動させたレイヤーは、元の場所に戻ります。別のグラフを作っても、前のグラフの縦横比が固定されなくなりました。
- **「元に戻す」** の 1 回で、結果のセル 1 つではなく、操作全体が戻ります。データを直しても計算し直さない結果のワークシートには `[Stale]` が付きます。
- **設定したとおりに残るもの**：0° にしたラベルの角度、途中を省略した対数軸、右軸の色、図形の重なり順、等高線の太さ、列の幅。
- **プリセット**：オプションの画面で何も変えずに OK を押すと、85 mm のグラフの文字が 22 pt になっていました。ISIJ のプリセットの文字は 11/10/9 pt です（ボタンの説明は 10/9/8 pt となっていました）。
- **複数パネルの新しいグラフ** と、行列から描いたグラフは、プリセットの用紙（幅 85 mm か 170 mm）になります。自動レイアウトは、縦に並べたパネルの並びを保ちます。
- **フィットの結果の枠を置く余白**：Y 軸は 5 倍ではなく、広くても 3 倍ほどまでです。
- 低い画面でも、新しいグラフの端が切れなくなりました。
- **プロジェクトのフォルダ**：フォルダやウィンドウをドラッグすると、異常終了したり、1 つのウィンドウが 2 つのフォルダに入ったりしていました。フォルダを右クリックすると、開いているフォルダが切り替わっていました。
- **ウィンドウの改名と、フォルダの追加、改名、削除** が変更とみなされず、閉じるときに保存を確認していませんでした。
- **ノート** に書いた `<b>` のような文字が、開き直すと消えていました。
- **プロットウィザード** で、曲線とは別のワークシートの列を選べてしまい、違う列が描かれることがありました。1 つのワークシートから選ぶように知らせます。
- **日本語の表示**（値、マスク、カスタム）が、統計の機能を使った後に別の語に変わっていました。
- **スクリプトや「プロット」メニューで行った変更** が、プロジェクトの変更として扱われず、保存するか尋ねられないまま閉じることがありました。
- **グラフインスペクター** の欄に入力している途中でグラフが変わると、入力中の内容が消えていました。
- **読み込みや解析の後** に、新しい表やグラフとは別のウィンドウが前に出ることがありました。
- **切り取り** が、ほかのプログラムがクリップボードを使っているときも、セルを消していました。セルを残して知らせます。

#### スクリプトとファイルに影響する変更

- **ファイル**：文字の回転角が効くので、以前の文字が傾いて表示されることがあります。PDF の文字は正しい大きさになりました（Arial は 10 % 大きく出ていました）。Origin のシートは 1 枚ずつ別の表になります（`Book1`、`Book1@2`）。
- **知らない引数では `UserWarning` が出て**、誤った値、名前、拡張子はエラーになります。[エラー](python/API.ja.md#エラー) を見てください。
- **1 回の呼び出しが、1 回の「元に戻す」で戻ります。**
- **データから決まらないパラメータ**：`converged` が `False`（`fit_nonlinear` と `fit_surface_3d` では `ok` も）、そのパラメータの誤差が `None` になります。
- **`notice` や `notes` の付いた `None`**：無限大の統計量、値がすべて等しいデータの検定、数値で表せないオッズ比です。
- **`passing_bablok`** は 10,000 行までです。
- **`normality`**：5000 個を超えると、`is_normal` は Anderson-Darling 検定に従います。
- **`fit_linear` の `n`** は、実際に使った点の数です。除いた点は `notes` に書きます。
- **`fit_global`、`compare_datasets`、`batch_peaks`、`average_curves`** は、`curves` で指定しない限り、フィット曲線を除きます。
- **`analyze_peaks`**：以前と同じ形で計算するには、`voigt_mu=0.5` か `pearson_m=2` を指定します。`EMG` の尾の長さは `tail_tau` です。
- **`compare_models`**：指数減衰の初期値をデータから決めるようになったので、順位が変わることがあります。ほとんど改善しないモデルは、早めに打ち切ります。
- **ずらして並べた曲線**：`x_min`、`x_max` と `lookup_xy` の `x` は、元のデータの値です。X が対数軸の `quick_sigmoidal` では、傾きの名前が `dx_SlopeWidth_log10X` です。
- **`import_csv`** は、日付のある 1 行目と、列名の下の `Run,1,2` のような行を、データとして読みます。列名なら `header=True` を指定してください。
- **`import_csv` と `paste_tsv`** は、数値のすぐ上の行 `# x,y` を列名にします。
- **窓を消す呼び出し**（`close_window`、`new_project`、`undo` など）は、画面にダイアログやメニューが出ている間、エラーになります。
- **`get_info` と `inspect` の `spectrograms[].z_min`、`z_max`** は、対数の色スケールでもデータの値です。
- **`batch_clone`** は、対応する列のない曲線と、元のデータの解析結果を除き、警告で知らせます。
- **表への書き込み**（`set_cell`、`set_column`、`set_data_dict`、`paste_tsv`）は、書き込んだ行の式を外します。
- **Python で付けたグラフの題** の `s^{-1}` や `H_{2}O` は、軸の題と同じく上付き、下付きになります。
- **3D グラフ**：`.eps` を指定すると、2D と同じく PDF と警告になります。指定より低い dpi になったときは、結果に `warning` が入ります。
- **`to_pptx(replace=True)`** は、同じグラフを 1 回渡すごとに、スライドの順に 1 か所ずつ差し替えます。残った分は警告で知らせます。
- **`fit_polynomial`** が式を書くのは `show_legend=True` のときだけです。`plot_stacked_bars` で `legend=False` が効きます。`set_curve_style(y_axis=...)` は、エラーバーも一緒に移します。
- **`fit_nonlinear` と `fit_implicit_odr`** は、読めない `constraints`、`bounds`、`fixed`、初期値を、無視せずエラーにします。`fixed` に渡すのは値ではなく、true か false です。
- **`table=` と一緒に渡す `curve=`** は、その表の Y 列です。列名、0 から数えた番号、曲線の名前のどれかで指定します。
- **`paste_tsv`** は、数値だけの 1 行目をデータとして残します。列名なら `header=True` を指定してください。
- **`plot_xy` と `plot_polar` の `color=`** は、その呼び出しで描くすべての曲線に効きます。
- **並べた棒の `bar_gap`** は、棒どうしが接する値（2 系列なら 56）より小さくなりません。
- **円グラフへの `set_axis`** は、軸を表示させようとするとエラーになります。
- **`stat_mode`、`algorithm`、`paste_format` の範囲** などは、知らない語をエラーにします。
- **`install-python-sdk.ps1`** は、失敗すると終了コード 1 を返します（`-Silent` のときを除く）。
- **`arrhenius()` と `analyze_kissinger()` の `temp_in_celsius`** は、既定が `None` になりました。列の単位に従います。
- **`batch_clone`** は、計算した値、極座標の系列、行列だけのグラフではエラーになります。ほかの曲線もあれば、警告を出して複製します。
- **`save_style_preset`** は ID を返します。同じ名前の自分のプリセットがあれば、2 つ目を作らずに更新します。
- **夏時間のある地域**：夏の日付の軸の値が 1 時間変わります。以前は、切り替えの日をまたぐ積分が誤った値になるか、拒否されていました。以前の版で固定した軸の範囲や結果の表は、夏の日付で 1 時間ずれます。日本では変わりません。
- **黙って別の値に置き換えていた引数がエラーになります**：0〜1 の外の `conf_level`、`weighting` のない `weight_col`、`attach_gadget` の存在しない曲線、`mode="ref_x"` のない `ref_x`、0 以下の `sigma`、0.1〜2.5 の外の `scherrer_k`、0〜5 の外の `instr_fwhm`、知らない塗りの色。
- **`set_column()` と `set_data_dict()`** は、日付の列の種類を保ちます。以前は、新しい時刻を入れると文字の列になり、曲線が消えていました。文字にするには `mode="text"` を指定します。この 2 つと `add_column()`、`set_meta()`、`import_xlsx()` は、警告を出すことがあります。
- **信号処理の結果** に `frequency_unit` と `time_unit` が加わりました。X が秒でないとき、結果の列名は `Hz` の付かない `Frequency` と `InstFreq` になります。
- **`--headless`** で、開けないファイルや知らないオプションを渡すと、スクリプトを実行せずに終了コード 2 で終わります。使用中のパイプ名も同じです。
- **`--run-python`**：`input()` で止まったままにならず、Python が見つからないときは知らせます。出力の改行が二重になることもなくなりました。
- **ToriGraph から起動するスクリプト**（`-x`、スクリプト画面）が、pytest の入った micromamba の環境で失敗していました。起動できない `py.exe` を、Python のランチャーと取り違えていました。
- **`import_csv()`** は、省いた行やセルがあると警告（`UserWarning`）を出すことがあります。
- **`fit_label`** の名前が、フィット曲線に付きます。以前は、複数のピークの 1 つや、2 回目のフィットの帯の線に付くことがありました。
- **`new_project(force=False)`** が拒否する場合が増えます。スクリプトで行った変更と、ウィンドウやフォルダの名前の変更も、未保存として扱うためです。
- **「PowerPoint 用サイズ」で PowerPoint へ送っている間** の呼び出しは、コード -32003 で拒否されます。終わってから、もう一度実行してください。以前は受け付けた後に、変更が失われていました。

#### ドキュメント

- `app.describe_api` の説明に誤りがありました。`anova_oneway` の既定の多重比較は、Tukey ではなく Holm です。`analyze_peaks` の既定は、`PseudoVoigt` と `als` ではなく、`Gauss` と `linear` です。`paired_plot` が描くのは標準誤差で、信頼区間は描きません。論文の方法の欄を確かめてください。

## v1.1.0 (2026-12-25)

### English

#### Direct Graph Editing, `GUI 1.0.0` Inspector & Side-by-Side Workspace
- **1-click direct graph editing (`#2563EB` hover highlight & pointing-hand cursor)**: Click directly on graph elements to edit them in place via compact floating cards with Undo/Redo support:
  - **4 plot frame borders** (`Bottom` / `Left` / `Top` / `Right`): adjust From/To scale, major step, line width, inward ticks, and `Log10` scale directly from the frame edge.
  - **Tick numbers**: customize font family, font size (with optional 4-axis sync), Bold/Italic, and color.
  - **Axis and plot titles, per-curve legend rows, and text annotations**: edit title/label text alongside line/symbol style on legend rows, and rich-text annotations (`x₂`, `x²`, Greek `αβγ`) with font, size, Bold/Italic, and color controls.
- **Auto-expanding Object Manager + Live Property Inspector**: In `GUI 1.0.0`, the combined Object Manager and live Property Inspector dock opens expanded by default at a `290 px` width for immediate curve, axis, and object adjustments without extra modal dialogs.
- **Non-overlapping `Table | Graph` side-by-side tiling (`Suite 70c`)**: Automatically tiles the source table and newly created graph side by side (~38% table / ~62% graph) with no overlap, and can be triggered anytime via **Window → Arrange Side by Side** or the Standard toolbar split-view button (`split-view` duotone icon).

#### Rendering, Focus Safety, CI & Quality Assurance
- **Non-wrapping long Japanese axis titles (`Suite 220`)**: Disabled automatic `Qt::TextWordWrap` on axis titles so long CJK titles on right/top axes no longer wrap repeatedly and collapse the plot canvas.
- **Win32 mini-toolbar reactivation focus guard (`Suite 221c`)**: Guarded inline-edit reactivation focus handling on Windows so floating mini-toolbar interactions remain stable.
- **Hidden-desktop GUI QA & Windows CI parity**: Defaulted GUI verification scripts (`torigraph-dev` MCP `torigraph_launch`) to hidden-desktop execution, installed `BIZ UDPGothic` on Windows CI runners (`scripts/ci-install-biz-udpgothic.ps1`), and aligned `TORIGRAPH_PYTHON_EXECUTABLE` with Conda Python in `.github/workflows/release-windows.yml`.
- **Coverage & localization**: Expanded C++ automated regression coverage to **219 suites** (`1..221`, skipping `54` and `140`: `35` inline `1..35` + `184` modular `36..139` and `141..221`, across `148` translation units) and **`8,780` verified Japanese dictionary entries** (`libscidavis/src/i18n/ja_dictionary.tsv`). Release assets: `ToriGraph-1.1.0-win64-setup.exe`, `ToriGraph-1.1.0-win64-portable.zip`, and `SHA256SUMS.txt`.

### 日本語

#### ワンクリック直接グラフ編集・`GUI 1.0.0` インスペクタ・左右並列表示
- **ワンクリックの直接グラフ編集（`#2563EB` ホバー強調とポインタカーソル）**: グラフ上の各要素をクリックするだけで、Undo/Redo 対応のコンパクトな浮動カードから直接編集できます。
  - **4 辺のプロット枠（下 / 左 / 上 / 右）**: From/To スケール、主目盛り間隔、線幅、内向き目盛り、`Log10` を枠辺から直接変更。
  - **目盛り数値**: フォント、サイズ（4 軸一括同期オプション対応）、太字 / 斜体、色を直接設定。
  - **軸・グラフタイトル、凡例の各曲線行、テキスト注釈**: 凡例行のテキストと線/記号スタイル、およびリッチテキスト注釈（`x₂`・`x²`・ギリシャ文字 `αβγ`、フォント・サイズ・太字 / 斜体・色）をその場で編集。
- **自動展開オブジェクトマネージャ＋ライブプロパティインスペクタ**: `GUI 1.0.0` では、オブジェクトマネージャとライブプロパティインスペクタのドックが既定幅 `290 px` で展開された状態で起動し、ダイアログを開かずに曲線・軸・各要素を即座に調整できます。
- **重ならない `テーブル | グラフ` の左右並列タイル配置（`Suite 70c`）**: グラフ作成時に元テーブル（約 38%）とグラフ（約 62%）を重ならないよう左右に自動配置します。「**ウィンドウ → 左右に並べて表示**」または標準ツールバーの分割表示ボタン（`split-view` デュオトーンアイコン）からいつでも再配置できます。

#### 描画・フォーカス安全性・CI・品質保証
- **長い日本語軸タイトルの折り返し防止（`Suite 220`）**: 軸タイトルの既定 `Qt::TextWordWrap` を解除し、右軸・上軸の長い和文タイトルが意図せず多段折り返しされてキャンバスが潰れる不具合を修正しました。
- **Win32 ミニツールバー再アクティブ化時のフォーカス保護（`Suite 221c`）**: インライン編集中に再アクティブ化が起きた際のフォーカス制御を保護し、浮動ミニツールバー操作を安定化しました。
- **非表示デスクトップ既定の GUI 検証と Windows CI 整合**: GUI チェックスクリプトの既定起動を非表示デスクトップ（画面に窓を出さない起動）に変更し、Windows CI ランナーへ `BIZ UDPGothic` を導入（`scripts/ci-install-biz-udpgothic.ps1`）したほか、`.github/workflows/release-windows.yml` の `TORIGRAPH_PYTHON_EXECUTABLE` を Conda Python に統一しました。
- **テスト・辞書規模**: C++ 自動回帰テストを **219 スイート**（Suites `1..221`、`54`・`140` 欠番：インライン `35` スイート `1..35`＋モジュラー `184` スイート `36..139`・`141..221`、148 翻訳単位）へ拡張し、日本語辞書（`libscidavis/src/i18n/ja_dictionary.tsv`）は **`8,780` 項目** の検証済みエントリとなりました。配布アセットは `ToriGraph-1.1.0-win64-setup.exe`・`ToriGraph-1.1.0-win64-portable.zip`・`SHA256SUMS.txt` です。

---

## v1.0.1 (2026-12-14)

### English

#### Maintenance, Reliability & Regression Hardening (`53` New Suites: `167..219`)
- **Localization & accessibility**: Hardened live EN↔JA runtime retranslation and `accessibleName` synchronization across dialogs, dock buttons, menus, and toolbars (`Suite 183`, plus `Suites 186, 193, 205, 206, 209, 211, 214`).
- **Data import, mixed text & formulas**: Improved mixed-text export/paste, BOM stripping, comment escaping, Unicode blank-delimited pasting, CSV preamble detection, and Origin `.opj`/`.opju` date-column and formula import (`Suites 167, 174, 175, 179, 181, 211`).
- **Recalculation & OLE reload fidelity**: Fixed cross-table recalculation queues, exact table-name link resolution, scale/auto-legend healing after reload, linked top-axis spacing, and OLE graph-scope reload fidelity (`Suites 169, 191, 212, 213, 215`).
- **Fitting, statistics & PDF rendering**: Corrected weighted fit error scaling (`Suite 177`), kept `FitDialog` summary boxes compact and clear of legends across reload/recalc (`Suite 210`), fixed small-sample p-values (`Suite 173`), and fixed Japanese Arial PDF graph text rendering (`Suite 180`).
- **3D plots, auto-layout & UI/SDK fixes**: Hardened 3D framing/callouts and Arrhenius/Bode/DateTime/Double-Y auto-layout (`Suites 182, 192, 195, 197, 216, 217`), fixed undo/redo and ribbon/menu regressions (`Suites 187–218`), and synced Python SDK/RPC style-preset catalog entries with `to_pptx()` tilde path expansion (`Suite 184`).
- **Coverage**: Added **53 regression suites** (`167..219`), bringing `v1.0.1` coverage to **217 C++ suites** (`1..219`, skipping `54` and `140`, across `146` translation units).

### 日本語

#### 保守・信頼性強化（新規 `53` スイート：`167..219`）
- **バイリンガル切替・アクセシビリティ**: ダイアログ・ドックボタン・メニュー・ツールバーの実行時 EN↔JA 再翻訳と `accessibleName` 同期を強化しました（`Suite 183`、関連 `Suites 186, 193, 205, 206, 209, 211, 214`）。
- **データ取込・混在文字列・数式**: 混在文字列の書き出し/貼り付け、BOM 除去、コメントエスケープ、Unicode 空白区切り貼り付け、CSV 前書き判定、および Origin `.opj`/`.opju` の日時列・列数式インポートを改善しました（`Suites 167, 174, 175, 179, 181, 211`）。
- **再計算チェーン・OLE 再読込の忠実性**: 他テーブル間再計算のキュー処理、リンク先テーブル名の厳密解決、再読込後の軸範囲・凡例自動修復、連動上軸タイトル間隔、および OLE グラフスコープ再読込の整合性を修正しました（`Suites 169, 191, 212, 213, 215`）。
- **フィット・統計・PDF 日本語描画**: 重み付きフィットの誤差スケーリング修正（`Suite 177`）、再読込・再計算を通じた `FitDialog` 結果枠のコンパクト化と凡例回避（`Suite 210`）、小標本統計量の p 値修正（`Suite 173`）、および PDF グラフの日本語テキスト描画修正（`Suite 180`）を実施しました。
- **3D・自動レイアウト・UI/SDK 修正**: 3D 描画枠/コールアウトおよびアレニウス・Bode・日時・2 軸グラフの自動レイアウトを強化し（`Suites 182, 192, 195, 197, 216, 217`）、Undo/Redo・リボン・メニュー不具合（`Suites 187–218`）を修正するとともに、Python SDK/RPC のスタイルプリセットカタログ同期と `to_pptx()` のチルダパス展開（`Suite 184`）を行いました。
- **テスト規模**: 新規 **53 スイート**（`167..219`）を追加し、`v1.0.1` 時点で **217 スイート**（`1..219`、`54`・`140` 欠番、146 翻訳単位）となりました。

---

## v1.0.0 (2026-12-10)

> **Version numbering note**: `v1.0.0` marks the first **1.0** public major release of ToriGraph (superseding the earlier `v2.4.0`–`v3.0.1` pre-1.0 development series that still carried SciDAVis-lineage numbers).

### English

#### `GUI 1.0.0` Workspace & Localization
- **Default `GUI 1.0.0` interface**: ToriGraph now launches by default into **`GUI 1.0.0`**, featuring a context-sensitive classic menu bar (`File`, `Edit`, `View`, `Insert`, `Graph`, `Format`, `Data`, `Analysis`, `Statistics`, `Gadgets`, `Tools`, `Connectivity`, `Preferences`, `Window`, `Help`), 4-edge dockable and floatable toolbars (`Standard`, `Column`, `Format`, `ToriGraph`, `Tools`, `2D Graphs`, `Graph`, `Object Edit`), a collapsible left side rail (`Project Explorer`, `Results Log`, `Command Window`), and the `Object Manager` / `Graph Inspector` dock. Users can switch between `GUI 1.0.0` and the optional **ToriGraph Ribbon UI** anytime via **View → UI Style**, **Preferences**, or `--ui-style=<gui_1_0_0|torigraph>`, while non-persisting preview switches (`persist=false`) never overwrite saved settings.
- **Shortcut ergonomics & accessibility**: Added contextual `GUI 1.0.0` shortcuts (`Ctrl+J` for OLE PowerPoint copy with focus-aware `ScriptEdit`/`Note` routing, `Ctrl+Q` for column values on tables, `Ctrl+Y` for Nonlinear Curve Fit, `Ctrl+Shift+Z` for Redo, `Ctrl+K` for ASCII import and `Ctrl+Alt+K` for Command Palette, `Ctrl+G` for Go to Cell / Export Graph, `F4`/`F5`/`F7`/`F11`/`F12`, `Alt+1/2/3/8`, and single-key `2/3/4/6` 2D graph tools), expanded the Japanese localization dictionary to `8,714` verified entries with zero English leaks on toolbar/menu tooltips, and added disabled-reason tooltips across toolbars.
- **Documentation & Tutorial Video**: Updated the built-in `F1` Quick Guide (`manual/index.html` / `manual/index.en.html`), bilingual `README` / `docs/` hubs, and published the ~3-minute walkthrough video (`ToriGraph-1.0.0-Tutorial.mp4` on GitHub Releases `v1.0.0`).

#### Graphing, 2D/3D Rendering & Dialogs
- **`1.0.0` Journal Defaults & Snug Graph Windows**: New 2D graphs start with a 1 px square plot frame, 4 px major / 2 px minor inward ticks on all four sides, transparent canvas/layer backgrounds, Arial typography, data points drawn in front of axes, and snug graph windows fitted cleanly to layers (`fitPageToLayers`).
- **2D/3D Plots, Insets & Image Markers**: Added right-Y mapping and automatic legend/data avoidance for zoom insets on double-Y graphs, additive drop lines and stable column-backed curve labels, top-anchored error bars and labels on stacked and 100%-stacked bars, distinct stacked vs. 100%-stacked bar icons, Base64 XML persistence and `Ctrl+V` image paste for `ImageMarker`, live 3D OpenGL mesh/axis parity with export in `Graph3D`, non-overlapping fit callouts with preserved opaque backgrounds, wheel scrolling (`Shift+Wheel` horizontal, `Ctrl+Wheel` canvas zoom), and clean delimiter-trimmed multi-Y axis titles.
- **Dialog & Workflow Hardening**: Fixed `ErrDialog` and `PlotSetup` column-role handling (`yErr`/`xErr`), opened `PlotDialog` directly on the Colors/Contour tab when double-clicking spectrograms, preserved mm-page MDI geometry across `PlotDialog` Cancel/Undo, and unified X-Function dialog headers with per-link recalculation bars.

#### Worksheets, Formulas, Recalculation & Data Safety
- **Cross-table formula rewriting & `log(` migration**: Column insert, remove, and move operations automatically rewrite cross-table formula references (`col("SrcTbl/B")`, `tablecol`, `cell`) and update cleanly on Undo; added one-time `QSettings` migration for legacy `UserFunctions` `log(` formulas with `FormulaLogBase=10`.
- **Per-link recalculation (`Auto` / `Manual` / `None`)**: Independent recalculation mode per analysis/fit link (without mutating global modes), `[Stale - ...]` markers on dirty manual links, and graphless worksheet `RecalcLink` persistence across `.sciprj` reload.
- **Numeric-column mixed text & formatting**: Preserved non-numeric tokens inside numeric columns across cell edits, row insertions, sorting, copy/paste, Undo/Redo, and `.sciprj` round-trip, with automatic numeric/text paste conversion and explicit `Default`, `Decimal Places`, `Significant Digits`, `Engineering`, and thousands-separator column formats. Default new worksheet column short names follow `A, B, C, ...`, and CSV/XLSX headers populate Long Name cleanly.
- **Project/template header carries the schema version**: Saved `.sciprj` projects and templates now begin with `SciDAVis 3.0.1 project file …` (the schema version) instead of `SciDAVis 1.0.0 …`, so SciDAVis 3.0.x and earlier ToriGraph builds read the line cap/join/custom dash fields and the relative 3D zoom correctly instead of shifting the curve settings. Such older versions still interpret column formulas their own way: `log()` is not read as the base-10 logarithm and `cell(row, col)` takes their argument order.

#### Auto-Updater & Quality Assurance
- **GitHub Releases Auto-Updater**: Enhanced `AutoUpdater` with companion `SHA256SUMS.txt` / `<asset>.sha256` manifest parsing, exact asset checksum matching, 24-hour startup check throttling, `ConfigDialog` **Software Updates** controls, and **Help → Check for Updates…**; hardened `PythonAutomationServer` mid-handler client disconnect safety; expanded C++ automated regression coverage to **164 suites** (`1..166`, skipping `54` and `140`, across `93` translation units).
- **TCP RPC limits before `rpc.auth`**: When the JSON-RPC server listens on TCP (the fallback when the named pipe is unavailable), a connection that has not authenticated may send only one request line of up to 8 KiB and must authenticate within 10 s; at most 16 such connections (64 in all) are accepted. Previously every unauthenticated connection could make ToriGraph buffer up to 64 MiB, with no limit on the number of connections. The named pipe and authenticated SDK clients are unchanged.

### 日本語

#### `GUI 1.0.0` ワークスペースとバイリンガル対応
- **`GUI 1.0.0` を標準 UI として採用**: 起動時の既定インターフェースを **`GUI 1.0.0`** とし、コンテキスト連動のクラシックメニューバー、上下左右 4 辺の着脱・フローティング対応ツールバー（標準・列・書式・ToriGraph・ツール・2D グラフ・グラフ・オブジェクト編集）、左サイドレール（プロジェクトエクスプローラ・結果ログ・コマンドウィンドウ）、および右側のオブジェクトマネージャ / グラフインスペクタドックを備えました。「表示 → UI スタイル」「環境設定」、または `--ui-style=<gui_1_0_0|torigraph>` からいつでも **ToriGraph リボン UI** と切り替えられ、`persist=false` のプレビュー切替では保存済み設定を上書きしません。
- **操作性と日本語品質の向上**: `GUI 1.0.0` の文脈に応じたショートカット体系（`Ctrl+J` の PowerPoint OLE コピーとスクリプト編集時のフォーカス連携、`Ctrl+Q` の列値設定、`Ctrl+Y` の非線形フィット、`Ctrl+Shift+Z` のやり直し、`Ctrl+K` の ASCII 取込、`Ctrl+Alt+K` のコマンド検索、`F4`/`F5`/`F7`/`F11`/`F12`、`Alt+1/2/3/8`、グラフ上の `2/3/4/6` ツールなど）を整備し、日本語辞書を `8,714` 項目へ拡充するとともに無効操作の理由ツールチップを追加しました。
- **ドキュメントとチュートリアル動画**: 内蔵 `F1` かんたんガイド（`manual/index.html` / `manual/index.en.html`）および `README` / `docs/` を v1.0.0 対応へ全面刷新し、約 3 分のチュートリアル動画（GitHub Releases `v1.0.0` の `ToriGraph-1.0.0-Tutorial.mp4`）を公開しました。

#### 2D/3D 描画・グラフ機能・ダイアログ改善
- **`1.0.0` 論文既定体裁とぴったりサイズ枠**: 新規 2D グラフの既定値を 1 px 正方形枠・四辺内向き目盛り（主 4 px / 副 2 px）・透明背景・Arial フォント・軸前面データ描画とし、グラフウィンドウをレイヤー外接サイズに合わせてコンパクトに開くようにしました。
- **インセット・棒グラフ・3D・画像貼り付け**: 2 軸グラフでの拡大インセット右軸対応と凡例/データ自動回避、ドロップラインの加算適用と安定したラベル列参照、積み上げ/100% 積み上げ棒グラフの上端エラーバー・ラベルと識別しやすいアイコン、Base64 XML 保存と `Ctrl+V` 貼り付けに対応した `ImageMarker`、`Graph3D` のライブ OpenGL 描画とエクスポート一致、フィット結果注釈の自動回避と不透明背景保持、マウスホイールでのページスクロール / `Ctrl`+ホイールでのキャンバス拡大縮小を実現しました。
- **ダイアログ堅牢化**: 誤差棒ダイアログ・作図設定の `yErr`/`xErr` 判定、スペクトログラムのダブルクリック時カラー/等高線タブ直開き、`PlotDialog` キャンセル/Undo 時の mm ページ幾何保持、X-Function ダイアログのヘッダとリンク単位再計算バーの統一を行いました。

#### ワークシート・数式・再計算・データ安全性
- **他テーブル参照数式の自動書き換えと `log(` 移行**: 列の挿入・削除・移動および Undo に合わせて `col("SrcTbl/B")`・`tablecol`・`cell` などの他テーブル参照を自動更新し、旧 `UserFunctions` の `log(` 表記を初回起動時に安全に移行する仕組み（`FormulaLogBase=10`）を追加しました。
- **リンク単位の再計算モード**: 解析・フィットリンクごとに独立した再計算モード（自動 / 手動 / なし）を保持し、手動リンクの更新待ちを `[Stale - ...]` マーカーで保護するとともに、グラフを伴わないワークシート間 `RecalcLink` の `.sciprj` 保存・復元に対応しました。
- **数値列での混在文字列保持と書式設定**: 数値列に入力された注記文字列をセル編集・行挿入・ソート・コピー/貼り付け・Undo/Redo・`.sciprj` 保存を通じて保持し、貼り付け時の数値/文字列自動判定および桁区切り・有効数字・指数表記などの数値書式を拡充しました。新規表の既定列名は `A, B, C, ...`、CSV/XLSX のヘッダ行は Long Name へ格納されます。
- **保存ファイルの見出しをスキーマ版に**: `.sciprj` プロジェクトとテンプレートの先頭行を `SciDAVis 1.0.0 …` から `SciDAVis 3.0.1 project file …`（スキーマ版）に改め、SciDAVis 3.0.x や以前の ToriGraph が曲線の線端・角の結合・破線と 3D の相対拡大率を正しく読むようにした（以前は曲線の設定が順にずれた）。ただし旧版（3.0.x）で新しいファイルを開くと、列数式の `log()` の意味（常用対数）と `cell(行, 列)` の引数順は旧版の解釈になる。

#### 自動アップデータと品質保証
- **GitHub Releases 自動アップデータ**: `SHA256SUMS.txt` / `.sha256` チェックサム一覧の取得・照合、起動時チェックの 24 時間間隔制限、「環境設定」の「ソフトウェアの更新」欄と「ヘルプ → アップデートを確認…」を強化し、`PythonAutomationServer` の通信途中切断耐性を改善するとともに、C++ 自動回帰テストを **164 スイート**（Suites `1..166`、`54`・`140` 欠番、93 翻訳単位）へ拡張しました。
- **TCP RPC の認証前の制限**: JSON-RPC サーバを TCP で待ち受けるとき（名前付きパイプが使えないときの代替）、`rpc.auth` を済ませていない接続は 8 KiB までの 1 行しか送れず、10 秒以内に認証しないと切断する。認証前の接続は 16 本（全体で 64 本）まで。以前は認証前の接続 1 本ごとに 64 MiB まで受信データをため込み、接続数にも上限がなかった。名前付きパイプと認証済みの SDK クライアントの動作は変わらない。

---

## v3.0.1 (2026-12-01) *(Pre-1.0 Development Milestone)*

### Visual Defaults & Inspector
- **Transparent graph backgrounds by default**: New graphs now default to no fill (0% opacity white) for both layer and canvas backgrounds (`497c9d07`).
- **Data points drawn in front of axes**: Added a per-layer option (enabled by default for new graphs) to draw data points above axis lines and ticks; existing legacy projects without this flag open with it disabled to preserve their saved appearance (`9f219ae1`).
- **Frame-based Plot Details geometry**: Measured Plot Details position and size relative to the plot frame rather than the outer bounding box including axis labels, and sized the dialog so controls stay unclipped (`9ab3e943`).
- **Tick length controls in Graph Inspector**: Added Major and Minor Tick Length fields to the Axis tab of the Graph Inspector dock (`17a4616f`).

### Fixes
- **100% zoom export precision**: Stored the 100% zoom frame in integer pixels so exporting after Undo/Redo no longer shifts by 1 px (`ba774c3b`).

---

## v3.0.0 (2026-12-01)

### Graphing, Presets & UI
- **New scientific plot types**: Added error bands, color-mapped scatter, histogram + cumulative curve, lognormal and Gumbel probability plots, 2D density (2D histogram), and XRD pole figures (Schmidt / Wulff / MRD).
- **Default palette & custom presets**: Set `ToriGraph Standard` (black + Okabe–Ito colorblind-safe colors) as the default curve palette; added per-user editable/persistent style presets (`isij_85mm`, `lab_slide_83mm`, `slide_28pt`, `journal_2col_175mm`); updated `lab_slide_83mm` (83.3×83.3 mm, 12.9 pt Arial) to render at 140% (= 18 pt) when placed in slides.
- **Unified modern UI & built-in Quick Guide**: Streamlined the light-theme ribbon + dock workspace (narrow-width collapse/minimize, `Ctrl+K` Command Palette, 2-stage `F11` Focus HUD with slide-over worksheet drawer, keyboard navigation for mini-toolbar and graph elements, `Ctrl`+drag proportional font scaling, `Ctrl`+wheel page zoom), and bundled the bilingual `F1` Quick Guide (`manual/index.html` / `manual/index.en.html`).

### PowerPoint OLE & Zero-COM `.pptx`
- **GUI "Send to PowerPoint…" & `to_pptx()` hardening**: Added native OpenXML `.pptx` export from the GUI (`PptxExport`) and hardened Python `to_pptx()` to preserve existing PowerPoint sections, animations, and manual layout on idempotent `alt_text` updates, reject Strict OOXML, and enforce 128 MB stream / 256 MB CFB guards with safe fallback.
- **Clipboard & COM OLE reliability**: Unified PowerPoint clipboard copy (`Embed Source` + EMF + DIB + PNG) with screen-matched vector rendering, and hardened `OleServer` load/save handling for legacy DIBs, malformed EMFs, missing metadata, and abnormal-exit recovery.

### Data Import, Workbooks & Settings
- **Native `.xlsx` / `.xlsm` multi-sheet importer**: Built-in Excel workbook import without external libraries, supporting 3-row Long Name / Units / Comments detection and Excel 1900/1904 dates.
- **Multi-sheet Workbooks**: Added tabbed multi-sheet workbook windows alongside single tables.
- **Import, formula & undo robustness**: Fixed timezone-independent datetime conversion, European decimal commas, circular column formula detection, Dynamic Recalculation curve-name preservation across cell edits, and graph/curve/legend restoration on table/column Undo.
- **Settings transfer & lab defaults**: Added **Export / Import / Reset Settings** (`.ini`) and `torigraph-lab-defaults.ini` beside `ToriGraph.exe`.

### Analysis, Numerics & Python SDK
- **Fitting & materials science accuracy**: Fixed histogram bin-center X coordinates, scale-independent nonlinear/surface fit convergence & `R²`, global fit KKT boundary checks, `t`-distribution confidence intervals, tensile elastic/Considère detection, and tube-specific XRD Kα2 stripping.
- **JSON-RPC 2.0 & `torigraph` SDK**: Stabilized the 236-method (`ping` + 235 dotted methods across 12 domains) RPC surface, added `py.typed`, fixed `to_python_script()` curve index fidelity, cross-stack `app.undo()`/`redo()`, `workbook` APIs, and `app.batch()` rollback.

### Build, Updater & Quality Assurance
- **Developer workflow & verification**: Split C++ sources and `ole_test` into modular suites (`1..124` excluding `54`, 123 suites across 52 translation units), added `scripts/dev.ps1` (PCH, `sccache`, parallel CTest, MSVC ASan, `check_static_hygiene.py`, Python `pytest-xdist` + Hypothesis + visual regression), enforced single-source versioning (`check_version.py`), and pinned CI to netlib BLAS on `windows-2022`.
- **Auto-updater**: Added URL allow-list, mandatory SHA-256 verification, Windows Authenticode (`WinVerifyTrust`) checks with manual download fallback for unsigned builds, and PowerShell 7 launch compatibility.

---

## v2.4.0 (2026-11-21)

- **20 built-in materials science sample datasets**: Expanded sample datasets and multi-window project packs focusing on tensile testing, work-hardening, XRD, spectroscopy, EIS, and reliability analysis.
- **All-in-One Windows Installer**: Introduced the per-user Inno Setup 6 installer (`ToriGraph-<version>-win64-setup.exe`) bundling Qt 5 / GSL / muParser runtimes, `ToriGraph.Graph.1` OLE registration, offline `torigraph` Python wheel, `.sciprj` file association, and GitHub Releases auto-updater.
- **Materials Science Workbench & Origin Import**: Built-in `.opju` (CPYUA/ZIP) importer alongside `-DORIGIN_IMPORT=ON` (`.opj`/`.ogw`/`.ogm`/`.ogg`/`.org`), MultiPeakFit (11 profiles, 5 baselines incl. ALS), Dynamic Recalculation ("Green Lock"), and `F(x)=` worksheet formulas.
- **Bilingual UI, OLE & Python SDK Foundation**: Shipped full English / Japanese live-switchable UI (`ja_dictionary.tsv`), ribbon + Graph Inspector dock, EMF+ Dual anti-aliased OLE output with double-click parity, and the zero-dependency Python JSON-RPC 2.0 SDK (`torigraph`) with Zero-COM `to_pptx()`.

---

## Compatibility & Migration Notes / 互換性に関する注意

### English Summary
- **Default `GUI 1.0.0` workspace (`v1.0.0+`)**: New installs and first-run profiles start in **`GUI 1.0.0`** (classic menu bar + 4-edge toolbars). Switch back to the optional Ribbon UI anytime from **View → UI Style → ToriGraph UI (Ribbon)**, **Preferences**, or `--ui-style=torigraph`.
- **Worksheet `A, B, C` short names & `log(` migration (`v1.0.0+`)**: Newly created worksheets and CSV/XLSX imports use `A, B, C, ...` short names and store descriptive column headers in **Long Name**; legacy `UserFunctions` `log(` formulas are migrated once with `FormulaLogBase=10`.
- **Timezone-independent datetime conversion**: Converting between DateTime and Numeric columns (or reading DateTime as numeric in formulas) now uses wall-clock `1970-01-01 00:00` without applying local PC timezone offsets. On a JST (UTC+9) machine, numeric values converted in older builds are `0.375` days (9 hours) smaller than in `v3.0.0+` (e.g., `2024-03-01 00:00` was `19782.625`, now `19783`). Saved cell values in existing `.sciprj` files load unchanged; if you convert legacy numeric columns back to DateTime on a JST system, add `0.375` first or reconvert from the original DateTime data.
- **Histogram curve X at bin centers (`v3.0.0+`)**: Histogram curve X coordinates moved from the bin left edge to the bin center. Bar positions and axis ranges are unchanged, while curve fits (such as Gaussian peak centers), `graph.get_info` `x_min`/`x_max`, copied/exported curve data, and Data Reader readouts shift right by half a bin width.
- **Non-persisting headless & batch sessions (`v3.0.0+`)**: Running with `--headless`, default `tg.launch()`, or `batch` mode no longer overwrites your persisted GUI preferences (UI language, recent projects, default plot styles). `launch(language=...)` applies only for that session.
- **Transparent backgrounds, data-in-front & Plot Details geometry (`v3.0.1+`)**: New graphs default to transparent layer/canvas backgrounds and draw data points in front of axis lines/ticks (`setDataInFront(true)`). Legacy projects saved without this flag open with it off to preserve their appearance. Plot Details position and size now reference the graph frame rather than the outer bounding box including labels.

### 日本語（互換性に関する注意）
- **`GUI 1.0.0` の標準採用（`v1.0.0+`）**: 新規環境および初回起動時の標準インターフェースが **`GUI 1.0.0`**（クラシックメニュー＋4 辺ツールバー）になりました。従来のリボン UI を使いたい場合は、「表示 → UI スタイル → ToriGraph UI (リボン)」「環境設定」、または `--ui-style=torigraph` からいつでも切り替えられます。
- **ワークシートの既定列名 `A, B, C` と `log(` 移行（`v1.0.0+`）**: 新規ワークシートおよび CSV/XLSX 読込時の列短縮名は `A, B, C, ...` となり、元のヘッダ名は **ロングネーム**（Long Name）へ格納されます。旧 `UserFunctions` の `log(` 式は `FormulaLogBase=10` として初回起動時に一度だけ移行されます。
- **日時と数値の換算（タイムゾーン非依存化）**: 日時と数値の換算（日時列 ⇄ 数値列の型変換、列の数式で日時列を数として読むとき）は、これまで PC のタイムゾーンに依存していましたが、現在は壁時計の `1970-01-01 00:00` を基準にゾーンを使わずに換算します。日本時間（UTC+9）の PC では、旧版で日時から換算した数値は新版より `0.375` 日（9 時間）小さくなります（例：`2024-03-01 00:00` は旧版 `19782.625`、新版 `19783`）。旧版で保存したプロジェクトのセルの値は読み込んでも変わりません。旧版で日時から数値に換算して保存した列を新版で日時に戻すと 9 時間ずれた時刻になるため、必要なら数値列に `0.375` を足してから日時に戻すか、元の日時データから換算し直してください。
- **ヒストグラム曲線の X 座標（ビン中心化・`v3.0.0+`）**: ヒストグラムの曲線の点の X は、ビンの左端からビンの中心に変わりました。棒の位置と見た目、軸範囲は変わりません。曲線へのフィット（Gauss などの中心）、`graph.get_info` の `x_min`/`x_max`、曲線のデータのコピー・書き出し・データ読み取りツールの値は、半ビン分右（中心）になります。
- **ヘッドレス・batch セッションでの設定非保存（`v3.0.0+`）**: ヘッドレス（`--headless`、Python SDK の `tg.launch` の既定）と `batch` のセッションは、利用者の設定（言語、最近使ったプロジェクト、新しいグラフの既定の体裁など）を保存しません。`launch(language=...)` の言語もその起動中だけ有効になります。
- **背景透明化・データ点手前描画・プロットの詳細の枠基準化（`v3.0.1+`）**: 3.0.1 から、新規グラフのレイヤー背景とキャンバス背景は塗りつぶしなし（透明）が既定になり、データ点を軸の枠・目盛りより手前に描く設定（既定オン）が加わりました。この設定を持たない旧版のプロジェクトはオフで開き、保存時の見た目を保ちます。「プロットの詳細」の位置とサイズは、ラベルを含む全体ではなくグラフの枠を基準にした値になりました。

---

## Historical Upstream Changelog (SciDAVis)

=== Release 2.1 ===
- Qt4 support was dropped

=== Release 1.26 ===
- Added simplified and traditional Chinese translations, courtesy of Anbang Li and Wen Li
- Updated Czech translation from Pavel Fric
- some bugs were fixed

=== Release 1.25 ===
- added support for Qt 5.x;
- liborigin updated;
- some bugs were fixed;
- color picker for symbol edge and fill colors was enhanced
- Color settings are saved as hex values in .sciprj files

=== Release 1.23 - 2018-06-04 ===
- Bug fix release;
- added Python 3 support
- dropped Qt3 support
- Russian translation updated
- Origin import support updated

# The events below are more for historical reference than for recording changes in SciDAVis

# Changelog between versions 1.D1 and 1.22

=== Release 1.22 - 2017-10-22 ===
- Bug fix release;
- add calculation and display of curve integral

=== Release 1.21 - 2017-08-08 ===
- Bug fix release

=== Release 1.18 - 2017-06-21 ===
- Bug fix release

=== Release 1.17 - 2017-05-31 ===
- Bug fix release

=== Release 1.14 - 2016-07-28 ===
- Bug fix release;
- new numbering format

=== Release 1.D13 - 2016-06-05 ===
- Bug fix release

=== Release 1.D9 - 2015-11-24 ===
- Bug fix release

=== Release 1.D8 - 2014-07-23 ===
- Bug fix release

=== Release 1.D5 - 2014-02-15 ===
- Bug fix release

=== Release 1.D4 - 2014-01-25 ===
- Bug fix release

=== Release 1.D1 - 2013-12-27 ===
- Bug fix release;
- New project leader;
- new numbering format;
- version bump

# Changelog before SciDAVis 1.D1

=== Release 0.2.4, 2010-03-12 ===
Most important changes (since 0.2.3)
- Some parts of the Python API have been marked as deprecated and generate warnings when used. This
  may be a bit unusual for a bugfix release; on the other hand, they won't be removed any time soon
  and inserting the deprecation warnings now will give everyone as much time as possible for getting
  accustomed to the API we're moving towards.
  Most prominently,
    Table.cell(column,row) and
	 Table.setCell(column,row,value)
  are deprecated in favour of
    Table.column(column - 1).valueAt(row - 1) and
    Table.column(column - 1).setValueAt(row - 1, value)
  (note that the column/row INDICES DIFFER BY ONE!); the same goes for
    Table.text(c,r) -> Table.column(c - 1).textAt(r - 1) and
    Table.setText(c,r,text) -> Table.column(c - 1).setTextAt(r - 1,text).
  This serves multiple purposes. It simplifies the interfaces by grouping all functionality specific
  to a certain column in the Column class; it allows column objects to be stored and passed around;
  and it moves from the unconventional 1-based indexing to the more conventional 0-based indexing.
  Future additions to the API will increasingly make use of the columns-as-objects paradigm.
- lots of bugfixes, again including crashes
- fixed compatibility issues with Qt 4.6 and SIP 4.9
- performance improvements
- substantially improved support for plots involving date/time data
- added two Czech translations: a default one by Pavel Fric (feedback requested via
  http://fripohled.blogspot.com) and an alternative one by Jan Helebrant
- updated Spanish translation, thanks to Mauricio Troviano; Brazilian Portuguese translation, thanks
  to Fellyp do Nascimento; and German translation
- fixed and extended many parts of the API for Python scripts, including the new methods
    Layer.pickPoint()
	 MDIWindow.clone()
	 Folder.save(filename)
	 newGraph(string)
	 Layer.printDialog()
	 Graph.printDialog()
	 Layer.setRightTitle(string)
	 Layer.setTopTitle(string)
	 Layer.grid() # => returns an instance of the new class Grid
	 Layer.insertFunctionCurve(formula,from=0,to=1,points=100,title="")
	 Layer.insertPolarCurve(radial_formula,angular_formula,from=0,to=2*pi,parameter="t",points=100,title="")
	 Layer.insertParametricCurve(x_formal,y_formula,from=0,to=1,parameter="t",points=100,title="")
	 Matrix.recalculate()
  the constants QwtPlot.yLeft, QwtPlot.yRight, QwtPlot.xBottom, QwtPlot.xTop for specifying axes
  and the Grid class
- multiple graphs can have active tools simultaneously
- based on user feedback, the default behaviour when importing ASCII files has been changed to
  interpret the data as numeric (only applies to fresh installations of SciDAVis)
- automatic resizing of table rows for multi-line cells intentionally dropped, because this seems
to be rarely needed and has a huge impact on performance for large tables

=== Release 0.2.3, 2009-07-05 ===
Most important changes (since 0.2.2)
- fixed many more bugs, including various crashes
- performance improvements
- improved pasting of cells from OpenOffice.org Calc and KSpread into tables
- Brazilian Portuguese and German translations improved
- Some build system fixes for building on MacOS X Tiger and detecting lupdate-qt4/lupdate
- now also compatible with Qwt 5.2.0
- main window remembers size from the last session instead of always displaying maximized
- added the following methods to the Python interface:
    MDIWindow.name()
	 MDIWindow.setName(string)
	 Note.text()
	 Note.setText(string)
	 Note.executeAll()
	 Note.setAutoexec(bool)
	 Note.exportASCII(filename)
	 Note.importASCII(filename)

=== Release 0.2.2, 2009-04-19 ===
Most important changes (since 0.2.1)
- added Brazilian Portuguese translation by Fellype do Nascimento
- fixed opening of legacy files with non-numeric data
- fixed various crashes
- fixed importing of numeric data as new rows or overwriting the current table
- fixed various issues with invalid/empty cells
- implemented a more sophisticated file-saving protocol, which is supposed to
  protect against data loss in the event of a system crash shortly after saving
  the file; see
  http://bugs.launchpad.net/ubuntu/+source/linux/+bug/317781/comments/54
- performance improvements
- Python function Table.importASCII() reimplemented, which was missing in
  SciDAVis 0.2.0 and 0.2.1.

=== Release 0.2.1, 2009-03-09 ===
Most important changes (since 0.2.0)
- fixed saving of project files with function/fit curves
- fixed opening of backup copy on discovery of a corrupt project file
- Spanish translation update by Mauricio Troviano
- fixed several regressions introduced by the table/matrix rewrites in 0.2.0
- added per mille and per ten thousand signs to SymbolDialog
- compatibility problems between SIP versions triggers a warning instead of a
  crash (happens sometimes when SIP version at runtime differs from the one
  used at compile time)

=== Release 0.2.0, 2009-02-14 ===
Most important changes (since 0.1.4)
- multi-level undo/redo for all operations on
  tables and matrices
- many operations on tables and matrices now support
  non-contiguous selections
- the important options/controls for matrices
  and tables are now integrated in a sidebar
  of control tabs which make working with
  column or matrix based data much more
  convenient (almost no more opening and closing of
  dialogs necessary)
- tables now support different formulas
  for each cell
- numeric values are now stored independent of
  their textual representation, i.e., you don't
  lose data when hiding decimal digits
- formula edit mode: tables feature a new
  mode which allows the user to individually edit
  the formula for each cell 
- invalid cells: tables now mark cells without
  input as invalid rather than treating them
  as 0; these cells are ignored in plots
- date/time values are now internally stored
  as QDateTime objects which opens up many
  new possibilities of date/time manipulation 
  using PyQt/Python scripting
- many bug fixes

=== Release 0.1.4, 2009-02-08 ===
Most important changes (since 0.1.3)

- Weighted linear and polynomial fits required actual weights
 (1/sigma^2) to be specified in place of standard errors, while all others
 (as well as error bar plots) needed the standard errors themselves.
 Solution:  Switched everything to using standard errors, eliminating the term
				"weighting" from the GUI and most of the source code.
 Rationale: Avoid confusion for users, especially given the previous
				inconsistent treatment of the matter. Avoid confusion for
				devs. Arbitrary weights don't work naturally with non-linear fits;
				and they almost certainly lead to nonsensical error estimates of
				results (unless you _really_ know what you're doing, in which case
				you can simply specify 1/sqrt(weight) as standard error).

- Fixed estimation of parameter errors in case of non-linear fitting with
  unknown Y errors.

- Fixed computation of R^2 in case of known Y errors.

- Fixed handling of parameters in fit curve formulas as well as constant
  fit parameters; both of which used naive string-substitution; i.e. if
  you used parameter names which appeared elsewhere as substrings of other
  parameter names or functions, you'd get weird errors. Unfortunately, the fix
  makes non-linear fitting with user-supplied formulas a bit slower; hopefully,
  we'll come up with a Really Good Solution(tm) for one of the next major
  releases.

- Fixed problem with FFT filters which could lead to incorrect results:
  Cutoffs could fall between real and imaginary part of a Fourier component,
  producing a reduced amplitude and bogus phase at this point.

- Fixed crash when creating bargraph with errorbars.

- New Russian translation by f0ma.

- Ported the hack that prevents axes gaps in graph vector exports
  (eps, pdf, svg) from QtiPlot.

- Numerous small tweaks and bug fixes.

=== Release 0.2.0-beta1, 2008-08-10 ===
Most important changes (since 0.1.3)
- multi-level undo/redo for all operations on
  tables and matrices
- many operations on tables and matrices now support
  non-contiguous selections
- the important options/controls for matrices
  and tables are now integrated in a sidebar
  of control tabs which make working with
  column or matrix based data much more
  convenient (almost no more opening and closing of
  dialogs necessary)
- tables now support different formulas
  for each cell
- numeric values are now stored independent of
  their textual representation, i.e., you don't
  lose data when hiding decimal digits
- date/time values are now internally stored
  as QDateTime objects which opens up many
  new possibilities of date/time manipulation 
  using PyQt/Python scripting

Known issues (to be fixed until 0.2.0 stable):
- the Python bindings for the new table
  features are not finished yet
- there is currently no way to display which
  formula has been assigned to which cell
  in a table
- the date/time column functionality has
  not been completely integrated and may
  lead to empty plots in many cases

=== Release 0.1.3, 2008-04-19 ===
Most important changes (since 0.1.2)
- page orientation for PDF/EPS export can now be chosen manually
- executing script code now gives a visual feedback
- new Windows installer
- many improvements to make compilation and Linux packaging easier
- fixed graph duplication
- fixed unnecessary graph rescaling
- several other bugs fixed

=== Release 0.1.2, 2008-02-03 ===
Most important changes (since 0.1.1)
- fixed crash when changing the type of a curve
- fixed crash when plotting an empty table
- fixed the fit wizard which did not accept function definition
- fixed pasting into tables
- fixed some other minor issues

=== Release 0.1.1, 2007-12-21 ===
Most important changes (since 0.1.0)
- several bugs fixed

=== Release 0.1.0, 2007-08-05 ===
Most important changes (since QtiPlot 0.9-rc2):
- improved handling of custom decimal separators
- many improvements/additions to Python scripting
- improved user interface: restructured menus and tool bars, several restructured dialogs
- script window removed since notes offer the same capabilities
- more stable project loading/saving
- easier ASCII import/export, improved appending of projects and Origin graphs
- lots of small improvements and bug fixes
- export to eps and pdf without large white borders
