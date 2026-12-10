# PowerPoint OLE 連携 & Zero-COM `.pptx` ガイド

[English](powerpoint-ole.md) | **日本語**

[← ドキュメント一覧](README.md) · [はじめてガイド](getting-started.ja.md) · [トラブルシューティング](troubleshooting.ja.md)

ToriGraph 1.0.0（`GUI 1.0.0`）は、Windows OLE（`ToriGraph.Graph.1`）を使って Microsoft PowerPoint（`.pptx`）スライドへ **編集可能なベクターグラフ** を埋め込みます。静止画（PNG / EMF）の貼り付けとは異なり、埋め込まれたグラフには元データやプロジェクト状態が保持されるため、後から PowerPoint 上でダブルクリックするだけで ToriGraph が開き、曲線・軸・数値をそのまま再編集できます。

---

## 1. アーキテクチャ概要

```mermaid
flowchart LR
    subgraph ToriGraph["ToriGraph 1.0.0 (GUI 1.0.0 / ヘッドレス)"]
        G["グラフウィンドウ + データテーブル"]
    end

    G -->|"経路 1: PowerPoint 用にコピー (GUI 1.0.0: Ctrl+J / リボン: Ctrl+Shift+O)"| CB["クリップボード: Embed Source + EMF + DIB + PNG"]
    CB -->|"PowerPoint 上で Ctrl+V"| PPT["PowerPoint スライド (.pptx)"]

    G -->|"経路 2: GUI「PowerPoint へ送る (.pptx)...」"| Z1["Zero-COM PptxExport (OpenXML + Win32 CFB)"]
    Z1 --> PPT

    G -->|"経路 3: Python SDK to_pptx()"| Z2["Zero-COM python-pptx + StgCreateDocfile"]
    Z2 --> PPT

    PPT -->|"OLE オブジェクトをダブルクリック"| COM["Windows COM 参照 (ToriGraph.Graph.1)"]
    COM -->|"ToriGraph.exe -Embedding を起動"| EDIT["ライブ再編集 -> 保存して閉じるとスライドを即時更新"]
```

### OLE サーバー識別子と埋め込み構造

| 項目 | 値・動作 |
|---|---|
| **COM CLSID** | `{8E6B9541-3C74-4D28-A915-7D84E5A12001}` |
| **ProgID** | `ToriGraph.Graph.1`（互換エイリアス `SciDAVis.Graph.1` も同時登録） |
| **起動コマンド** | `"<インストール先>\ToriGraph.exe" -Embedding` |
| **埋め込み範囲** | `GraphOnly`（既定: アクティブなグラフ＋使用中の表/行列のみ）または `WholeProject`（プロジェクト全体＋結果ログ） |
| **スライドプレビュー** | ベクター **Windows EMF**（拡大しても劣化しない滑らかな表示） |

> **既定 `GraphOnly` と `WholeProject` の違い:** アクティブなグラフのみを埋め込むことで `.pptx` ファイル容量を小さく抑え、PowerPoint の OLE サイズ上限を回避します。GUI コピー時にプロジェクト全体を含めたい場合は、**「編集」→「PowerPoint コピーにプロジェクト全体を含める」** を切り替えてください。

---

## 2. PowerPoint へグラフを入れる 3 つの方法

| 方法 | 向いている用途 | クリップボード使用 | `POWERPNT.EXE` 起動 | 主な特徴 |
|---|---|---|---|---|
| **1. PowerPoint 用にコピー (編集可能)** | 開いているスライドへ手早く貼る | あり（`Embed Source` + EMF + DIB + PNG） | なし（手動 `Ctrl+V`） | **`GUI 1.0.0`** ではグラフ上で `Ctrl+J`（リボン UI では `Ctrl+Shift+O`）→ PowerPoint で `Ctrl+V` |
| **2. GUI「PowerPoint へ送る (.pptx)…」** | 複数グラフをまとめてスライド化する | なし | なし（**Zero-COM**） | 1 枚あたり `1 / 2 / 3 / 4 / 6` 図、`16:9` / `4:3`、`lab_slide_83mm` 自動 140% (18 pt) 配置、末尾追記・上書き |
| **3. Python SDK `to_pptx()`** | 再現可能な自動レポート・CI・エージェント | なし | なし（**Zero-COM**） | `alt_text` による冪等更新、テンプレート内の図形置換、cm 単位の `box` 指定 |

### 方法 1: PowerPoint 用にコピー (編集可能)

