# Changelog — ToriGraph

All notable changes to **ToriGraph** (a derivative of SciDAVis) are documented below.
The historical upstream SciDAVis changelog is preserved at the bottom of this file.

---

## Unreleased

### English

Corrections found in a review of 1.1.0. Each item names the data or settings that were affected.

**If you use ToriGraph for published work, check these first:**

- **Fits calculated again** after a change in the data, and **curves shown with an offset or normalised** → [All analyses](#all-analyses)
- **Tensile curves with unloading**; Young's modulus in Python for stress in ksi, psi, kN/mm² or kgf/mm² → [Tensile tests](#tensile-tests)
- **Weibull, Kaplan-Meier and two-way ANOVA** with gaps or unread status words → [Statistics](#statistics)
- **Peak areas, peak shapes and statistical weighting** → [Fitting and peaks](#fitting-and-peaks)
- **Fine heat maps, labels at lines or peaks, error bars from text cells** → [Figures](#figures)
- **Formula columns that use another worksheet** (perhaps empty) → [Lost data](#lost-data-and-files-that-did-not-open)
- **Imported files**: first row, decimal commas, two-digit years → [Import](#import)
- **3D graphs with a "logarithmic" axis** → [3D graphs](#3d-graphs)

#### Lost data and files that did not open

- **Formula columns that use another worksheet** were emptied on opening if that worksheet came later in the file, and saving stored the empty column. The formula is kept: **Analysis → Recalculation → Recalculate Pending Links Now** (`Ctrl+Shift+U`) brings the values back.
- **A control character in a column comment**, or a broken character in a cell, made a file that could not be opened. Projects with such a comment open again.
- **Worksheets of more than 25,000,000 cells** were saved to a project that could not be opened. Saving is now refused, and the old file is kept.
- **QtiPlot `.qti` files** were overwritten by `Ctrl+S` with a file that did not open. It now asks for a new name, and the overwritten files open again.
- **A damaged worksheet inside a folder** made ToriGraph hang on opening.
- **Old SciDAVis 0.1.x and QtiPlot 0.9.0 files** with the other decimal sign than your PC: numbers became 0 or 1000 times too large. If a file holds only numbers such as `3,125`, the setting of your PC still decides.
- **Undo did not bring back** error bars, histograms, box plots, pie charts and vectors after a cell or column became text or a date, the curves of a closed worksheet that also had a histogram, or the data of a 3D graph.
- **Exporting all tables or graphs** kept only the last of names that differ only in case (`Data`, `data`).
- **Worksheets and matrices printed or saved as PDF** lost the columns beyond the page width and the end of long texts.
- OK in Worksheet Properties cut tables of more than 1,000,000 rows, and changing a curve to bars, or back, deleted its error bars.
- Fill Down and formulas for a selection also wrote to columns that were not selected.
- Saving overwrote read-only projects and, after appending a project to an untitled one, the appended file.
- An output name with `:` (such as `fig:2.png`) left an empty file but reported success.
- From Python, `True` / `False` were stored as empty cells, and of two DataFrame columns with the same name only one was kept.
- **Delete Selection** in a note deleted the whole note, and Undo in a note that had just been opened emptied it.
- After importing an Origin project, commands for your own `Book1` could act on the imported table of that name.
- Dialogs lost settings: the 3D settings kept only the tab and axis on screen, the axes dialog could write the title and number format of the bottom axis onto the left one, and OK on "Special Ticks" removed the category names.
- The Object Manager wrote back rounded axis limits and, with "All Panels", copied one panel's range to the others.
- TeX export of a table lost everything after a `%` in a row and garbled Japanese text.
- Templates changed `_` in column names to `-`, lost some table, matrix and axis settings, and gave batch plots without curves. A damaged preset file was overwritten.

#### 3D graphs

- **The axis type "logarithmic"** never took the logarithm; it only numbers the axis with powers of ten. With data that are not log10 values already, the numbers on the axis are wrong. It is now called "10^n (data are log10)" and no longer goes back to linear by itself.
- **Axis ranges that you set** went back to the range of the data when a cell was edited. They now stay; to follow the data again, leave both limits empty in the 3D settings. In older projects, set the range once more.
- **Other settings changed by themselves**: ticks, smooth lines, projection, and the preference "Autoscaling" when off. Grid lines of new graphs are now black, as their setting says.
- **The box turned into a needle** after a change of an axis range. A graph saved like this is repaired with **Graph → Fit frame to window**.
- **Very small X values** (about 1e-15) gave an empty picture, and **bars with large Z values** (about 1e6) filled all of it.
- **Missing cells** and points where a function has no value were drawn, and **ribbons** were evenly spaced instead of standing at their X values.
- **SVG files** had the right side cut off and tiny points, and `.eps` files from Python were turned by 90°.
- Bars, crosses and cones are now sized relative to the box, so old graphs can look a little different.

#### Results that were wrong and are now right

##### All analyses

- **Fits calculated again after a change in the data** (automatic for fits from menus and dialogs) did not use the weights, fixed values, bounds and range of the first fit. In older projects make the fit again once.
- **Curves shown with an offset, or normalised to 0-1**: nearly all analyses used the shifted or normalised values.
- **Values written into a formula column** by Replace, Delete, Cut, Normalize Selection, row numbers or Python were lost at the next recalculation.
- **Masked cells in a column of weights or errors** were still used. The point is now left out.

##### Tensile tests

- **Curves with unloading and reloading**: the work-hardening values were wrong (in our example the Hollomon n was 0.139 instead of 0.068), and the analysis could stop with "fractured". The loops are now left out, with a warning.
- **`youngs_modulus_gpa` in the Python result** was wrong for stress in ksi, psi, kN/mm² or kgf/mm². MPa, GPa, kPa and Pa were right.

##### Statistics

- **Weibull analysis** counted a row with an empty, masked or unknown status as a failure. **Kaplan-Meier** did not know words such as `Failure` and `Censored` and drew S = 1 throughout.
- **Two-way ANOVA**: F and p were wrong when a combination of the two factors had no data. The main effects now use Type II sums of squares in this case.
- **Two-sample t-test against a difference other than 0**: "Diff − H0" and its confidence interval did not subtract H0. t and p were right.
- **Quantile regression** below 0.01 or above 0.99 used 0.01 or 0.99 without saying so.
- **Passing-Bablok regression** could differ slightly between data with decimals and the same data as whole numbers.
- **Statistics on Rows** (menu) included the X and error columns.

##### Fitting and peaks

- **Statistical weighting (1/|Y|)**: when the largest |Y| was 1 or more, all points with |Y| < 1 got the same weight, so the fit depended on the unit of Y. Y = 0 now gets the weight of the smallest other |Y|.
- **Peak integration** (areas, area percent, centroids) added the noise of the baseline, more so the longer the baseline (area 16.7 instead of 16.0 in our example), and shifted the centroid. Fitted peak areas are not affected.
- **`PseudoVoigt`, `Voigt` and `PearsonVII`** in `analyze_peaks` and Batch Peak Analysis: the shape was held at μ = 0.5 or m = 2 without notice, so widths, heights and areas were wrong for other shapes. One shape for all peaks is now fitted. In the Peak Analyzer you still choose this yourself.
- **Nonlinear Curve Fit with two or more peaks**: Auto Guess gave every peak the same starting values, so the centres could be wrong. Themes saved with `ExpDecay1` or `ExpGrowth` loaded `Boltzmann`.
- **Fits with bounds** that were very wide, or with a true value at or near a bound, could report a wrong value as converged.
- **`compare_datasets` and global fits from Python** without `curves` counted an existing fit curve as data.
- **Two curves with the same Y but different X columns**: an analysis of the second silently used the first. In Python this is now an error.
- **Fits whose parameters the data cannot determine** (a peak on a flat line, or `a*b*x`) were reported as converged, with errors of 0 or meaningless ones. So was logistic regression of completely separated groups. Multiple regression gave too small errors for collinear predictors.
- **Standard errors** were wrong or missing in 3D surface fits with very small or large X and Y, depended on the unit of Y for the breakpoint of piecewise fits, and could be wrong, like the centre, for peaks beyond about X = 5e6.
- **Implicit (ODR) fits** could report a wrong ellipse as converged when the scales of X and Y differed by 1000 or more, when the points covered only a short arc, or with your own formula without initial values. With poor starting values a circle could become a huge one.
- **`EMG` and `Asym2Sig` in the Peak Analyzer**: the length of the tail, which is not fitted, was 1.2 in X units whatever the width of the peaks. The default is now half the typical peak width.
- **Numbers that could not be read in a dialog** were skipped or taken as 0 in the Kissinger analysis (which also mixed up the following pairs), the Peak Analyzer and the implicit fit.
- **Very small numbers** (about 1e-9 and below, such as lengths in m or currents in A) could give wrong values, no peaks or an empty plot in many tools.

##### Signals, curves and column formulas

- **Column formulas**, function curves and fit formulas: `erfz` and other special functions gave an empty cell where the result is practically 0, so sums became empty too. `asinh` and `atanh` were wrong for large negative or very small numbers (`asinh(-3e7)` gave -18.02, not -17.91), and `round` for more than 15 decimals (`round(1.6e-19,22)` gave 0).
- **Renaming a column to `e`, `pi`, `i` or `j`**: formulas that used it silently took the constant or the row number instead.
- **Formulas that use the rows above in their own column**, such as a running sum, did not see the values just calculated.
- **FFT of evenly spaced data in descending X**: the phase was wrong. The amplitude was right.
- **2D Gaussian filter** with sigma above about 21 smoothed too little, as did the 2D median filter with a radius above 32. **Decimation** by a factor above 32 let false signals through.
- **Integration between limits that are not data points** stopped at the last points inside them (area 16 instead of 18 in our example).
- **Gadgets**: the EC50 of Quick Sigmoidal was wrong on a logarithmic X axis. Quick fit, quick peaks, rise time, FFT, derivative and interpolation left out points above or below the box. Image profile and 2D integration counted empty cells as 0. Cursors showed a value beyond the end of a curve. Intersections used shifted or normalised curves as shown.
- **Find Y at X** in the dialog gave a value between the branches of a loop. It now lists one per branch.
- **Mean of several curves**: the SD was 0 where only one curve had data; now it is empty.
- **Convolution and deconvolution** of worksheet columns added rows at the end, with a false spike.
- **Moving a function curve up or down** with Translate changed only the last term of its formula.
- **IIR filter**: a cutoff below 1/2000 of the sampling rate was raised without notice (at 1000 Hz, 0.02 Hz became 0.5 Hz), and one just below half the sampling rate was lowered.
- **FFT, correlation and convolution of worksheet columns**: empty cells counted as 0 and masked cells as data. FFT of a curve with an explicit interval had a shifted frequency axis when Y cells were empty.
- **Convert to Matrix and ternary plots** used the digits shown (usually 6) and 0 for empty cells. Empty cells and text pasted into a matrix also became 0.

##### Figures

- **These curves did not follow edited data**: normal, log-normal and cumulative curves over a histogram, and the band and difference curve of `fill_between`. In older projects make them again.
- **Histograms and 2D histograms**: a value on a bin edge could be counted in the bin below, for example 0.3 with bins of 0.1. Plot Details could also drop the smallest value.
- **Error bars from a text column** (cells such as `±0.5`) showed the row number as the error.
- **100 % stacked bars from Python** had an axis up to 136 % or more.
- **Box, violin and histogram plots from Python** left out the first group of data given in the call without `cols`.
- **Labels that name a line, an arrow or a peak** (Bland-Altman, PCA, XRD hkl, 2D peaks, significance brackets) were moved away from it by style presets and Automatic Layout.
- **Heat maps** were drawn up to 1/8 of a cell out of place, images made of colour blocks and correlation matrices 1/4 of a cell.
- **Exported heat maps and contours of fine matrices** lost single cells and small peaks (only 42 of 121 cells were left in our test), and PDF changed the colours a little. Export such figures again.
- **Contour, heat map and 3D surface from XYZ columns**: the map turned into stripes when X and Y had very different ranges.
- **Masked cells** were used in maps from XYZ columns, in Q-Q, Pareto, polar, ternary and grouped box plots from the menus, in the colours of colour scatter plots, and in curves normalised to 0-1. Q-Q and Pareto also used only the digits shown.
- **Another worksheet of the project** could be drawn by stacked bars and areas, bubble, scatter matrix, grouped box and polar plots when a graph, matrix or note was active. Multi-panel and bubble plots ignored selected rows.
- **Confidence ellipse of a curve on the right axis** was drawn on the left axis and changed its range.
- **Kaplan-Meier curves** were drawn with slanted lines instead of steps, and **fit curves on a logarithmic X axis** as a straight line over the first decades. The numbers were right. Make old Kaplan-Meier graphs again.
- **After editing data**: the legend of a pie chart kept the old names and percentages, new category names were lost on reopening, and one of several panels with a shared axis could change its range unnoticed.
- **Tick numbers** on a narrow range could be rounded to wrong values (60000, 60000, 60001 for steps of 0.5). The format Engineering divided the numbers without saying so (1500 was shown as 1.5, now 1.5k).
- **Date axes that show only the date** had their ticks at 21:00 in Japan. **Stacked bars** placed rows without X at the row number. **Stacked areas** did not start at 0.
- **Points of Bland-Altman, PCA, Arrhenius and some other analysis graphs** were joined by a line until reopening.
- **VASP band structure dialog**: the example k-point positions and labels were drawn unless you removed them.
- **3D graphs from Python**: single peaks could vanish in tables of more than about 1500 rows, axis ranges were ignored, and `to_python_script()` always wrote the first three columns as a scatter plot.

##### Import

- **The first data row taken as names**: a row such as `RT,250,300` below the names (and units), or the first line of a log without a header that starts with a date or time.
- **Decimal commas**: with Japanese or English number settings, `0,125` was read as 125 when it was pasted or converted from text. With German settings, `1,234` was read as 1234.
- **Dates with a two-digit year** were put in the 1900s (now 1950 to 2049), and `26/12/24` was always read with the day first. The whole column now decides the order.
- **Columns named `sigma`, `sigma_y` and the like** were taken as errors of the column before and left out of plots.
- **CSV, text and Excel**: names were lost when the first data row was all missing or a column of remarks had no name, a first record such as `A1, N/A, N/A` was dropped, and tab-separated text such as `Al 7075` was split at the blank.
- **Reading the source file again (`Ctrl+4`)** did not use the options of the first import: `007` became 7, and a data row could become the names.
- **Origin files**: missing cells of a matrix became 0. From `.opju`, sheets were merged, rows of 0 could follow the data, names could go to wrong columns, text columns and many matrices were not read, and times lost their milliseconds.
- **VASP `DOSCAR`**: for non-collinear runs, the magnetisation was added to the s, p and d densities. Reading stopped at values such as `0.1234-102`.
- **SPEC files**: MCA spectra (`@A`) were read as scan points. **`.uxd` files** with counts only: the angles were ignored.

#### Crashes
- After messages or dialogs opened from a menu, with a dialog taller than the screen, on closing the graph or worksheet of an open dialog, and on new work after undoing a result sheet.

#### Graphs and windows
- **Tick numbers, category names and dates** no longer print over each other: some are left out, names are turned, and dates can drop the time.
- **Undo** takes back a whole action. Result sheets used to need one step per cell or column, and large ones could not be undone completely.
- **Legends and result boxes** no longer cover bars or data, or leave the frame. For this, an axis can become longer, and the legend of a bar graph can move to the right of the frame and widen a page set in mm.
- **Titles** longer than their axis are drawn in full if the layer has room. Superscripts work with a line break and in colour bar titles. Paper presets change `(MPa)` to `/ MPa` only for units, not `Yield (theoretical)`.
- **OK in the unchanged options** made 85 mm graphs with 22 pt text after the next start.
- **Kept as you set them**: a fixed frame shape when titles or ticks are changed from Python, a logarithmic axis with an axis break, the right axis colour in Paste Format, the order of arrows, texts and images, contour widths such as 1.2, the axes of a pole figure, and column widths.
- **After an edit**, a filtered signal keeps its result worksheet and the columns you added. Residuals, peak integration and parameter worksheets are not recalculated; their label shows `[Stale]`.
- The Pareto chart names its bars (new column `Category`) and numbers its percent axis. Contour lines no longer cover the maxima of a small pole figure. The scatter matrix draws points and names the columns it leaves out.
- The "Zero-Crossed Axes" frame keeps the right and top axes that curves use, "From Current Graph" stores the right frame, and boxes and whiskers in SD or SE are no longer cut off.
- Plot buttons, curve calculations and 3D graphs that gave nothing now say why.
- "Print All Plots" has no blank first page and follows the page range, and prints have the background colour of the page.

#### Changes that can affect your scripts and files

##### Files and pictures

- **Text angles are now drawn.** They were stored but had no effect, so texts in old projects can appear turned (degrees counterclockwise).
- **Text in PDF has its true size.** Arial was about 10 % too large and Yu Gothic UI too small, so new PDFs differ from old ones.
- **PDF, SVG and EMF files with heat maps are larger**, because they keep the fine cells (EMF up to 17 MB in our tests).
- From Origin files, each sheet becomes a table of its own (`Book1`, `Book1@2`). Labels in `.opj` files go to Long Name and units instead of the comment.
- Multi-line titles saved by this version show `&#10;` in older versions.

##### Python: errors, warnings and Undo

- **Unknown parameters give a `UserWarning`**; they used to be ignored silently. The call is still carried out, but a script that turns warnings into errors stops there. In RPC results see `param_warnings`.
- **One call is one undo step** (in `app.batch`, one per command). A script that calls `app.undo()` several times to take back one call now undoes too much.
- When `ok` is `False`, or `export` to an image, SVG or EMF fails, you now get the reason.
- Wrong input that used to be ignored or corrected is now an error: unknown models, names in `shared_params`, file extensions, codecs and styles, values out of range or of the wrong type, a text column as errors, a `to_pptx` path without `.pptx`, too few different X values for `fit_polynomial`, a worksheet of more than 25,000,000 cells in `save_project`, and in `app.call` a window under the wrong name (`name` instead of `table`).
- Other new warnings are listed in the [Python API reference](python/API.md#errors).

##### Python: fits and analyses

- When the data do not determine a parameter, `converged` is `False` (in `fit_nonlinear` and `fit_surface_3d` also `ok`), its error is `None`, and `convergence_message` names it.
- With too few points, `fit_implicit_odr` raises an error (it returned zeros), and `compare_models` lists the model last with the reason.
- `n` of `fit_linear` is the number of points used. `fit_linear`, `fit_polynomial` and `weibull` return `notes` when points were left out.
- `fit_global`, `compare_datasets`, `batch_peaks` and `average_curves` leave out fit curves and plotted functions unless you name them in `curves`.
- `analyze_peaks` and `batch_peaks` fit the shape of `PseudoVoigt`, `Voigt` and `PearsonVII`. For the old behaviour give `analyze_peaks` the value `voigt_mu=0.5` or `pearson_m=2`. The tail of `EMG` peaks is half the typical peak width unless you give `tail_tau`.
- Exponential decay fits with two or three terms take their start values from the data, so a model comparison may rank differently.
- For curves shown with an offset, `x_min`, `x_max` and the `x` of `lookup_xy` are now values of the data.
- On a logarithmic X axis `quick_sigmoidal` names the slope `dx_SlopeWidth_log10X`.

##### Python: tables and graphs

- `import_csv` keeps a first row that starts with a date or time, and a row such as `Run,1,2` below names and units, as data. Use `header=True` if the first row holds names.
- `set_cell`, `set_column`, `set_data_dict` and `paste_tsv` remove the formula from the rows they write. `get_meta` returns `Label` for a label column, not `None`.
- `set_page_size` can fix the frame with `frame_width` and `frame_height` (mm). `to_python_script()` uses this, so the redrawn frame has the same size.
- `set_3d_options` keeps a range `[min, max]` when the data change; `"auto"` follows them.
- In `inspect`, `tick_labels` holds `""` for labels that are not drawn and a line break in two-line dates.
- These are no longer ignored: `rows` or `cols` alone in `merge_graphs`, `z_min` or `z_max` alone in `set_colorbar` and `plot_color_scatter`, `legend=False` in `plot_stacked_bars`.
- `set_curve_style(y_axis=...)` also moves the error bars. `fit_polynomial` writes the equation on the graph only with `show_legend=True`. `share_x` / `share_y` give the panels one common range.

#### Documentation
- New: a short README, a cheat sheet and a Python API reference.
- `app.describe_api` was wrong: `anova_oneway` without `posthoc` uses Holm's test, not Tukey's; `analyze_peaks` uses `Gauss` and `linear` by default, not `PseudoVoigt` and `als`; `paired_plot` draws means with standard errors and a p value, no confidence interval. Correct your description of the method if you relied on this.

### 日本語

1.1.0 を見直して見つけた誤りの修正です。影響を受けるデータや設定を、項目ごとに書きました。

**ToriGraph の結果を論文などに使った方は、まず次の項目を確かめてください。**

- **データを直した後に計算し直されたフィット**と、**ずらした曲線や正規化した曲線の解析** → [解析全般](#解析全般)
- **除荷を含む引張試験**と、応力が ksi、psi、kN/mm²、kgf/mm² のときの Python のヤング率 → [引張試験](#引張試験)
- **ワイブル、Kaplan-Meier、二元配置分散分析**で、データに空きや読めない語があるもの → [統計](#統計)
- **ピークの面積と形、統計重み** → [フィットとピーク](#フィットとピーク)
- **細かいヒートマップ、線やピークを指すラベル、文字の列から付けたエラーバー** → [図](#図)
- **別のワークシートを参照する式の列**：空になっていることがあります → [失われたデータ](#失われたデータと開けなかったファイル)
- **読み込んだファイル**の 1 行目、小数点のカンマ、2 桁の年 → [読み込み](#読み込み)
- **軸の種類を「対数」にした 3D グラフ** → [3D グラフ](#3d-グラフ)

#### 失われたデータと、開けなかったファイル

- **別のワークシートを参照する式の列**：参照先がファイルの後ろの方にあると、開いたときに値が消え、保存すると空の列が残りました。式は残っているので、**解析 → 再計算 → 保留中の再計算リンクを今すぐ更新**（`Ctrl+Shift+U`）で値が戻ります。
- **列のコメントに入った制御文字**や、セルの壊れた文字があると、保存したファイルを開けませんでした。コメントが原因のプロジェクトは、開けるようになりました。
- **25,000,000 セルを超えるワークシート**：保存したプロジェクトを開けませんでした。今は保存を断り、元のファイルを残します。
- **QtiPlot の `.qti` ファイル**：`Ctrl+S` で、開けないファイルに上書きしていました。今は新しい名前を尋ね、上書きしたファイルも開けます。
- **フォルダの中のワークシートが壊れたプロジェクト**：開くと応答しなくなっていました。
- **小数点の記号が PC の設定と違う、古い SciDAVis 0.1.x と QtiPlot 0.9.0 のファイル**：数値が 0 や 1000 倍になっていました。`3,125` のような数値しかないファイルでは、今も PC の設定に従います。
- **「元に戻す」で戻らなかったグラフ**：セルや列を文字や日付に変えたときのエラーバー、ヒストグラム、箱ひげ図、円グラフ、ベクトル図、ヒストグラムのあるワークシートを閉じたときの曲線、3D グラフのデータです。
- **すべての表やグラフの書き出し**：`Data` と `data` のように大文字と小文字だけが違う名前があると、最後の 1 つしか残りませんでした。
- **ワークシートと行列の印刷と PDF**：ページの幅に入らない列と、長い文字の終わりが抜けていました。
- 100 万行を超える表で、ワークシートのプロパティの OK を押すと、超えた行が消えていました。曲線を棒グラフに変えたり戻したりすると、エラーバーが消えていました。
- 下方向へのコピーと、選択範囲への式の適用が、選んでいない列にも書き込んでいました。
- 読み取り専用のプロジェクトに上書きしていました。無題のプロジェクトに別のものを追加して保存すると、その元のファイルに上書きしていました。
- `fig:2.png` のように `:` を含む名前で書き出すと、成功と表示されるのに、ファイルは空でした。
- Python から渡した `True` / `False` が空のセルになり、同じ名前の列が 2 つある DataFrame では片方しか残りませんでした。
- ノートで **選択範囲を削除** を使うと、ノート全体が消えていました。開いたばかりのノートで「元に戻す」を使ったときも、本文が消えていました。
- Origin のプロジェクトを取り込んだ後、自分の `Book1` への操作が、取り込んだ同じ名前の表に向くことがありました。
- 設定画面で設定が失われていました。3D グラフでは、表示中のタブと軸の変更しか反映されませんでした。軸の設定では、下軸の題と数値の書式が左軸に入ることがあり、「特殊な目盛りラベル」で OK を押すと項目名が消えていました。
- オブジェクトマネージャで軸を編集すると、丸めた範囲の値が書き戻されていました。「全パネル」では、1 つのパネルの範囲がほかのパネルにも写っていました。
- 表の TeX 出力で、`%` から後ろが行の終わりまで失われ、日本語が文字化けしていました。
- テンプレートで、列名の `_` が `-` に変わり、表・行列・軸の設定の一部が失われ、一括作図では曲線のないグラフができていました。壊れたプリセットのファイルは上書きしていました。

#### 3D グラフ

- **軸の種類の「対数 (Log10)」** は、対数を計算せず、目盛りを 10 のべき乗で書くだけでした。log10 にしていないデータでは、軸の数字が誤っています。名前を「10^n(データは log10)」に変え、ひとりでに線形に戻る点も直しました。
- **自分で決めた軸の範囲** は、セルを直すとデータの範囲に戻っていました。今は残ります。データに合わせるには、3D の設定画面で両端を空欄にします。以前のプロジェクトでは、もう一度範囲を指定してください。
- **ひとりでに変わっていた設定**：目盛りの数と長さ、線の滑らかさ、投影の方法と、オフにした環境設定の「再スケール」です。新しいグラフの格子線は、設定のとおり黒になりました。
- **軸の範囲を変えると**、箱が針のように細くなっていました。細いまま保存したグラフは、**グラフ → フレームをウィンドウサイズに合わせる** で直ります。
- **X がとても小さいデータ**（1e-15 程度）では何も描かれず、**Z が大きい棒グラフ**（1e6 程度）では棒が画面全体を埋めていました。
- **欠損セル** や、関数の値がない点まで描いていました。**リボン** は、X の値の位置ではなく等間隔に並んでいました。
- **SVG** では右端が切れ、点がとても小さくなっていました。Python から書き出した `.eps` は 90 度回っていました。
- 棒、十字、円錐の大きさを箱に対する割合で決めるので、以前のグラフとは見た目が少し変わることがあります。

#### 誤っていた結果の修正

##### 解析全般

- **データを直した後に計算し直されたフィット**（メニューや画面で行ったフィットは自動で計算し直します）：最初に指定した重み、固定値、上下限、範囲が使われていませんでした。以前の版のプロジェクトでは、一度フィットをやり直してください。
- **ずらして並べた曲線、0〜1 に正規化した曲線**：ほとんどの解析が、元のデータではなく、見えている値を使っていました。
- **式のある列に書き込んだ値**：置換、削除、切り取り、選択範囲の正規化、行番号の入力と、Python で書き込んだ値が、次の再計算で失われていました。
- **重みや誤差の列でマスクしたセル**：マスクしても値を使っていました。今はその点を除きます。

##### 引張試験

- **途中で除荷・再負荷をしたデータ**：加工硬化の値が誤っていました（手元の例では、Hollomon の n が 0.068 のところ 0.139）。「破断」と判断して止まることもありました。今は除荷の部分を除いて警告します。
- **Python の結果の `youngs_modulus_gpa`**：応力の単位が ksi、psi、kN/mm²、kgf/mm² のとき誤っていました。MPa、GPa、kPa、Pa では正しい値でした。

##### 統計

- **ワイブル解析**：破壊か打ち切りかの欄が空、マスク、または読めない語の行を、破壊と数えていました。**Kaplan-Meier** では `Failure` や `Censored` などを読めず、生存率がずっと 1 でした。
- **二元配置分散分析**：2 つの因子の組み合わせにデータのないものがあると、F 値と p 値が誤っていました。今は、この場合の主効果を Type II の平方和で計算します。
- **0 以外の差と比べる 2 標本 t 検定**：「Diff − H0」とその信頼区間から H0 が引かれていませんでした。t 値と p 値は正しい値でした。
- **分位点回帰**：0.01 より小さい、または 0.99 より大きい分位点では、知らせずに 0.01 か 0.99 で計算していました。
- **Passing-Bablok 回帰**：小数のデータでは、同じデータを整数で表したときと、結果がわずかに違うことがありました。
- **行の統計**（メニュー）：X と誤差の列まで計算に入っていました。

##### フィットとピーク

- **統計重み（1/|Y|）**：|Y| の最大値が 1 以上だと、|Y| が 1 より小さい点の重みがすべて同じになり、Y の単位によって結果が変わっていました。Y = 0 の点には、0 を除いて最も小さい |Y| の重みを使います。
- **ピーク積分**（面積、面積の割合、重心）：ベースラインのノイズを足していたため、ベースラインが長いほど面積が大きくなり（手元の例では、16.0 のところ 16.7）、重心もずれていました。フィットで求めた面積には影響ありません。
- **`analyze_peaks` とバッチピーク解析の `PseudoVoigt`、`Voigt`、`PearsonVII`**：知らせずに形を μ = 0.5、m = 2 に固定していたので、形が違うピークでは、幅、高さ、面積が誤っていました。今は形もフィットします（全ピークで共通）。ピークアナライザでは、これまでどおり自分で選びます。
- **2 本以上のピークの非線形曲線フィット**：「初期値自動推定」がすべてのピークに同じ値を入れ、誤った位置に収束することがありました。`ExpDecay1` や `ExpGrowth` で保存したテーマは `Boltzmann` になっていました。
- **上下限を指定したフィット**：範囲がとても広いときや、真の値が限界の近くにあるとき、誤った値が「収束」と報告されることがありました。
- **Python の `compare_datasets` とグローバルフィット**：`curves` を省くと、すでにあるフィット曲線までデータに数えていました。
- **Y の列が同じで X の列が違う 2 本の曲線**：2 本目を解析したつもりでも、1 本目を解析していました。Python では、今はエラーになります。
- **データからパラメータが決まらないフィット**（平らなデータへのピーク、`a*b*x` のような式など）：「収束」と報告し、0 や意味のない標準誤差を付けていました。2 群が完全に分かれるデータのロジスティック回帰も同じです。重回帰では、互いに比例するような説明変数の標準誤差が小さすぎました。
- **標準誤差**：3D 曲面フィットでは、X と Y がとても小さい、または大きいと、誤っているか、出ませんでした。折れ線フィットの折れ点では、Y の単位で変わっていました。X = 0 から遠いピーク（およそ 5e6 以上）では、中心とその誤差が誤ることがありました。
- **陰関数（ODR）フィット**：X と Y の大きさが 1000 倍以上違うとき、測定点が楕円の短い弧にしかないとき、自分の式に初期値を指定しないときに、誤った結果が「収束」と報告されることがありました。円は、初期値が大きく外れていると、巨大になることがありました。
- **ピークアナライザの `EMG` と `Asym2Sig`**：フィットしない尾の長さが、ピークの幅に関係なく 1.2（X の単位）になっていました。今の既定は、代表的なピークの幅の半分です。
- **数値として読めない入力**：Kissinger 解析（その後の値の組み合わせもずれていました）、ピークアナライザ、陰関数フィットで、知らせずに飛ばすか 0 とみなしていました。
- **とても小さい数値のデータ**（およそ 1e-9 以下。m で書いた長さや A で書いた電流など）：多くの解析や作図で、値が誤る、ピークが見つからない、図が空になる、といったことがありました。

##### 信号処理、曲線の計算、列の式

- **列の式、数式の曲線、フィットの式**：`erfz` などの特殊関数は、結果がほぼ 0 になるところで空のセルを返し、それを含む和も空になっていました。`asinh` と `atanh` は大きい負の数やとても小さい数で（`asinh(-3e7)` が -17.91 ではなく -18.02）、`round` は 15 桁を超える指定で（`round(1.6e-19,22)` が 0）誤っていました。
- **列の名前を `e`、`pi`、`i`、`j` に変えたとき**：その列を使う式が、知らせずに定数や行番号を使っていました。
- **自分の列の上の行を使う式**（累積和など）：直前に計算した値を読めていませんでした。
- **X が大きい順に並んだ等間隔データの FFT**：位相が誤っていました。振幅は正しい値でした。
- **行列のガウシアンフィルタ** は sigma がおよそ 21 を、**メディアンフィルタ** は半径が 32 を超えると、指定より弱くしか平滑化していませんでした。**間引き** では、32 分の 1 より粗くすると、実際にはない信号が混じっていました。
- **測定点と測定点の間を限界にした積分**：限界の内側の点までしか積分していませんでした（手元の例では、面積が 18 のところ 16）。
- **ガジェット**：X が対数軸のとき、クイックシグモイドの EC50 が誤っていました。クイックフィット、クイックピーク、立ち上がり時間、FFT、微分、補間は、枠の上下にはみ出した点を除いていました。画像プロファイルと 2 次元積分は、空のセルを 0 としていました。カーソルは、曲線の外でも端の値を表示していました。交点検出は、ずらした曲線や正規化した曲線を見えている位置で使っていました。
- **画面の「指定 X に対する Y」**：ループになった曲線で、行きと帰りの間の値を返していました。今は、それぞれの値を並べます。
- **曲線の平均**：曲線が 1 本しかない範囲の標準偏差を 0 としていました。今は空欄です。
- **ワークシートの列の畳み込みと逆畳み込み**：結果の最後に、実際にはないピークを含む余分な行が付いていました。
- **数式の曲線の上下移動**（曲線移動）：移動した量が、式の最後の項にしか反映されていませんでした。
- **IIR フィルタ**：サンプリング周波数の 1/2000 より低い遮断周波数を、知らせずに引き上げていました（1000 Hz のデータで 0.02 Hz が 0.5 Hz）。サンプリング周波数の半分にごく近い値は、引き下げていました。
- **ワークシートの列の FFT、相関、畳み込み**：空のセルを 0、マスクしたセルをデータとして数えていました。曲線の FFT では、間隔を指定し、Y に空のセルがあると、周波数の軸がずれていました。
- **行列へ変換、三角図**：セルに表示された桁（ふつう 6 桁）の値を使い、空のセルを 0 にしていました。行列に貼り付けた空のセルや文字も 0 でした。

##### 図

- **データを直しても変わらなかった曲線**：ヒストグラムに重ねた正規分布・対数正規分布・累積の曲線と、`fill_between` の帯と差の曲線です。以前のプロジェクトでは、作り直してください。
- **ヒストグラムと 2 次元ヒストグラム**：区間の境界と同じ値が、1 つ下の区間に数えられることがありました（幅が 0.1 のときの 0.3 など）。「作図の詳細」で設定を変えると、いちばん小さい値が外れることもありました。
- **文字の列から付けたエラーバー**（`±0.5` のようなセル）：行番号を誤差として描いていました。
- **Python から作る 100 % 積み上げ棒**：軸が 136 % かそれ以上まで伸びていました。
- **Python の箱ひげ図、バイオリン図、ヒストグラム**：データを直接渡して `cols` を省くと、最初の群が描かれていませんでした。
- **線、矢印、ピークを指すラベル**（Bland-Altman、主成分分析、XRD の hkl、2 次元ピーク、有意差の印）：スタイルプリセットや自動レイアウトを使うと、指すものから離れた場所に動いていました。
- **ヒートマップ**：最大で 1/8 セル、色のブロックで描いた画像と相関行列では 1/4 セル、位置がずれていました。
- **細かい行列のヒートマップと等高線の書き出し**：1 セルだけの点や小さな極大が消えていました（手元の試験では、121 点のうち 42 点だけが残りました）。PDF では色も少し変わっていました。書き出し直してください。
- **XYZ の列から描く等高線、ヒートマップ、3D 曲面**：X と Y の範囲が大きく違うと、縞模様の図になっていました。
- **マスクしたセル**：XYZ の列から描く図、メニューから描く Q-Q、パレート図、極座標、三角図、グループ別の箱ひげ図、色付き散布図の色の範囲、0〜1 に正規化した曲線で使われていました。Q-Q とパレート図は、表示された桁の値で計算していました。
- **別のワークシートのデータ**：グラフ、行列、ノートが手前にあると、積み上げ棒・積み上げ面、バブル、散布図行列、グループ別の箱ひげ図、極座標が、別のワークシートを描くことがありました。複数パネルとバブルチャートは、行の選択を無視していました。
- **右軸の曲線の信頼楕円**：左軸に描かれ、左軸の範囲まで変わっていました。
- **Kaplan-Meier 曲線** は階段ではなく斜めの線で、**X が対数軸のグラフのフィット曲線** は最初の数桁が直線で描かれていました。数値は正しい値でした。保存した Kaplan-Meier のグラフは、作り直してください。
- **データを直した後のグラフ**：円グラフの凡例に、古い名前と割合が残っていました。直した項目名は、開き直すと元に戻っていました。軸を共有する複数パネルでは、1 つのパネルの範囲だけが変わることがありました。
- **軸の数字**：狭い範囲では、誤った値に丸められることがありました（0.5 刻みが 60000、60000、60001 など）。数値表記の「工学単位換算」は、知らせずに数値を割っていました（1500 が 1.5。今は 1.5k）。
- **日付だけを表示する日時軸**：日本では、目盛りがその日の 21:00 にありました。**積み上げ棒** では、X のない行が行番号の位置に描かれていました。**積み上げ面** は、縦軸が 0 から始まっていませんでした。
- **Bland-Altman、主成分分析、アレニウスなどの解析のグラフ**：開き直すまで、点が線で結ばれていました。
- **VASP のバンド図の画面**：例として入っていた k 点の位置とラベルが、消さない限り描かれていました。
- **Python の 3D グラフ**：約 1500 行を超える表では 1 点だけのピークが消えることがあり、軸の範囲の指定も効いていませんでした。`to_python_script()` は、いつも先頭の 3 列の散布図として書き出していました。

##### 読み込み

- **列名と間違えた最初のデータ行**：列名（と単位）の下にある `RT,250,300` のような行と、見出しのないログの、日付や時刻で始まる 1 行目を、列名として読んでいました。
- **小数点のカンマ**：日本語や英語の数値設定では、貼り付けた `0,125` や、文字から数値に変えた `0,125` を 125 と読んでいました。ドイツ語の設定では、`1,234` を 1234 と読んでいました。
- **年が 2 桁の日付**：1900 年代と読み、`26/12/24` はいつも日が先とみなしていました。今は 1950〜2049 年と読み、順序は列全体から判断します。
- **`sigma`、`sigma_y` などの名前の列**：直前の列の誤差とみなされ、グラフに描かれませんでした。
- **CSV、テキスト、Excel**：最初のデータ行がすべて欠損のときや、備考の列に見出しがないときに列名が失われ、`A1, N/A, N/A` のような 1 件目のデータが消え、タブ区切りの `Al 7075` が空白で分かれていました。
- **元ファイルの読み直し（`Ctrl+4`）**：最初に読み込んだときの設定を使わず、`007` が 7 になったり、データの行が列名になったりしていました。
- **Origin のファイル**：行列の欠損セルが 0 になっていました。`.opju` では、シートが 1 つの表にまとめられ、データの後ろに 0 の行が付いたり、列名が別の列に付いたりしました。文字の列と多くの行列は読めず、時刻からミリ秒が落ちていました。
- **VASP の `DOSCAR`**：非共線の計算では、磁化の成分を s、p、d の状態密度に足していました。また、`0.1234-102` のような値があると、そこで読み込みが止まっていました。
- **SPEC と `.uxd` のファイル**：SPEC では MCA スペクトルの行（`@A`）を測定点として読み、強度だけの `.uxd` では角度の情報を無視していました。

#### 異常終了の修正
- メニューから開いた画面やメッセージを閉じた後、画面より縦に長いダイアログを開いたとき、ダイアログの元のグラフやワークシートを閉じたとき、結果のワークシートを「元に戻す」で消して作業を続けたときに、落ちることがありました。

#### グラフと画面
- **目盛りの数字、項目名、日付** が、重ならなくなりました。一部を省いたり、項目名を傾けたり、日付の時刻を省いたりします。
- **「元に戻す」** の 1 回で、1 つの操作が戻ります。以前は結果のセルや列ごとに 1 回と数え、大きい結果は戻しきれませんでした。
- **凡例と解析結果の枠** が、棒やデータに重ならず、図の枠からもはみ出さなくなりました。そのために軸を長くすることがあります。棒グラフの凡例は枠の右側に移ることがあり、mm で決めたページは横に広がります。
- **軸の題** は、軸より長くても、レイヤーに収まるなら全体を描きます。上付き文字は、改行のある題やカラーバーの題でも使えます。論文用のプリセットが `(MPa)` を `/ MPa` に直すのは単位だけで、`Yield (theoretical)` はそのまま残ります。
- **オプションの画面で何も変えずに OK を押すと**、次に起動したときから、85 mm のページに 22 pt の文字で描いていました。
- **設定したとおりに残るようになったもの**：Python から題や目盛りを変えたときの枠の比、軸の途中を省略したときの対数軸、書式の貼り付けでの右軸の色、矢印・文字・画像の重なり順、1.2 のような等高線の太さ、極点図で表示した軸、列の幅。
- **データを直した後** も、フィルタをかけた信号の結果のワークシートと、そこに足した列が残ります。フィットの残差、ピーク積分、パラメータのワークシートは計算し直さず、ラベルに `[Stale]` が付きます。
- パレート図の棒に項目名（結果の表の `Category` の列）を、右の % 軸に数字を付けます。小さい極点図で、等高線が極大を塗りつぶさなくなりました。散布図行列は点で描き、省いた列の名前を知らせます。
- 「原点交差軸」の枠でも、曲線が使っている右軸と上軸が残ります。「現在のグラフから作成」で、枠の種類が正しく保存されます。標準偏差や標準誤差の箱とひげが切れなくなりました。
- 何も起きなかった作図ボタンや曲線の計算、空になる 3D グラフで、理由を表示します。
- 「全プロットを印刷」で、先頭に白紙が出なくなり、ページ範囲の指定が効きます。グラフの印刷に、ページの背景色も付きます。

#### スクリプトとファイルに影響する変更

##### ファイルと図

- **文字の回転角が効くようになりました。** これまでは保存されるだけだったので、以前のプロジェクトの文字が傾いて表示されることがあります（反時計回りの度数）。
- **PDF の文字が正しい大きさになりました。** Arial は約 10 % 大きく、Yu Gothic UI は小さく出ていたので、以前の PDF とは変わります。
- **ヒートマップのある PDF、SVG、EMF は、ファイルが大きくなります。** 細かいセルを残すためです（手元の試験では、EMF で最大 17 MB）。
- Origin のファイルのシートは、1 枚ずつ別の表になります（`Book1`、`Book1@2`）。`.opj` の列のラベルは、コメントではなくロングネームと単位に入ります。
- 複数行の題は、この版で保存したファイルを古い版で開くと、改行が `&#10;` と表示されます。

##### Python：エラー、警告、元に戻す操作

- **知らない引数を渡すと `UserWarning` が出ます。** これまでは黙って無視していました。呼び出しは実行しますが、警告をエラーとして扱うスクリプトはそこで止まります。RPC の結果では `param_warnings` に入ります。
- **1 回の呼び出しを、1 回の「元に戻す」で戻します**（`app.batch` では 1 コマンドごと）。1 回の呼び出しを戻すために `app.undo()` を何度も呼ぶスクリプトは、戻しすぎになります。
- `ok` が `False` のときと、画像、SVG、EMF の `export` が失敗したときに、理由が分かるようになりました。
- 黙って無視したり直したりしていた次のものは、エラーになります。知らないモデル名、`shared_params` の名前、拡張子、`codec`、`style`、範囲外や型の違う値、誤差に指定した文字の列、`.pptx` で終わらない `to_pptx` の保存先、異なる X の値が足りない `fit_polynomial`、25,000,000 セルを超えるワークシートの `save_project`、`app.call` で引数名を間違えたウィンドウの指定（`table` の代わりに `name`）。
- そのほかの新しい警告は、[Python API 一覧](python/API.ja.md#エラー) にあります。

##### Python：フィットと解析

- データから決まらないパラメータがあると、`converged`（`fit_nonlinear` と `fit_surface_3d` では `ok` も）は `False`、その誤差は `None` になり、`convergence_message` に名前が入ります。
- 点が足りないとき、`fit_implicit_odr` はエラーになり（以前は 0 を返していました）、`compare_models` はそのモデルを理由とともに最後に並べます。
- `fit_linear` の `n` は、実際に使った点の数です。`fit_linear`、`fit_polynomial`、`weibull` は、除いた点を結果の `notes` で知らせます。
- `fit_global`、`compare_datasets`、`batch_peaks`、`average_curves` は、`curves` で指定しない限り、フィット曲線と数式の曲線を除きます。
- `analyze_peaks` と `batch_peaks` は、`PseudoVoigt`、`Voigt`、`PearsonVII` の形もフィットします。以前と同じ計算にするには、`analyze_peaks` で `voigt_mu=0.5` か `pearson_m=2` を指定します。`EMG` の尾の長さは、`tail_tau` を指定しなければ、代表的なピークの幅の半分です。
- 2 項と 3 項の指数減衰は、初期値をデータから決めるようになったため、モデル比較の順位が変わることがあります。
- ずらして並べた曲線では、`x_min`、`x_max` と `lookup_xy` の `x` は、元のデータの値です。
- X が対数軸の `quick_sigmoidal` では、傾きの名前が `dx_SlopeWidth_log10X` です。

##### Python：表とグラフ

- `import_csv` は、日付や時刻で始まる 1 行目と、列名と単位の下の `Run,1,2` のような行を、データとして読みます。1 行目が列名なら `header=True` を指定してください。
- `set_cell`、`set_column`、`set_data_dict`、`paste_tsv` は、書き込んだ行の式を外します。ラベルの列では、`get_meta` が `None` ではなく `Label` を返します。
- `set_page_size` の `frame_width` と `frame_height`（mm）で、枠の大きさを決められます。`to_python_script()` もこれを使うので、描き直した枠が同じ大きさになります。
- `set_3d_options` の範囲は、`[最小, 最大]` ならデータが変わっても残り、`"auto"` ならデータに合わせて変わります。
- `inspect` の `tick_labels` では、描かれないラベルが `""`、2 行の日付が改行入りの文字になります。
- 次の指定は、無視されなくなりました。`merge_graphs` の `rows` か `cols` だけ、`set_colorbar` と `plot_color_scatter` の `z_min` か `z_max` だけ、`plot_stacked_bars` の `legend=False`。
- `set_curve_style(y_axis=...)` は、エラーバーも一緒に移します。`fit_polynomial` がグラフに式を書くのは、`show_legend=True` のときだけです。`share_x` / `share_y` は、パネルの軸の範囲をそろえます。

#### ドキュメント
- 短い README、設定早見表、Python API 一覧を作りました。
- `app.describe_api` の説明に、実際の動作と違うものがありました。`posthoc` を省いた `anova_oneway` の多重比較は、Tukey ではなく Holm です。`analyze_peaks` の既定は、`PseudoVoigt` と `als` ではなく、`Gauss` と `linear` です。`paired_plot` が描くのは平均と標準誤差、p 値で、信頼区間は描きません。論文の方法の欄にこれらを書いた方は確かめてください。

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
