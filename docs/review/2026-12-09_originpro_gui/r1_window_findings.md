# R1 ウィンドウ管理（親が要約転記）
S: WIN-01 PEで新規フォルダ→ルートに戻ると以後ウィンドウ切替不能（題名バー/PE DC/ウィンドウメニュー/RPC activate すべて無効、新規作成で回復）3セッション再現。changeFolder() の blockSignals（ApplicationWindow.cpp:4545-4710, 4576, 4594）推定。要手動再確認
A: WIN-02 左レールが自動隠しでなく常設ドック切替。開くとMDI約255px縮小、子窓の閉じるボタン見切れ、ピン無し（OriginStyleSideRail.cpp:127-164）実機
A: WIN-03 レール「Pythonコンソール」(Alt+3)が読取専用「スクリプトコンソール」。Command Window 相当なし。名称3種不一致（ApplicationWindow.cpp:705-713, OriginStyleMenus.cpp:1352-1353）実機
B: WIN-04 左レールの結果ログが下に出る 実機
B: WIN-05 新規名 ワークシート1/グラフ1/行列1、シート名不一致（Book1/Sheet1/Graph1/MBook1/Notes1/Folder1 であるべき）実機
B: WIN-06 新規窓サイズ/位置不揃い、行列は右下にはみ出す（arrangeOriginProSubWindow ApplicationWindow.cpp:6328-6398 を行列/ノート経路で未呼出）実機
B: WIN-07 表示メニュー：「グラフインスペクタ(G) Ctrl+Shift+I」名称不一致、メッセージログ/ステータスバー切替/全画面無し、ツールバー… ダイアログ(Ctrl+T)無し、Alt+8 無し（OriginStyleMenus.cpp:420-485）実機
B(要確認): WIN-08 キー衝突 F5次ウィンドウ/F6前/Ctrl+W閉じる/F7新規フォルダ/F11（Origin: F5再描画, Ctrl+W全体表示, Ctrl+Tab切替, Ctrl+F4閉じる, F7テーマ, F11 Learning Center）（ApplicationWindow_Menus.cpp:4033,5540,3110,6290）
C: WIN-09 ウィンドウメニュー一覧に番号無し、チェック付かず、並べて表示1種のみ、「タブ表示モード(Origin風)」（ApplicationWindow_Menus.cpp:2723-2777）実機
B: WIN-10 オブジェクトマネージャが行列非対応（クイックスタート表示）、見出し「(グラフ未選」見切れ、911幅でワークシート時にグラフ用項目 実機
B: WIN-11 サブフォルダが無いとフォルダツリー非表示（ApplicationWindow.cpp:5616-5621）実機
参考C: WIN-12 ステータスバー右クリックで統計項目選択不可、「自動: ON」(AU : ON)、角度単位無し
参考C: WIN-13 新規グラフ毎に「グラフの操作のヒント」が描画領域に重なる
同等: 題名バーDC最大化、Alt+1/2/3、閉じる時 削除/非表示/キャンセル(MyWidget.cpp:76-112 コード)