1. ToriGraph で 2D または 3D グラフウィンドウをアクティブにします。
2. **PowerPoint 用にコピー (編集可能)** を実行します：
   - **`GUI 1.0.0` の場合:** **「編集」→「PowerPoint 用にコピー (編集可能)」**、**「グラフ」→「PowerPoint」→「PowerPoint 用にコピー (編集可能)」**、**グラフ** ツールバーのボタン、またはグラフ選択中に **`Ctrl+J`** を押します。（※ `GUI 1.0.0` では `Ctrl+Shift+O` はカラーマネージャ、`Ctrl+Alt+O` は静止画像コピーに割り当てられています。）
   - **リボン UI の場合:** **「ホーム」** または **「書式・出力」→「PowerPoint 用にコピー」**、あるいは **`Ctrl+Shift+O`** を押します。
3. クリップボードに `Embed Source`（OLE2 複合ドキュメント）と **EMF** / **DIB** / **PNG** プレビューが格納されます。
4. PowerPoint へ切り替えて `Ctrl+V` で貼り付けます。

### 方法 2: GUI「PowerPoint へ送る (.pptx)…」 (Zero-COM)

1. **「ファイル」→「PowerPoint へ送る (.pptx)…」**（`GUI 1.0.0` の **グラフ** ツールバーの「PowerPoint へ送る」、またはリボン UI の **「書式・出力」→「PowerPoint へ送る」**）を開きます。
2. 対象グラフを選択します：**現在のグラフ** / **すべてのグラフ** / **選択したグラフ**。
3. スライドレイアウトを設定します：
   - **1 スライドあたりのグラフ数:** `1`、`2 (横並び)`、`3 (1 × 3)`、`4 (2 × 2)`、`6 (2 × 3)`
   - **スライドサイズ:** **ワイド画面 16:9**（`33.9 × 19.1 cm`）または **標準 4:3**（`25.4 × 19.1 cm`）（※既存 `.pptx` へ追記する場合は既存スライド寸法を維持）
   - **倍率 / プリセット:** `lab_slide_83mm`（`83.3 × 83.3 mm`, `12.9 pt` Arial）を適用したグラフは自動的に **140%**（`11.7 × 11.7 cm`）で配置され、スライド上で **18 pt** の読みやすい文字サイズになります。
4. 出力先の `.pptx` を指定します。既存ファイルがある場合は **末尾にスライド追加** または **ファイルを置換** を選べます。

### 方法 3: Python SDK `to_pptx()` (Zero-COM)

`app.to_pptx()` と `g.to_pptx()` は、`python-pptx` と Win32 `ole32.dll`（`StgCreateDocfile`）を使って **COM プロセスを一切起動せず**（`POWERPNT.EXE` を起動・終了せず、クリップボードも汚さずに）`.pptx` を生成・更新します。

```bash
pip install python-pptx
```

```python
import torigraph as tg

with tg.launch(headless=True) as app:
    # ... g1, g2 を作成 ...
    # 16:9 スライドに 1 枚あたり 2 グラフ配置。lab_slide_83mm は自動で 140% (18 pt) に拡大
    app.to_pptx(
        "weekly_report.pptx",
        [g1, g2],
        per_slide=2,
        widescreen=True,
        preset="lab_slide_83mm",
        overwrite=True,
    )

    # 冪等な差分更新: alt_text="torigraph:<グラフ名>" を照合し、
    # PowerPoint 側で調整した重なり順・位置・サイズを保持したまま差し替え
    app.to_pptx("weekly_report.pptx", [g1, g2], deck="weekly_report.pptx", replace=True, overwrite=True)

    # テンプレートの 2 枚目にある特定の図形 / プレースホルダを置換
    app.to_pptx("out.pptx", [g1], deck="template.pptx", replace=[(2, "Picture 3")], overwrite=True)

    # cm 単位の座標を指定して 1 枚だけ配置: (left_cm, top_cm, width_cm)
    g1.to_pptx("single_slide.pptx", box=(2.5, 3.0, 14.0), overwrite=True)
```

主なオプション：
- **`per_slide`:** `1`, `2`, `3`, `4`, `6`。
- **`widescreen`:** `True` で 16:9（`33.867 × 19.05 cm`）、`False` で 4:3（`25.4 × 19.05 cm`）。
- **`preset="lab_slide_83mm"`:** `83.3 × 83.3 mm`・`12.9 pt` Arial プリセットを適用し、明示的な `scale` や幅指定 `box` がない限り **140%** 倍率（スライド上で実効 **18 pt**）で自動配置します。
- **`replace=True`（`deck=` 併用）:** 既存図形の `alt_text="torigraph:<グラフ名>"` を一致検索して差し替えるため、PowerPoint 上で調整済みの配置・サイズ・Z 順が維持されます。
- **`replace=[(slide_num, "Shape Name"), ...]`:** 既存テンプレート `.pptx` 内の指定図形やプレースホルダを置き換えます。
- **`box=(left, top, width)` / `(left, top, width, height)`:** 位置と寸法を **cm 単位** で明示指定します。
- **`embed_scope` / `allow_whole_project`:** 既定は `embed_scope="graph"`。プロジェクト全体を埋め込む場合は `embed_scope="project"` を指定します（グラフ単体抽出に失敗したときは `allow_whole_project=True` を指定しない限り `ToriGraphError` を送出します）。

