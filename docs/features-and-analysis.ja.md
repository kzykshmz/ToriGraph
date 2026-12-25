# ToriGraph 機能・解析リファレンス (v1.1.0)

[English](features-and-analysis.md) | **日本語**

[ドキュメント一覧](README.md) · [CLI・自動化](cli-and-automation.ja.md) · [アーキテクチャ](architecture.md) · [英語 README](../README.md) · [日本語 README](../README.ja.md)

本ドキュメントは **ToriGraph 1.1.0（`GUI 1.0.0`）**（2026-12-25）に搭載されたグラフ描画、`1.0.0+` 論文既定スタイル、`1.1.0` の UX 強化、各種エクスポート、カーブフィッティング、多重ピーク分離、材料科学ツール群、信号処理、統計解析、クロス表数式、およびリンク単位の動的再計算機能の完全リファレンスです。

---

## v1.1.0 の主な UX 強化
- **グラフ要素の 1 クリック直接編集:** 要素にホバーすると `#2563EB` のハイライトと指カーソルが表示され、1 クリックで開く専用ポップオーバーから **四辺枠**（スケール・目盛り間隔・線幅・内向き目盛り・Log10）、**目盛り数値**（フォント・4 軸同期サイズ・B/I・色）、**軸タイトル / グラフタイトル**、**凡例行**（線種＋シンボル様式を含む）、**テキスト注釈**（`x₂`・`x²`・ギリシャ文字 `αβγ`・書体）を直接編集できます。
- **自動展開オブジェクトマネージャ＋ライブプロパティインスペクタ（幅 `290 px`）:** グラフ編集時に右側ドックが自動で展開し、要素ツリーの選択とプロパティの即時反映をスムーズに行えます。
- **重なりのない `Table | Graph` 左右並列タイル表示:** ワークシートから作図すると表とグラフが重ならない左右並列配置へ自動で整列します。**ウィンドウ** メニューや標準ツールバーの分割表示ボタンからもいつでも切り替えられます。
- **長い日本語軸タイトルの折り返し防止:** 長い日本語の軸タイトルが途中で意図せず改行されず、1 行で見やすく表示されます。

---

## 1. プロットと可視化

### 基本 2D プロット種別
- **XY 曲線:** 折れ線、散布図、線 + シンボル（`line_symbol`）、スプライン、面グラフ、縦棒、横棒、縦階段、横階段、ドロップライン / ステム（`drop_lines`）。
- **追加方式のドロップライン（`DropLineFlags`）:** **プロットの詳細** から、元の主プロット種別（`線 + シンボル` 等）を上書きせずに垂直ドロップラインや水平ステップドロップラインを重ねて有効化でき、`.sciprj` にそのまま保存されます。
- **カテゴリ軸・データラベル・エラーバー:** X 列が `Text` 型のときは自動的に離散カテゴリ目盛りラベルを表示します。データラベル機能は専用のラベル列指定・フォント・太字・位置・XY オフセットに対応し、他曲線を削除しても設定が対応曲線へ追従します。エラーバー（`plot.add_error_bars` / `y_err_cols`）も充実しており、プロット設定ダイアログは `Y` 列のみを自動選択（`yErr` / `xErr` / `None` は除外）、エラーバー設定ダイアログは指定済みの誤差列を自動で選びます。
- **2D ベクトル・円グラフ:** 始点/終点（`xyxy`）または角度/大きさ（`xyam`）モードのベクトル図（`plot.vectors`）と 2D 円グラフ（`plot.pie`）。
- **関数曲線:** 陽関数 $y = f(x)$、媒介変数 $[x(t), y(t)]$、極座標 $r(\theta)$ 曲線（`plot.function`）。
- **積み上げ棒グラフ（`StackPercent100` および通常積み上げ）:** 縦・横の積み上げ棒および 0–100% 規格化積み上げ棒（`plot.stacked_bars`）。`1.0.0+` では `<ToriStackedBars mode="..."/>` が `.sciprj` 保存・再読込やグラフ複製でも保持され、誤差バーやデータラベルも積み上げ上端へ正確に追従します。
- **拡大インセット（`<ToriInset>`）:** グラフ内に拡大レイヤーを追加できます（`addInsetLayer` / `graph.add_inset`）。2 軸（Double-Y）グラフでは ROI が対応する左右の Y 軸（`yLeft` / `yRight`）へ正しく紐付けられて保存され、既存の凡例やデータ点と重ならない位置へ自動配置されます。
- **画像注釈（`ImageMarker`）:** `Ctrl+V` でクリップボード画像（`QImage`）をグラフへ直接貼り付けられ、Base64 形式で `.sciprj` に永続化されます。

