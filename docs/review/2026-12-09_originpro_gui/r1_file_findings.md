# R1 ファイル入出力（親が要約転記）
A: FILE-01 新規プロジェクトで保存確認キャンセル→メインウィンドウが2つ残る（ApplicationWindow.cpp:2868-2887 newProject が新窓を先に作る, 3439-3462）実機
A: FILE-02 Ctrl+G が新規グラフ（Origin: グラフのエクスポート expGraph）（ApplicationWindow_Menus.cpp:3609,5241）実機
A: FILE-03 Ctrl+3(ウィザード)/Ctrl+K(単一ASCII)/Ctrl+4(再インポート) 無し、Ctrl+K はコマンドパレット（_Menus.cpp:4831）実機
A: FILE-04 インポート/開く/エクスポートのファイルダイアログが 678x489/427 と小さく一覧2行、列見出し切れ「Date Modified」英語 実機
B: FILE-05 インポート後名前に不要な番号 tensile_test1、シート名 Sheet1 のまま、題にフルパス（_DataAndExport.cpp:1258-1262, ApplicationWindow.cpp:5284）
B(要確認): FILE-06 インポートで短い名前がヘッダ文字列(Strain等)に置換（Originは A,B,C 維持）
B(要確認): FILE-07 D&D が常に新ウィンドウ（ドロップ先シート無視）（ApplicationWindow.cpp:2945-）コード
B: FILE-08 作図メニューにテンプレートライブラリ無し、ファイル→テンプレート (.qpt) 拡張子露出（OriginStyleMenus.cpp:540-558,332-341）
B: FILE-09 ファイルメニュー：印刷プレビュー無し、最近使ったファイル無し、最近使ったプロジェクトが空で3x3pxポップアップ、新規にフォルダ/レイアウト無し、「新規ワークシート」「新しいブック」並存
B: FILE-10 グラフのエクスポートで幅/高さ/余白指定不可、初期フォルダがドキュメント
参考B: FILE-11 Ctrl+J は PNG/DIB のみ（Origin: EMF+OLE）、OLE は Ctrl+Shift+O 別
C: FILE-12 ツールバーのインポートに OPJ 無し（OriginStyleToolbars.cpp:537、UiManager.cpp:114-115 でメニューより先に作成→d_act_import_opj null、Menus.cpp:92）
B: FILE-13 メインタイトルに古い/存在しない窓名残存
C: FILE-14 保存確認に英語「untitled」(ApplicationWindow.cpp:3440)、起動直後 Ctrl+S 無効(2883)
C: FILE-15 インポート項目名がメニュー/ツールバーで不統一、単一ASCII/複数ASCII/CSV/ウィザード名無し
参考C: FILE-16 単位行 [%] 角括弧（TableCommentsHeaderModel.cpp:132）
C(要確認): FILE-17 Ctrl+N が新規プロジェクト（Origin新規作成ダイアログ?）
C(要確認): FILE-18 Ctrl+Shift+E 注入でエクスポート開かず
良: ASCIIインポート自動判定/プレビュー、3ラベル行、空初期シート置換、再インポート、ASCIIエクスポート
