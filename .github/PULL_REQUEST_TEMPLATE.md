## Summary

<!-- Briefly describe what this PR changes and why. -->

## Related Issue

<!-- Closes #123 -->

## Component(s)

- [ ] Core GUI / Plotting & Inspector (`libscidavis/`, `scidavis/`)
- [ ] Curve Fitting / MatSci Workbench / Plugins (`libscidavis/`, `fitPlugins/`)
- [ ] Python SDK / JSON-RPC (`python/torigraph/`)
- [ ] PowerPoint OLE / `.pptx` / File Import (`.xlsx`, `.opju`, `.opj`, ASCII)
- [ ] i18n (`libscidavis/src/i18n/`, `I18nJapanese.cpp`)
- [ ] Build / Installer / CI (`CMakeLists.txt`, `scripts/`, `installer/`, `.github/workflows/`)
- [ ] Documentation

## Verification

- [ ] `powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 lint` passes (version SSOT, `ja_dictionary.tsv` glossary, static hygiene rules, Ruff)
- [ ] Relevant C++ regression suites pass (`powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 test -Suite ...` or `test -Parallel`)
- [ ] MSVC AddressSanitizer passes (`powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 asan -Suite ...`) *(required when touching C++ memory management, object lifetime, or parsers)*
- [ ] Python SDK tests pass (`powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 py-test`) *(required when touching Python SDK, JSON-RPC, or `.pptx`)*
- [ ] Documentation, Japanese translations (`ja_dictionary.tsv`), and Version SSOT (`CMakeLists.txt` + `python/torigraph/__init__.py`) updated where applicable

## Safety & Policy Checks

- [ ] `TORIGRAPH_NO_OLE_REGISTER=1` maintained during development/testing (no HKCU OLE registry pollution)
- [ ] No Intel MKL (`mkl_rt`) dependency introduced or redistributed
- [ ] No forced termination of existing `POWERPNT.EXE` or Origin processes (`.pptx` export uses Zero-COM)
- [ ] No unintended `git push` or local user configuration side-effects