### 拡張 2D・統計・結晶学プロット
- **2 軸 Y グラフ（`plot.double_y`）:** 左右の独立 Y 軸と曲線色同期（`graph.sync_axis_color`）に対応し、複数 Y 列プロット時の共通軸タイトル接頭辞も区切り記号の境界で綺麗に整形されます。
- **ウォーターフォール / Y オフセット（`plot.waterfall` / `graph.set_stack_offsets`）:** XRD や分光スペクトル向けの段階オフセット描画（`x_offset_pct`、`y_offset_pct`、曲線ごとの 0–1 規格化、上→下順の凡例）。
- **箱ひげ図（`plot.box`）:** 標準およびノッチ付き箱ひげ図（7 種類のひげ定義 `1.5iqr`, `sd`, `se`, `minmax`, `p5_95`, `p10_90`, `p1_99` と生データジッター表示）。
- **バイオリン + ジッタープロット（`plot.violin`）:** カーネル密度分布と個別データ点の重ね合わせ。
- **パレート図（`plot.pareto`）:** 降順棒グラフ＋右 Y 軸の累積百分率曲線。
- **正規 Q-Q プロット（`plot.qq`）:** 正規分布に対する分位点診断。
- **三元状態図 / 三角座標（`plot.ternary`）:** 3 成分系 $(A + B + C)$ シンプレックスプロット。
- **極座標プロット（`plot.polar`）:** 度・ラジアン両対応の $(\theta, r)$ プロット。
- **カラーマップ散布図（`plot.color_scatter`）:** Z 列によるマーカー色分け（第 4 列によるサイズ変更も可）＋カラーバー。
- **ヒストグラム & 累積ヒストグラム（`plot.histogram`, `plot.histogram_cumulative`）:** ビン数/幅指定、正規分布 PDF 重畳、右軸累積 % 表示。
- **誤差帯（`graph.add_error_band`）:** 曲線周りの半透明 $\pm\text{error}$ バンド（非対称 `err` / `err_minus` 対応、`.sciprj` 保存対応）。
- **2D 密度図 / 2D ヒストグラム（`plot.density2d`）:** 10 万点以上の $(X, Y)$ 点群を高速グリッド集計して線形または対数カラーマップで表示。
- **対数正規・グンベル確率プロット（`stats.probability_plot`）:** 順位確率位置（`median`, `mean`, `hazen`, `blom`）、最小二乗直線、極値再現期間推定。
- **XRD 極点図（`plot.pole_figure`）:** $(\alpha, \beta, I)$ 列または $\alpha \times \beta$ 行列からの等面積（Schmidt）／等角（Wulff）投影、MRD 規格化、等高線、カラーバー。
- **2D 行列可視化（`plot.matrix`）:** カラーマップ、等高線図、グレースケール、生画像表示。スペクトログラム上をダブルクリックすると **プロットの詳細** の **色 / 等高線** タブを直接開きます。

### 3D プロット（`QwtPlot3D`）
- **3D 行列プロット（`plot.3d_matrix`）:** `surface`, `wireframe`, `hidden_line`, `bars`, `scatter` モード。
- **3D XYZ テーブルプロット（`plot.3d_xyz`）:** テーブル 3 列からの `scatter`, `trajectory`, `bars`, `ribbon`。
- **3D 解析関数曲面（`plot.3d_function`）:** 自動または明示的 $Z$ 範囲での $z = f(x, y)$ 曲面描画。

---

## 2. 論文向け `1.0.0+` 既定体裁・スタイルプリセット・配色

