# R2 書式ダイアログ深掘り（親が要約転記）
A: FMT-01 Origin エスケープ \g() が効かない、テキストプロパティでは \+() \-() も効かない、入口で解釈が違う（CanvasInlineTextEditor.cpp:108-152 normalizeOriginRichText は i/b/-/+ のみ、TextDialog 無変換、ImportOPJU.cpp:682-701）。\u \f: \c も無し
B: FMT-02 再編集で生HTML（<sup>2</sup>）が編集欄に出る、軸タイトルも HTML 保存
B: FMT-03 作図の詳細でキャンセルした変更が Ctrl+Y で復活（PlotDialog.cpp:2920-2955 revertToBaseline「stay as Redo」, 4378-4388）
B: FMT-04 書式ツールバーのシンボルサイズ欄が固定一覧・編集不可、実値9を「8」と表示（OriginStyleToolbars.cpp:864-882,1822-1835、線幅1797-1808も）
B: FMT-05 シンボル形状一覧がツールバー(8種文字のみ)とダイアログ(15種)で食い違い、訳不統一（円 (●)/長方形）、「長方形」アイコン崩れ（SymbolBox.cpp:66-140, ja_dictionary.tsv:1965,3880）
B: FMT-06 色選択UIが2種（ダイアログ24色格子 / ツールバー16進名の縦リスト）、「自動」「点ごと(インデックス/カラーマップ)」無し（ColorHistory.cpp:127-215, OriginStyleToolbars.cpp:1166-1200）
B(要確認): FMT-07 シンボル内部の種類選択無し、エッジ太さpt、「不透明度」表記（Originは透明度）
B: FMT-08 接続方法/線種が少ない（B-スプライン、ベジエ、中央ステップ、セグメント無し、線種6種）
B: FMT-09 テキストのプロパティが1枚（記号/枠/プログラミングコントロール タブ無し）、背景なしが「黒100%」表示、右クリック項目不足（_Menus.cpp:3008-3020, TextDialog.cpp:381-387, _Plots.cpp:4113-4150）
B: FMT-10 軸の種類が線形/Log10のみ（Ln, Log2, 逆数, 確率, Probit, Logit 無し）、再スケール指定無し（AxesDialog.cpp:650-660）
C: FMT-11 目盛ラベル書式4種のみ（桁区切り/Engineering無し）、左軸の角度欄無効（AxesDialog.cpp:1827-1830）
C: FMT-12 文字サイズ変更後も選択枠が元サイズ
参考C: FMT-13 ギリシャ文字ボタンが末尾追加のみ（OriginStyleToolbars.cpp:2104-2144）
C: FMT-14 レイヤ選択中の線幅変更で4軸+枠一括、0.5刻みが整数pxに丸め
B: FMT-15 (開発RPC) 処理中要求の接続切断でクラッシュ（QObject::qt_static_metacall null ← QIODevice::channelReadyRead）dmp 20261209T043124Z-pid63092
良: 作図の詳細の即時プレビュー/1変更1Undo、ツリー切替で編集保持、書式ツールバーの対象別反映、目盛ラベルDCで該当軸選択
