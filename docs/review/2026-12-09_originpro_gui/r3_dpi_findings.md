# R3 高DPI・キーボードフォーカス（親が要約転記）
B: DPI-01 論理幅の小さい窓（200%既定、1920x1080 で150%等）でグラフ縮小表示時に文字だけ縮まず軸タイトルが見切れる
B: DPI-02 125%/150% で QTextEdit（列プロパティのコメント・列数式）の枠線が欠ける（Table.cpp:4968 付近、main.cpp:199 PassThrough）
C: DPI-03 200% で記号ボタン cm⁻¹ の上付きマイナスが描かれない
B: DPI-04 作図の詳細が論理幅1280前後で右側が切れ横スクロール、左ツリーが長い曲線名で半分を占める（PlotDialog.cpp:4908-4934）
B: DPI-05 選択行の上のフォーカス枠が同系色の青でコントラスト1.15:1（ModernUiTheme.cpp:336-353、OriginStyleTheme.cpp:384）
B: DPI-06 軸ダイアログ・作図の詳細の Tab が見た目の変化のない QScrollArea に止まる（AxesDialog.cpp:218、PlotDialog.cpp:340）
C: DPI-07 作図の詳細「線」タブで Tab 順が表示順と逆、色見本が飛ばされる（PenWidget.cpp:68, 84, 351-352）
B: DPI-08 accessibleName 無し・誤り（軸ダイアログの開始/終了/種類/目盛、オプション、列プロパティ、キャンバス）（AxesDialog.cpp:705-756、ConfigDialog.cpp:595-638、Table.cpp:5168）
B: DPI-09 グラフ内の Tab 巡回が一巡すると別の MDI 窓へ移って前面に出る（Graph.cpp:1631-1656 focusExternalPane）
C(要確認): DPI-10 Alt 単独・F10 でメニューバーに入れない（合成イベントの限界の可能性）
C(要確認): DPI-11 ドックへキーボードで移る手段が Tab 巡回のみ（Alt+1 等は表示だけ）
C: DPI-12 ダイアログ内でボタン・タブ 9.5pt、グループ題 10pt、他は既定で文字サイズ混在（OriginStyleTheme.cpp:342, 472, 630）
C: DPI-13 軸ダイアログの軸一覧で4軸とも横軸アイコン、選択行で沈む
良: SVG アイコンは各倍率で鮮明、メニュー・行高・ステータスバー崩れなし、ui_lint 150/200% で0件、200% で軸ダイアログが画面内、Esc の段階解除、列プロパティ・オプションの初期フォーカスと Tab 順は妥当
試験注意: gui.key で Ctrl+F4 → 旧式確認の自動クローズが「削除」扱い（MENU-22 と同根）
