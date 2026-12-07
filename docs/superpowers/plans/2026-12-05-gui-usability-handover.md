# 最新状況（2026-12-05 追加検証後）

## 12月7日の更新（本節を最優先）

追加GUI改修は最新ビルド・全C++回帰・ASanまで通過。最終ログはux-final-build2.log、ux-final-full2.log（全8バケット成功、152.1秒）、ux-final-asan.log（Suite125成功）、ux-final-lint.log。詳細はdocs/ToriGraph_GUI検証結果_2026-12-07.md。残りは実マウス確認。ソースを変更していなければ全回帰を繰り返す必要はない。

新規修正：列未選択の先頭列変更防止、列設定の名称、3D保存入口、DataCurveの参照先へ戻る処理、画像形式と拡張子同期、F11見出し。Qtの実コンボ操作が通知前に未知suffixを置換するためImageExportDialogはcurrentIndexChangedで名前を退避しfilterSelectedで既知拡張子のみ置換。programmatic selectFilterも名前保持、Directoryでは古い退避名を使わない。Suite125に実コンボキー操作・日付名・Directoryモードの回帰を追加済み。

デスクトップ確認はCUAでランチャー.cmd指定が非対応、Explorerウィンドウの取得がunknown or expired node_repl continuationで失敗。起動成功・実マウス確認済みとは報告しない。output/ux-desktop-20261206/launch.cmdはOLE登録禁止・隔離INI付きの検証用。未起動。操作ツールの回復確認後にのみ再試行し、同じ失敗を延々と繰り返さない。

サブエージェントnavigation_reviewとux_testsは再開でき、追加レビューを完了した。下記のクレジット不足記録は古い。push・インストール・リリースは未実施。

追記：データ書出し画面も改修済み。ExportDialog.cppで詳細設定を折りたたみ、実行ボタンを「保存先を選ぶ…」に変更。ux-export-build.log / ux-export-lint.log / ux-export-tests.logで最新ビルド・lint・Suite125/88成功。詳細は2026-12-05-data-workflow-review.md。次はワークシート・解析・図出力の未監査経路から進める。

以下の旧記録より本節を優先する。

- ミニツールバーの低頻度操作の「その他」への集約は実装済み。メニューのキーボード実行、Undo、対象切替時の誤適用防止をSuite125で検証。
- 最新ビルド・lint成功。全C++並列回帰はux-tests-full-final2.logで全8バケット成功、終了コード0、111.8秒。Suite125のASanもux-asan.logで成功。
- 39/42は隔離INI指定時の更新ステージングも隔離して解決。44はdev.ps1で既存opengl32sw.dllの絶対パスをQT_OPENGL_DLLに設定して解決。60はOLE登録禁止時の登録存在要求を外し、書換え禁止の確認を維持。117はクリップボードを使うため直列グループに移動。OLE登録禁止は解除していない。
- 更新後画像はoutput/ux-review-20261205-more/。親がpreflight後に目視確認済み。
- CUA listWindowsでも検証用ウィンドウが見えず実マウス検証は未完了。
- 次は実マウス検証方法と、データ取込み・ワークシート・解析・出力の使いやすさをレビューして追加仕様を作る。書式編集改修だけで全体完了とせず5時間ごとの継続を維持。
- コード変更がなければ同じ全回帰を繰り返す必要はない。未コミット、push禁止、ユーザーのoutput/を保持。

---

## 以下は更新前の経過記録

# GUI改善 継続メモ（2026-12-05）

## 実装・検証済み

仕様書は docs/ToriGraph_GUI修正仕様書_2026-12-04.md。リボン、インスペクター、ミニツールバー、設定サブメニューを改修済み。未コミット。push禁止。

関連Suite 125/38/47/48/52/68/76/80/113/114/124は最新ビルドで一括実行して終了コード0。確定ログはux-tests-verified.log。途中失敗ログも残してあるため、最後の変更と対応する後続ログを確認すること。

Suite113の実ユーザープリセットへのアクセスは、MultiLayer::userStylePresetsFilePathでTORIGRAPH_SETTINGS_INI指定時の保存先を隔離して解決。Suite125に隔離確認を追加。通常起動は従来パスのまま。

ビルドはscripts/dev.ps1。lintはプロセスPATHに .tools/dev-env と .tools/dev-env/Scripts を追加して実行する。このPythonにensurepipとruffを導入済み。既定PATHにはpythonがない。

## 画面確認

output/ux-review-20261205/ に curve/axis/legend/page.png と mini-axis/mini-legend/mini-curve.png を保存。preflightでいずれもREAD-OK、親が目視済み。

ミニツールバーは操作を先頭へ移動したが、低頻度ボタンもまだ常時表示される。軸では反転・対向軸・基準線など、凡例では再構築などを「その他」へ集約する改善余地がある。既存のキーボード操作・モーダル破棄安全性・テストでの操作入口を維持して検討する。

@oai/skyのlist_windowsにはexecから起動したToriGraphが現れなかった。マウスでの通し検証は未完了。アプリのapp.grab_gui_diagnosticでレンダリングした画面を実マウス確認と呼ばない。

RPCのTCP自動トークン読込みはこの環境で認証失敗する。確認には専用の --rpc-pipe を使い、torigraph.connect('pipe://専用名')で接続する。必ずTORIGRAPH_NO_OLE_REGISTER=1を設定する。作成した検証プロセスだけを終了する。

## 残り

- 全C++並列回帰は106.1秒で終了し、4バケット失敗。Suite39（更新PS1生成）、42（[x64]パスの更新PS1）、44（3D UnicodeパスPDF出力）、60h（OLE起動登録の妥当性）で停止。未到達スイートがあるため全体通過とは扱わない。OLE登録禁止を解除して通してはならない。GUI変更によるものか既存/環境要因かは未確定。
- ミニツールバーの低頻度操作集約と実マウス検証。
- 最終状態のビルド・lint・関連回帰、必要に応じてASan。
- 完了時は仕様書と検証結果を更新し、自動実行torigraph-guiを停止する。現時点では未完了なので継続。

ユーザーが元から持つoutput/を削除しない。親以外のサブエージェントの追加レビューは一度クレジット不足で失敗したため、そのレビューが完了したとは扱わない。

最後のスマホ通知はInvoke-RestMethodの接続切断で失敗。送信成功とは報告しない。Geminiの旧画面抽出キャッシュは通常保存先への権限がなく、output/ux-review-cache/へ保存した。
