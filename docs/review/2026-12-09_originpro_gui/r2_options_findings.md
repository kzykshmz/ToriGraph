# R2 オプション・ヘルプ・初回（親が要約転記）
B: OPT-01 オプションダイアログ構成が Origin（数値形式/テキストフォント/グラフ/ページ/軸/その他/ファイルの場所/開く閉じる/Excel/システムパス）と別物。ページ（コピー比率・解像度）・ファイルの場所・開く/閉じる 相当なし（ConfigDialog.cpp:117-137,895-918）
B: OPT-02 オプションのシンボルサイズ表示が実値の半分(4 vs 9)、線幅整数のみ単位なし（ConfigDialog.cpp:836-849,1282; PlotDialog.cpp:1228）
B: OPT-03 実行中の言語切替で Origin ツールバーのツールチップ未翻訳（101中72英語残り）、列ツールバーのアイコンが歯車に化ける（OriginStyleToolbars.cpp:1318 retranslateOriginToolbars 不完全、_SettingsAndStyles.cpp:3419）
C: OPT-04 --lang=en で最初の窓名「ワークシート1」、ヘルプ「開発者向け」日本語、「Quit」（ApplicationWindow.cpp:3902付近）
B(要確認): OPT-05 --ui-style / persist=false でも終了時に UiStyle 保存（_SettingsAndStyles.cpp:2887-2888, ConfigDialog.cpp:1416）
C: OPT-06 起動経路（環境変数/引数/実行中切替/再起動）で初期窓サイズ・書式ツールバー初期値・空シート案内が不揃い
B: OPT-07 テーマオーガナイザ相当がダイアログテーマのみ、グラフテーマ無し（RecalcEngine.h:161）
参考C: OPT-08 システム変数無し（不要）
B: OPT-09 F1 文脈ヘルプ無し（常に manual/index.html、ApplicationWindow.cpp:3717）、モーダル中 F1 無効、ダイアログの「?」ボタンが中身なし（AA_DisableWindowContextHelpButton 未設定）
C: OPT-10 ヘルプメニュー：プログラミング/ビデオ/ラーニングセンター無し、「開発者向け」「OLE登録修復」がトップ（_Menus.cpp:1562-1590）
C: OPT-11 メニュー「オプション」→題「環境設定」、ConfigDialog に objectName 無し（ConfigDialog.cpp:897）
C: OPT-12 数値書式タブのチェック欄が文言から離れる、プレビュー枠切れ
C: OPT-13 空シート案内が列セルに重なる（Originは無し）
C(要確認): OPT-14 「誤差を sqrt(Chi^2/doF) でスケーリング」既定・意味（_SettingsAndStyles.cpp:2792, Fit.cpp:1385）
参考C: OPT-15 初回起動にラーニングセンター相当なし
良: 設定即保存・反映、キーボードショートカットダイアログ（検索・変更・HTML出力）
