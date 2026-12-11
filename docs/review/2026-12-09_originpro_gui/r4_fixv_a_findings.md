# R4 S級修正の検証 A（S-01〜S-07、ビルド 2ea61ce2。親が要約転記）
S-01: 部分修正。移動は書換えあり・Undo 可、自己参照は検出。列の挿入で col(A) が新しい空列を指し空値（エラーなし）、削除は循環参照扱いのみ。書換えは moveColumn（future_Table.cpp:2672-2750 kPosRefRx）だけで insertColumns(526)/removeColumns(544)/insertEmptyColumns(1383) に無い（親が裏取り）
S-02: 修正確認（ID 重複なし、保存で消えない、落ちない）
S-03: 修正確認（中央・先頭削除後のボタン・Undo で落ちない）
S-04: 修正確認（log10、保存再オープン、旧プロジェクトの列数式 log→ln）。参考: max(col(X)+1) は集計されない
S-05: 修正確認（データ変更・Undo・バッチ変更で表と直線が追従、凡例名保持）
S-06: 修正確認（PE ダブルクリック・RPC で切替。題名バークリックとウィンドウメニューは未確認）
S-07: 修正確認（全パネル・PE 新規グラフ・新規プロジェクト後の plot.xy で visible=true）。付随問題 FVA-02。全パネルが同じ位置・大きさで重なって開く
A: FVA-01 列の挿入・削除で F(x) の列参照が書き換わらず、挿入後は空列を指して黙って空値（S-01 の残り）
A: FVA-02 パネル作図（縦2・横2・4・スタック）でページが 640x640 のまま文字 20/22/18pt も1レイヤ用のままで、各領域 80px 程度・目盛り数字が重なって読めない、スタックは窓からはみ出す（ApplicationWindow_Plots.cpp:2051-2097, 2063, 2077 setAutoscaleFonts(false)、applyPendingNewGraphStylePreset、3170-3188）
B: FVA-03 [Auto ✓] 再計算バッジが凡例1行目に重なる（B-59 残存）
C(要確認): FVA-04 注入 Ctrl+Tab で QMdiArea の rubberband が残る（物理キーで要確認）
C: FVA-05 テンプレート復元の <com> で log→ln 移行なし（Table.cpp:4724-4740）、旧テキスト経路は無条件に移行して新版の式を ln に化かす恐れ（ApplicationWindow_ProjectIO.cpp:3375-3390）コード推定
