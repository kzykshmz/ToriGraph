# Project migration (`.opju` / `.opj`)

**English** | [日本語](origin-migration.ja.md)

How to open `.opju` / `.opj` files made with Origin, and where to find the matching commands. For people who are moving from Origin or use both.

[← Documentation](README.md) · [Getting started](getting-started.md) · [Settings cheat sheet](cheatsheet.md) · [Troubleshooting](troubleshooting.md)

## 1. Open a file

Drop the `.opju` or `.opj` file onto the window, or choose **File → Import → Import Origin Project (.opj/.opju)...**. Origin itself is not needed.

What is imported depends on the file format.

| | `.opj` | `.opju` |
|---|---|---|
| Worksheets with numbers and texts, matrices | yes | yes |
| Long Name, units, comments and role (X, Y, error) of each column | yes | yes |
| Folders, notes | yes | no |
| 2D graphs, also with several layers (curve type, colour, line and symbol, axis titles and ranges, logarithmic axes, grid, legend, annotations) | yes | no |

- Every sheet of a workbook becomes a table of its own: `Book1`, `Book1@2` and so on.
- From an `.opju` file, column formulas, cell masks, complex numbers, the results log, the date and time formats and the X/Y ranges of matrices are not read either. Dates arrive as Origin's day numbers. A message after the import says what was left out; from Python, see `skipped_graphs`, `skipped_matrices`, `skipped_datasets` and `warnings` in the result of `app.import_opj`.
- Graphs from `.opj` are placed on the default page. Layers that overlap in Origin, such as a double Y axis, are placed side by side. If texts overlap, enlarge the page or apply a style preset.
- Custom templates, LabTalk scripts and special graph types are not reproduced as they are. Check the result after importing.
- Missing cells of a matrix stay empty.
- The original file is not changed. Your work is saved as a ToriGraph `.sciprj` file.
- If you build ToriGraph yourself, reading `.opj` needs `-DORIGIN_IMPORT=ON` (the released version has it).

The text encoding is detected. If the text is garbled, give the encoding from Python:

```python
app.import_opj("old.opj", codec="Shift-JIS")
```

The encoding you give is used only for texts that are not valid UTF-8. A misspelt name is an error.

## 2. Matching commands

| Origin | In ToriGraph | Where |
|---|---|---|
| Long Name / Units / Comments | the same | double-click the header row |
| Set Column Values | Set Column Values | `Ctrl+Q`, or the `F(x)=` row |
| Set As X / Y / Y Error | Set Column(s) As | right-click the column header |
| Plot Details | Plot Details | double-click a curve |
| Axis dialog | Axes dialog | double-click an axis, or the Axis tab of the Object Manager |
| Object Manager | Object Manager | `Alt+8` |
| Layer Contents | Layer Contents | `F12` |
| Merge Graph Windows | Merge Graph Windows | **Graph** menu |
| Theme, Copy / Paste Format | Style presets, Copy / Paste Format | **Format → Style Presets**, `Ctrl+Alt+C` / `Ctrl+Alt+V` |
| Graph Template (`.otpu`) | Template (`.qpt`) | **File → Templates (.qpt)** |
| Recalculate (green lock) | Recalculation (auto / manual / off) | **Analysis → Recalculation** |
| Mask | Data Masking | **Data → Data Masking** |
| Peak Analyzer | Peak Analyzer | **Analysis → Peaks and Baseline** |
| Nonlinear Curve Fit | Nonlinear Curve Fit | `Ctrl+Y` |
| Gadgets | Gadgets | **Gadgets** menu |
| Screen Reader / Data Reader | the same | `2` / `3` (`Esc` to leave) |
| Copy Page | Copy for PowerPoint | `Ctrl+J` |

The other keys are in the [shortcut section of the cheat sheet](cheatsheet.md#12-shortcuts).

## 3. What works differently

| Item | In ToriGraph |
|---|---|
| Column formulas | write `col("Stress") / 1000`; refer to another table with `col("Table/B")`. LabTalk is not available |
| Logarithms | in column formulas `log(x)` is base 10 and `ln(x)` is natural |
| Text in numeric columns | you can put `ND` in a cell; the column stays numeric and the text is kept |
| Dates as numbers in worksheets | days since 1970-01-01 00:00; this differs from Origin's Julian days |
| Numbers on a date axis | Julian days in UTC, also in result sheets; in Japan local midnight ends in .125. See [date axes](../python/API.md#what-tables-accept) |
| Automation | Python instead of LabTalk; see [Python SDK](../python/README.en.md) |
| Pasting into slides | with the preset `lab_slide_83mm` graphs are pasted at 140 % and the text becomes 18 pt; see the [PowerPoint guide](powerpoint-ole.md) |
