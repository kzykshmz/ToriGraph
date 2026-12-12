# ToriGraph × OriginPro 2021 GUI同等性レビュー 共通ブリーフ

## 目的
ToriGraph（D:\agy\ToriGraph、C++/Qt5、SciDAVis派生）の「OriginPro互換GUIモード」（UIスタイル `origin`）が、
OriginPro 2021（日本語版）と同等の GUI 操作感になっているかを判定する。観点は次のとおり。
- メニュー（項目の有無・並び・名称・ニーモニック・ショートカット・有効/無効の条件）
- ボタン・ツールバー（位置・アイコン・ツールチップ・クリック結果）
- ウィンドウ（ワークブック／グラフ／行列／ノート、MDI、ドック、ステータスバー）
- 使い勝手（OriginProユーザーが同じ手順で同じ結果に辿り着けるか）
- 視認性（文字・アイコンの大きさ、コントラスト、見切れ、重なり、日本語訳の自然さ）
- クリック感＝「どこをクリック（ダブルクリック・右クリック）したら、どのウィンドウ・ダイアログ・メニューが出るか」

**これはレビューのみ。ソースコード・設定・リポジトリを一切変更しない（git操作もしない）。**

## 実機の動かし方（torigraph-dev MCP。ToolSearchで `select:mcp__torigraph-dev__torigraph_launch,...` を読み込む）
1. `torigraph_launch(headless=false, width=1600, height=1000, language="ja")` → session_id を得る
   （TORIGRAPH_NO_OLE_REGISTER=1・隔離INIは自動。ビルドは D:\agy\ToriGraph\build\scidavis\ToriGraph.exe＝最新コミット c14595b3）
2. `torigraph_rpc(method="app.set_ui_style", params={"style":"origin"})` で OriginPro互換モードにする（必須）
3. `torigraph_gui_tree` / `torigraph_gui_click` / `torigraph_gui_key` / `torigraph_gui_screenshot` / `torigraph_gui_ui_lint` / `torigraph_gui_layout_lint` で操作・観察。
   RPC のメソッド一覧は `torigraph_rpc(method="rpc.list")` や `help` 系で確認できる（データ投入・グラフ作成に使ってよい）。
4. 終了時は必ず `torigraph_close(session_id)`。
- スクリーンショットは自分の出力フォルダに保存し、Readで画像を見て判断してよい（画像のReadは許可済み）。
- 他のレビュアーが同時に別セッションのToriGraphを動かしている。**実マウスを動かす windows-uia の uia_click / uia_drag / uia_type_keys は使わない**
  （フォーカスを奪い合うため）。ネイティブのファイルダイアログ等を見る必要があるときは uia_list_windows / uia_tree / uia_screenshot を pid 指定で使うだけにする。
- ユーザーが起動している PowerPoint・Origin・他アプリには触れない・終了させない。OriginProの実機（originlab MCP）も操作しない。
- モーダルダイアログを開いたら、観察後に Esc やキャンセルで必ず閉じる（開いたままだと以後の操作が止まる）。
- アプリが落ちたら、その操作手順を「要修正（クラッシュ）」として記録し、torigraph_launch で起動し直して続ける。

## OriginPro 2021 側の基準
- 基準は OriginPro 2021（9.8）日本語版の既定状態。あなた自身の知識で判断し、自信がない点は「確信度：低」と明記する。
  必要なら OriginLab 公式ヘルプ（https://www.originlab.com/doc/ 以下）を WebFetch / WebSearch で確認してよい（出典URLを添える）。
- 「Originと違うが ToriGraph の方が明らかに良く、Originユーザーが迷わない」ものは要修正にしない（参考として書くのは可）。
- 機能そのものが未実装で、GUIの入口だけ無い／入口はあるが何も起きない／別物が開く、は要修正。

## コードの参照（裏取り用）
- OriginPro互換モードの実装: libscidavis/src/OriginStyleMenus.cpp, OriginStyleToolbars.cpp, OriginStyleUiManager.cpp/.h,
  OriginStyleTheme.cpp, OriginStyleSideRail.cpp, ApplicationWindow*.cpp, GraphInspectorDock*.cpp, GraphMiniToolbar.cpp,
  future/table/TableView.cpp, TableDoubleHeaderView.cpp, i18n/ja_dictionary.tsv, I18nJapanese.cpp
- 大きいファイルは必要な箇所だけ Grep→Read する。Gemini への委譲はしない。

