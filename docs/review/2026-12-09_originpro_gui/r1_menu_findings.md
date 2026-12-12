# R1 メニュー（親が要約転記）
状態別トップメニュー（OriginStyleMenus.cpp:1156-1217）実機:
- WS: ファイル 編集 表示 データ(D) 作図 列 ワークシート(K) フォーマット(O) 解析 統計(T) ツール(L) 環境設定 ウィンドウ ヘルプ
- Graph: ファイル 編集 表示 グラフ(G) フォーマット 挿入(I) データ 解析 統計 ガジェット(S) ツール 環境設定 ウィンドウ ヘルプ
- 行列: ファイル 編集 表示 作図 行列(M) 解析 ツール フォーマット 環境設定 ウィンドウ ヘルプ / ノート・なし: 最小
A: MENU-01 Ctrl+J が PNG コピー（Origin: ページのコピー=OLE）（OriginStyleMenus.cpp:1339-1342, OLE は Ctrl+Shift+O _Menus.cpp:4250）
A: MENU-02 Ctrl+G 新規グラフ（Origin: グラフ時エクスポート/WS時セル移動）（_Menus.cpp:3609,5241, OriginStyleMenus.cpp:1320）
A: MENU-03 WSで Ctrl+D 列追加が効かない（btnCursor に割当）
A: MENU-04 作図メニューがカテゴリ階層（基本2D/棒・円・面/マルチパネル/統計/等高線/特殊2D/3D）でない（OriginStyleMenus.cpp:540-558）
A: MENU-05 統計メニュー階層なし、ニーモニック重複（OriginStyleMenus.cpp:904-922）
A: MENU-06 「非線形曲線フィット」無し→「フィットウィザード」、列未選択で Ctrl+Shift+Y 無反応（ApplicationWindow_Analysis.cpp:543-548）、選択時は先にグラフ作成
B: MENU-07 トップニーモニック 統計(T)/ツール(L)/ガジェット(S)（Origin 統計S ツールT）（OriginStyleMenus.cpp:62-64, ja_dictionary.tsv:8275-8276, _SettingsAndStyles.cpp:336）
C: MENU-08 「フォーマット(O)」→「書式(O)」（ja_dictionary.tsv:8274,8277）
B(要確認): MENU-09 「画像」「接続」メニュー無し、Python は接続メニュー Ctrl+Shift+P
B: MENU-10 F9(Python→Originはフィット関数オーガナイザ)/F11/Ctrl+K/F5/F6、ASCII は Ctrl+Alt+I（_Menus.cpp:4904,4842,5288）
B: MENU-11 Ctrl+U(オプション)/F4(WSプロパティ)/F12(レイヤの内容) 無し
B: MENU-12 書式コピー/貼付 Ctrl+Shift+C/V（Origin Ctrl+Alt+C/V）（_Menus.cpp:4623,4628）
B: MENU-13 データ/列/ワークシート/フォーマット の項目重複・別名（Ctrl+Q 3か所、並べ替え2か所、データ型・書式の変更/列データ型と書式）（OriginStyleMenus.cpp:515-536,560-611,708-724）
参考B: MENU-14 Ctrl+Q が複合ダイアログ（行範囲/関数メニュー/事前スクリプト無し、「1. 1」表示）
C: MENU-15 サブメニューのニーモニック重複多数、ui_lint がサブメニュー未検査
B(要確認): MENU-16 新規作成に「新規ワークシート」「新しいブック」並存（OriginStyleMenus.cpp:281-298）
C(要確認): MENU-17 行列時のみフォーマットがツールの後ろ（1194-1196）
C: MENU-18 ウィンドウ無し時ウィンドウメニュー全体無効、一方で対象無し項目（閉じる/PPT送付/貼付）は有効（OriginStyleMenus.cpp:1136）
C: MENU-19 「グラフインスペクタ」名称、Alt+8 無し（ja_dictionary.tsv:256）
参考C: MENU-20 並べて表示1種、一覧番号無し、「(Origin風)」
参考C: MENU-21 グラフ時に挿入系がグラフ/挿入両方、曲線の追加/削除3か所、デジタイザ4か所（OriginStyleMenus.cpp:650-660）
参考B: MENU-22 (開発ツール) gui.replay が旧式 QMessageBox を「保存」扱い（GuiEventRecorder.cpp:573-576, ApplicationWindow.cpp:3442）
同等: 作図の詳細、軸ダイアログ、ページ設定、オプション、並べて表示、Ctrl+O/S/P/R/L, Alt+1/2
