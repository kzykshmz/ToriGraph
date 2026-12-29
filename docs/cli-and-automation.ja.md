# CLI・自動化リファレンス

[English](cli-and-automation.md) | **日本語**

ToriGraph をコマンドラインから起動する方法と、外部プログラムからの接続の仕組みをまとめています。バッチ処理を組む方、Python 以外から接続する方に向けています。Python から使うだけなら [Python SDK](../python/README.md) で足ります。

[← ドキュメント一覧](README.ja.md) · [Python SDK](../python/README.md) · [Python API 一覧](../python/API.ja.md) · [設定早見表](cheatsheet.ja.md)

- [1. よく使う形](#1-よく使う形)
- [2. 起動オプション](#2-起動オプション)
- [3. 終了コード](#3-終了コード)
- [4. 環境変数](#4-環境変数)
- [5. 接続のしかた](#5-接続のしかた)

## 1. よく使う形

```powershell
# Python スクリプトを、画面を出さずに実行する
ToriGraph.exe --headless --run-python batch.py D:\measured\data.csv

# 英語の画面で、ファイルを開いて起動する
ToriGraph.exe --lang=en experiment.sciprj

# 画面を出さずに起動しておき、接続先をファイルに書く
ToriGraph.exe --headless --rpc-port-file endpoint.txt
```

`--run-python` で動くスクリプトの中では、`tg.connect()` だけでつながります。

```text
import torigraph as tg
app = tg.connect()
```

スクリプトは、コマンドを入力したフォルダーではなく、**スクリプトのあるフォルダー**で動きます。`data.csv` や `fig.png` のような相対パスは、スクリプトと同じ場所のファイルを指します。ほかのフォルダーのファイルは、フルパスで指定してください。

## 2. 起動オプション

`ToriGraph.exe [オプション] [ファイル]`

| オプション | 働き |
|---|---|
| `-l=XX`、`--lang=XX` | 画面の言語（`ja`、`en`） |
| `--ui-style <名前>` | 画面の種類。`gui_1_0_0`（既定）、`torigraph`（リボン）。`--ui-style=<名前>` でもよい |
| `--headless` | 画面を出さずに起動し、接続を受け付ける。設定は保存しない |
| `--run-python <スクリプト> [引数]` | Python スクリプトを実行する。スクリプト名より後ろは、スクリプトの引数になる（下の注を参照） |
| `--rpc-pipe <名前>` | 名前付きパイプで接続を受け付ける |
| `--rpc-port <番号>` | TCP（`127.0.0.1` のみ）で接続を受け付ける。0 は空いている番号を使う |
| `--rpc-port-file <パス>` | 接続先（`pipe://...` または `tcp://...`）をファイルに書く。これだけを付けると TCP で受け付ける |
| `-x`、`--execute` | 続けて指定したファイルをスクリプトとして実行する。`.py` は `--run-python` と同じ、それ以外は muParser スクリプトとして扱う |
| `-m`、`--manual` | かんたんガイドを開く |
| `-v`、`--version` | 版を表示して終わる |
| `-h`、`--help` | 使い方を表示して終わる |
| `-a`、`--about` | 版と著作権の画面を表示して終わる |
| `--` | ここでオプションの読み取りを終える |

- `--headless` と `--rpc-*` は、スクリプト名より後ろに書いても ToriGraph のオプションとして扱われます。同じ名前の引数をスクリプトに渡すときは、`--` の後ろに書きます。
- `--headless` や `--run-python` だけを付けたときは、名前付きパイプを使います。
- `--headless -x` で実行した muParser スクリプトが失敗すると、ToriGraph は終了コード `1` で終わります。成功したときは、終了せずに接続を受け付けます。

開けるファイルは、`.sciprj`、`.sciprj.gz`、`.qti`、`.opju`、`.opj`、`.xlsx`、`.xlsm`、`.py`、テキストのデータです。
`-Embedding` は、PowerPoint や Word が内部で使うものです。

## 3. 終了コード

| コード | 意味 |
|---|---|
| `0` | 正常に終わった |
| `2` | オプションの値がない・正しくない、または接続の受け付けを始められなかった（ポートやパイプの名前が使用中のときなど）。`--headless` では、知らないオプションがあるときと、指定したファイルを開けないときも含む。理由は標準エラー出力に書き、スクリプトは実行しない |
| そのほか | `--headless --run-python` では、スクリプトの終了コードをそのまま返す（起動できない、異常終了のときは `1`） |

## 4. 環境変数

ふだん使うものは [設定早見表](cheatsheet.ja.md#10-環境変数) にあります。ここでは、自動化で使うものを挙げます。

| 変数 | 意味 |
|---|---|
| `TORIGRAPH_RPC_ENDPOINT` | `tg.connect()` の接続先。`--run-python` では自動で入る |
| `TORIGRAPH_RPC_TOKEN` | TCP で接続するときの認証トークン。`--run-python` では自動で入る |
| `TORIGRAPH_EXE` | `tg.launch()` と `tg.connect_or_launch()` で起動する実行ファイル |
| `TORIGRAPH_PYTHON_EXECUTABLE` | `--run-python` とコンソールで使う Python |
| `TORIGRAPH_SETTINGS_INI` | 設定をこのファイルに分ける。ふだんの設定に影響を与えずに試せる |

## 5. 接続のしかた

ふつうに起動した ToriGraph は、外からの接続を受け付けません。受け付けるのは、`--headless`、`--rpc-*`、`--run-python` を付けたときと、アプリ内の Python コンソールを開いたときだけです。

| | 名前付きパイプ（既定） | TCP |
|---|---|---|
| 接続先の形 | `pipe://<名前>` | `tcp://127.0.0.1:<番号>` |
| つなげる人 | 同じ Windows ユーザーだけ | 同じ PC で、トークンを知っているプログラムだけ |
| 認証 | 不要 | 最初に `rpc.auth` を送る |

**TCP のトークン**は、次の順に探します。

1. `tg.connect(..., token="...")`
2. 接続先の後ろの `?token=...`
3. 環境変数 `TORIGRAPH_RPC_TOKEN`
4. ToriGraph が書いたファイル `%LOCALAPPDATA%\ToriGraph\rpc\tcp_<番号>.token`

**Python 以外からつなぐとき**は、JSON-RPC 2.0 のメッセージを 1 行に 1 つ、UTF-8 で送ります。送るメッセージは 1 つ 64 MiB までです。返ってくるメッセージは、これより大きいことがあります。

```json
{"jsonrpc":"2.0","id":0,"method":"rpc.auth","params":{"token":"..."}}
{"jsonrpc":"2.0","id":1,"method":"app.describe_api","params":{"method":"plot.xy"}}
```

使えるメソッドは `app.supported_methods`、引数は `app.describe_api` で調べられます（`aliases` は引数の別名です）。名前の一覧は [Python API 一覧](../python/API.ja.md) にもあります。

**結果では、次の項目を見てください。**

| 項目 | 意味 |
|---|---|
| `ok` | 結果が得られなかったときは `false`。理由は `error`、または `message`、`notice`、`convergence_message` などに入ります |
| `param_warnings` | ToriGraph の知らない引数。無視して実行しました |

値が正しくないときは、結果ではなく JSON-RPC のエラーが返ります。「元に戻す」は、リクエスト 1 つが 1 回分です（`app.batch` では 1 コマンドごと）。
