# R3 ワークシート高度機能（親が要約転記）
S: WSA-01 列数式 log() が自然対数（log(100)=4.605）。説明文は log_10（MuParserScripting.cpp:110 は muParser 組込みに委ねる）実機
S: WSA-02 max/min/sum(col(B)) が行ごとの値をそのまま返す（Origin: 列集計）（MuParserScripting.cpp:114-128）実機
S: WSA-03 cell() 引数順が (列,行)（Origin: Cell(row,col)）（MuParserScript.cpp:696-719）実機
A: WSA-04 F(x)= に A*2（短い名前を変数）→全行 nan、fx 緑のまま、エラー無し 実機
A: WSA-05 mean/total/stddev/diff/cumsum/normal/data()/{1:12}/int/round/nint/if/and/col(B)[i-1]/wcol/文字列$/** が通らない、エラー文が英語生メッセージ（future_Table.cpp:1697-1698 正規乱数無し）
A: WSA-06 列フィルタ・ワークシートクエリ無し（コード推定）
B: WSA-07 転置/スタック/アンスタック/列の分割/重複削除 無し
B: WSA-08 列の凍結無し
B: WSA-09 並べ替えダイアログ：基準列1つ、初期値先頭列、候補が短い名前のみ、「並べ替え」で閉じない（future_SortDialog.cpp:85-102 accept() が QDialog::accept 未呼出, future_Table.cpp:2695-2706）、右クリックに並べ替えサブメニュー無し
B(要確認): WSA-10 昇順ソートボタンが選択列のみ並べ替え XY 対応崩れ、警告なし（OriginStyleToolbars.cpp:1481-1511）
B: WSA-11 欠損値表記不統一（nan / 黒「-」/ 赤「-」、Origin は「--」）
B: WSA-12 「小数点以下桁数」が実は有効桁数（controltabs.ui:252-254, ja_dictionary.tsv:1715, TableView.cpp:1906-1910）
B: WSA-13 データ型に「テキスト&数値」「カテゴリ」無し、工学表記/桁区切り無し（TableView.cpp:1440-1444）
B(要確認): WSA-14 空列に日付入力→テキスト列になる
C: WSA-15 メニュー「検索・置換 Ctrl+F」だが Ctrl+F は検索のみ、置換 Ctrl+H、検索範囲指定無し（Table.cpp:4715-4716）
C(要確認): WSA-16 日時型変換で 1970 起点、列幅切れ
参考: 1万行操作は体感問題なし。マスクは Origin 同等（統計・フィットから除外、×印）
