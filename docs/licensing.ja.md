# ライセンスと商標

[English](licensing.md) | **日本語**

ToriGraph を使う・配る・改変するときの条件をまとめています。正式な条件は、リンク先のライセンス本文です。

[← ドキュメント一覧](README.ja.md)

## どのライセンスが適用されるか

| 対象 | ライセンス | 本文 |
|---|---|---|
| ソースコード（本体、Python SDK） | GNU General Public License 第 2 版またはそれ以降（`GPL-2.0-or-later`） | [LICENSE](../LICENSE) |
| 配布している実行ファイル（インストーラー、ポータブル ZIP） | GNU General Public License 第 3 版またはそれ以降（`GPL-3.0-or-later`） | [LICENSE-GPL-3.0.txt](../LICENSE-GPL-3.0.txt) |
| 同梱・利用しているライブラリ | それぞれのライセンス | [THIRD_PARTY_LICENSES.md](../THIRD_PARTY_LICENSES.md) |

実行ファイルが第 3 版になるのは、GSL、Qt 5、liborigin など、GPL-3.0 以降または LGPL-3.0 のライブラリと結合しているためです。

## 著作権

ToriGraph は SciDAVis を元にした派生ソフトウェアです。SciDAVis は QtiPlot 0.9-rc2 から分かれたものです。

- Copyright (C) 2026 Kazuyuki Shimizu / ToriGraph Project（ToriGraph での変更と追加）
- Copyright (C) SciDAVis & QtiPlot Contributors（元のコード）

元の開発者の一覧は [クレジット](credits.md) にあります。

## 論文などで引用するとき

引用用の論文や DOI は、今のところ案内していません。名前、使った版、アドレスを書いてください。例：

> ToriGraph, version 1.1.0, Kazuyuki Shimizu / ToriGraph Project (2026). https://github.com/kzykshmz/ToriGraph

版は **ヘルプ → ToriGraph について** か、`ToriGraph.exe --version` で確かめられます。

## 無保証

ToriGraph はフリーソフトウェアです。Free Software Foundation が発行した GNU General Public License の第 2 版、またはそれ以降の版の条件のもとで、再配布や改変ができます。

役に立つことを願って配布していますが、**いかなる保証もありません**。商品性や特定目的への適合性についての、黙示の保証もありません。詳しくは GNU General Public License をご覧ください。

## 商標

- Origin と OriginPro は、OriginLab Corporation の登録商標です。
- Microsoft、Windows、PowerPoint は、Microsoft Corporation の商標または登録商標です。
- ISIJ International は、一般社団法人日本鉄鋼協会の刊行物です。

ToriGraph は独立したオープンソースプロジェクトです。これらの企業・団体とは関係がなく、承認や後援も受けていません。
