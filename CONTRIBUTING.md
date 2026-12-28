# Contributing to ToriGraph

How to set up the source, check a change and add tests or translations. Reports of bugs and requests are welcome as [GitHub issues](https://github.com/kzykshmz/ToriGraph/issues). Please report security problems [privately](SECURITY.md).

- [1. Set up](#1-set-up)
- [2. Everyday commands](#2-everyday-commands)
- [3. Before you open a pull request](#3-before-you-open-a-pull-request)
- [4. Coding rules](#4-coding-rules)
- [5. Adding a C++ test](#5-adding-a-c-test)
- [6. Adding a Python test](#6-adding-a-python-test)
- [7. Japanese translation](#7-japanese-translation)
- [8. Changing the documentation](#8-changing-the-documentation)
- [9. Safety rules](#9-safety-rules)
- [10. License of contributions](#10-license-of-contributions)

The [architecture](docs/architecture.md) page shows what is where in the source tree.

## 1. Set up

```bash
git clone --recursive https://github.com/kzykshmz/ToriGraph.git
```

Then follow [Building on Windows](INSTALL.md#2-building-on-windows). On Japanese Windows use `scripts/dev.ps1` rather than `cmake` directly. Otherwise changes to header files may be missed.

## 2. Everyday commands

Run them as `powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 <command>`.

| Command | What it does |
|---|---|
| `build` | configure and build what has changed |
| `test -Suite 78` | build, then run the chosen C++ suites (`40,77,78` for several) |
| `test -Parallel` | run all C++ suites in several processes |
| `asan -Suite 78` | the same with AddressSanitizer, in `build-asan/` |
| `smoke` | start the real program and close it |
| `py-test` | Python tests without the slow ones (`-Slow` adds them, as `gate` does) |
| `lint` | version, glossary, C++/Qt rules, documentation, Ruff |
| `format` | format the C++ files you changed |
| `cppcheck -Files <file>`, `tidy -Files <file>` | static analysis |
| `gate`, `gate-parallel` | everything; `gate-parallel` adds AddressSanitizer |

Useful flags: `-BuildDir <dir>`, `-Preset release|asan`, `-TestOnly`, `-NoBuild`, `-Jobs <n>`, `-Notify`.

`scidavis_ole_test.exe --list-suites` shows the suites.

## 3. Before you open a pull request

1. `lint` passes.
2. The C++ suites for the part you changed pass. If you changed memory handling, object lifetime or a file reader, run them with `asan` too.
3. `py-test` passes if you changed the SDK, the RPC methods or the `.pptx` export.
4. New texts in the interface have a Japanese translation, and the documentation is up to date in both languages.

## 4. Coding rules

**C++**: format with `dev.ps1 format` ([`_clang-format`](_clang-format)). `lint` also checks these rules ([`check_static_hygiene.py`](scripts/check_static_hygiene.py)):

| Rule | Do this |
|---|---|
| Settings | use `ApplicationWindow::getSettings()`, not a bare `QSettings` |
| Reading numbers | use `QLocale::RejectGroupSeparator`, not `OmitGroupSeparator` |
| Background colours in style sheets | put them in a selector block `{ ... }`, so that tooltips and popups do not inherit them |
| `&` in labels and actions | write `&&` where Qt reads shortcuts from the text |
| `&&` in `QFormLayout::addRow(QString, QLayout*)` | write a single `&`; this label has no shortcut |
| `Ctrl+A` with `QShortcut` | pass `Qt::WidgetWithChildrenShortcut` |
| Before `deleteLater()` | no `blockSignals(true)` and no `disconnect()` without arguments; Qt 5 may crash |
| `registerExtraTranslation()` | not for common words that have several meanings |

**Python**: Ruff with the settings in [`python/pyproject.toml`](python/pyproject.toml). The code must run on Python 3.8, and `torigraph` itself needs only the standard library. `python-pptx` is optional.

**Version**: see [INSTALL.md](INSTALL.md#5-version).

**Widgets**: give new buttons, tabs, fields and dialogs a unique `setObjectName(...)` and a clear `setAccessibleName(...)`.

## 5. Adding a C++ test

Take the next free number from `scidavis_ole_test.exe --list-suites`; `N` stands for it here.

1. Create `scidavis/src/ole_test_suites_N.cpp` with `int runSuiteN...(ApplicationWindow *)`.
2. Declare the function in [`ole_test_common.h`](scidavis/src/ole_test_common.h).
3. Add it to `kModularSuites[]` in [`ole_test.cpp`](scidavis/src/ole_test.cpp).
4. Add the file to `OLE_TEST_SRCS` and the number to `_ole_suite_ids` in [`scidavis/CMakeLists.txt`](scidavis/CMakeLists.txt).
5. If the suite uses the clipboard, add the number to `$serialClipboardSet` in [`scripts/dev.ps1`](scripts/dev.ps1) and to `kClipboardSuites[]` in `ole_test.cpp`.

## 6. Adding a Python test

Tests are in `python/tests/`. Mark them where it applies:

| Marker | Meaning |
|---|---|
| `app` | needs `ToriGraph.exe`; skipped if it is not found |
| `slow` | long; only `gate` and `py-test -Slow` run it |
| `gui` | opens a visible window |
| `visual` | compares pictures (needs Pillow and PyMuPDF) |
| `fuzz` | random input with Hypothesis |

## 7. Japanese translation

Add the text to [`ja_dictionary.tsv`](libscidavis/src/i18n/ja_dictionary.tsv): `English<TAB>Japanese`, and a Qt context as the third column if the same word needs different translations. Then run:

```powershell
python scripts/check_ja_glossary.py
```

`--fix` corrects known wording. `--sources` lists translations that are written in C++.

## 8. Changing the documentation

- User guides exist in Japanese (`*.ja.md`) and English (`*.md`). Change both.
- Settings and their defaults belong in the [cheat sheet](docs/cheatsheet.md); other pages link to it.
- Do not write numbers that go out of date, such as the number of tests or methods.
- `python scripts/check_docs.py` finds broken links, missing translations and names that no longer exist. `lint` runs it.

## 9. Safety rules

1. Keep `TORIGRAPH_NO_OLE_REGISTER=1` while you develop and test. Otherwise the development build replaces the PowerPoint link of the installed program. `dev.ps1` and the CMake presets set it.
2. Never end a running PowerPoint or Origin from a test or the SDK.
3. Do not link or ship Intel MKL. Use netlib BLAS or OpenBLAS.
4. If you build in parallel, use a different `-BuildDir` for each build.

## 10. License of contributions

Contributions are licensed under GPL-2.0-or-later, like the rest of the source. ToriGraph is based on SciDAVis and QtiPlot. Keep the existing copyright notices, [the credits](docs/credits.md) and [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md). More in [License and trademarks](docs/licensing.md).