### `1.0.0+` 既定描画スタイル
- **1 px 四辺枠（Box Frame）:** 新規 2D グラフは線幅 1 px の四辺枠（`axesLineWidth = 1`, `drawBackbones = true`, `allAxesOn = true`）が既定です。
- **4 px / 2 px 内向き目盛り:** 主目盛り長 **4 px**・副目盛り長 **2 px** の内向き目盛り（`ScaleDraw::In`）が既定です。
- **透明レイヤー & キャンバス背景:** 新規 2D レイヤーおよびキャンバスは透明白（`QColor(255, 255, 255, 0)`）が既定で、色付きのスライドテンプレート上でも白枠が浮かずに馴染みます（拡大インセットレイヤーは背後が透けないよう不透明白を維持）。
- **非太字 Arial タイポグラフィ:** 軸タイトル・目盛りラベル・凡例・グラフタイトル・注釈はすべて非太字 **Arial**（エクスポート鮮明化のため `QFont::PreferNoHinting`）が既定です。
- **ページ密着ウィンドウ & データ最前面描画:** 新規グラフ MDI ウィンドウは物理ページ比率にぴったり合った寸法（`preferredSubWindowSizeForPage`）で開き、`Graph::setDataInFront(true)` により曲線・シンボルを軸線・目盛りより手前に描画します。
- **枠基準のレイアウト幾何:** `PlotDialog` の配置指定は `MultiLayer` の物理ページ座標と一致するコンパクトな枠基準で動作し、キャンセルおよび OK → 元に戻す（Undo）でも `mm` ページのウィンドウ寸法が崩れません。

### 内蔵スタイルプリセット（`MultiLayer::defaultBuiltInStylePresets()`）
| プリセット ID | 表示名 | ページ寸法 | 解像度 | 軸タイトル / 目盛り / 凡例 (pt) | 用途・特徴 |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `isij_85mm` | ISIJ 1-Column (85×85 mm, 600 DPI) | 85.0 × 85.0 mm | 600 | 11.0 / 10.0 / 9.0 | 論文単欄図（ISIJ スラッシュ単位 `物理量 / 単位`、1 px 枠、4/2 px 内向き目盛り） |
| `lab_slide_83mm` | Lab Slide (18 pt on slide, 83.3 mm, paste at 140%) | 83.3 × 83.3 mm | 600 | 12.9 / 12.9 / 11.5 | 研究室・学会スライド用。`to_pptx()` / **PowerPoint へ送る (.pptx)…** で **140%**（11.7 cm 角・スライド上 **18 pt**）に自動配置 |
| `slide_28pt` | Large Slide (28 pt, 185 mm) | 185.0 × 185.0 mm | 300 | 28.0 / 28.0 / 24.0 | 従来の大判 185 mm スライド体裁 |
| `journal_2col_175mm` | Journal 2-Column (175×85 mm, 600 DPI) | 175.0 × 85.0 mm | 600 | 11.0 / 10.0 / 9.0 | 論文 2 段抜き図（ISIJ スラッシュ単位形式） |

### 曲線パレット（内蔵 11 種 + カスタム）
既定は **`ToriGraph Standard`** です：
1. `ToriGraph Standard` *(既定: 黒、朱赤、青、…)*
2. `Origin Classic`
3. `Matplotlib (tab10)`
4. `Viridis`
5. `Plasma`
6. `Inferno`
7. `CoolWarm`
8. `Nature (NPG)`
9. `Science (AAAS)`
10. `Okabe-Ito (Colorblind Safe)`
11. `Monochrome / Grayscale`

カスタムパレットは設定ファイルの `CustomColorPalettes` に保存されます。複数系列向け論文配色スキーム（`graph.apply_series_scheme`）では `okabe_ito`, `bw_hollow_filled`, `blue_red_hollow`, `muted_categorical`, `cool_to_warm`, `viridis`, `origin_classic` 等でシンボル形状や中抜き・塗りつぶしのペア切り替えも行えます。

### スペクトログラム & カラー散布図カラーマップ（内蔵 10 種 + カスタム）
1. `Default`（`PresetLegacyDefault`）
2. `Viridis`
3. `Magma`
4. `Inferno`
5. `Plasma`
6. `Cividis`
7. `Cool-Warm`（`PresetCoolWarm`）
8. `Blue-White-Red`（`PresetBlueWhiteRed`）
9. `Jet`
10. `GrayScale`（`PresetGrayScale`）

反転表示、対数カラースケール、セルブロック表示（補間なし）、Z 範囲・等高線レベル・カラーバー幅・タイトル編集に対応しています。

### 枠プリセット（4 種）
1. `box_inward` / `box`: 1 px 四辺枠＋4/2 px 内向き目盛り
2. `box_plain`: 四辺枠（上・右軸目盛りなし）
3. `open_l` / `top_right_off`: L 字枠（下・左軸のみ）
4. `zero_crossed`: 原点交差軸

