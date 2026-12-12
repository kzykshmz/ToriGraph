# R3 注記・描画・ラベル（親が要約転記）
A: ANN-01 複数選択の Delete/Ctrl+C/Ctrl+X が最後の1つだけに効く（Graph_LegendAndStyles.cpp:233-274 removeMarker, 292-313 copyMarker が selectedMarker のみ）実機
A: ANN-02 矢印を含む複数選択が壊れる、Ctrl+クリックで追加されない、矩形ドラッグ選択無し（CanvasPicker.cpp:1881-1896, 1837/1857, 634-652）実機
A: ANN-03 整列・グループ化・重なり順が全く無い、オブジェクト編集ツールバー無し、矢印右クリックに書式コピー無し
B: ANN-04 矢印プロパティ：頭の形状無し、始点/終点別設定無し、単位表示無し、アタッチ先無し（LineDialog.cpp:87-114,150-192）
B: ANN-05 矢印は軸スケール追従・テキストは枠固定で、アタッチ先を変えられない
A: ANN-06 書式のコピー/貼付(Ctrl+Shift+C/V)が常にグラフ全体（ApplicationWindow_SettingsAndStyles.cpp:4496-4501, 4556-）。オブジェクト間は書式ブラシのみ
B: ANN-07 書式ブラシが矢印・直線・画像非対応（FormatPainter.cpp:126-145）
B: ANN-08 挿入画像がファイルリンクのみ（埋め込み無し）、クリップボード画像を貼れない（Graph_Serialization.cpp:702-709, ImageMarker.cpp:40-68, ApplicationWindow_ProjectIO.cpp:4318）コード
C: ANN-09 基準線タブの Orientation が「用紙の向き」、幅 px（AxesDialog.cpp:1522, ja_dictionary.tsv:3314）
C: ANN-10 Cap Width が「エラーバー端線幅」、単位無し、0 無し（PlotDialog.cpp:1695-1703, ja_dictionary.tsv:1252）
B(要確認): ANN-11 凡例行がプロット順に追従しない、行の並べ替え・凡例記号サイズ設定無し
B: ANN-12 %(1) が内部名 Book1_Y、%(?Y) が文字のまま
参考C: ANN-13 選択ハンドルが矢頭を隠す
補足(C→A): ANN-14 データラベル・ドロップラインが未実装（PlotDialog.cpp:2232-2282 insertTabs）
良: 矢印の選択・端点ドラッグ・Shiftで水平垂直・矢印キー微動(2/1/10px)・単一コピー貼付・誤差棒DC→誤差棒タブ・\l(n) %(n)・凡例列数・書式ブラシ(テキスト間)
