# R2 典型ワークフロー（親が要約転記）
通し結果: インポート→列役割→線+シンボル→軸→タイトル→凡例→作図の詳細→パレット→線形フィット→エクスポート→保存/再オープン すべて通せた。手数は Origin とほぼ同等(30〜40クリック)。迷い: グループ増分の場所、範囲指定線形フィット不可。
A: WF-01 作図の詳細をキャンセル／OK後undo でグラフウィンドウが 1075x739→544x597 に縮む（ページ単位 mm 時、MultiLayer_ExportAndUndo.cpp:2817-2823 restoreSnapshotInPlace→resizeMultiLayerSubWindowForCanvas）3回再現
B: WF-02 origin モードの既定配色が ToriGraph Standard（黒/朱/青）で Origin Classic でない（Graph_Curves.cpp:3029, _Menus.cpp:1169）
B: WF-03 複数Y作図の軸タイトル「Y / MPa」（共通接頭辞が空白区切り非対応、Graph_Axes.cpp:2385-2420）、新規グラフに isij_85mm 自動適用で「量 / 単位」表記（Origin は「Stress T4 (MPa)」）
B: WF-04 「線形フィット(L)」がクイック線形フィットと同動作で範囲指定不可（_Menus.cpp:3971, 4694）AN-04 補足
C: WF-05 フィット凡例「線形フィット」のみで元曲線名無し
C: WF-06 作図の詳細ダイアログの出現位置が毎回違い、アプリ窓外にはみ出す
R1補足: GR-09 グループタブ無し→重大度Aに上げる提案（増分色はカラーパレット別ダイアログのみ、線種/記号の増分不可）
R1異議(部分): GR-08 ISIJプリセットでは mm 表示。単位選択欄が無い点は正しい