---

## 3. エクスポート形式

| 形式 | 対象 | 備考 |
| :--- | :--- | :--- |
| **PNG** | 2D / 3D | 解像度 (DPI) 指定および透明背景オプション対応（`graph.export`） |
| **TIFF** | 2D / 3D | 可逆 LZW 圧縮＋DPI 指定 |
| **PDF** | 2D / 3D | ベクター PDF 出力 |
| **SVG** | 2D | 物理寸法 mm スケールのベクター SVG |
| **EMF** | 2D / 3D (Windows) | 2D はネイティブ Windows GDI/GDI+ ベクター拡張メタファイル（`EmfPaintDevice`）、3D（`Graph3D.cpp`）は高解像度 OpenGL 画像を EMF へラップ出力 |
| **`.pptx`** | 2D / 3D | Zero-COM OpenXML 出力（編集可能な `ToriGraph.Graph.1` OLE2 CFB＋ベクター EMF プレビュー、128 MB ストリーム / 256 MB CFB ガード付き） |

> [!WARNING]
> **Qt 5 ビルドにおける EPS / PostScript 非対応**: Qt 5 では `QPrinter::PostScriptFormat` が廃止されています。`.eps` または `.ps` 拡張子を指定して出力すると、警告を返した上で自動的にベクター **PDF** として保存されます。

---

## 4. カーブフィッティング & 多重ピーク解析

### 回帰分析・特殊フィッティング
- **線形フィット（`analysis.fit_linear`）:** 重み付き/なし線形回帰（傾き・切片・標準誤差・$R^2$・ピアソン $r$・ANOVA $p$ 値）。グラフ上のフィット要約ボックスはデータ点との重なりを自動回避し、不透明背景（`alpha=255`）で保存・再読込されます。
- **多項式フィット（`analysis.fit_polynomial`）:** $N$ 次多項式回帰。
- **指数・シグモイドフィット:** 単相/多相減衰・成長・会合モデル、Boltzmann / Logistic / Hill 曲線。
- **ヨーク回帰（`analysis.fit_york`）:** $\sigma_X$ と $\sigma_Y$ の両誤差を考慮した 2 変数直線回帰。
- **陰関数 / 直交距離回帰 ODR（`analysis.fit_implicit_odr`）:** `circle`, `ellipse`, `superellipse` および任意式 $F(x,y)=0$ の幾何フィット。
- **グローバル多曲線同時フィット（`analysis.fit_global`）:** 共有パラメータ（例: 活性化エネルギー $E_a$）を用いた複数曲線の同時非線形フィット。
- **折れ線・区分線形フィット（`analysis.fit_piecewise`）:** 折れ点（ブレークポイント）位置を自動最適化する連続区分線形回帰。
- **ロバスト回帰（`analysis.fit_robust`）:** `huber`, `bisquare` (Tukey), `theil_sen` による外れ値耐性線形フィット。
- **分位点回帰（`analysis.fit_quantile`）:** 条件付き分位点 $\tau \in (0, 1)$ 回帰。
- **重回帰分析（`analysis.fit_mlr`）:** 多変量線形回帰と VIF（分散拡大要因）多重共線性診断。
- **二項ロジスティック回帰（`analysis.fit_logistic`）:** $P(Y=1|X)$、オッズ比、AUC、$p$ 値算出。
- **モデル・データセット比較（`analysis.compare_models`, `analysis.compare_datasets`）:** AICc・BIC・$F$ 検定によるモデル順位付け、およびネスト型グローバル $F$ 検定によるデータセット間パラメータ同一性検証。
- **3D 曲面フィット（`analysis.fit_surface_3d`）:** `Plane2D`, `Poly2DQuadratic`, `Gauss2D`, `Lorentz2D`, `PseudoVoigt2D`, `Exponential2D`, `Chebyshev2D`, `Custom2D` の 8 モデル（行列・XYZ テーブル両対応）。

### 内蔵非線形フィットモデル（6 カテゴリ・全 58 モデル）
1. **ピーク関数（14）:**
   `Gauss`, `GaussAmp`, `Lorentz`, `PseudoVoigt1`, `PseudoVoigt2`, `VoigtApprox`, `PearsonVII`, `BiGaussian`, `EMG`, `LogNormal`, `Asym2Sig`, `DoniachSunjic`, `Extreme`, `GramCharlier`
