---
name: torigraph-crash-triage
description: ToriGraphがクラッシュした際に保存されたMiniDump (.dmp) とビルド時の分離PDBを使って、cdb.exe または WinDbgX でスタックトレースと原因箇所を特定するときに使う。「ToriGraphが落ちた」「クラッシュダンプを見て」「dmpを解析して」「起動時に落ちる原因を調べて」が合図。
---

# ToriGraph クラッシュダンプ（MiniDump + PDB）解析手順

## 1. ダンプと PDB の場所

- **クラッシュダンプ既定フォルダ**: `%LOCALAPPDATA%\ToriGraph\CrashDumps\ToriGraph-*.dmp`（環境変数 `TORIGRAPH_CRASH_DUMP_DIR` 指定時はその先）。
- **分離 PDB**: Release / RelWithDebInfo ビルドともに `build\scidavis\ToriGraph.pdb`（テスト実行ファイルなら `build\scidavis\scidavis_ole_test.pdb`、ASan ビルドなら `build-asan\scidavis\`）に出力される。
  - PDB と実行ファイルはビルドごとに GUID で紐づくため、**クラッシュしたバイナリと同じビルドの `build\scidavis\`** をシンボルパスに指定すること。

## 2. 最短の自動解析（MCP / `cdb.exe`）

1. **`torigraph-dev` MCP の `torigraph_crash_triage` ツール**を呼ぶ:
   - `dmp_path` 省略時は `%LOCALAPPDATA%\ToriGraph\CrashDumps` の最新 `.dmp` を自動で選ぶ。
   - `pdb_dir` にはクラッシュしたビルドの `scidavis` ディレクトリを指定する。
2. **CLI から直接 `cdb.exe` を実行する場合**:
   ```powershell
   $cdb = (Get-AppxPackage -Name '*WinDbg*' | Select-Object -First 1).InstallLocation + "\amd64\cdb.exe"
   $dmp = (Get-ChildItem "$env:LOCALAPPDATA\ToriGraph\CrashDumps\ToriGraph-*.dmp" | Sort-Object LastWriteTime -Descending | Select-Object -First 1).FullName
   $pdb = "D:\agy\ToriGraph\build\scidavis"
   & $cdb -z $dmp -y "$pdb;srv*" -c "!analyze -v; .ecxr; kp 30; q"
   ```
3. 対話的にメモリや変数を追いたい場合は `WinDbgX.exe -z "<dmp_path>"` を開く。

## 3. よくある終了コード（NTSTATUS）の読み方

| コード | 意味 | 典型原因 |
|---|---|---|
| `0xC0000005` | `STATUS_ACCESS_VIOLATION` | ダングリングポインタ（`QPointer` 未確認）、解放済み親ウィジェット参照、null 逆参照 |
| `0xC0000374` | `STATUS_HEAP_CORRUPTION` | 二重解放、ヒープ境界外書き込み（`dev.ps1 asan` で再現・特定） |
| `0xC0000409` | `STATUS_STACK_BUFFER_OVERRUN` | `__fastfail` / Qt `qFatal` / `abort()` / CRT セキュリティチェック失敗 |
| `0xC0000135` / `0xC0000139` | DLL / エントリポイント不在 | `.deps\Library\bin` の PATH 不足、古いオブジェクトとヘッダーの不整合（`dev.ps1 configure` で再構成） |

## 4. 原因特定後の標準対応

1. `kp 30` で見つかったソース行・ファイルを確認し、ポインタ寿命が絡む場合は `scripts/dev.ps1 asan -Suite <N>` でも検証する。
2. `ToriGraph.exe` 起動直後のクラッシュは C++ スイートでは検出できないため、修正後は必ず `scripts/dev.ps1 smoke` を通す。