---

## 3. ガードレールとファイル形式の制限

GUI エクスポータと Python `to_pptx()` の双方が PowerPoint の仕様上限を自動保護します：

| 制限・制約 | 動作 |
|---|---|
| **Strict OOXML (`.pptx`)** | **非対応。** *Strict Open XML プレゼンテーション* 形式で保存されたテンプレートは名前空間が異なるためエラーになります。PowerPoint で標準の **PowerPoint プレゼンテーション (`.pptx`)** として保存し直してください。 |
| **128 MB OLE ストリーム上限** | PowerPoint は単一 OLE2 ストリーム ≥ 128 MB を拒否します。`WholeProject` が 128 MB を超える場合は自動で `GraphOnly` にダウングレードし、それでも超える場合は警告を出して静的 EMF 画像にフォールバックします。 |
| **256 MB OLE2 CFB 上限** | OLE2 複合ファイル（`.bin`）は合計 256 MB 未満である必要があります。上限を超える場合も同様に自動ダウングレード／静的 EMF フォールバックを行います。 |

---

## 4. PowerPoint 上でのダブルクリック再編集

1. PowerPoint スライド上の埋め込み ToriGraph オブジェクトをダブルクリックします。
2. Windows COM が `"ToriGraph.exe" -Embedding`（または登録済み `ToriGraph.Graph.1` サーバー）を起動します。
3. ToriGraph 上で曲線・軸範囲・ラベル・フィットモデル・元データ表を編集します。
4. 編集ウィンドウを閉じる（または更新して閉じる）と、PowerPoint 側のベクター EMF プレビューが即座に最新化され、スライド上の配置とサイズはそのまま保たれます。

---

## 5. OLE サーバー登録・修復・開発時の保護

### 一般ユーザー・ポータブル版での登録と修復

- 統合インストーラー（Inno Setup）は管理者権限不要で `HKCU\Software\Classes` へ `ToriGraph.Graph.1` と `SciDAVis.Graph.1` を自動登録します。
- ポータブル ZIP 版を移動した後や開発ビルド実行後などに、PowerPoint でダブルクリックしても起動しなくなった場合は：
  1. ToriGraph 内の **「ヘルプ」→「PowerPoint 連携 (OLE 登録) を修復…」**（またはスタートメニューの **ToriGraph → Re-register OLE Server**）を実行します。
  2. PowerPoint を完全に閉じて開き直し、再度グラフをダブルクリックします。

### PowerShell 登録スクリプト（`scripts/register-ole.ps1`）

```powershell
# HKCU / HKLM の登録状態と ToriGraph.exe 隣の Qt5Core.dll を点検
powershell -ExecutionPolicy Bypass -File scripts/register-ole.ps1 -Mode Inspect

# ユーザー単位で OLE サーバーを登録（ToriGraph.exe を自動検出、または -ExePath 指定）
powershell -ExecutionPolicy Bypass -File scripts/register-ole.ps1 -Mode Install

# ユーザー単位の HKCU OLE キーを削除
powershell -ExecutionPolicy Bypass -File scripts/register-ole.ps1 -Mode Uninstall
```

### `HKCU` と `HKLM` の優先順位

古い全ユーザー向けインストールが `HKLM\Software\Classes\CLSID\{8E6B9541-3C74-4D28-A915-7D84E5A12001}` に残っている場合でも、Windows は現在のユーザーの `HKCU\Software\Classes` を優先します。両方の状態は `scripts/register-ole.ps1 -Mode Inspect` で確認できます。古い `HKLM` 登録を完全に消したい場合は、Windows の「設定」→「アプリ」から旧版をアンインストールしてください（管理者権限が必要）。

### 安全な開発・テスト実行（`TORIGRAPH_NO_OLE_REGISTER=1`）

開発ビルドや自動テストを実行するときは、環境変数 `TORIGRAPH_NO_OLE_REGISTER=1` を維持してください（`scripts/dev.ps1` と `CMakePresets.json` では自動設定されます）。これによりテスト実行が日常使用中の `ToriGraph.Graph.1` 登録を上書きする事故を防げます。
