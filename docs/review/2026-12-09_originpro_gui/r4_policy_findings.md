# R4 方針 P1〜P5 の実装検証（ビルド 2ea61ce2。親が要約転記。S・A-06 は親がコードで裏取り）
判定: P5 修正確認／P1・P2・P4 部分修正／P3 設定UIは修正確認・Origin モードの既定は ISIJ のまま（B-30/B-31 未修正）
P1 未対応: A-12.1（ツールチップを QAction text から生成していない。曲線フィット/非線形曲線フィット、新規凡例/凡例の新規作成・再構築、基本統計量/列統計量 等10組）、A-12.3（glossary の同一アクション訳語検査なし）、A-13 未修正（統計(T)/ツール(L)/グラフ(G)、サブメニュー・右クリックのニーモニック重複、ui_lint がトップのみ）。要確認: 用語置換が ToriGraph モードにも効く
P2 修正確認: Book1/A(X)/Graph1/MBook1/Notes1、単一シートで題・タブ・OM・ステータス一致、保存再オープン、col(A) と A*2
P4 修正確認: log=log10, ln, max/min/mean/total/stddev 列集計, sum 累積, Cell(行,列), col(B)[i-1], if, ?:, int, nint, **, diff, cumsum, wcol, 日本語エラー、旧形式の列数式 log→ln。部分: round(x,n) 不可、列名の大文字小文字区別、prec 無し
S: POL-05 旧プロジェクトの log→ln 変換が列数式だけ。関数グラフ log(x) は log10 で描かれ、行列の数式も未変換（旧ビルドは自然対数）。変換は future_Table.cpp:3484-3572, ApplicationWindow_ProjectIO.cpp:3380-3390 のみ、MyParser.cpp:52 と MuParserScripting.cpp:112 は全体 log10。フィット式・軸数式ラベル・3D 関数も推定
A: POL-06 小文字 cell() の意味が UI スタイルで変わり再計算で値が変わる（MuParserScript.cpp:1232 _tg_origin_pro_ui_style）
A: POL-01 ファイル→新規→新しいブックで「Book」/題「Book_Sheet1」、ステータスがずれる（Workbook.cpp:573 uniqueBookName("Book")）
A: POL-02 シート追加後、題 Book1_Sheet2・先頭タブ Book1・PE/ウィンドウ一覧に別窓、OM/ステータスが古いまま（Workbook.cpp:1711）
B: POL-03 既定名の連番が飛ぶ Book1,Book2→Book5（ApplicationWindow.cpp:5376 前方一致の数を数える）
B: POL-04 グラフツールバー「レイヤ管理」が実際は自動レイアウト（OriginStyleToolbars.cpp:1102、ApplicationWindow_Plots.cpp:4641）P1 誤置換
B: POL-07 「列値の設定...」(Ctrl+Q) が題「列プロパティ」を開く、数式入口の名前が4通り
B(要確認): POL-08 数式エラーでも直前の値が列に残り保存される
C: POL-09 ISIJ/スライドのプリセット名が4通り/3通り
参考C: POL-10 SDK の import_csv・matrix.create は Origin モードでも Table1/Matrix1
C: POL-11 列プロパティの数式例が col("1")、レイヤの内容の列一覧が内部名 Book1_B
C(要確認): POL-12 インポートで付けたシート名（_tg_sheet_label）が保存されない推定
C: POL-13 「新しい曲線の色:」のコロン、キャンバス右クリック「画像 / PDF として書き出し」
P5 修正確認: 既定ツールバー、ToriGraph ツールバー既定非表示、リボン確認（既定いいえ）、UI 往復で状態保持、MDI ボタン名
