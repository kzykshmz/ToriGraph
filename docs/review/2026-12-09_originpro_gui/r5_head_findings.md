# 第5ラウンド（コード照合）の指摘 — HEAD 7abc4b8b

作成日：2026年12月10日
方法：v0.96（判定基準 2ea61ce2）の全項目を、Wave 3・4 の30コミット（2ea61ce2..7abc4b8b）後のコードと突き合わせた。担当を5つに分けたサブエージェント（S級と数式、A級のメニュー・キー、A級のグラフ・解析、B・C級の棚卸し、計画全体）が読み取りだけで調べ、主な指摘は親がコードを開いて裏取りした。ビルド、テスト、実機の操作はしていない。このため「修正済み」はコードと回帰スイートの内容による判定で、実機の確認は第5ラウンドの実機検証に回す。

確度：確実＝コードで確かめた／推定＝コードからの推論／要確認＝実機か Origin 日本語版での照合が要る。

## 新しい指摘

| ID | 内容 | 根拠 | 確度 | 本書での扱い |
|---|---|---|---|---|
| R5-01 | 100%積み上げの種類が保存されない。`<ToriStackedBars>` は indices・gap・offset だけを書き、読み込み時の setStacked(true) で StackCumulative に戻る。グラフの複製でも同じ | Graph_Serialization.cpp:1283、QwtBarCurve.cpp:70-80、:1865 | 確実（親が裏取り） | S-16 の残り |
| R5-02 | 積み上げ棒の誤差棒が、積み上げた高さでなく元の値 y(i) の高さに描かれる。データラベルも同じと推定 | QwtErrorPlotCurve.cpp:532-537 | コードで確実、見た目は要確認 | S-16 の残り |
| R5-03 | 他の表から参照された列（`col("Table1/B")`）は、参照先で列を挿入・削除しても書き換えない（'/' を含む参照は飛ばす） | future_Table.cpp:2953 | 確実（親が裏取り） | S-01 の残り |
| R5-04 | 数値列に残した文字（A-23）は QObject の動的プロパティ `_tg_mixed_texts` に持つだけで、保存するコードが無い。開き直すと消える。並べ替えにも追従しないと推定 | future_Table.cpp:3788-3827、TableModel.cpp:131-516 | 確実（親が裏取り） | S-18（新規） |
| R5-05 | 解析ダイアログの「再計算」欄が RecalcManager 全体のモードを書き換える。1つのダイアログで「なし」を選ぶとプロジェクト全体の再計算が止まる | PolynomFitDialog.cpp:164-166、InterpolationDialog.cpp:170-172、SmoothCurveDialog.cpp:269、RecalcEngine.cpp:3683 | 確実（親が裏取り） | A-39 の残り |
| R5-06 | ワークシートから実行した解析（グラフの無い link）は再計算の対象外 | RecalcEngine.cpp:758 | 確実（親が裏取り） | A-39 の残り |
| R5-07 | markStaticResultTable が `[Stale]` で判定し、付ける文字は `[Stale - op]`。元データを編集するたびに題へ印が足される。印は保存されず、消す処理も無い | RecalcEngine.cpp:2605-2620 | 確実（親が裏取り） | A-39 の残り |
| R5-08 | ドロップライン「縦」「横ステップ」が、線を描き足さずに曲線の様式を Sticks／Steps に置き換える | PlotDialog.cpp:4244-4250 | 確実（親が裏取り） | A-29 の残り |
| R5-09 | ワークシートの d_view と Origin モードの全体用アクションで F12・Ctrl+Alt+G・Ctrl+Alt+O が重なる（表示切替／レイヤの内容、セルへ移動／新規グラフ、型と書式／画像コピー）。Ctrl+Alt+G は行列にもある | future_Table.cpp:2119・2159・2224・2381・2390・2406、future_Matrix.cpp:669、OriginStyleMenus.cpp:2121・2181・2212 | 重複は確実、キーが効かなくなるかは要確認 | A-02 の残り |
| R5-10 | ScriptEdit の Ctrl+J を findChildren で一括して止めるため、Note 以外が前面の間は開いている非モーダルなスクリプト欄で Ctrl+J が効かない | OriginStyleMenus.cpp:2154-2170 | 推定 | A-02 の残り |
| R5-11 | F7（テーマオーガナイザ）が全体用なので、PE で F7 を押しても新規フォルダにならない | Folder.cpp:338 | 推定 | A-02 の残り |
| R5-12 | F9 を非線形フィットに割り当てている。Origin では F9 はフィット関数オーガナイザ、非線形フィットは Ctrl+Y のはず | OriginStyleMenus.cpp:2199 | 要確認（記憶による） | A-02 の残り |
| R5-13 | ツールチップの文が QAction の text と別に書かれ、食い違いが残る（actionLoad、actionColorPaletteEditor、actionReimportData、actionNewTable、actionExportGraph）。check_ja_glossary の A-12.3 検査は英語原文が同じ組しか比べない | OriginStyleMenus.cpp:2084-2184 | 確実 | A-12 の残り |
| R5-14 | 選択が無いとき showFitDialog が windowsList の先頭の表を使う。X 列は選んだ Y に対応する X でなく最初の X 列 | ApplicationWindow_Analysis.cpp:816-823、FitDialog.cpp:1505-1514 | 確実 | A-05 の残り |
| R5-15 | 曲線ラベルの設定（CurveLabelSpec）を曲線の番号で持ち、曲線を削除しても付け替えない | Graph.h:1275-1293 | 確実 | A-37 の残り |
| R5-16 | 参照線とレイヤアイコンの右クリックは描画枠を避ける配置のまま | CanvasPicker.cpp:809、MultiLayer_Layout.cpp:1588 | 確実 | A-08 の残り |
| R5-17 | Plot Setup で yErr/xErr 列が Y に最初からチェックされる | UxNavigation.cpp:1902 | 確実 | B-112（新規） |
| R5-18 | XYZ 等高線で Z 指定の列が無いと最後の列を黙って Z に使う | OriginStyleMenus.cpp:97-122 | 推定 | B-113（新規） |
| R5-19 | 作図メニューの代理アクション（スプライン、カラーマップ散布、極点図）が作成時の有効・無効を写すだけで追従しない。objectName も無い | OriginStyleMenus.cpp:931-941 | 推定 | B-114（新規） |
| R5-20 | Peak Analyzer は前面が表でもグラフでもないとき最後のグラフを黙って対象にする | ApplicationWindow_Analysis.cpp:1537-1549 | 推定 | B-115（新規） |
| R5-21 | 日本語 GUI と表の書体を Yu Gothic UI から Arial に移した（fccc840a）。和文は代替フォントで描かれ、和欧で字形が混ざる。利用者が自分で選んだ書体も区別せず上書きする。ToriGraph モードにも効く | fccc840a | 要確認 | B-116（新規） |
| R5-22 | 作図の詳細の「ワークシート」ボタンが close() を呼び、closeEvent の revertToBaseline() で未適用の編集が捨てられる | PlotDialog.cpp:2957、5062-5075 | 要確認 | B-117（新規） |
| R5-23 | 統計メニューの「多変量・生存時間」に対数正規・Gumbel の確率プロットが入っている | OriginStyleMenus.cpp:1490-1535 | 確実 | C-94（新規） |
| R5-24 | 棒グラフ6種が plot-bars と plot-hbar の2つのアイコンを使い回す（B-21 の悪化） | ApplicationWindow_Menus.cpp:4069-4097 | 確実（親が裏取り） | B-21 |
| R5-25 | Table::column で大文字小文字を無視した照合が位置の解釈より先に行われる。列名が x, a, y の表で `A` が1列目でなく a を指す | future_Table.cpp:541、561 | 確実（影響は限定的） | A-32 の残り |
| R5-26 | QSettings に保存したユーザー定義のフィット式と関数の履歴は log 変換の対象外。Wave 2 の版で保存したファイルは見出しに印が無い | ApplicationWindow_ProjectIO.cpp:279-287、3514-3531 | 確実 | S-17 の残り |
| R5-27 | ole_test は開始時に ToriGraph モードへ切り替えるので、Suite 1〜148 は ToriGraph モードで走る。既定の Origin モードを通るのは 149〜158 だけ。smoke は Origin モードでしか起動しない | ole_test.cpp:495-500 | 確実（親が裏取り） | 8章 |
| R5-28 | 既定の UI スタイルが origin になった（設定の既定値） | ApplicationWindow_SettingsAndStyles.cpp:2265 | 確実（親が裏取り） | 方針 P6 |
| R5-29 | dist/ に 12-01 の v3.0.1 と同じ版番号の配布物が 12-10 10:28 に作り直されている。ChangeLog は v3.0.1（12-01）で止まり、log・cell・既定 UI・書体の変更が無い。11-21 の 2.4.0・3.0.0 の配布物も残る | dist/、ChangeLog.md、CMakeLists.txt:30 | 確実（親が裏取り） | 10.3 |
| R5-30 | AGENTS.md の「146 スイート」は古い。実際は 1〜158（54・140 欠番）の 156 スイート | AGENTS.md、kModularSuites | 確実 | 10.3 |

## 修正済みと判定して本文から外した項目

コードと回帰スイートで確かめた。実機の確認は第5ラウンドで行う。

- S：なし（S-11 は主要部分が直ったが、残りがあるので本文に残した）
- A：A-03、A-04、A-06、A-07、A-09、A-11、A-15、A-17、A-18、A-19、A-21、A-24、A-25、A-27、A-34、A-36、A-38、A-40、A-41、A-42、A-43、A-44、A-45、A-46
- B：B-58、B-59、B-68、B-79、B-80、B-95、B-104、B-105、B-107、B-108、B-109、B-110、B-111
- C：C-02、C-25、C-59、C-84、C-87、C-88、C-91、C-92

検査の弱さ（実機で確かめる点）：A-06（値の検査が部分一致）、A-07（ドラッグしてからズーム、旧プロジェクト）、A-40（目盛りの重なりを見ていない）、A-41（当たり判定の行を未読）、A-45（縦横比・mm 寸法を見ていない）、A-46（125%/150% の実機）。
