# 設定早見表（チートシート）

[English](cheatsheet.md) | **日本語**

設定項目の意味・既定値・設定例を 1 ページにまとめました。GUI で使う人にも Python で使う人にも役立つように、両方の指定場所を並べています。

[← ドキュメント一覧](README.ja.md) · [はじめてガイド](getting-started.ja.md) · [困ったときは](troubleshooting.ja.md)

| 知りたいこと | 行き先 |
|---|---|
| 論文用・スライド用の体裁を選びたい | [1. スタイルプリセット](#1-スタイルプリセット) |
| 軸の範囲・目盛り・単位を変えたい | [2. 軸と目盛り](#2-軸と目盛り) |
| 線・シンボル・色を変えたい | [3. 線・シンボル・色](#3-線シンボル色) |
| 凡例・注釈・参照線を付けたい | [4. 凡例と注釈](#4-凡例と注釈) |
| ページ寸法やパネルの並びを決めたい | [5. ページとレイアウト](#5-ページとレイアウト) |
| 画像や PDF で保存したい | [6. 書き出し](#6-書き出し) |
| PowerPoint に入れたい | [7. PowerPoint](#7-powerpoint) |
| フィットの重みや出力を決めたい | [8. フィット](#8-フィット) |
| 起動オプション・環境変数を調べたい | [9. 起動オプション](#9-起動オプション) / [10. 環境変数](#10-環境変数) |
| 設定を研究室でそろえたい | [11. 設定ファイルと研究室の既定値](#11-設定ファイルと研究室の既定値) |
| ショートカットを調べたい | [12. ショートカット](#12-ショートカット) |
| コピーして使える例がほしい | [13. レシピ集](#13-レシピ集) |

**表の見方**

- `g` はグラフ（`g = app.plot_xy(...)` の戻り値）、`app` は接続（`app = tg.launch()` の戻り値）です。
- 既定値の「—」は「指定しなければ今の値のまま」という意味です。
- GUI の「インスペクタ」は、グラフを選ぶと画面の右に出る **オブジェクトマネージャ**（`Alt+8`）の下半分です。**全体・軸・曲線・凡例** の 4 つのタブがあります。

## 1. スタイルプリセット

寸法・文字・線の太さをまとめて決めます。書体はどれも Arial、枠は四辺で太さ 1 px、目盛りは内向き（主 4 px、副 2 px）、凡例の枠はなしです。

| ID | GUI での名前 | ページ (mm) | dpi | 文字 pt（軸題 / 目盛り / 凡例） | 線 / シンボル (px) | 使いどころ |
|---|---|---|---|---|---|---|
| `isij_85mm` | ISIJ 1段幅 | 85 × 85 | 600 | 11 / 10 / 9 | 2 / 7 | 論文の 1 段幅の図 |
| `journal_2col_175mm` | 論文 2 段幅 | 175 × 85 | 600 | 11 / 10 / 9 | 2 / 7 | 論文の 2 段幅の図 |
| `lab_slide_83mm` | 研究室スライド | 83.3 × 83.3 | 600 | 12.9 / 12.9 / 11.5 | 2 / 7 | スライド。140 % で貼ると 11.7 cm 角、文字 18 pt |
| `slide_28pt` | 大判スライド | 185 × 185 | 300 | 28 / 28 / 24 | 3 / 12 | スライド 1 枚に大きく 1 図 |

- 論文用の 2 つは、軸題の `Stress (MPa)` を `Stress / MPa` の形に直します。`Yield (theoretical)` のように、括弧の中が単位でないものは変えません。
- **GUI でワークシートや行列から描いたグラフには `isij_85mm` が自動で付きます。Python で作ったグラフには付きません。** 空の新規グラフ、円グラフ、三角図、極座標プロット、散布図行列と、解析が作るグラフの多くは、ピクセル単位のページのままです。Python で作ったグラフの大きさは、設定が初期状態なら 640 × 640 px、そうでなければ GUI で最後に使った寸法になります。Python では `g.apply_style_preset(...)` を呼んで、いつも同じ寸法にしてください。

| したいこと | GUI | Python |
|---|---|---|
| プリセットを付ける | インスペクタ **全体** の一覧で選び **適用** | `g.apply_style_preset("isij_85mm")` |
| 複数のグラフにまとめて付ける | **書式 → スタイルプリセットを複数グラフへ一括適用...** | `for` で繰り返す |
| 新規グラフに付けるものを変える | プリセット管理の **新規グラフに適用するプリセット**（「なし」も選べます） | — |
| 自分用のプリセットを作る | プリセット管理の **現在のグラフから作成** | `app.save_style_preset("my80", "80 mm", page_width_mm=80, page_height_mm=80)` |
| 一覧を見る | プリセット管理 | `app.list_style_presets()` |

プリセット管理は **書式 → スタイルプリセット → グラフプリセットの編集・追加...** で開きます。

## 2. 軸と目盛り

GUI はインスペクタの **軸** タブ、または **書式 → 軸と目盛り...** です。Python は `g.set_axis("x", ...)` の引数で、軸は `"x"`・`"y"`・`"top"`・`"right"` から選びます。

| 項目（GUI） | 意味 | Python 引数 | 既定・選択肢 | 例 |
|---|---|---|---|---|
| 最小 / 最大 | 軸の範囲 | `lim`（または `min`, `max`） | — | `lim=(0, 5)` |
| 刻み | 主目盛りの間隔。GUI では 0 で自動 | `step` | — | `step=1` |
| 補助目盛り | 主目盛りの間に入れる副目盛りの数 | `minor_ticks` | — | `minor_ticks=1` |
| スケール | 線形か対数か | `scale` | `"linear"`, `"log10"` | `scale="log10"` |
| 軸を反転 | 大きい値を左（下）に置く | `inverted` | — | `inverted=True` |
| 軸タイトル | 軸の題。単位は `(MPa)` のように書く | `title` | — | `title="Stress, σ (MPa)"` |
| 単位表記 | 単位の書き方 | `unit_format` | `"paren"` → `(MPa)`、`"slash"` → `/ MPa`、`"bracket"` → `[MPa]` | `unit_format="slash"` |
| 軸タイトル pt | 軸題の大きさ | `title_font_size` | —（プリセットの値） | `title_font_size=11` |
| 目盛り数字 pt | 目盛りの数字の大きさ | `numbers_font_size` | —（プリセットの値） | `numbers_font_size=10` |
| 数値表記 | 目盛りの数字の書式。「工学単位換算」（GUI のみ）では 1500 を 1.5k と表示する | `tick_format` | `"auto"`, `"f"`（小数）, `"e"`（指数）, `"superscript"`（10ⁿ） | `tick_format="superscript"` |
| 桁数 | 小数点以下の桁数など。指定しなければ、目盛りに合わせて自動で決まる | `precision` | — | `tick_format="f", precision=2` |
| 目盛りラベル | 数字を出すかどうか | `show_labels` | — | `show_labels=False` |
| 目盛りの向き | 内向きにするか | `ticks_inward` | — | `ticks_inward=True` |
| 角度（ダイアログ） | ラベルの傾き（度） | `label_rotation` | X 軸の項目名は、重なるときだけ -35° か -90° に傾く。自分で決めた角度は、プリセットを付けても変わらない | `label_rotation=45`。項目名を水平のままにするなら `0` |
| カテゴリ軸 | 数字の代わりに文字を並べる | `categories` | — | `categories=["A", "B", "C"]` |

| 軸のほかの設定 | GUI | Python（既定値） |
|---|---|---|
| 途中を省略する | インスペクタ **軸** の「軸の途中省略」 | `g.set_axis_break("x", start=1.5, end=2.5, position_pct=50)` |
| グリッド線 | **書式 → グリッド...** | `g.set_grid(x_major=True, y_major=True)`（すべて `False`） |
| 枠の形 | **書式 → 軸フレームプリセット** | `g.apply_frame_preset("box_inward")` ほかに `box_plain`, `open_l`, `zero_crossed` など |
| 右 Y 軸に曲線を描く | インスペクタ **曲線** の「右Y軸にプロット」 | `g.add_curve(t, "Rate", right_axis=True)`。右にカラーバーがあるグラフでは使えない |

## 3. 線・シンボル・色

GUI はインスペクタの **曲線** タブ、Python は `g.set_curve_style(0, ...)` です。最初の引数は曲線の番号（0 から）か名前です。

| 項目（GUI） | 意味 | Python 引数 | 選択肢 | 例 |
|---|---|---|---|---|
| 色 | 線とシンボルの色 | `color` | `#RRGGBB` か色名 | `color="#D55E00"` |
| 線幅 | 線の太さ | `lw`（`line_width`） | 数値 | `lw=1.5` |
| 線種 | 実線・破線など | `ls`（`line_style`） | `"-"`, `"--"`, `":"`, `"-."`, `"none"` | `ls="--"` |
| 形状 | シンボルの形 | `marker`（`symbol_style`） | `"o"` 丸, `"s"` 四角, `"^"` `"v"` `"<"` `">"` 三角, `"D"` ひし形, `"x"`, `"+"`, `"*"`, `"h"`, `"none"` | `marker="o"` |
| シンボルサイズ | シンボルの大きさ | `ms`（`symbol_size`） | 数値 | `ms=7` |
| 白抜きシンボル | 中を白く抜く | `symbol_hollow` | `True` / `False` | `symbol_hollow=True` |
| シンボルの間引き | 何点ごとに描くか | `symbol_skip` | 整数 | `symbol_skip=10` |
| 不透明度 | 線の濃さ | `alpha` | 0〜1、または 0〜255 | `alpha=0.5` |

`color`・`lw`・`ls`・`marker`・`ms`・`symbol_skip` は `app.plot_xy(...)` と `g.add_curve(...)` にもそのまま書けます。`plot_xy` では、その呼び出しで描くすべての曲線に効きます。

| まとめて変える | GUI | Python |
|---|---|---|
| 配色とシンボルの組 | インスペクタ **曲線** の「全曲線の配色・シンボルスキーム」 | `g.apply_series_scheme("okabe_ito")`。ほかに `bw_hollow_filled`, `blue_red_hollow`, `muted_categorical`, `cool_to_warm`, `viridis`, `origin_classic` |
| 配色だけ | **書式 → カラーパレットを適用** | `g.apply_palette("okabe_ito")`。ほかに `"ISIJ Monochrome"`, `"Nature NPG"`, `"Viridis"` など |
| 縦にずらして重ねる | **グラフ → ウォーターフォール / スタックオフセット...** | `g.set_stack_offsets(y_offset_pct=15)`（単位は %）。フィットや解析には元のデータを使う |
| 等高線・ヒートマップの色 | インスペクタ **曲線** の「カラースケール・等高線」 | `g.set_colorbar(palette="viridis", log=True)`。範囲は `z_min` と `z_max`（片方だけでもよい）。`palette` は `viridis`, `plasma`, `inferno`, `magma`, `cividis`, `jet`, `coolwarm`, `bwr`, `grayscale` |

## 4. 凡例と注釈

| したいこと | GUI | Python | 既定・選択肢 |
|---|---|---|---|
| 凡例の位置 | インスペクタ **凡例** の「ワンクリック配置」 | `g.set_legend(position="top_left")` | `auto`, `avoid_data`, `top_right`, `top_left`, `bottom_right`, `bottom_left`, `top_center`, `bottom_center`, `outside_right`（紙面が横に広がることがある） |
| データを避けて置く | 同「空白領域へ配置」 | `g.auto_place_legend()` | |
| 凡例の列数・大きさ・枠 | インスペクタ **凡例** | `g.set_legend(columns=2, font_size=9, frame=False)` | |
| 凡例を隠す | 同「凡例を表示」を外す | `g.set_legend(visible=False)` | |
| 文字を置く | **挿入 → テキスト追加**（`6`） | `g.add_text("annealed", x=1.0, y=300)` | `font_size=11`, `angle=0`（反時計回りの度数）, `frame=0`。`x`, `y` は左上の位置（軸の値） |
| 矢印を描く | **挿入 → 矢印を描画** | `g.add_arrow(1, 100, 2, 300)` | `width=1.0`, `end_arrow=True`, `start_arrow=False` |
| 参照線 | インスペクタ **軸** の「参照線」 | `g.add_reference_line(235, orientation="horizontal", label="YS")` | `style` は `solid`, `dash`（既定）, `dot`, `dashdot` |
| 帯を塗る | — | `g.add_shaded_band([0, 4], [200, 200], [260, 260])` | `color="#1E66B8"`, `alpha=55`（0〜255） |
| エラーバー | **挿入 → エラーバー追加...** | `g.add_error_bars("SD")` | 数値の列だけ使える。`direction="y"`（または `"x"`） |
| エラーバンド | **挿入 → エラーバンドを追加...** | `g.add_error_band(0, "SD")` | `alpha=64`（0〜255） |
| (a), (b) の記号 | インスペクタ **全体** の「パネルラベル」 | `g.set_panel_labels()` | `placement` は `outside_top_left`（既定）か `inside_top_left` |

### 上付き・下付き・斜体・ギリシャ文字

| 書きたいもの | 軸の題 | すべての文字（題、凡例、注釈、ラベル） |
|---|---|---|
| s⁻¹、m<sup>1/2</sup> | `s^{-1}`、`m^{1/2}` | `s<sup>-1</sup>` |
| H₂O | `H_{2}O` | `H<sub>2</sub>O` |
| 斜体の *T* | `<i>T</i>` | `<i>T</i>` |
| σ、ε、° | そのまま入力 | そのまま入力 |

- 波括弧は省かないでください。`H_2O` と書くと「2O」が下付きになります。
- タグは列の名前にも使え、凡例にもその形で出ます。例：`t.set_meta("y", long_name="H<sub>2</sub>O")`
- 画面では、文字をダブルクリックします。上に出るバーに、斜体、X²、X₂、ギリシャ文字のボタンがあります。

## 5. ページとレイアウト

| したいこと | GUI | Python | 既定・選択肢 |
|---|---|---|---|
| ページ寸法を決める | **書式 → ページ設定...** | `g.set_page_size(85, 60, unit="mm", dpi=600)` | `unit` は `mm`（既定）, `cm`, `inch`, `px`。`dpi=300` |
| グラフの枠の大きさを決める | インスペクタ **全体**「描画枠の大きさ (100 % 表示)」 | `g.set_page_size(85, 60, frame_width=50, frame_height=35)` | 単位は mm、5〜1000。目盛りや題の場所が足りないときは、小さく描かれる |
| 縦横比を固定する | **書式 → グラフ縦横比** | `g.set_aspect_ratio(1.0)` | 1.0 = 正方形。軸や凡例を変えても比は変わらず、場所が足りないときは枠が小さくなる |
| 余白と重なりを自動で直す | **グラフ → 自動レイアウト** | `g.auto_layout()` | `dry_run=True` なら調べるだけ。自分で決めた軸の範囲は、データが見えるかぎり変えない |
| パネルを足す | **グラフ → 新しいレイヤ (軸)** | `g.add_layer()` | |
| パネルを並べる | **グラフ → レイヤ管理...** | `g.arrange_layers(1, 2)`（1 行 2 列） | `share_x=True` で列ごとに X の範囲、`share_y=True` で行ごとに Y の範囲がそろう。データを変えても、この範囲は変わらない |
| 別々のグラフを 1 枚にまとめる | **グラフ → グラフウィンドウを結合...** | `app.merge_graphs(["Graph1", "Graph2"], cols=2)` | `rows` か `cols` の片方だけでよい |
| 拡大図を入れる | **グラフ → 新しいレイヤ (軸)** | `g.add_inset(x_min=1, x_max=2, y_min=200, y_max=420)` | `rel_x=0.55`, `rel_y=0.10`, `rel_w=0.38`, `rel_h=0.38`（ページに対する割合） |

## 6. 書き出し

GUI は **ファイル → グラフのエクスポート → 現在のグラフ...**（グラフを選んで `Ctrl+G`）、Python は `g.export("fig1.png", dpi=600)` です。形式は拡張子で決まります。

| 形式 | 向いている用途 | GUI | Python |
|---|---|---|---|
| PNG | スライド、Word、Web | ○ | `.png` |
| TIFF | 論文の投稿（可逆圧縮） | ○ | `.tif`, `.tiff` |
| PDF | 論文、LaTeX（拡大しても粗くならない） | ○ | `.pdf` |
| SVG | Inkscape や Illustrator での仕上げ | ○ | `.svg` |
| EMF | Word・PowerPoint（Windows） | ○ | `.emf` |
| JPEG, BMP | 指定されたとき | — | `.jpg`, `.bmp` |

EPS と PS は書けません。Python で `.eps` を指定すると `fig1.eps.pdf` という PDF ができ、戻り値に警告が入ります。

| 項目（GUI） | 意味 | Python 引数 | 既定・範囲 |
|---|---|---|---|
| 出力解像度 (DPI) | 画像の細かさ | `dpi` | GUI は 600。Python はグラフのページの DPI（設定が初期状態なら 300、`isij_85mm` など 600 dpi のプリセットを当てると 600）。範囲は GUI が 72〜2400、Python が 36〜2400 |
| 背景を透明にする | 白い背景を抜く | `transparent` | オフ |

**画素数の目安**は「幅 mm ÷ 25.4 × dpi」です。85 mm・600 dpi なら約 2008 px、175 mm・600 dpi なら約 4134 px になります。1 枚の画像は 2 億画素までなので、185 × 185 mm のページは 1941 dpi までです。上限を超えると、使える最大の dpi をメッセージで知らせます。

**3D グラフ**は 72〜600 dpi で、長いほうの辺が 3200 px までです。指定より低い dpi になったときは、結果に `warning` が入ります。

**細かいヒートマップ**は細部まで書き出すため、PDF、SVG、EMF のファイルが数 MB になることがあります。

## 7. PowerPoint

貼り付けたグラフは、ダブルクリックすると ToriGraph で編集し直せます。手順は [PowerPoint 連携ガイド](powerpoint-ole.ja.md) にあります。

| 方法 | GUI | Python |
|---|---|---|
| 開いているスライドに貼る | グラフを選んで `Ctrl+J`、PowerPoint で `Ctrl+V` | `g.copy_ole()` |
| `.pptx` を作る・追記する | **ファイル → PowerPoint へ送る...** | `app.to_pptx("report.pptx", [g])`（名前は `.pptx` で終える） |

`to_pptx` の設定です（Python では `pip install python-pptx` が必要です）。

| 項目（GUI） | 意味 | Python 引数 | 既定・選択肢 | 例 |
|---|---|---|---|---|
| 1 枚に並べる数 | スライド 1 枚のグラフ数 | `per_slide` | `1`。ほかに `2`, `3`, `4`, `6` | `per_slide=2` |
| スライドの大きさ | 16:9 か 4:3 | `widescreen` | `True`（16:9） | `widescreen=False` |
| 貼り付け倍率 | 元の寸法に対する倍率 | `scale` | なし（枠に合わせる）。`lab_slide_83mm` の図は自動で 140 %（1 枚に 3 図以上並べると枠に合わせて縮む） | `scale=1.4` |
| — | 書き出す前に付けるプリセット | `preset` | なし | `preset="lab_slide_83mm"` |
| — | 位置と幅（cm） | `box` | なし。`(左, 上, 幅)` か `(左, 上, 幅, 高さ)` | `box=(2.5, 3.0, 14.0)` |
| — | 元にする既存のファイル | `deck` | なし（新しく作る） | `deck="template.pptx"` |
| — | 置くスライドの番号（1 から） | `slide` | なし（新しいスライド） | `slide=2` |
| — | 前に入れた同じグラフを差し替える | `replace` | なし。`True` か `[(2, "Picture 3")]` | `replace=True` |
| — | 同じ名前のファイルを上書きする | `overwrite` | `False` | `overwrite=True` |
| — | スライドの題 | `titles` | なし | `titles=["引張試験"]` |
| PowerPoint 用コピーにプロジェクト全体を埋め込む（**編集** メニュー、コピーのとき） | 埋め込むデータの範囲 | `embed_scope` | `"graph"`（図と、その表だけ）か `"project"` | `embed_scope="graph"` |

## 8. フィット

GUI は **解析 → 非線形曲線フィット...**（`Ctrl+Y`）と **解析 → フィット** です。Python では `app.fit_linear`・`app.fit_polynomial`・`app.fit_nonlinear` を使います。

| 項目 | 意味 | Python 引数 | 既定・選択肢 | 例 |
|---|---|---|---|---|
| 対象 | どの曲線に合わせるか | `graph`, `curve` | 作業中のグラフの最初の曲線 | `graph=g, curve=0` |
| 関数 | 組み込みの式の名前 | `model` | `"Gauss"`, `"Lorentz"`, `"Boltzmann"`, `"Arrhenius"`, `"Hollomon"` など。一覧は `app.list_fit_models()` | `model="Gauss"` |
| 自分の式 | `x` を使った式 | `formula`, `param_names` | — | `formula="a*x+b", param_names=["a", "b"]` |
| 初期値 | 計算の出発点 | `init_params` | 自動 | `init_params={"xc": 2}` |
| 範囲 | パラメータの下限と上限 | `bounds` | なし | `bounds={"xc": [1, 4]}` |
| 固定 | 動かさないパラメータ | `fixed` | なし | `fixed=["y0"]` |
| 次数 | 多項式の次数 | `order` | `2` | `app.fit_polynomial(3, graph=g)` |
| 式の表示 | グラフに式を書く（多項式） | `show_legend` | `False` | `show_legend=True` |
| X の範囲 | 使う点の範囲（線形・非線形フィット）。片方だけでもよい | `x_min`, `x_max` | 全体 | `x_min=0.1, x_max=0.5` |
| 重み | 点ごとの重み（下の表） | `weighting` | エラーバーがあれば `"instrumental"`、なければ `"none"` | `weighting="none"` |
| 重みの列 | 重みや誤差の入った列。`weighting` も一緒に指定する | `weight_col` | なし | `weighting="instrumental", weight_col="SD"` |
| 誤差のスケーリング | 標準誤差に √(χ²/自由度) を掛ける | `scale_errors` | 重みなしでは掛け、重みありでは掛けない | `scale_errors=True` |

| `weighting` | GUI での名前 | 重み |
|---|---|---|
| `"none"` | 重みなし | すべて同じ |
| `"instrumental"` | 器械重み（関連付けられたY誤差列） | 1/σ²。σ はエラーバー、または `weight_col` |
| `"dataset"` | 器械重み（任意の誤差列を指定） | 1/σ²。`weight_col` が必要 |
| `"statistical"` | 統計重み | 1/\|Y\|。Y = 0 の点には、0 を除いて最も小さい \|Y\| の重みを使う |
| `"proportional"` | 比例重み | 1/Y²。Y = 0 の点は除き、`r["notes"]` で知らせる |
| `"variance"` | 分散重み | 1/s²。s² を `weight_col` で渡す |
| `"direct"` | 直接重み | 列の値そのもの。`weight_col` が必要 |

戻り値は辞書です。`r["r2"]`・`r["slope"]`・`r["slope_se"]`（線形）、`r["params"]`・`r["errors"]`（多項式・非線形）で結果を読めます。実際に使われた重みは `r["weighting"]` で確かめられます。重みや誤差が空、またはマスクしてある点は、計算から除きます。

### 外れ値を除く

その点をマスクします。値は表に残り、グラフには赤い × 印が付きますが、フィットと統計の計算からは除かれます。

| したいこと | GUI | Python |
|---|---|---|
| 1 点をマスクする | 点を右クリックして **このデータ点をマスク**。または **データ → データマスク → データ点をマスク (クリック)**（`Ctrl+Shift+M`） | `t.mask_rows(2, "y")`（行は 0 から数える） |
| 範囲をマスクする | **データ → データマスク → 矩形領域をマスク (ROI)** | `g.mask_region(2.5, 3.5, 20, 40)` |
| 検定で外れ値を探してマスクする | **統計 → 記述統計 → 外れ値検定 (Grubbs / ESD / Dixon)...** | `app.outlier(t, "y", mask_outliers=True)` |
| マスクを外す | **データ → データマスク → グラフ上の全マスクをクリア** | `g.clear_masks()`、`t.clear_masks()` |

マスクする前に Python から行ったフィットの結果は変わりません。もう一度実行してください。

## 9. 起動オプション

`ToriGraph.exe [オプション] [ファイル]` の形で使います。

| オプション | 意味 | 例 |
|---|---|---|
| `--lang=XX`, `-l=XX` | 表示言語（`ja` か `en`） | `ToriGraph.exe --lang=en` |
| `--ui-style <名前>` | 画面の種類。`gui_1_0_0`（既定）か `torigraph`（リボン） | `--ui-style torigraph` |
| `--run-python <スクリプト> [引数]` | Python スクリプトを実行する | `--headless --run-python plot.py D:\data\data.csv` |
| `--headless` | 画面を出さずに起動する | 上の例 |
| `--rpc-port <番号>` | 自動操作を受け付ける TCP ポート（0 = 自動） | `--rpc-port 0` |
| `--rpc-port-file <パス>` | 接続先をファイルに書き出す | `--rpc-port-file ep.txt` |
| `--rpc-pipe <名前>` | 名前付きパイプで受け付ける | `--rpc-pipe mytg` |
| `-m`, `--manual` | かんたんガイドを開く | |
| `-v`, `--version` / `-h`, `--help` | 版数 / 使い方を表示する | |

`--run-python` のスクリプトは、スクリプトのあるフォルダーで動きます。データのファイルはフルパスで指定してください。終了コードなどの詳細は [CLI と自動化](cli-and-automation.ja.md) にあります。

## 10. 環境変数

| 変数 | 意味 | 例 |
|---|---|---|
| `TORIGRAPH_EXE` | Python が起動する `ToriGraph.exe` の場所 | `C:\Tools\ToriGraph\ToriGraph.exe` |
| `TORIGRAPH_UI_STYLE` | 画面の種類（保存した設定は変わりません） | `torigraph` |
| `TORIGRAPH_PYTHON_EXECUTABLE` | アプリの中から使う Python | `C:\Python313\python.exe` |
| `TORIGRAPH_RPC_ENDPOINT` | `tg.connect()` の接続先 | `tcp://127.0.0.1:50000` |
| `TORIGRAPH_SETTINGS_INI` | 設定の保存先を INI ファイルに変える | `D:\tg\settings.ini` |
| `TORIGRAPH_NO_OLE_REGISTER` | `1` で PowerPoint 連携の登録を変えない（開発・試用向け） | `1` |
| `QT_OPENGL` | `software` で 3D グラフをソフトウェア描画にする（表示が崩れるとき） | `software` |

## 11. 設定ファイルと研究室の既定値

自分の設定は Windows のレジストリ（`HKEY_CURRENT_USER\Software\ToriGraph\ToriGraph`）に保存されます。別の PC に移すときは **環境設定 → 設定ファイル → 設定を書き出す...** と **設定を読み込む...** を使います。自分で作ったスタイルプリセットと軸フレームプリセットも一緒に移ります。

研究室で設定をそろえるには、`ToriGraph.exe` と同じフォルダに `torigraph-lab-defaults.ini` を置きます。

```ini
[%General]
Language=ja
AutoSaveTime=10

[2DPlots]
ToriGraphStyleVersion=10
Curves\LineWidth=2
Curves\SymbolSize=7

[StylePresets]
NewGraphPreset=lab_slide_83mm

[ExportImage]
Resolution=600
```

- 優先順位は「本人の設定 → 研究室のファイル → 組み込みの既定値」です。本人が変えた項目は上書きされません。
- グラフを開いたまま ToriGraph を終了すると、そのグラフの見た目が記憶され、以後は本人の設定として扱われます。
- `[%General]` の `%` は必要です。付けないと読み込まれません。
- **`[2DPlots]` の項目を書くときは、`ToriGraphStyleVersion=10` も一緒に書いてください。** ないと、初めて起動した人の `Curves\...` や `Ticks\...` は組み込みの値になります。
- 確実なのは、1 台で好みの設定にして書き出した INI から、必要な行だけ残す方法です。

| キー | 意味 | 組み込みの既定値 |
|---|---|---|
| `[%General] Language` | 表示言語 | 日本語版 Windows では `ja` |
| `[%General] UiStyle` | 画面の種類（`origin` = GUI 1.0.0、`torigraph` = リボン） | `origin` |
| `[%General] UndoLimit` | 元に戻せる回数 | `50` |
| `[%General] AutoSave` / `AutoSaveTime` | 回復用コピーを作るか / 間隔（分） | `true` / `15` |
| `[StylePresets] NewGraphPreset` | 新規グラフに付けるプリセット（`none` で付けない） | `isij_85mm` |
| `[StylePresets] SharedFolder` | 共有プリセット（`.json`）のフォルダ | なし |
| `[2DPlots] Curves\LineWidth` / `Curves\SymbolSize` | プリセットを付ける前の線幅 / シンボル | `2` / `9` |
| `[2DPlots] Ticks\MajTicksLength` / `Ticks\MinTicksLength` | 主・副目盛りの長さ (px) | `4` / `2` |
| `[ExportImage] Resolution` | GUI の書き出し解像度 | `600` |
| `[ExportImage] ExportTransparency` | 背景を透明にするか | `false` |
| `[Fitting] OutputPrecision` | 結果に出す桁数 | `4` |
| `[Fitting] PasteResultsToPlot` | フィット結果をグラフに貼るか | `true` |
| `[ImportASCII] IgnoreLines` | 読み込みで飛ばす先頭の行数 | `0` |

## 12. ショートカット

**環境設定 → キーボードショートカット...** で一覧の表示・検索と変更ができます。ここでは既定の割り当てを載せます。

### ファイルと編集

| 操作 | GUI 1.0.0 | リボン |
|---|---|---|
| ヘルプ | `F1` | `F1` |
| 開く / 保存 / 別名で保存 | `Ctrl+O` / `Ctrl+S` / `Ctrl+Shift+S` | 同じ |
| 元に戻す / やり直し | `Ctrl+Z` / `Ctrl+Shift+Z` | 同じ（`Ctrl+Y` でもやり直し） |
| CSV・テキストを読み込む | `Ctrl+K` | `Ctrl+Alt+I` |
| 元のファイルから読み込み直す | `Ctrl+4` | — |
| 検索・置換 | `Ctrl+F` | — |
| オプション | `Ctrl+U` | — |
| コマンドを名前で探す | `Ctrl+Alt+K` | `Ctrl+K` |
| Python コンソール | `Ctrl+Alt+Y` | `F9` |

### グラフ

| 操作 | GUI 1.0.0 | リボン |
|---|---|---|
| PowerPoint 用にコピー | `Ctrl+J` | `Ctrl+Shift+O` |
| 画像としてコピー | `Ctrl+Alt+O` | `Ctrl+Alt+C` |
| グラフを書き出す | `Ctrl+G` | `Ctrl+Shift+E` |
| 書式をコピー / 貼り付け | `Ctrl+Alt+C` / `Ctrl+Alt+V` | `Ctrl+Shift+C` / `Ctrl+Shift+V` |
| 全体が入るように軸を合わせ直す | `Ctrl+R` | `Ctrl+R` |
| 凡例を作り直す | `Ctrl+L` | `Ctrl+L` |
| エラーバーを付ける | `Ctrl+B` | `Ctrl+B` |
| 非線形フィット | `Ctrl+Y` | `Ctrl+Shift+Y` |
| レイヤの内容 | `F12` | `Ctrl+Shift+D` |
| オブジェクトマネージャ | `Alt+8` | `Ctrl+Shift+I` |
| ページを拡大 / 縮小 / 全体表示 | `Ctrl+I` / `Ctrl+M` / `Ctrl+W` | — |
| 画面座標を読む / データを読む / 範囲を選ぶ | `2` / `3` / `4` | — / `Ctrl+D` / `Ctrl+Alt+S` |

リボンでは `Ctrl+W` がウィンドウを閉じる、`Ctrl+Q` が終了になります。

### グラフ上のマウスとキー

| 操作 | 結果 |
|---|---|
| 軸題・凡例・文字をダブルクリック | その場で編集 |
| 曲線を右クリック | 色・線幅・線種・シンボルを変更 |
| `[` / `]` | 前 / 次の曲線を選ぶ |
| 矢印キー | 選んだものを動かす（`Shift` で 10 px、`Ctrl` で 1 px ずつ） |
| ホイール | ページを上下に動かす（`Shift` で左右） |
| 枠の中で `Ctrl`+ホイール | マウスの位置を中心に X・Y 軸を拡大・縮小 |
| 軸の上で `Alt`（または `Shift`）+ホイール | その軸だけを拡大・縮小 |
| 枠の外で `Ctrl`+ホイール | ページを拡大・縮小 |
| `Esc` | 今のツールや編集をやめる |

リボンでは、枠の中のホイールだけで軸が拡大・縮小します。

## 13. レシピ集

最初に「準備」を 1 回実行し、そのあとに使いたいレシピを貼り付けてください。

```python
# 準備
import torigraph as tg

app = tg.launch()
t = app.create_table({
    "Strain": [0, 1, 2, 3, 4],
    "Stress": [0, 210, 405, 480, 500],
    "SD":     [5, 8, 10, 12, 12],
    "Rate":   [1, 2, 4, 8, 16],
}, name="Data")
g = app.plot_xy(t, "Strain", ["Stress"], y_err_cols=["SD"],
                xlabel="Strain, ε (%)", ylabel="Stress, σ (MPa)")
```

終わったら `app.close()` で ToriGraph を閉じます。

### ISIJ 1 段幅の図を 600 dpi で保存する

```python
g.apply_style_preset("isij_85mm")
g.set_axis("x", lim=(0, 5), step=1)
g.set_axis("y", lim=(0, 600), step=100)
g.auto_layout()
g.export("fig1.tif", dpi=600)
g.export("fig1.pdf")
```

### 2 つの図を (a), (b) として 2 段幅に並べる

```python
g2 = app.plot_xy(t, "Strain", ["Rate"], xlabel="Strain, ε (%)", ylabel="Rate (1/s)")
m = app.merge_graphs([g, g2], cols=2)
m.apply_style_preset("journal_2col_175mm")
m.set_panel_labels()
m.export("fig2.png", dpi=600)
```

### スライド 1 枚に 2 図を並べる（文字 18 pt）

```python
g2 = app.plot_xy(t, "Strain", ["Rate"], xlabel="Strain, ε (%)", ylabel="Rate (1/s)")
app.to_pptx("weekly.pptx", [g, g2], per_slide=2,
            preset="lab_slide_83mm", overwrite=True)
```

### 作り直したグラフで、同じスライドを更新する

```python
app.to_pptx("weekly.pptx", [g], preset="lab_slide_83mm", overwrite=True)
g.set_curve_style(0, color="#D55E00")
app.to_pptx("weekly.pptx", [g], deck="weekly.pptx", replace=True, overwrite=True)
```

### 誤差を重みにして直線を当てはめる

```python
r = app.fit_linear(graph=g, x_max=2, weighting="instrumental")
print(f"傾き {r['slope']:.1f} ± {r['slope_se']:.1f} MPa/%, R² = {r['r2']:.4f}")
```

### 縦軸を対数にして 10ⁿ で表示する

```python
h = app.plot_xy(t, "Strain", ["Rate"], style="scatter", marker="o")
h.set_axis("y", scale="log10", lim=(1, 100), tick_format="superscript",
           title="Strain rate (1/s)")
h.export("log.png", dpi=300)
```

### 右 Y 軸に別のデータを重ねる

```python
g.add_curve(t, "Rate", right_axis=True, color="#D55E00", marker="^")
g.set_axis("right", title="Rate (1/s)")
g.set_legend(position="top_left")
g.export("double_y.png", dpi=300)
```

### フォルダの CSV を全部図にする

```python
from pathlib import Path

for csv in Path(".").glob("*.csv"):
    d = app.import_csv(csv)
    k = app.plot_xy(d, 0, [1])
    k.apply_style_preset("isij_85mm")
    k.export(csv.with_suffix(".png"), dpi=600)
```

ここにない引数は、`app.describe_api("graph.set_axis")` のように名前を渡して調べられます。全メソッドの一覧は [Python API 一覧](../python/API.ja.md) にあります。
