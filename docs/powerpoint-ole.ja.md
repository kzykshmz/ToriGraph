# PowerPoint 連携ガイド

[English](powerpoint-ole.md) | **日本語**

グラフを PowerPoint に貼り、後からダブルクリックで直すための説明です。スライドや報告資料を作る方に向けています。

[← ドキュメント一覧](README.ja.md) · [設定早見表](cheatsheet.ja.md#7-powerpoint) · [困ったときは](troubleshooting.ja.md#powerpoint)

- [1. どの方法を使うか](#1-どの方法を使うか)
- [2. 開いているスライドに貼る](#2-開いているスライドに貼る)
- [3. メニューから pptx を作る](#3-メニューから-pptx-を作る)
- [4. Python から pptx を作る](#4-python-から-pptx-を作る)
- [5. 貼った後に直す](#5-貼った後に直す)
- [6. ダブルクリックで開かないとき](#6-ダブルクリックで開かないとき)
- [7. 制限](#7-制限)

## 1. どの方法を使うか

| 方法 | 向いている場面 |
|---|---|
| `Ctrl+J` → `Ctrl+V` | 開いているスライドに 1 枚ずつ貼る |
| **ファイル → PowerPoint へ送る...** | 複数のグラフをまとめてスライドにする |
| Python の `to_pptx()` | 同じ資料を何度も作り直す、決まった位置に置く |

どの方法でも、貼ったものは画像ではなく編集できるグラフです。後の 2 つは PowerPoint を起動しません。

**スライド用の文字の大きさ**は、プリセット `lab_slide_83mm` で揃えるのが簡単です。83.3 mm 角のグラフが 140 % で貼られ、11.7 cm 角・文字 18 pt になります。

## 2. 開いているスライドに貼る

1. グラフをクリックして選びます。
2. `Ctrl+J` を押します（メニューでは **編集 → PowerPoint 用にコピー (編集可)**）。
3. PowerPoint のスライドで `Ctrl+V` を押します。

リボンの画面では `Ctrl+Shift+O` です。画像として貼りたいときは `Ctrl+Alt+O` でコピーします。

`Ctrl+V` で貼ると、グラフの元の大きさで入ります。`lab_slide_83mm` のグラフは、貼った後に PowerPoint で 140 % に拡大してください。

## 3. メニューから pptx を作る

1. **ファイル → PowerPoint へ送る...** を開きます。
2. 送るグラフを選びます（現在のグラフ、すべて、選んだもの）。
3. 1 枚に並べる数（1、2、3、4、6）、スライドの大きさ、倍率を決めます。
4. 保存先を選びます。既存のファイルを選ぶと、最後に追加するか置き換えるかを選べます。

`lab_slide_83mm` のグラフは、倍率が自動で 140 % になります。ただし 16:9 のスライド 1 枚に 3 図以上並べると枠に入らないため、3 図で約 118 %、4・6 図で約 95 % に縮みます（文字も 18 pt より小さくなります）。既存のファイルに追加するときは、そのファイルのスライドの大きさを使います。

## 4. Python から pptx を作る

`pip install python-pptx` が必要です。

```python
import torigraph as tg

with tg.launch() as app:
    t = app.create_table({"x": [0, 1, 2, 3], "a": [0, 1, 4, 9], "b": [0, 1, 8, 27]})
    g1 = app.plot_xy(t, "x", ["a"], xlabel="Time (h)", ylabel="Depth (mm)")
    g2 = app.plot_xy(t, "x", ["b"], xlabel="Time (h)", ylabel="Volume (mL)")

    # 1 枚に 2 つ並べる
    app.to_pptx("report.pptx", [g1, g2], per_slide=2,
                preset="lab_slide_83mm", overwrite=True)

    # グラフを直して、同じ位置のまま差し替える
    g1.set_curve_style(0, color="#D55E00")
    app.to_pptx("report.pptx", [g1, g2], deck="report.pptx",
                replace=True, overwrite=True)

    # 位置と幅を cm で決める（左、上、幅）
    g1.to_pptx("single.pptx", box=(2.5, 3.0, 14.0), overwrite=True)
```

- `replace=True` は、前に同じ名前のグラフを置いた場所を探して差し替えます。PowerPoint で動かした位置や大きさ、重なり順はそのままです。同じグラフが何か所にもあるときは、`graphs` に書いた回数だけ、スライドの順に差し替えます。残った分は警告で知らせます。
- 雛形の図を置き換えるときは、スライド番号と図形の名前で指定します。例：`replace=[(2, "Picture 3")]`
- ほかの引数は [設定早見表](cheatsheet.ja.md#7-powerpoint) にあります。

## 5. 貼った後に直す

1. PowerPoint でグラフをダブルクリックします。ToriGraph が開きます。
2. 曲線、軸、表の数値などを直します。
3. ウィンドウを閉じると、スライドのグラフが新しくなります。位置と大きさは変わりません。

**資料を人に渡すときの注意**：貼ったグラフには、描くのに使った表のデータが入っています。データを渡したくないときは、画像としてコピーして貼ってください。
**編集 → PowerPoint 用コピーにプロジェクト全体を埋め込む** を有効にすると、ほかの表やグラフも一緒に入ります（既定では無効です）。

## 6. ダブルクリックで開かないとき

1. ToriGraph で **ヘルプ → PowerPoint 連携を修復(OLE 登録)...** を実行します。
2. PowerPoint を閉じて開き直し、もう一度ダブルクリックします。

ポータブル版は、解凍した後と、フォルダを移動した後に、この操作が必要です。編集するには、その PC に ToriGraph が入っている必要があります。入っていない PC でも、表示と印刷はできます。

登録の状態は、ToriGraph のフォルダで次のように確かめられます。

```powershell
# 状態を見る
powershell -ExecutionPolicy Bypass -File scripts/register-ole.ps1 -Mode Inspect
# 登録する / 登録を消す
powershell -ExecutionPolicy Bypass -File scripts/register-ole.ps1 -Mode Install
powershell -ExecutionPolicy Bypass -File scripts/register-ole.ps1 -Mode Uninstall
```

古い版を全ユーザー用に入れていた場合は、その登録が残っていることがあります。Windows の「設定 → アプリ」から古い版を削除してください。

## 7. 制限

| 条件 | どうなるか | 対処 |
|---|---|---|
| 雛形が「Strict Open XML プレゼンテーション」形式 | エラーになる | PowerPoint で通常の `.pptx` として保存し直す |
| 埋め込むデータが大きい（128 MB 以上） | グラフと使った表だけに減らす。それでも大きければ画像で貼り、警告を出す | 使わない列や行を減らす |

仕組みを詳しく知りたい方は [Architecture](architecture.md) をご覧ください（英語）。
