# R1 ツールバー（親が要約転記）
A(要確認): TB-01 2Dグラフボタン有効なのに押して無反応（selectPlotType ApplicationWindow_Plots.cpp:5173-5184 は activeSubWindow のみ参照、有効判定は activeWindow() OriginStyleToolbars.cpp:1244-1293）plotColorMap 4865, addText 3922, pickDataTool 4686 も同様。前面で再現ならS
A: TB-02 列未選択で2Dボタン→Plot Setup なしで全Y列を即作図（UxNavigation.cpp:1832-1841）
B: TB-03 行列で線/散布、ワークシートで等高線ボタンが有効なのに無反応（OriginStyleToolbars.cpp:1268-1269, _Plots.cpp:4865-4869, 5173-5195）
A: TB-04 テキストツール中にポインタを押しても解除されない（actionAddText が dataTools 排他グループ外、_Plots.cpp:3919-3920, 4676）
A: TB-05 ツールツールバーにデータセレクタ無し（btnSelect 実装済み、OriginStyleToolbars.cpp:949-980）、リーダー/セレクタのフライアウト無し
B: TB-06 図形描画ツール（矩形/円/多角形/領域/折れ線/曲線矢印）未実装（ApplicationWindow.h:1690-1691）
B: TB-07 ツールバーのフロート/他辺ドッキング不可（OriginStyleToolbars.cpp:419-420 setFloatable(false)、931-943,1047-1059 左右は埋め込み setMovable(false)）
B: TB-08 ツールバー右クリックに「ツール」「グラフ」無し、左右ツールバーは右クリック無反応（_Menus.cpp:6329-6351 createPopupMenu）
A: TB-09 ツールバーのカスタマイズ(Ctrl+T)無し、Ctrl+T=新規ワークシート（OriginStyleMenus.cpp:426-441, _Menus.cpp:3617,5248）
B: TB-10 ショートカット衝突一覧：Ctrl+G 新規グラフ, Ctrl+M 新規行列, Ctrl+D データリーダ(Originは列追加/リーダーはキー3), Ctrl+Shift+O OLE, Ctrl++/- 拡大縮小(Origin Ctrl+I/Ctrl+M)。グラフ前面数字キー 2/3/4/6 も。（_Menus.cpp:463,3609,3621,3739,3786,4250）
B: TB-11 3D/等高線グラフのツールバー無し（OriginStyleToolbars.cpp:982-1042）
B: TB-12 2Dツールバーにフライアウト無し、誤差棒/バブル/カラーマップ散布/9パネル/テンプレートライブラリ無し（26個平置き）
B: TB-13 同一アイコン：縦棒=積み上げ棒 plot-bars、Yオフセット積み上げ=スタックパネル plot-waterfall（_Menus.cpp:3854-3861, 3913, 4186）、折れ線と線+シンボルもほぼ同じ
B: TB-14 グラフツールバーに Rescale X/Y、Extract to Layers/Graphs、Whole Page、カラースケール、日時スタンプ(actionTimeStamp 無効)無し（OriginStyleToolbars.cpp:1065-1103）
B: TB-15 フォント色ボタン無し、「線色」が文脈で文字色/軸色/曲線枠色に変わる、無選択時4軸一括変更（OriginStyleToolbars.cpp:1695-1747）
B: TB-16 フォントサイズ欄 54-56px で 10.5→「0.5」に見える（OriginStyleToolbars.cpp:686-687）ui_lint 未検出
A: TB-17 「リボン」ボタン1クリックで確認なしにUI全体切替、戻すボタン無し、戻した後ボタン間隔変化（OriginStyleToolbars.cpp:579-595）
参考C: TB-18 「ISIJ」「スライド」ボタン即時一括適用、スライドショーと紛らわしい（885-919）
B: TB-19 基本統計量 未選択で警告のみ、「列値・数式の設定」が列プロパティ画面（Set Column Values 専用ダイアログでない）（OriginStyleToolbars.cpp:634-650）
B: TB-20 標準ツールバーに新規ノート/新規関数/テンプレート保存/再計算/コマンドウィンドウ/新規フォルダ/PowerPoint送付 無し、「重ねて表示/サブウィンドウ」MDI切替が紛らわしい（498-595）
C: TB-21 再スケールが左右重複、ツールチップ名不統一（全体表示に再スケール/自動スケール/全範囲に自動スケール）
C: TB-22 円グラフボタン常時グレー、理由不明（UxNavigation.cpp:1868）
C: TB-23 テキストツール時ステータスバー案内と常設ラベルが重なる
C(要確認): TB-24 用語不統一（オブジェクトマネージャ/グラフインスペクタ、曲線の追加・削除/レイヤの内容、フォーマット/書式）
C: TB-25 列未選択で昇順/降順ソート無反応（OriginStyleToolbars.cpp:1498-1506）
参考C: TB-26 マスク4ボタンが Tools に混在
未確認: ツールバードラッグ、ツールチップ遅延、Y列選択時2D、書式反映、結合/PPT/OLE/エクスポート/フィットダイアログ中身
