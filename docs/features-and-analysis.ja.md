# 機能・解析リファレンス

[English](features-and-analysis.md) | **日本語**

ToriGraph で描けるグラフと、できる解析の一覧です。「この解析はあるか」「どこから使うか」を調べるときにご覧ください。設定項目の意味は [設定早見表](cheatsheet.ja.md)、Python の引数は [Python API 一覧](../python/API.ja.md) にあります。

[← ドキュメント一覧](README.ja.md) · [設定早見表](cheatsheet.ja.md) · [はじめてガイド](getting-started.ja.md)

- [1. グラフの種類](#1-グラフの種類)
- [2. 表と列の式](#2-表と列の式)
- [3. フィット](#3-フィット)
- [4. ピーク分離](#4-ピーク分離)
- [5. 材料の解析](#5-材料の解析)
- [6. 信号処理と曲線の計算](#6-信号処理と曲線の計算)
- [7. 統計](#7-統計)
- [8. ガジェットと画像の読み取り](#8-ガジェットと画像の読み取り)
- [9. サンプルデータ](#9-サンプルデータ)

## 1. グラフの種類

列を選んで **2Dグラフ** ツールバーか、列見出しの右クリックから選びます。Python の名前は `app.` の後に付けます。

| グラフ | Python | 補足 |
|---|---|---|
| 折れ線、散布図、線 + シンボル、スプライン、面、階段、ドロップライン | `plot_xy` | X が文字の列なら、項目名の軸になる。[Python で日付を使うときは設定が要る](../python/API.ja.md#表に入れられる値) |
| 棒（縦・横） | `plot_bars` | |
| 積み上げ棒、100 % 積み上げ棒 | `plot_stacked_bars` | |
| 左右 2 軸 | `plot_double_y` | 軸の色を曲線に合わせられる |
| 縦にずらして重ねる（XRD、スペクトル） | `plot_waterfall` | |
| 箱ひげ、バイオリン | `plot_box`、`plot_violin` | ひげの定義を選べる。元の点も重ねられる |
| ヒストグラム、累積 % 付き | `plot_histogram`、`plot_histogram_cumulative` | 正規分布を重ねられる |
| パレート図、正規 Q-Q、円グラフ | `plot_pareto`、`plot_qq`、`plot_pie` | |
| 三角図、極座標、ベクトル図 | `plot_ternary`、`plot_polar`、`plot_vectors` | |
| Z の値で色を変える散布図 | `plot_color_scatter` | |
| 2 次元ヒストグラム | `plot_density2d` | 点が多い散布図向け |
| ヒートマップ、等高線、グレースケール | `plot_matrix` | 行列から描く |
| XRD の極点図 | `plot_pole_figure` | |
| 数式のグラフ | `plot_function`、`plot_3d_function` | |
| 3D の曲面、棒、散布図、軌跡、リボン | `plot_3d_matrix`、`plot_3d_xyz` | |

グラフに足せるものは、エラーバー、誤差の帯、基準線、塗りつぶしの帯、文字、矢印、画像、拡大した挿入図、軸の省略です。操作は [設定早見表の 4・5 章](cheatsheet.ja.md#4-凡例と注釈) にあります。

**3D グラフの設定**は、グラフをダブルクリックすると開きます。

- **スケール** のページで入力した範囲は、データが変わっても残ります。**開始値** と **終了値** を空欄にすると、データに合わせて変わります。
- 軸の種類の **10^n(データは log10)** は、目盛りを 10 のべき乗で書くだけです。対数軸にするには、先に `log(col("Z"))` のような式で対数の列を作ってください。

## 2. 表と列の式

列見出しの `F(x)=` の行をダブルクリックするか、`Ctrl+Q` で式を書きます。

| 書き方 | 意味 |
|---|---|
| `col("Stress") * 2` | 同じ表の列 |
| `col("Data/Stress")` | 別の表（Data）の列 |
| `cell("Data/Stress", i)` | 別の表の i 行目 |
| `log(x)`、`ln(x)` | 常用対数、自然対数 |

- 参照している列を動かしたり、名前を変えたりすると、式も自動で直ります。
- 式の中で、自分の列の上の行を使えます。列 `Sum` に `if(i==1, col("A"), cell("Sum", i-1) + col("A"))` と書くと、累積和になります。それ以外の形で自分の列を参照すると「循環参照」と表示され、値は変わりません。
- 数値の列に `ND` などの文字を入れても、列は数値のままです。計算では、そのセルを飛ばします。
- **行列へ変換** では、空のセルや文字は 0 ではなく欠損値になります。3D 曲面では、そこが穴になります。等高線とヒートマップでは、小さな欠けは周りのセルの平均で埋めて描き、大きな欠け（3 × 3 セル以上）の内側だけが空白になります。
- 式のあるセルに値を入力するか貼り付けると、または Python から書き込むと、そのセルの式は外れます。ほかの行の式は残ります。
- メニューから行ったフィット、平滑化、補間、積分は、元のデータを変えると、最初と同じ設定で計算し直されます。方式は **解析 → 再計算** で、自動・手動・無効から選びます。Python から行ったフィットと平均曲線は計算し直されないので、もう一度実行してください。
- フィットで作られる残差、ピーク積分、パラメータのワークシートは計算し直されません。データを変えると、ラベルに `[Stale]`（古い結果）と出ます。フィットをもう一度実行してください。
- 1.1.0 以前に保存したプロジェクトのフィットは、重みや上下限なしで計算し直されます。一度フィットをやり直してください。

## 3. フィット

**解析 → フィット**、または `Ctrl+Y`（非線形曲線フィット）から使います。重みなどの設定は [設定早見表の 8 章](cheatsheet.ja.md#8-フィット) にあります。

| やりたいこと | Python |
|---|---|
| 直線、多項式 | `fit_linear`、`fit_polynomial` |
| 内蔵関数や自分の式 | `fit_nonlinear` |
| X と Y の両方に誤差がある直線（York） | `fit_york` |
| 外れ値に強い直線、分位点回帰 | `fit_robust`、`fit_quantile` |
| 折れ線（折れ点を自動で探す） | `fit_piecewise` |
| 複数の曲線を共通のパラメータで | `fit_global` |
| 円、楕円、任意の F(x, y) = 0 | `fit_implicit_odr` |
| 曲面 | `fit_surface_3d` |
| 重回帰、二値ロジスティック回帰 | `fit_mlr`、`fit_logistic` |
| モデルを比べる（AICc、BIC、F 検定） | `compare_models` |
| 曲線の間でパラメータが同じかを調べる | `compare_datasets` |

- データからパラメータが決まらないときは、「未収束」と表示され、そのパラメータの誤差は空欄になります。モデルと初期値を見直してください。
- 点の数がパラメータの数より少ないときは、フィットせずにそのことを知らせます。
- ずらしたり正規化したりして表示した曲線でも、フィットなどの解析には元のデータを使います。
- 複数の曲線をまとめて扱う画面では、フィット曲線と数式の曲線は最初から除かれています。
- Y の列が同じで X の列が違う曲線があるときは、2 本目を `Data_Y [X2]` のように X の列名付きで表示します。

### 内蔵のフィット関数

| 分類 | 名前 |
|---|---|
| ピーク | `Gauss`、`GaussAmp`、`Lorentz`、`PseudoVoigt1`、`PseudoVoigt2`、`VoigtApprox`、`PearsonVII`、`BiGaussian`、`EMG`、`LogNormal`、`Asym2Sig`、`DoniachSunjic`、`Extreme`、`GramCharlier` |
| 指数 | `ExpDec1`、`ExpDec2`、`ExpDec3`、`ExpGrow1`、`ExpGrow2`、`ExpAssoc`、`BoxLucas1`、`Strexp (KWW)`、`Chapman` |
| S 字・成長 | `Boltzmann`、`Logistic`、`DoseResp (Hill EC50)`、`Gompertz`、`Hill`、`Richards`、`MMF`、`WeibullGrowth` |
| 材料・物理 | `Arrhenius`、`VTF (Vogel-Tammann-Fulcher)`、`Avrami (JMAK)`、`HallPetch`、`Hollomon`、`Ludwik`、`Voce`、`Swift`、`ParisLaw`、`Langmuir`、`Freundlich`、`MichaelisMenten`、`Planck` |
| 波形 | `Sine`、`SineDamp`、`SineSq`、`GaussianEnvelopeCosine` |
| べき・対数・有理式・多項式 | `Allometric1`、`Allometric2`、`Logarithm`、`Hyperbl`、`Rational0`、`Rational1`、`Parabola`、`Cubic`、`Poly4`、`Poly5` |

式とパラメータ名は、フィットの画面か `app.list_fit_models()` で確かめられます。

## 4. ピーク分離

**解析 → ピークとベースライン** から使います。Python では `analyze_peaks`、多くの列をまとめて処理するときは `batch_peaks` です。

| 項目 | 選べるもの |
|---|---|
| ピークの形 | `Gauss`（Python の既定）、`GaussAmp`、`Lorentz`、`PseudoVoigt`、`Voigt`、`PearsonVII`、`BiGaussian`、`EMG`、`LogNormal`、`DoniachSunjic` |
| ベースライン | `none`、`constant`、`linear`（Python の既定）、`als`（ピークの下になだらかな曲線を自動で引く）、`anchors`（点を手で指定）。結果の `y0` は、ピークの位置でのベースラインの高さ |
| `PseudoVoigt`、`Voigt`、`PearsonVII` の形 | Python と **バッチピーク解析** では、形もフィットする（全ピークで共通の値）。ピークアナライザでは値を入力する（最初は μ = 0.5、m = 2）か、μ を最適化するチェックを入れる |
| `EMG` の尾の長さ（画面では `Asym2Sig` も） | フィットせず、X の単位で指定した値を使う（Python では `tail_tau`）。「自動」では、代表的なピークの幅の半分 |
| そのほか | ピークの自動検出、XPS のスピン軌道二重線の拘束、行列の 2 次元ピーク（`m.analyze_2d_peaks()`） |

`als` は、名前と違って非対称最小二乗法ではありません。各点を両隣を結ぶ直線まで少しずつ下げ、最後に平滑化します（SNIP 法）。幅の広いピークの下では、曲がった背景に沿えません。面積 30 のピークで試すと、上に膨らんだ背景では 41、下にへこんだ背景では 28 になりました。面積が大事なときは `anchors` の結果と比べてください。

## 5. 材料の解析

**解析 → 材料解析** から使います。

| 解析 | 分かること | Python |
|---|---|---|
| 引張試験 | ヤング率、0.2 % 耐力、引張強さ、破断点、真応力-真ひずみ | `analyze_tensile` |
| 加工硬化 | 加工硬化率（Kocks-Mecking）、くびれの条件（Considère）、Hollomon・Voce の係数 | `analyze_work_hardening` |
| XRD | Kα2 の除去、結晶子径（Scherrer）、格子ひずみ（Williamson-Hall）、指数付け、格子定数 | `analyze_xrd` |
| 2θ・d・q の変換 | | `bragg_convert` |
| 昇温脱離（TDS）、DSC | Kissinger プロットと活性化エネルギー | `analyze_kissinger` |
| アレニウスプロット | 活性化エネルギー | `arrhenius` |
| Tauc プロット | バンドギャップ | `tauc` |
| 電気化学インピーダンス | 等価回路の値、ナイキスト線図・ボード線図 | `eis_fit` |
| VASP の結果 | 状態密度、バンド構造、バンドギャップ | `plot_vasp_dos`、`plot_vasp_bands`、`plot_vasp_band_dos` |
| ワイブル解析、確率プロット | ワイブル係数、最大欠陥寸法の推定など | `weibull`、`probability_plot` |

- ワイブル解析は、JIS R 1625 / ISO 20501 の補正に対応しています。3 母数の場合、しきい値は最尤法（`mle=True`）を選んでも回帰直線から決めます。
- 引張の途中で除荷・再負荷をしたデータでは、その部分を除いて引張試験と加工硬化の解析をします。除いた点の数は警告に出ます。
- 応力の列には単位を付けてください。`Stress (ksi)` のように、列の名前や軸の題に書いても読み取ります。ヤング率を GPa で出すのに使います。単位がどこにもないと MPa とみなし、ふつうは警告も出ません。知らない単位のときは、警告を出して MPa とみなします。

### 破壊と打ち切り

破壊しなかった試験片（途中で止めた試験など）は「打ち切り」です。どの試験片がそれに当たるかを、状態の列に書きます。

| 状態の列 | 破壊 | 打ち切り |
|---|---|---|
| ワイブル解析の既定（`censor_coding=0`） | 1 | 0 |
| ワイブル解析で `censor_coding=1` のとき | 0 | 1 |
| 生存曲線（Kaplan-Meier） | 1 | 0 |
| 語で書くとき（どちらの解析でも） | `failed`、`event`、`dead` | `censored`、`suspended`、`right`、`alive` |

```python
S = [210, 250, 270, 300, 310, 330, 325, 345, 400, 410]
t = app.create_table({"S": S, "status": ["failed"] * 6 + ["censored"] * 4})
r = app.weibull(t, "S", censor_col="status", mle=True)
print(r["beta"], r["censored_count"])  # 4.11, 4
```

結果の `censored_count`（打ち切りの数）を確かめてください。同じデータを 0 = 破壊、1 = 打ち切りで書いて `censor_coding=1` を付け忘れると、打ち切りが 6 個と数えられ、ワイブル係数は 4.1 ではなく 13.7 になります。語で書くほうが安全ですが、読めるのは上の英語だけです。空の行と読めない語の行は、どちらの解析でも除きます。読めない語の行を除いたときは、その数を知らせます。

## 6. 信号処理と曲線の計算

**解析 → 信号処理**、**解析 → 数学・曲線演算** から使います。

| やりたいこと | Python |
|---|---|
| 平滑化（Savitzky-Golay、FFT、移動平均、メディアン、LOWESS など） | `smooth` |
| ノイズを抑えた微分 | `savgol_derivative` |
| FFT、FFT フィルタ、IIR フィルタ | `fft`、`fft_filter`、`iir_filter` |
| 短時間フーリエ変換、ウェーブレット | `stft`、`wavelet_cwt`、`wavelet_denoise` |
| パワースペクトル、コヒーレンス | `welch_psd`、`coherence` |
| 包絡線、間引き、ピークの先鋭化 | `envelope`、`decimate`、`fsd` |
| 曲線どうしの足し算・引き算・掛け算・割り算 | `curve_eval` |
| 平均と標準偏差の帯（曲線が 1 本だけの範囲では、標準偏差は空欄） | `average_curves` |
| 規格化、直線の差し引き | `normalize_curve`、`subtract_line` |
| 積分、微分、補間 | `integrate_curve`、`differentiate_curve`、`interpolate_curve` |
| 交点、値の読み取り、閉じた曲線の面積 | `intersections`、`lookup_xy`、`polygon_area` |

周波数の単位は 1/(X の単位) です。X が秒か単位なしなら Hz、ms なら kHz、日付なら 1/d になります。単位は、列の「単位」の欄から読み取ります。

IIR フィルタの遮断周波数は、サンプリング周波数の 100 万分の 1 以上、半分未満で指定します。範囲の外の値はエラーになります。

## 7. 統計

**統計** メニューから使います。

| やりたいこと | Python |
|---|---|
| 平均、標準偏差などの統計量 | `tbl.stats()`、`tbl.row_stats()` |
| 正規性、外れ値 | `normality`、`outlier` |
| 分散分析（一元・二元）と多重比較 | `anova_oneway`、`anova_twoway` |
| ノンパラメトリック検定 | `nonparametric` |
| 測定法の比較 | `bland_altman`、`passing_bablok` |
| 対応のある 2 群の前後比較図 | `paired_plot` |
| 相関、主成分分析、クラスタリング | `correlation`、`pca`、`clustering` |
| 信頼楕円、ROC 曲線、生存曲線 | `confidence_ellipse`、`roc`、`kaplan_meier` |

- メニューの **行の統計** は、選んだ列だけを使います。列を選ばないときは、X と誤差を除いた数値の列をすべて使います。`tbl.row_stats()` は、X を含む数値の列をいつもすべて使います。
- 二元配置分散分析では、データのない組み合わせがあると、主効果の計算方法が変わります（Type II の平方和）。そのときは、結果の表の見出しに「空のセルあり: Type II 平方和」と出ます。
- 統計量が空欄で注が付いているときは、群内の値にばらつきがなく、統計量が無限大です。
- Mann-Whitney 検定と Wilcoxon 検定の p 値は、いつも正規近似の値です（同順位と連続性の補正つき）。データが 10 個くらいより少ないと、正確な p 値とずれることがあります。たとえば 9 組のデータで、正確には 0.039 のところが 0.044 になります。論文には「正規近似」と書き添えてください。
- 正規性の検定の `anderson_darling_a2` は A*² で、A² × (1 + 0.75/n + 2.25/n²) です。8 個未満では p 値を出しません。`ks_p` は、平均と標準偏差をデータから求めた場合の p 値（Lilliefors）で、5 個以上のときに出します。
- 5000 個を超えるデータでは、Shapiro-Wilk 検定の p 値は近似値なので、正規かどうかは Anderson-Darling 検定で判定します。
- 生存曲線で群が 1 つだけのときは、比べる相手がないので `log_rank_p` は `None`（値なし）になります。
- Passing-Bablok 回帰は、点のすべての組を使うため 10,000 行までです。それより多いときは、一部の行を使ってください。

## 8. ガジェットと画像の読み取り

**ガジェット** メニューから選ぶと、グラフの上に範囲の枠が出ます。枠を動かすと、結果がその場で変わります。

- 使えるもの：領域の統計、クイックフィット、クイックピーク、積分、微分、補間、FFT、交点、立ち上がり時間、2 次元積分など
- カーソル：全レイヤーの X を揃えて読む垂直カーソル、2 点の差を読むデルタカーソル。日付の軸では日付を示し、差は日数（`d`）で示す
- 終わるとき：**アクティブなガジェット/ROIを解除**

**ツール → デジタイザ (画像からデータ抽出)...** では、論文などの画像のグラフから数値を読み取れます。軸の 4 点（または 3 点、2 点）を指定すると、曲線の色を追って値を取り出します。

## 9. サンプルデータ

`F11` のラーニングセンターか、Python の `app.load_sample_dataset("tensile_alznmg")` で開けます。引張、疲労、クリープ、硬さ、TDS、XRD、拡散、CT ひずみマップ、強度のワイブル分布などがあります。一覧は `app.list_sample_datasets()` で表示できます。
