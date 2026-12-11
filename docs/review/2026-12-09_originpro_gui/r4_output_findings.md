# R4 出力系（印刷・エクスポート・テンプレート・PowerPoint。ビルド 2ea61ce2。親が要約転記）
B: OUT-01 Origin モードで 3D グラフの「PowerPoint 用にコピー」「画像としてコピー」が無効（OriginStyleMenus.cpp:1046-1047, 1117-1118 isGraph2D のみ。Ribbon は 2D/3D 有効）
A(要確認): OUT-02 「PowerPoint へ送る」ダイアログ 482x898 でスクロール無し、125%/150% の 1080p で下端ボタンが画面外の見込み（PptxExport.cpp:1840-2280）
B: OUT-03 全プロットを印刷で1枚目が白紙、ページ範囲を setFromTo で上書き、非表示・別フォルダも印刷（ApplicationWindow_DataAndExport.cpp:2775-2805）コード
A: OUT-04 グラフ印刷サイズが画面ピクセル依存、用紙に合わせると縦横別倍率で歪む、向きをキャンバス比で決める（MultiLayer_ExportAndUndo.cpp:986-1069, 991-996, 1021-1044）コード＋一部実機
B: OUT-05 ファイル→ページ設定（用紙）が無い、印刷ダイアログに Origin の印刷オプション無し、QPrintDialog に親なし（OriginStyleMenus.cpp:350-353, 800-801、MultiLayer_ExportAndUndo.cpp:998、Table.cpp:561、Matrix.cpp:884）。R1「同等: ページ設定」への異議
B: OUT-06 エクスポート形式に EPS・JPG・BMP・WMF 無し（ImageExportDialog.cpp:175-186）、RPC 説明は EPS 対応と食い違い
B: OUT-07 グラフのエクスポート→すべて：対象・ファイル名規則を選べない、ボタン「Choose」英語（ApplicationWindow_DataAndExport.cpp:2218-2291）
B: OUT-08 ワークシート印刷が白黒固定、用紙幅を超える列を捨てる（Table.cpp:551-644、Matrix.cpp:877）コード
B: OUT-09 ファイル→ウィンドウを名前を付けて保存 が無い
B(要確認): OUT-10 .ogwu/.oggu/.ogmu/.otpu/.otwu を開けない（OpenProjectDialog.cpp:76-103、ProjectIO.cpp:1975-1978）コード
C: OUT-11 テンプレートからワークシートを作図 がグラフ前面でも有効で先頭ワークシートを黙って使う（ProjectIO.cpp:5929-5939）
C: OUT-12 PowerPoint 送付の完了メッセージでパスが「C:」で改行
参考: OUT-13 書式をテーマとして保存の入口を右クリックにも（MultiLayer_StylePresets.cpp:2588。B-46）
参考: OUT-14 送付ダイアログの研究室スライドプリセットが 18pt 前提（清水の現行約束は 28pt・140%）
良: ファイルメニューの出力系入口、エクスポート DPI600・透明背景・mm/px 表示、一括エクスポートで実ファイル、PowerPoint へ送る（対象・並べ数・スライド寸法・倍率・保存先）で pptx 生成、開くダイアログのフィルタ・エンコーディング、テンプレート保存・開く・作図の入口
未確認: 実印刷、ワークシート・ノート・行列の印刷ダイアログ、グラフ右クリックの撮影。原因不明の空「ワークシート1」増加（試験ツール由来の可能性）
