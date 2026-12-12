# R2 ダイアログ作法・右クリック（親が要約転記）
S: DLG-01 軸タイトル右クリック→凡例右クリック→テキスト追加でクラッシュ（Graph::saveMarkers→QwtPlotMarker::xValue null、←MultiLayer::pushUndoSnapshot←ScopedGraphUndoGuard::commit）3セッション中2回。dmp pid26024（解析済）、pid19128/pid40616。凡例右クリック後 add_text が使用済み marker_id(2)を返す。= R1 AN-02 の再現経路（TitlePicker / CanvasPicker 凡例分岐が無効 marker index を残す疑い）
A: DLG-02 作図の詳細・曲線の追加/削除がモードレスで二重に開ける（_Plots.cpp:3433 pd->show(), 3038 crvDialog->show()）
B: DLG-03 大きいダイアログ（PlotDialog/AxesDialog/レイヤーの整列）が画面左端に出る、位置サイズ記憶無し（GR-15 一般化）
B: DLG-04 ダイアログの「?」と F1 が何もしない（_Menus.cpp:4022,5532、AxesDialog に setWhatsThis 無し）= R2 OPT-09 と統合
A: DLG-05 ワークシートで Ctrl+矢印がデータ端へ跳ばない、Ctrl+Shift+矢印選択も（TableView 既定動作）
B: DLG-06 軸の右クリックに 目盛りラベル…/Rescale Margins/Center/Axis Zoom In/Out 無し、ニーモニック S 重複（Graph.cpp:1268-1360）
B: DLG-07 ページ余白・灰色域の右クリックでもレイヤーメニュー（ページ用メニュー無し）
B: DLG-08 曲線右クリックに 書式コピー/貼付・X/Y変更 無し、ニーモニック W×4 等重複でキー到達不可、ui_lint が右クリックメニュー未検査
B: DLG-09 凡例・テキスト右クリックに 重なり順/アタッチ先/書式コピー 無し、「凡例を再構築(R) (Ctrl+L)」文字列埋め込み、ニーモニック重複、凡例枠切替にチェック無し（_Menus.cpp:2885-2976, ja_dictionary.tsv:384）
C: DLG-10 オブジェクトマネージャ右クリック：ニーモニック無し、先頭区切り線、表示中なのに「オブジェクトを表示」（GraphInspectorDock_Tree.cpp:1429-1492）
C: DLG-11 PE/題名バー右クリックが窓種別で不揃い、開いている窓にも「開く」、ニーモニック重複、題名バーにOS標準操作無し
C: DLG-12 入口名とダイアログ題の不一致（軸と目盛り…→「全般プロット設定」、データ範囲を編集→「プロット範囲」、曲線の正規化→「曲線の規格化 (正規化)」、レイヤープロパティ/レイヤーのプロパティ、レイヤーを削除(M)/レイヤーの削除(D)）
良: Enter/Esc、…項目、Tab でグラフオブジェクト巡回、Alt+F、フォルダ右クリック、Undo 項目名に操作名と窓名
