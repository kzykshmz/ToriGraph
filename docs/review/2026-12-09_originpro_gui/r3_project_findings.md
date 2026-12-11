# R3 プロジェクト管理・保存復元（親が要約転記）
A→S(親が引上げ): PRJ-01 PE で非表示ウィンドウを右クリック→名前変更/複製/閉じるが直前のアクティブ窓に作用（別窓を削除しうる）。ブック内の非表示シートでも同じ（ApplicationWindow_Menus.cpp:6354-6463 showWindowMenuImpl 6356 setActiveSubWindow(widget) FIXME、共有アクションが activeSubWindow() 依存、ApplicationWindow.cpp:1846-1858）実機
A: PRJ-02 最大化して保存した窓が開き直すと通常窓で MDI 外にはみ出す、通常サイズも失う（ApplicationWindow.cpp:1779-1839 restoreWindowGeometry 1791-1793、ProjectIO.cpp:2125-2139、6341-6344）実機
B: PRJ-03 PE で非表示窓が見分けられない（淡色表示無し、表示列が既定で隠れる）（ApplicationWindow.cpp:4775-4822, 5749-5757）
B: PRJ-04 PE 一覧の並べ替え不可、列選択不可、更新日時/大きさ/コメント列無し（ApplicationWindow.cpp:576-577, 5749-5757）
B: PRJ-05 未保存の * がタイトルに出ない（ApplicationWindow.cpp:2904-2920）
B: PRJ-06 ラベル行の非表示状態がプロジェクトに保存されない（future_Table.cpp:3227-3266, 3367-3377）
C(要確認): PRJ-07 PE で窓の F2 が全選択にならず末尾に追記（フォルダは全選択 ApplicationWindow.cpp:4128-4131）
B: PRJ-08 ウィンドウのプロパティが読取専用 QMessageBox、パスが現在フォルダ（ApplicationWindow.cpp:4824-4867）
参考C: PRJ-09 PE 右クリックに フォルダ複製/フォルダノート/コピー貼付/PPT送り/元のフォルダへ/複数選択の表示非表示 無し
B(要確認): PRJ-10 名前を付けて保存で拡張子なし入力→後付け .sciprj で既存を確認なし上書きの恐れ（ProjectIO.cpp:2341-2421, 2349-2360）コード
参考C: PRJ-11 自動保存既定15分（Origin 12）、復旧フォルダを開くメニュー無し、「保存前にバックアップ」設定無し（ConfigDialog.cpp:623-631, _SettingsAndStyles.cpp:2306-2307, ProjectIO.cpp:277-340, 2527-2575）
参考C: PRJ-12 (開発RPC) app.batch ロールバックで既定ワークシート名が変わる
B: PRJ-13 PE がブックの各シートを別窓として並べる（Origin はブック1項目）、オブジェクトマネージャと食い違う（ApplicationWindow.cpp:4775-4822）
LY-02 補足: パネル系に限らず、RPC でプロジェクトを開く/新規後は PE 右クリック新規グラフや plot.xy 単純折れ線でも窓が visible=false（3回）
良: フォルダ入れ子・フォルダごとのアクティブ窓・非表示状態・列幅は保存復元OK、ルート名がプロジェクト名に、非表示窓 DC で表示、最近使ったプロジェクト更新、「ワークシートへ移動」実装済み
