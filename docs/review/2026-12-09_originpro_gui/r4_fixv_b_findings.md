# R4 S/A級修正の検証 B（ビルド 2ea61ce2。親が要約転記）
修正確認(9): S-10（インセット右Y一致・凡例回避。インセット 58x95px と小さい）、S-13（キャンセル経路のみ）、S-14（PE 右クリックが隠し窓・ブックのシートに正しく効く）、S-15（ブラケット OFF・無効、どのグラフも不変）、B-07、A-16、A-22（単位セル1クリックで編集。確定後にカレントが A3 へ移る軽微）、A-26、A-30
部分修正(4):
- S-09: 列選択から自動作図→フィットは動く。ダイアログをキャンセルしても一時グラフが残る、空シートから実行で空グラフ＋「利用可能な曲線がありません」、案内文に内部名 fitLinear が入る経路（ApplicationWindow_Analysis.cpp:501-560, 551, 899）
- S-11: 誤差列の既定がもう一方の曲線の Y 列 D になる（ErrDialog.cpp:331-362 isAcceptableFallback, 362 bestOtherCol）。Suite150 の assert（ole_test_suites_150.cpp:470-482）が idx!=2 のみ
- A-18: フォントサイズ欄は 68px で解消。シンボルサイズは実値9を「8」表示、シンボルサイズ・線幅は固定一覧で入力不可・最寄り値に丸め（OriginStyleToolbars.cpp:778-795, 859-876, 1857-1868）
- A-34: Shift の3つ選択→Delete→Undo は1回で戻る。Ctrl+クリックは置換のまま、矢印を先に選ぶと Shift で外れる、矩形選択なし（CanvasPicker.cpp:681-700, 1837, 1857, 1881, 1890）
未修正: A-38（保存行 `geometry 0 0 1021 702 maximized active` に最大化中の矩形、通常矩形が失われ、再読込で最大化されない。normalGeometry() は MDI 子では無効 ApplicationWindow.cpp:1748-1757、restoreWindowGeometry 1808-1819 は setStatus のみ、表示側 4677-4679 は showNormal）、S-12（対象外。エクスポートは格子のみ）
回帰: 0
A: FVB-01 = S-09 の残り（空シート・キャンセルでグラフが残る）
B: FVB-02 新規窓7枚目以降のカスケードが止まり (222,186) に完全に重なる（arrangeOriginProSubWindow ApplicationWindow.cpp:6328-6398）
B-C: FVB-03 積分結果追加後 OM が「曲線(1)」のまま、積分曲線の凡例ラベルが「2」
C: FVB-04 [Auto ✓] バッジが凡例に重なる・フィット注記がデータに重なる（B-59・B-73 と同根）
C: FVB-05 PE 右クリックのたびに *_PeMenuItem アクションが溜まる（ApplicationWindow_Menus.cpp:3118 showWindowPopupMenu で QMenu 未削除）
C参考: FVB-06 多項式フィットの Xmin/Xmax 初期値が軸範囲 0.7046〜10.295（C-59 と同根）
C: FVB-07 PE で隠し窓の見分けなし（B-66 既知）、再オープンで種類順に並び替わる
C: FVB-08 無選択時に書式ツールバーの書体が Yu Gothic UI 12（C-28 既知の再現）
