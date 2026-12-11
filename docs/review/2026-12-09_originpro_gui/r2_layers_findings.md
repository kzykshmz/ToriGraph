# R2 多層・マルチパネル（親が要約転記）
S: LY-01 レイヤ番号ボタンをクリックすると checked が外れる（mousePressEvent→activateGraph setChecked(true)→QPushButton がトグルで false）。レイヤー削除で removeLayer がチェック済みボタンを探すため削除されず buttonsList/graphsList ずれ→残ボタン押下でクラッシュ（INVALID_POINTER_READ QWidget::setFocus←MultiLayer::activateGraph+0xd5←LayerButton::mousePressEvent）MultiLayer.cpp:209-219,1180-1196,1444-1458。dmp ToriGraph 3.0.1-20261209T043714Z-pid41340.dmp 2セッション再現
S: LY-02 パネル系作図（縦2/横2/4/スタック）でグラフ窓が visible=false のまま表示されない（initMultilayerPlot ApplicationWindow_Plots.cpp:2207-2232 が arrangeOriginProSubWindow のみ呼び、ApplicationWindow.cpp:6332 で isHidden なら return）3回再現
S: LY-03 非アクティブレイヤの軸DC→アクティブレイヤの軸ダイアログが開く（MultiLayer.cpp:1606-1607, _Plots.cpp:3257-3268）誤対象編集。題にレイヤ番号無し
A: LY-04 番号ボタンでレイヤ切替してもオブジェクトマネージャ/ステータスバー未更新、操作対象と表示が食い違う（MultiLayer.cpp:1180-1196）
A: LY-05 「レイヤー追加」既定「初期推定」(Guess誤訳)でグラフ全体崩壊、Undo後も窓サイズ変化（_Plots.cpp:4612-4655, ja_dictionary.tsv:263）
A: LY-06 「上X・右Y連動レイヤーを追加」で右Y出ない、新レイヤ非アクティブ（_SettingsAndStyles.cpp:3867-3892, MultiLayer.h:225 linkY=false, MultiLayer_Layout.cpp:2363-2364）
A: LY-07 グラフメニューに 新規レイヤー(軸) 種類サブメニュー、グラフへ抽出/レイヤーへ抽出 無し（未実装）（_Menus.cpp:1233-1241）
A: LY-08 二重Yで右Y軸の線/目盛/数字が曲線色に連動しない（題のみ）（_Plots.cpp:472-660, _Menus.cpp:2610-2632）
A: LY-09 拡大インセットが右Y割当無視（誤解を招く図）、凡例を覆う（_SettingsAndStyles.cpp:3894）
B: LY-10 スタックレイヤーがX共有・隙間0でない、X範囲不揃い、9パネル無し、4パネルに3列で空枠（_Plots.cpp:3170）
B: LY-11 レイヤー配置ダイアログにレイヤ一覧/プレビュー/寸法リンク/%単位/追加タブ無し（LayerDialog.cpp）
B(要確認): LY-12 凡例再構築がアクティブレイヤのみ（_Plots.cpp:3859-3884）
B: LY-13 オブジェクトマネージャで曲線の別レイヤDnD不可、レイヤ表示チェック無し（GraphInspectorDock.cpp:1876-1897）
参考C: LY-14 二重Yで3列以上の振り分け規則（_Plots.cpp:492-500,553,625）
良: キャンバスクリックでのレイヤ切替同期、[右Y]印、曲線の追加/削除で軸選択、結合ダイアログ
