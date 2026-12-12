# 独立検証2（verify2・親が要約転記）
R2-LY-01: 再現 S（dmp 20261209T045140Z-pid75380、MultiLayer::activateGraph+0x8f QPointer<Graph>::operator=）。試験注意: gui_click/replay の自動 reject で旧 QMessageBox は 0=はい を返す（MultiLayer.cpp:1398-1404）
R2-LY-02: 再現（垂直2・水平2・4レイヤー・スタック全部 visible=false）。検証者は A（PE で回復可）。RPC plot.xy の2枚目以降も非表示
R2-LY-03: 実マウス（押下→離す→DC）では再現せず、DC イベント単独のときだけ。C（信号にレイヤ情報が無い設計の弱さ）
R2-DLG-01/R1-AN-02: 条件付き再現。凡例を右クリック→Esc→graph.add_text で即落ち（2セッション、dmp 20261209T045506Z-pid19252）。軸タイトル右クリックは不要。凡例を左クリック選択後の add_text は落ちないが ID 重複（d_texts [3,4,3]）、追加文字が保存プロジェクトに入らない＝黙ったデータ欠落。GUI テキストツールでは未再現。原因推定: Graph_LegendAndStyles.cpp:781-789 insertTextMarker が selectedMarker に新キーを入れた後 detachAndDeleteMarkerSelector（Graph_Internal.h:99-117）を呼び、その後 d_texts.append(selectedMarker)。newLegend(text) 608-615 も同形。Plot::insertMarker（Plot.cpp:2562-2569）は既存キーでも黙って返す
R2-WF-01: キャンセル単独は再現せず。OK→Undo で窓が 734x687→1280x859（以前の最大化時サイズ）に変わる（MultiLayer_ExportAndUndo.cpp:2816-2823）。B
R2-M3-13: 画像出力で再現（回転・データ反映なし、PDF ほぼ白紙。Graph3D.cpp:2623-2700 grabFramebuffer）。画面上は未確認
R1-GR-05: 再現 B（目盛ラベル DC でもスケールタブ。ScalePicker.cpp:953）
R1-GR-11: 再現 B（ホイールで軸範囲ズーム。Plot.cpp:3367-3400）
R1-GR-14: 再現 B（Graph_Axes.cpp:2725-2743）
R1-WIN-08: F5/F6/Ctrl+W/F11 は再現、F7 は PE 右クリック内だけでグローバルではない（R1 の誤り）
R1-FILE-06: 再現 B（renameColumns=true 既定。_SettingsAndStyles.cpp:2802、ImportASCIIDialog.cpp:203）
R1-FILE-07: コード裏取り B（Table は URL ドロップを受けず常に newTable ApplicationWindow.cpp:3056）
R1-FILE-17: 異議（Ctrl+N 新規プロジェクトは Origin と同じ）→対応不要
R1-WS-18: 前面状態では再現しない（試験環境由来）→対応不要
R1-MENU-17: 現象はあるが直すならワークシート側を寄せる（OriginStyleMenus.cpp:1168-1170, 1194-1196）C
R2-FMT-07: 再現 B（内部の種類なし、「不透明度」表記）
R2-LY-12: Origin も新しい凡例はアクティブレイヤ対象→参考 C
R2-M3-12: 一部再現 B（ノート入力後も 元に戻す が灰色。ApplicationWindow.cpp:6275 の有効判定がプロジェクト Undo スタックのみ）
R2-OPT-05: コード確認 C（saveSettings が TORIGRAPH_UI_STYLE 環境変数なしなら無条件に /UiStyle を書く。_SettingsAndStyles.cpp:2889-2890、ConfigDialog.cpp:1412）
