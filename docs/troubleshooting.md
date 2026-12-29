# Troubleshooting

**English** | [日本語](troubleshooting.ja.md)

Find your problem in the table and follow the link.

[← Documentation](README.md) · [Getting started](getting-started.md) · [Settings cheat sheet](cheatsheet.md)

| Problem | See |
|---|---|
| "Windows protected your PC", or the update does not work | [Installing and updating](#installing-and-updating) |
| A pasted graph does not open on double-click, or became a picture | [PowerPoint](#powerpoint) |
| A file does not open, text is garbled, decimal commas or dates are read wrongly | [Loading data](#loading-data) |
| The wheel does not zoom, you are stuck in a mode, a plot button shows only a message | [Using the window](#using-the-window) |
| Axis labels are missing, text sizes or 3D graphs look wrong | [Display](#display) |
| ToriGraph closed before you saved, saving or exporting fails, EPS is not written, you want to reset the settings | [Saving and settings](#saving-and-settings) |
| Python cannot start ToriGraph, or shows a warning | [Python](#python) |
| Results or pictures differ from an older version, a formula column is empty | [Changes from older versions](#changes-from-older-versions) |

## Installing and updating

**"Windows protected your PC"**
The files are not signed. If you got the file from [GitHub Releases](https://github.com/kzykshmz/ToriGraph/releases/latest), click **More info → Run anyway**. To be sure, compare this value with `SHA256SUMS.txt` on the same page:

```powershell
Get-FileHash <downloaded file> -Algorithm SHA256
```

**"Check for Updates" opens a GitHub page**
If a release has no SHA-256 value to check against, ToriGraph does not install it by itself. Download the installer from that page and run it. Do the same if a proxy blocks the connection.

## PowerPoint

**A double-click does not open the graph, or opens another version**
Run **Help → Repair PowerPoint Link (OLE Registration)...** and restart PowerPoint. If that does not help, see [section 6 of the PowerPoint guide](powerpoint-ole.md#6-if-a-double-click-does-not-open-it).

**`to_pptx()` reports `Strict OOXML`**
The template has the wrong format. Open it in PowerPoint and save it as a normal **PowerPoint Presentation (.pptx)**.

**The graph became a picture**
The embedded data is over PowerPoint's limit (128 MB). Remove rows and columns you do not use.

## Loading data

**`.xls` or password-protected files do not open**
They are not supported. Save the file as `.xlsx` in Excel and remove the password.

**Text in a CSV or text file is garbled**
UTF-8, UTF-16 and Shift-JIS are detected, but short files can be misjudged. Choose the encoding in the import dialog, or save the file as UTF-8.

**Text in an `.opju` / `.opj` file is garbled**
Give the encoding from Python, for example `app.import_opj("old.opj", codec="Shift-JIS")`.

**Numbers with a decimal comma such as `1,25`**
Write a decimal point if you can. Otherwise, on a PC with Japanese or English number settings, it depends on where the data comes from:

| Data | `1,25` becomes |
|---|---|
| cells copied from Excel and pasted with `Ctrl+V` (separated by tabs) | 1.25; `1,234` is read as 1234 unless the column also has a value such as `0,5` |
| one column of such numbers, pasted | two columns, 1 and 25, because the comma is taken as the separator |
| a text file separated by `;` | 1.25 |
| a text file separated by tabs, or `paste_tsv` in Python | text |

**Dates with a two-digit year**
They are read as 1950 to 2049. Whether `26/12/24` starts with the day or the year is decided from the whole column. Four-digit years such as `2026-12-24` are always clear.

**You want to write `ND` in a numeric column**
Just type it. The column stays numeric, and plots and fits skip that cell.

## Using the window

**The wheel does not zoom**
In the standard interface the wheel scrolls the page. To zoom:

| Do this | Result |
|---|---|
| `Ctrl`+wheel inside the frame | zoom the X and Y axes |
| `Alt` (or `Shift`)+wheel over an axis | zoom that axis only |
| `Ctrl`+wheel outside the frame, `Ctrl+I` / `Ctrl+M` | zoom the page |
| `Ctrl+R` | show all data again |

**Stuck in zoom or data reader**
Press `Esc`.

**`Ctrl+Shift+O` does not copy for PowerPoint**
In the standard interface the key is `Ctrl+J` (`Ctrl+Shift+O` opens the palette editor). In the ribbon interface it is `Ctrl+Shift+O`. The [cheat sheet](cheatsheet.md#12-shortcuts) lists the differences.

**"Circular reference" appears for a column formula**
The formula uses its own result. Only rows above may be used, as in `cell("Sum", i-1)`. The old values are kept.

**A plot button shows a message instead of a graph**
No worksheet is active, the columns have no X and Y role, or the table is empty. Right-click a column header and choose a role under **Set Column(s) As**.

## Display

**Some numbers, category names or dates on an axis are missing**
There is no room for all of them, so only some of them are written. The tick marks and the data are complete. Make the page wider or the text smaller, or set a larger step.

**The numbers on a 3D axis are far too large, such as 10^100**
The axis type is "10^n (data are log10)", but the data are not logarithms. Double-click the graph and set the type to linear on the **Scale** page.

**The box of a 3D graph is as thin as a needle**
This could happen in 1.1.0 and earlier when an axis range was changed, and it is stored in the project. Choose **Graph → Fit frame to window** once and save.

**Text sizes do not match, or a 3D graph stays white or is broken**
This comes from the display scaling or the graphics driver. Set these variables before you start ToriGraph:

```powershell
$env:QT_OPENGL = "software"   # draw 3D in software
$env:QT_FONT_DPI = "96"       # fix the text scaling
```

**The same graph gets a slightly different layout on another screen**
Margins, legends and panels are placed in the page as you see it. Above 100 % zoom the result can differ a little from the one at 100 %. If several figures must match, set the page zoom to 100 % (`Ctrl+0`) before you make or arrange them.

**Japanese text uses a different font than on another PC**
Japanese text is drawn in BIZ UDPGothic. Japanese Windows 10 / 11 has it. On other PCs Windows uses another font such as Yu Gothic UI.

- Text widths change slightly, and "日" and "力" in a PDF may not be found by a text search.
- To get the font, add the Japanese supplemental fonts under "Settings → Time & language → Language & region → Japanese → Language options" and restart ToriGraph.
- For papers, export on a PC that has BIZ UDPGothic.

## Saving and settings

**ToriGraph closed unexpectedly before you saved**
Start it again. If there is a recovery copy, ToriGraph asks **Restore unsaved work?** Choose **Restore**, check the project and save it. Your project file does not change until you save. **Decide Later** asks again at the next start.

- A copy is made every 15 minutes if something has changed, so the last minutes can be lost. Set the interval in **Preferences**, "Create a recovery copy every".
- No copy is made for a ToriGraph started from Python. Call `app.save_project("work.sciprj")` in the script.

**An export at a high resolution is refused**
An image can have at most 200 million pixels. The message names the highest dpi that is possible for the page. PDF and SVG do not have this limit.

**You chose EPS but got a PDF**
EPS and PS are not supported. Use PDF, SVG or EMF.

**Saving to a OneDrive or Dropbox folder fails**
The file may be locked while it is being synchronised. Wait a moment and save again, or save to a folder that is not synchronised.

**Saving is refused**
A read-only file is not overwritten. Save under another name, or clear "Read-only" in the properties of the file. A file name cannot contain `:`. A project with a worksheet of more than 25,000,000 cells is not saved either, because it could not be opened again. Delete rows or columns you do not need, or split the worksheet.

**You want the original settings back**
Choose **Preferences → Settings File → Reset Settings...** and restart ToriGraph. Your projects and data are not deleted.

## Python

**`ToriGraph.exe` is not found**
Set the environment variable `TORIGRAPH_EXE` to the path of the program, or write `tg.launch(exe_path=r"C:\...\ToriGraph.exe")`. The search order is in [Python SDK](../python/README.en.md).

**`ToriGraphVersionWarning` appears**
The SDK and the program have different versions. Install the SDK of the same version. If you want to use them anyway, pass `check_version=False`.

**"holds dates stored as text" appears**
The points are evenly spaced, whatever the time between them. For a time axis, call `tbl.set_meta("Date", mode="datetime")` with the name of your column before plotting.

**"'...' was ignored: it is not a parameter of ..." appears**
ToriGraph does not know this argument, and the call was carried out without it. The message lists the valid names. Correct or remove the argument; if your script turns warnings into errors, it stops here.

**`app.undo()` takes back more than before**
One call of a method is now one step. Call `app.undo()` once for each call that you want to take back.

**An analysis refuses to choose between two curves**
The graph has two curves with the same Y column but different X columns. Plot the one you need in a separate graph.

## Changes from older versions

Some results of 1.1.0 and earlier were wrong and have been corrected. The [ChangeLog](../ChangeLog.md) says which analyses and which data are affected. Check it if you have published such results.

A fit in a project saved by 1.1.0 or earlier is calculated again without its weights, limits and range when you change the data. Make the fit again once in the present version.

**A formula column is empty after opening a project**
When 1.1.0 or earlier opened a project, it could empty formula columns that use another worksheet. If you then saved the project, the empty column was stored, but the formula is still there. To get the values back, choose **Analysis → Recalculation → Recalculate Pending Links Now** (`Ctrl+Shift+U`), or call `app.recalculate()` in Python, and save. If the project also has worksheets imported from Origin, their formulas are calculated too.

**A curve over a histogram, or a band between two curves, does not follow the data**
In projects saved by 1.1.0 or earlier it keeps its old shape. Make it again once.

**Text in an old graph is turned, or text in a new PDF has another size**
The angle of a text was stored but not drawn in 1.1.0 and earlier. Set the angle to 0 if you do not want it. In PDF files, Arial was about 10 % too large and Yu Gothic UI too small; it now has the size you set.

**A range you set on a 3D axis goes back to the range of the data**
Projects saved by 1.1.0 or earlier do not record that you set it. Set the range again once and save.

The table below only matters if you used a version before 1.0.0.

| Item | Now | What you need to do |
|---|---|---|
| `log(x)` in column formulas | base 10; the natural logarithm is `ln(x)` | your saved user functions are changed to `ln` automatically at the first start |
| Dates as numbers in worksheets | local time 1970-01-01 00:00 is day 0 | add 0.375 to columns converted by an old version in Japan time |
| X of histogram points | middle of the bin (it was the left edge) | the centre of a Gauss fit moves right by half a bin |
| Look of new graphs | box frame, inward ticks, Arial | old projects open with their original look |