2. **指数関数（9）:**
   `ExpDec1`, `ExpDec2`, `ExpDec3`, `ExpGrow1`, `ExpGrow2`, `ExpAssoc`, `BoxLucas1`, `Strexp (KWW)`, `Chapman`
3. **シグモイド / 成長曲線（8）:**
   `Boltzmann`, `Logistic`, `DoseResp (Hill EC50)`, `Gompertz`, `Hill`, `Richards`, `MMF`, `WeibullGrowth`
4. **材料科学 / 金属工学 / 物理（13）:**
   `Arrhenius`, `VTF (Vogel-Tammann-Fulcher)`, `Avrami (JMAK)`, `HallPetch`, `Hollomon`, `Ludwik`, `Voce`, `Swift`, `ParisLaw`, `Langmuir`, `Freundlich`, `MichaelisMenten`, `Planck`
5. **波形 / 周期関数（4）:**
   `Sine`, `SineDamp`, `SineSq`, `GaussianEnvelopeCosine`
6. **べき乗 / 対数 / 有理式 / 多項式（10）:**
   `Allometric1`, `Allometric2`, `Logarithm`, `Hyperbl`, `Rational0`, `Rational1`, `Parabola`, `Cubic`, `Poly4`, `Poly5`

*(別名エイリアス: `ExpDecay1` → `ExpDec1`, `ExpDecay2` → `ExpDec2`, `ExpDecay3` → `ExpDec3`, `ExpGrowth` → `ExpGrow1`, `PseudoVoigt` → `PseudoVoigt1`。)*

### GSL フィットプラグイン（`fitPlugins/` の 5 プラグイン）
`exp_saturation`, `explin`, `fitRational0`, `fitRational1`, `planck_wavelength`

### 多重ピーク分離 & バッチピーク解析
- **11 種のピークプロファイル:** `Gauss`, `Lorentz`, `GaussAmp`, `PseudoVoigt`, `PearsonVII`, `Voigt`, `BiGaussian`, `EMG`, `LogNormal`, `Asym2Sig`, `DoniachSunjic`（ピークごとの混在設定に対応）。
- **5 種のベースラインモード:** `BaselineConstant`, `BaselineZero`, `BaselineLinear`, `BaselineALS`（非対称最小二乗法）、`BaselineAnchors`（手動アンカー 3 次スプライン）。
- **スピン軌道二重線拘束:** 主ピークに対して面積比・エネルギー分裂 $\Delta x$・FWHM 共有を拘束（XPS 等向け）。
- **自動検出・バッチ・2D ピーク:** プロミネンス基準の自動ピーク検出、`analysis.batch_peaks` による全曲線一括解析、および行列の 2D ガウスピーク解析（`matrix.analyze_2d_peaks`）。

---

## 5. 材料科学・分光解析ワークベンチ

- **引張試験解析（`curvemath.offset_yield`）:** ヤング率 $E$、弾性域 $R^2$、0.2% 耐力（$\sigma_{0.2}$）、引張強さ（UTS）、一様伸び/破断伸び、立ち上がり補正（`toeStrainX0`）、破線オフセット補助線、真応力-真ひずみ変換表を出力。
- **加工硬化 & ネッキング解析（`curvemath.kocks_mecking`）:** Kocks-Mecking 加工硬化率 $\theta = d\sigma_t / d\varepsilon_t$、Considère ネッキング条件（$\theta = \sigma_t$）、Hollomon ($K, n$)、Voce 飽和応力（$\sigma_s, \sigma_0, \varepsilon_c$）。
- **粉末 XRD & 結晶解析（`curvemath.xrd_analyze`, `curvemath.bragg_convert`, `plot.pole_figure`）:** Rachinger $K\alpha_2$ 除去、Scherrer 結晶子径、Williamson-Hall 格子ひずみ分離、`fcc`/`bcc`/`sc`/`hcp` $(hkl)$ 指数付け、格子定数推定、上軸 $d$ 面間隔連動軸、座標変換（$2\theta \leftrightarrow d \leftrightarrow q$）、極点図。
- **昇温脱離 TDS & 反応速度論（`curvemath.kissinger`, `curvemath.arrhenius`）:** Kissinger プロット（$\ln(\beta/T_p^2)$ vs. $1000/T_p$、上軸 °C 連動、$E_a$ の kJ/mol & eV 算出）および Arrhenius プロット（$\ln k$ vs. $1000/T$）。
- **光学・電気化学（`curvemath.tauc`, `curvemath.eis_fit`）:** 直接/間接遷移 Tauc バンドギャップ（$E_g$ [eV]）と電気化学インピーダンス分光（`Randles`, `Randles_CPE` 等価回路フィット＋Nyquist/Bode 図）。
- **VASP 電子状態計算（`curvemath.vasp_dos`, `curvemath.vasp_bands`, `curvemath.vasp_band_dos`）:** `DOSCAR` / `EIGENVAL` の直接読込または表からのスピン分解 DOS、高対称点ラベル（$\Gamma$ 表記、$E - E_F$、バンドギャップ、$d$ バンド中心）付きバンド構造図、Band + DOS 連成 2 パネル図。

