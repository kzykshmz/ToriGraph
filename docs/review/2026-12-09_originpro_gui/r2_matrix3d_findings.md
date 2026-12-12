# R2 行列・3D・ノート等（親が要約転記）
A: M3-01 行列で Ctrl+Q（行列値の設定）無効、「数式を割り当て Alt+Q」、変数案内無し（future_Matrix.cpp:645）
A: M3-02 ワークシート→行列変換が直接のみ、XYZグリッド化無し、名前「ワークシート12」、列選択無視（_DataAndExport.cpp:1047-1077）
A: M3-03 ワークシート作図メニューに XYZ 等高線/ヒートマップ/3D曲面無し、3Dは棒/散布/軌跡のみ（OriginStyleMenus.cpp:540-558）
A: M3-04 ヒートマップ/等高線DCで作図の詳細がレイヤーレベルで開く（spectrogram 当たり判定無し）
A: M3-05 等高線レベルが本数のみ（既定4本）、レベル表/ダイアログ/等高線ラベル未実装、訳「等高線のみ」、カラーバー設定がスクロール外、コンボ切れ（PlotDialog.cpp:1517-1562, Spectrogram.cpp:185-195, ja_dictionary.tsv:1487）
A: M3-06 カラースケールが独立オブジェクトでない（右軸 colorBar、DCで軸ダイアログ・未丸め値、移動/サイズ/題不可、挿入メニュー無し）（Graph_Curves.cpp:3100, OriginStyleMenus.cpp:810-843）
B: M3-07 「等高線+カラー塗りつぶし」が等高線なし滑らかヒートマップ（Graph_Curves.cpp:3085-3089 ContourMode false）、Origin名の項目無し・旧QtiPlot名
B: M3-08 行列の次元設定が QInputDialog 2回、XY座標とラベル別パネル（future_Matrix.cpp:1041-1056）
B: M3-09 行列のイメージ/データモード、Show X/Y、MSheetタブ、回転/縮小/拡大 無し
B: M3-10 挿入メニューに日時スタンプ（UxNavigation.cpp:1941 legacyUiActionNames で隠蔽、OriginStyleMenus.cpp:826）・表・カラースケール無し
C: M3-11 新規関数プロットのダイアログ題「関数曲線の追加」、作図先選択無し、窓サイズ不揃い、objectName無し（FunctionDialog.cpp:48）
C: M3-12 ノートの保存がツールメニュー（OriginStyleMenus.cpp:948-951）、元に戻す灰色（要確認）
S候補(要確認): M3-13 3Dグラフ画像出力が格子平面だけ（Graph3D.cpp:2623-2700 renderExportImage、3件同一3156バイト）、画面上も空白（GL grab の可能性）
参考B: M3-14 3D作図の詳細（ズーム%表示、照明/側面無し、3D曲面フィットが書式メニュー）
良: 行列既定32x32/1-10、ROIガジェット、ガジェット群、関数プロット描画