## 出力（厳守）
1. 指摘はあなた専用フォルダの `findings.md` に書く（フォルダはプロンプトで指定）。1指摘＝1ブロック:
```
### <ID>  <短い題>
- 区分: 要修正 / 要確認 / 参考
- 重大度案: S（Originユーザーが作業できない・誤結果・クラッシュ）/ A（頻用操作でOriginと違い迷う・手戻り）/ B（低頻度操作の差・見た目の差が目立つ）/ C（細部の文言・余白・アイコン）
- 場所: メニュー経路やウィジェット objectName、該当コード file:line（分かれば）
- 再現手順: 実機で何をクリックしたか
- ToriGraphの現状: 何が起きたか（証拠＝スクリーンショットのパス、gui_tree の抜粋）
- OriginPro 2021の挙動: どうなるのが正しいか（確信度：高/中/低、出典URLがあれば）
- 修正案: 何をどう変えればよいか（実装の見当がつけば file:line も）
```
2. **実機で確かめた指摘と、コードを読んだだけの推定を区別する**（「実機確認済み」「コード推定」と明記）。推測で水増ししない。
3. 最後の返答（親に返すテキスト）は 1,500字以内: 指摘件数（区分・重大度別）、S/Aの題の一覧、findings.md のパス、確認できなかった範囲。

## 追記（ラウンド2以降。R1の経験から）
- **サブエージェントはファイルを書けない（ハーネスが Write を拒否する）。findings は最後の返答テキストに全文で返す**（1,500字の上限は撤廃。ただし1指摘は簡潔に）。スクリーンショットは MCP ツールで出力フォルダに保存してよい（必ず絶対パス。相対パスだと build\scidavis\ 配下に出てしまう）。
- `torigraph_gui_click` でモーダルダイアログを開くと自動で reject() される。モーダルを開いたまま観察・撮影するには `torigraph_gui_replay` のイベント列と screenshot 引数を使う。右クリックメニューも `gui_replay` の `context_menu` イベントで開いて撮る。
- 旧式 QMessageBox を replay で閉じると「保存」扱いになりネイティブ保存ダイアログで RPC が固まることがある。その場合は自セッションの hwnd に WM_CLOSE を送るか torigraph_close。
- 他レビュアーの ToriGraph が同時に動くため、ショートカットが発火しない・画面写真に他窓が写り込むことがある。前面依存の挙動は `app.activate_window` してから試し、screen 撮影ではなく main/active/widget 撮影を使う。
- R1 の既知指摘は scratchpad\review\r1_*\findings.md（要約）にある。**ラウンド2以降は既知指摘と重複するものを報告しない**。既知指摘が「実機で再現しない／誤り」と分かった場合だけ「R1指摘への異議」として報告する。
- **`torigraph_gui_replay` の `menu_action` には `&` 付きの実テキストを渡す（例 `フィット(&F)`）。`&` を省くと一致せず、メニュー先頭項目（材料解析→引張・0.2%耐力 等）が誤ってクリックされる。** メニュー経由の結果は、開いたダイアログ名で正しい項目が押されたか確かめること。
- OS 上でメインウィンドウが非アクティブだと QMdiArea::activeSubWindow() が null になり、ボタンが無反応になることがある（試験環境由来）。無反応を報告する前に app.activate_window 後に再試験する。
- **ラウンド3以降の既知指摘は r1_*\findings.md・r2_*\findings.md・verify1\verdict.md の全部**。重複は報告しない。

## 追記（ラウンド4。2026-12-09 夕方）
- **対象ビルドが変わった。** HEAD は 2ea61ce2（Wave 1＝95381611：S級12件ほか・Suite 150、Wave 2＝2ea61ce2：P1用語統一・P2命名/CSV・P3既定プリセット設定・P4数式互換・P5ツールバー分離・Suite 151）。build\scidavis\ToriGraph.exe は 17:10 にビルド済みで Wave 2 を含む。**ビルドし直さない**（他セッションと共有のため）。
- **既知指摘の正本は修正仕様書** `D:\agy\ToriGraph\docs\ToriGraph_OriginPro互換GUI修正仕様書_2026-12-09.md`（S/A/B/C の ID 付き）と、同フォルダ `docs\review\2026-12-09_originpro_gui\*.md`（各ラウンドの要約）。新規指摘はこれらと重複させない。
- 修正済みとされた項目を検証するときは、判定を「修正確認／未修正／部分修正／修正で別の不具合（回帰）」のいずれかで書き、仕様書の ID（S-01 等）を必ず添える。修正の中身は `git show 95381611 2ea61ce2 -- <file>` で読んでよい。
- **クリップボードに書き込む操作（コピー、Ctrl+J、PowerPoint 用にコピー、OLE コピー）は使わない**（ユーザーのクリップボードを壊すため）。貼り付けも、自分でクリップボードを用意できないので行わない。
- `gui_click`／`gui_replay` がモーダルを自動で閉じると旧式 QMessageBox は 0（多くは「はい」＝削除・実行）を返す。削除確認やクローズ確認が出る操作（Ctrl+F4、レイヤ削除、列削除）は replay で Esc を明示的に送るか、結果を「試験ツール由来」と区別する。
- 画面全体のスクリーンショット（screen）はユーザーのデスクトップが写るので使わない。main/active/widget 撮影だけを使う。
