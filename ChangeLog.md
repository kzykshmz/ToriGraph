# Changelog — ToriGraph

All notable changes to **ToriGraph** (a derivative of SciDAVis) are documented below.
The historical upstream SciDAVis changelog is preserved at the bottom of this file.

---

## v3.0.1 (2026-12-01)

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
- **Timezone-independent datetime conversion**: Converting between DateTime and Numeric columns (or reading DateTime as numeric in formulas) now uses wall-clock `1970-01-01 00:00` without applying local PC timezone offsets. On a JST (UTC+9) machine, numeric values converted in older builds are `0.375` days (9 hours) smaller than in `v3.0.0+` (e.g., `2024-03-01 00:00` was `19782.625`, now `19783`). Saved cell values in existing `.sciprj` files load unchanged; if you convert legacy numeric columns back to DateTime on a JST system, add `0.375` first or reconvert from the original DateTime data.
- **Histogram curve X at bin centers (`v3.0.0+`)**: Histogram curve X coordinates moved from the bin left edge to the bin center. Bar positions and axis ranges are unchanged, while curve fits (such as Gaussian peak centers), `graph.get_info` `x_min`/`x_max`, copied/exported curve data, and Data Reader readouts shift right by half a bin width.
- **Non-persisting headless & batch sessions (`v3.0.0+`)**: Running with `--headless`, default `tg.launch()`, or `batch` mode no longer overwrites your persisted GUI preferences (UI language, recent projects, default plot styles). `launch(language=...)` applies only for that session.
- **Transparent backgrounds, data-in-front & Plot Details geometry (`v3.0.1+`)**: New graphs default to transparent layer/canvas backgrounds and draw data points in front of axis lines/ticks (`setDataInFront(true)`). Legacy projects saved without this flag open with it off to preserve their appearance. Plot Details position and size now reference the graph frame rather than the outer bounding box including labels.

### 日本語（互換性に関する注意）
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
