# ToriGraph Python SDK (`torigraph`)

**English** | [日本語](README.md)

This package drives ToriGraph from Python: make graphs, analyse data, and write images or PowerPoint files. It needs Python 3.8 or later and no other packages.

- [Settings cheat sheet (what the arguments mean, with examples)](../docs/cheatsheet.md)
- [Recipes you can copy](../docs/cheatsheet.md#13-recipes)
- [Python API reference](API.md)
- [All documentation](../docs/README.md)

## 1. Install

The ToriGraph installer also installs the SDK if the PC has Python 3.8 or later. With the portable version, run this in the ToriGraph folder:

```powershell
powershell -ExecutionPolicy Bypass -File scripts/install-python-sdk.ps1
```

From the repository, use `pip install -e ./python`.

| To use | You also need |
|---|---|
| `to_pptx()` for PowerPoint | `pip install python-pptx` |
| pandas, NumPy or Polars data | that package |

## 2. Connect

| Write | When |
|---|---|
| `tg.launch()` | start ToriGraph without a window (the usual way) |
| `tg.launch(headless=False)` | start it with a window |
| `tg.connect("pipe://...")` | connect to a running ToriGraph |
| `tg.connect_or_launch()` | connect if the environment gives an address, otherwise start |

```python
import torigraph as tg

with tg.launch() as app:
    print(app.info()["version"])
```

ToriGraph ends when the `with` block ends. Without `with`, call `app.close()` at the end.

You can also use it inside the app. Open **Connectivity → Open Python Console...** (`Ctrl+Alt+Y`), and `import torigraph as tg` and `tg.connect()` are enough to control the current window. The SDK does not have to be installed for this.

**Where `ToriGraph.exe` is looked for**: `exe_path=` → the environment variable `TORIGRAPH_EXE` → `build/` in the repository → `PATH` → the registration made by the installer → the standard install folders

## 3. Examples

All of them run as they are.

### Draw a graph from a table and save it

```python
import torigraph as tg

with tg.launch() as app:
    t = app.create_table({"Time": [0, 1, 2, 3], "Depth": [0.0, 1.1, 1.9, 3.2]})
    g = app.plot_xy(t, "Time", ["Depth"], xlabel="Time (h)", ylabel="Depth (mm)")
    g.apply_style_preset("isij_85mm")
    g.auto_layout()
    g.export("depth.png", dpi=600)
```

### Analyse a tensile test from pandas

You need `pip install numpy pandas`.

```python
import numpy as np
import pandas as pd
import torigraph as tg

e = np.linspace(0, 0.16, 161)
s = np.where(e <= 0.004, 71000 * e, 284 + 310 * (1 - np.exp(-18 * (e - 0.004))))
df = pd.DataFrame({"Strain": e * 100, "Stress": s})
df.attrs["units"] = {"Strain": "%", "Stress": "MPa"}

with tg.launch() as app:
    g = app.plot_xy(df, "Strain", "Stress", style="line")
    r = g.analyze_tensile(offset=0.002)
    print(f"0.2 % proof stress {r['offset_yield_stress']:.0f} MPa")
    g.export("tensile.pdf")
```

### Send sample data to PowerPoint

You need `pip install python-pptx`. The graphs on the slide can be edited with a double-click.

```python
import torigraph as tg

with tg.launch() as app:
    names = ["tensile_alznmg", "xrd_aged_alloy"]
    graphs = [app.graph(app.load_sample_dataset(n)["graph"]) for n in names]
    app.to_pptx("samples.pptx", graphs, per_slide=2,
                preset="lab_slide_83mm", overwrite=True)
```

### Undo everything if a step fails

Everything inside `app.batch()` is run as one step and undone if something fails. You cannot read values (such as `g.info()`) inside it.

```python
import torigraph as tg

with tg.launch() as app:
    with app.batch():
        t = app.create_table({"Temper": ["T4", "T6", "T73"], "HV": [140, 190, 165]})
        g = app.plot_bars(t, "Temper", "HV")
        g.add_reference_line(180, label="Target")
    g.export("hardness.png")
    g.to_python_script("redraw.py")  # write code that redraws the graph
```

## 4. Good to know

**Passing data**: `plot_xy` takes a table, a DataFrame, a dictionary or arrays.

```python
import torigraph as tg

with tg.launch() as app:
    x, y1, y2 = [0, 1, 2, 3], [0, 1, 4, 9], [0, 2, 3, 5]
    app.plot_xy({"x": x, "y": y1}, "x", ["y"])                 # dictionary
    app.plot_xy(x=x, y=y1)                                      # arrays
    app.plot_xy(x=x, y=[y1, y2], y_err=[[0.1] * 4, [0.2] * 4])  # two curves with error bars
```

**Looking up arguments**: `app.describe_api("graph.set_axis")` shows the arguments, the allowed values and an example.

**Long calculations**: a call waits up to 120 seconds. To wait longer, use `tg.launch(rpc_timeout=600)`.

**Versions**: if the SDK and the program differ, you get a `ToriGraphVersionWarning`. Install the SDK of the same version.

**Connections and authentication**, exit codes and running scripts from the command line are described in [CLI and automation](../docs/cli-and-automation.md).

## 5. Working on the SDK

```bash
pip install -e "./python[test]"
pytest python/tests -m "not app"    # tests that do not need ToriGraph
pytest python/tests -m "not slow"   # also tests that use ToriGraph (set TORIGRAPH_EXE)
```

The license is GPL-2.0-or-later.
