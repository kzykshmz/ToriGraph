# ToriGraph Python SDK（`torigraph`）

[English](https://github.com/kzykshmz/ToriGraph/blob/main/python/README.en.md) | **日本語**

ToriGraph を Python から動かすためのパッケージです。グラフの作成、解析、画像や PowerPoint への書き出しを自動でできます。Python 3.8 以上で動き、ほかのパッケージは不要です。

- [設定早見表（引数の意味と例）](https://github.com/kzykshmz/ToriGraph/blob/main/docs/cheatsheet.ja.md)
- [そのまま使えるレシピ集](https://github.com/kzykshmz/ToriGraph/blob/main/docs/cheatsheet.ja.md#13-レシピ集)
- [Python API 一覧](https://github.com/kzykshmz/ToriGraph/blob/main/python/API.ja.md)
- [すべてのドキュメント](https://github.com/kzykshmz/ToriGraph/blob/main/docs/README.ja.md)

## 1. 入れる

ToriGraph のインストーラーを使うと、Python 3.8 以上がある PC では SDK も一緒に入ります。ポータブル版では、ToriGraph のフォルダで次を実行します。

```powershell
powershell -ExecutionPolicy Bypass -File scripts/install-python-sdk.ps1
```

リポジトリから入れるときは `pip install -e ./python` です。

| 使う機能 | 追加で必要なもの |
|---|---|
| `to_pptx()` で PowerPoint に書き出す | `pip install python-pptx` |
| pandas・NumPy・Polars のデータを渡す | それぞれのパッケージ |

## 2. つなぐ

| 書き方 | 使う場面 |
|---|---|
| `tg.launch()` | 画面を出さずに ToriGraph を起動する（ふつうはこれ） |
| `tg.launch(headless=False)` | 画面を出して起動する |
| `tg.connect("pipe://...")` | 起動中の ToriGraph につなぐ |
| `tg.connect_or_launch()` | 接続先が環境変数にあればつなぎ、なければ起動する |

```python
import torigraph as tg

with tg.launch() as app:
    print(app.info()["version"])
```

`with` を抜けると ToriGraph は終了します。`with` を使わないときは、最後に `app.close()` を呼んでください。

アプリの中からも使えます。**接続 → Pythonコンソールを開く...**（`Ctrl+Alt+Y`）で開くと、`import torigraph as tg` と `tg.connect()` だけで、今の画面を操作できます。SDK を入れておく必要はありません。

**`ToriGraph.exe` を探す順番**：`exe_path=` の指定 → 環境変数 `TORIGRAPH_EXE` → リポジトリの `build/` → `PATH` → インストール時の登録 → 標準のインストール先

## 3. 例

どれもそのまま動きます。

### 表からグラフを描いて保存する

```python
import torigraph as tg

with tg.launch() as app:
    t = app.create_table({"Time": [0, 1, 2, 3], "Depth": [0.0, 1.1, 1.9, 3.2]})
    g = app.plot_xy(t, "Time", ["Depth"], xlabel="Time (h)", ylabel="Depth (mm)")
    g.apply_style_preset("isij_85mm")
    g.auto_layout()
    g.export("depth.png", dpi=600)
```

### pandas のデータで引張試験を解析する

`pip install numpy pandas` が必要です。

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
    print(f"0.2 % 耐力 {r['offset_yield_stress']:.0f} MPa")
    g.export("tensile.pdf")
```

### サンプルデータを PowerPoint に送る

`pip install python-pptx` が必要です。スライドのグラフは、ダブルクリックで直せます。

```python
import torigraph as tg

with tg.launch() as app:
    names = ["tensile_alznmg", "xrd_aged_alloy"]
    graphs = [app.graph(app.load_sample_dataset(n)["graph"]) for n in names]
    app.to_pptx("samples.pptx", graphs, per_slide=2,
                preset="lab_slide_83mm", overwrite=True)
```

### 途中で失敗したら元に戻す

`app.batch()` の中の操作は 1 回にまとめて実行され、失敗すると全部が取り消されます。中では値の読み取り（`g.info()` など）はできません。

```python
import torigraph as tg

with tg.launch() as app:
    with app.batch():
        t = app.create_table({"Temper": ["T4", "T6", "T73"], "HV": [140, 190, 165]})
        g = app.plot_bars(t, "Temper", "HV")
        g.add_reference_line(180, label="Target")
    g.export("hardness.png")
    g.to_python_script("redraw.py")  # 同じグラフを描き直すコードを作る
```

## 4. 知っておくと便利なこと

**データの渡し方**：`plot_xy` には、表、DataFrame、辞書、配列のどれでも渡せます。

```python
import torigraph as tg

with tg.launch() as app:
    x, y1, y2 = [0, 1, 2, 3], [0, 1, 4, 9], [0, 2, 3, 5]
    app.plot_xy({"x": x, "y": y1}, "x", ["y"])                 # 辞書
    app.plot_xy(x=x, y=y1)                                      # 配列
    app.plot_xy(x=x, y=[y1, y2], y_err=[[0.1] * 4, [0.2] * 4])  # 2 本とエラーバー
```

**引数を調べる**：`app.describe_api("graph.set_axis")` で、引数、選べる値、例が分かります。

**時間のかかる処理**：応答は 120 秒まで待ちます。延ばすときは `tg.launch(rpc_timeout=600)` とします。

**版の違い**：SDK と本体の版が違うと `ToriGraphVersionWarning` が出ます。本体と同じ版の SDK を入れ直してください。

**接続の方式や認証**、終了コード、コマンドラインからの実行は [CLI・自動化リファレンス](https://github.com/kzykshmz/ToriGraph/blob/main/docs/cli-and-automation.ja.md) にあります。

## 5. SDK を開発する人へ

```bash
pip install -e "./python[test]"
pytest python/tests -m "not app"    # ToriGraph を使わないテスト
pytest python/tests -m "not slow"   # ToriGraph も使う（TORIGRAPH_EXE を設定する）
```

ライセンスは GPL-2.0-or-later です。