### 内蔵サンプルデータセット（全 20 種）
1. **金属・機械特性（13 種）:** `tensile_alznmg`, `tensile_temper_compare`, `tensile_hydrogen_embrittlement`, `fatigue_sn_curve`, `fatigue_crack_growth_paris`, `hall_petch_grain_size`, `creep_curve_9cr1mo`, `charpy_dbtt_curve`, `vickers_age_hardening`, `nanoindentation_load_depth`, `cyclic_hysteresis_bauschinger`, `fracture_toughness_jr_curve`, `strain_rate_flow_stress`
2. **その他材料科学（5 種）:** `tds_hydrogen_3rates`, `xrd_aged_alloy`, `arrhenius_diffusion`, `ct_local_strain_map`, `weibull_ceramics`
3. **複数ウィンドウ連動プロジェクトパック（2 種）:** `project_metal_mechanics_suite`, `project_alznmg_he_research`

*(ほかに導入用 2 系列データセット `intro_simple_xy` も `load_sample_dataset` で利用できます。)*

---

## 6. 信号処理・曲線演算・統計解析

### 信号処理（`AdvancedSignalProc`, `signal.*`）
- **平滑化・微分:** Savitzky-Golay、FFT、移動平均、メディアン、LOWESS、Whittaker、ガウス平滑化；正則化 Savitzky-Golay 1 次/2 次/3 次微分。
- **スペクトル・時間周波数解析:** 1D/2D FFT・IFFT、FFT 周波数フィルタ（`lowpass`, `highpass`, `bandpass`, `bandblock`）、STFT スペクトログラム、Welch 法 PSD、コヒーレンス。
- **デジタル IIR フィルタ:** Butterworth・Chebyshev I 型・Bessel フィルタのゼロ位相順逆フィルタ（`filtfilt`）。
- **包絡線・ウェーブレット・間引き・FSD:** Hilbert 解析/ピーク包絡線、Morlet/Ricker CWT スカログラム、Haar/Daubechies4 DWT VisuShrink ノイズ除去、FIR アンチエイリアス間引き、IR/Raman 用フーリエ自己デコンボリューション（FSD）、2D 行列フィルタ（`gaussian`, `median`, `laplacian`, `sobel`, `planar_tilt`）。

### 曲線演算（`CurveMathTools`, `curvemath.*`）
補間グリッド上の曲線四則演算（`+`, `-`, `*`, `/`）、複数曲線の平均化と $\pm$SD 誤差帯、7 種の規格化（`DivideByMax`, `Range0To1`, `RangeMinus1To1`, `ZScore`, `UnitArea`, `SumTo100`, `DivideByRefX`）、数値積分・微分・補間、直線ベースライン差し引き、交点・$X/Y$ 探索、多角形面積・曲線長、`fill_between` 塗りつぶし。

### 統計解析（`GraphStatsAndSurfaceFit`, `stats.*`）
- **記述統計・診断:** 列/行統計量、正規性検定（Shapiro-Wilk, Anderson-Darling, Kolmogorov-Smirnov）、外れ値検出（Grubbs, GESD, Dixon Q + 行マスク対応）。
- **仮説検定・一致度評価:** 一元配置分散分析（Tukey HSD, Holm, Games-Howell, Dunnett + 有意差ブラケット）、二元配置分散分析＋交互作用図、ノンパラメトリック検定（Mann-Whitney U, Wilcoxon, Kruskal-Wallis + Dunn, Friedman）、Gardner-Altman 対比較図、Bland-Altman 図、Passing-Bablok & Deming 回帰。
- **信頼性・生存時間・多変量:** 2/3 パラメータ Weibull 解析（メジアンランク回帰・右側打ち切り MLE、**JIS R 1625 / ISO 20501** 不偏補正係数 $B_n$ 対応）、対数正規・グンベル確率紙、Kaplan-Meier 生存曲線＋ログランク検定、ROC/AUC＋Youden 閾値、主成分分析 PCA＋バイプロット、相関行列ヒートマップ、K-Means・階層型クラスタリング、信頼楕円・予測楕円。

