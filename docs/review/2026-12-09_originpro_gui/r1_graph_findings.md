# R1 グラフ窓（親が要約転記）
A: GR-01 データリーダの座標がどこにも出ない（StatusBarContextLabel が origin モードで visible:false。ApplicationWindow_Menus.cpp:573, _Plots.cpp:3854-3856）内部名 Book1_2 表示 実機
A: GR-02 ホイール/軸ドラッグで凡例が動き目盛数字に重なる、Ctrl+Rで戻らない（Graph_LegendAndStyles.cpp:2429-2478 _toriLegendAnchor）実機
A: GR-03 右クリックメニューがカーソル位置でなく描画枠外に出る（UxNavigation.cpp:1089-1118 menuPosOutsideGraph; 呼出 ApplicationWindow_Menus.cpp:3162/3172/3185/3198, Graph.cpp:1244）コード推定
A: GR-04 軸ダイアログのタブが「スケール/グリッド/軸設定/枠線・目盛り/基準線/軸ブレーク」。目盛りラベル・タイトル・線と目盛り が無い（AxesDialog.cpp:798/949/1292/1432/1555/1692）実機
B(要確認): GR-05 軸DCは常にスケールタブ（MultiLayer.cpp:1607, _Plots.cpp:3257）
B: GR-06 レイヤ外の白ページDCで何も起きない（MultiLayer.cpp:2549 付近）実機
B: GR-07 作図の詳細ページレベルでサイズ変更不可（読取専用、別ダイアログ）実機
B(要確認): GR-08 レイヤレベル1タブのみ、px固定（Origin: 背景/サイズ/表示/スタック, 単位選択）
C(要確認): GR-09 プロットレベルのタブ「軸設定/折れ線/シンボル」、ドロップライン・グループ・ラベル無し
C(要確認): GR-10 「プロットの詳細」→「作図の詳細」（ja_dictionary.tsv:3649/3683）
B(要確認): GR-11 キャンバス上ホイールで軸範囲ズーム（Originはページスクロール）
参考B: GR-12 ミニツールバーが巨大(907x87 2段ラベル付)、クリック点から約500px離れる（GraphMiniToolbar.cpp:1114-1129,1064）
C: GR-13 軸ミニツールバー線幅のみ px（GraphMiniToolbar.cpp:1713,1862）
B(要確認): GR-14 2本目追加でY軸タイトルが空に（Graph_Axes.cpp:2725-2743）
B(要確認): GR-15 レイヤアイコンDC→「曲線の追加/削除」、内部名、グループ化無し、画面左上隅(x=12)に出る（MultiLayer.cpp:221）
参考C: GR-16 凡例選択でハンドル無し
C: GR-17 PlotDialog の子ウィジェットに objectName/accessibleName 無し（AGENTS.md 3-5 違反）
C(要確認): GR-18 初回再スケールでレイヤ枠 559x533→533x533 に変化
参考C: GR-19 インプレース編集が別ポップアップ(573x106)
同等: 曲線DC→作図の詳細、レイヤ空白DC→レイヤレベル、軸DC→軸ダイアログ、軸タイトルDC→その場編集、Ctrl+R、Esc
未確認: 右クリックメニュー中身（objectName 無しで捕捉不能）、ページ外周灰色、ズーム矩形
スクショ 01〜28 同フォルダ