---

## 7. ワークシート数式・リンク単位再計算・ガジェット

### ワークシート機能（`v1.0.0+`）
- **既定列名 `A, B, C` と統一列検索:** 新規テーブルの列短縮名は `A, B, C` となり、CSV/XLSX ヘッダーは **長い名前**・**単位** へマッピングされます。`Table::column` は「完全一致短縮名 → 列位置番号/アルファベット → 大文字小文字無視」の順で一貫して解決します。
- **クロス表数式（`F(x)=`）:** `col("SrcTbl/B")`、`col("SrcTbl/2")`、`tablecol("SrcTbl", "B")`、`tablecol("SrcTbl", 2)`、`cell("SrcTbl/B", i)` で他テーブルの列を参照できます。参照元テーブルで列を挿入・移動・削除すると、依存するクロス表数式も自動的に書き換わります（Undo 復元および削除時の `__deleted_col_...` マーク対応）。
- **数値列の混在テキスト保持:** 数値列の個別セルへ `"BelowDL"` や `"<0.01"` などのテキストを入力・貼り付けしても列全体を `Text` 型へ変えず、元の `Numeric` 列のまま `_tg_mixed_texts` として保持します。行の挿入/削除・`sortColumns`・Undo/Redo・`Table::copy`・`.sciprj` 保存/再読込すべてで失われません。
- **数値表示書式:** `Default`、`Decimal Places`、`Significant Digits`、`Engineering`、`Thousands separator`（桁区切り）を切り替えられます。
- **初回 `log()` 移行（`FormulaLogBase=10`）:** `v1.0.0+` の初回起動時、旧バージョンの `QSettings` 内 `UserFunctions` に保存された自然対数 `log(` を `ln(` へ自動移行し、`FormulaLogBase=10` を記録します。これにより `1.0.0+` 以降の常用対数 `log(x)` 式は上書きされません。

### リンク単位の動的再計算（`RecalcManager`）
`RecalcManager` は解析リンクごとに独立して再計算モード（`Auto` / `Manual` / `Disabled`）を管理します。そのため、後から `Manual` リンクを追加しても既存の `Auto` リンクの設定が上書きされません。グラフを伴わない **ワークシート単体解析リンク** の `.sciprj` 永続化や、静的結果テーブルのソース変更時 `[Stale - <op>]` ラベル付与（重複防止付き）にも対応します。

対応操作（`RecalcManager::OpType`、**全 14 種**）:
`OpLinearFit`, `OpPolyFit`, `OpNonLinearBuiltIn`, `OpMultiPeakFit`, `OpSmooth`, `OpNormalize`, `OpDifferentiate`, `OpRobustFit`, `OpPiecewiseFit`, `OpIIRFilter`, `OpSavGolDeriv`, `OpWaveletDenoise`, `OpInterpolate`, `OpIntegrate`

（また `repeatForAllCurves` によりレイヤー内の全曲線へ同一解析を一括適用できます。）

### 14 種の ROI ガジェット・カーソル・デジタイザ
- **14 種の対話 ROI ガジェット（`RoiGadgetTool`）:** `RegionStats`, `QuickFit`, `QuickPeaks`, `QuickSigmoidal`, `Integrate`, `Interpolate`, `FFT`, `RiseTime`, `Cluster`, `MaskRegion`, `UnmaskRegion`, `Differentiate`, `Intersect`, `Integrate2D`。
- **3 種の対話カーソル:** 垂直カーソル（レイヤー間同期 X 読取）、デルタカーソル（C1–C2 の `dx`, `dy`, 傾き, 比, 面積, RMS）、画像プロファイルガジェット。
- **グラフ画像デジタイザ（`GraphDigitizer`, `digitizer.extract`）:** 軸校正（4 点 / L 字 3 点 / 対角 2 点）と色自動トレース・手動ピックによる $(X, Y)$ データ抽出。
