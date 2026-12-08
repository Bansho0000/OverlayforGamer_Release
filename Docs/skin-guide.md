# Overlay for Gamer スキン作成ガイド

このドキュメントは、**Overlay for Gamer** のスキン（入力表示用・入力履歴用）を作成・量産するための実践リファレンス兼手順書です。
人間が読むことはもちろん、AI（Antigravity / Claude）に新しいデザインや色違いテーマを量産させる際の仕様書としてもそのまま使えます。

---

## 目次

1. [フォルダ構成と配置場所](#1-フォルダ構成と配置場所)
2. [入力表示用 `layout.json` の書き方](#2-入力表示用-layoutjson-の書き方)
3. [入力履歴用 `layout.json` の書き方](#3-入力履歴用-layoutjson-の書き方)
4. [テーマ（`themes/*.json`）と `{{変数}}` の仕組み](#4-テーマthemesjsonと-変数-の仕組み)
5. [使える入力名・アクションキー一覧](#5-使える入力名アクションキー一覧)
6. [SVG のルール（nanosvg の制約とデザインのコツ）](#6-svg-のルールnanosvg-の制約とデザインのコツ)
7. [新しいスキンを作る手順](#7-新しいスキンを作る手順)
8. [色違いテーマの作り方](#8-色違いテーマの作り方)
9. [読み込みチェック（テスト）の実行方法](#9-読み込みチェックテストの実行方法)
10. [有料スキン（BOOTH 等）に入れてよいもの・いけないもの](#10-有料スキンbooth-等に入れてよいものいけないもの)

---

## 1. フォルダ構成と配置場所

### 1.1 スキンが読み込まれる 2 つの場所

プラグインは以下の 2 か所を探索し、`layout.json` が入っているフォルダをスキンとして一覧に表示します。

| 場所 | 用途 | パス |
|---|---|---|
| 同梱スキン | プラグインに最初から入っている無料スキン | `（プラグインフォルダ）/data/skins/`<br>配布時：`C:\ProgramData\obs-studio\plugins\overlay-for-gamer\data\skins\`<br>開発時：`data/skins/` |
| ユーザー側スキン | 購入スキン・自作スキンを置く場所 | `%APPDATA%\obs-studio\plugin_config\overlay-for-gamer\skins\`<br>（OBS プロパティの「スキンフォルダを開く」ボタンで開けます。フォルダがなければ自動作成されます） |

- **優先順位**：同じ `id` のスキンが両方にある場合は、**ユーザー側が優先**されます（同梱スキンを上書きカスタマイズできます）。
- **開発中の作業場所**：リポジトリ内で試作・検証するときは、配布物である `data/skins/` は汚さず、`dev/skins/`（またはユーザー側スキンフォルダ）に作成してください。

### 1.2 スキン 1 つのフォルダ構成

```text
xbox-basic/
  layout.json        … スキンの配置と設定（必須）
  themes/            … カラーテーマ置き場（推奨。最低 default.json を用意）
    default.json     … 標準カラー
    light.json       … 色違いテーマ
    neon.json        … 追加する色違いテーマ
  parts/             … SVG または PNG のパーツ画像
    body.svg
    face.svg
    face_on.svg
    ...
  fonts/             … 任意。再配布可能なフォント（.ttf / .otf / .ttc、30MB まで）のみ配置
    MPLUS1-Bold.ttf
  LICENSE.txt        … スキンのライセンス（同梱スキンは GPL、有料スキンは独自の利用規約）
```

> **重要**：フォルダ名と `layout.json` の `"id"` は **必ず一致** させてください（例：フォルダ名 `xbox-neon-sample` なら `"id": "xbox-neon-sample"`）。

### 1.3 読み込みの制限（OBS を守るための上限）

壊れたスキンや極端な値で OBS が落ちないように、次の上限があります。上限を超えるとスキンは読み込まれず、プロパティの一番上にエラーが表示されます。

| 対象 | 上限 |
|---|---|
| `width` / `height`（入力表示） | 1〜4096 px |
| 部品の `x` / `y` / `travel` | -4096〜4096 px |
| 部品の `w` / `h` | 0〜4096 px |
| 入力履歴の `row.height` / `row.maxWidth` / `arrow.size` / `badge.width` / `badge.height` | 1〜4096 px |
| 入力履歴の `row.gap` / `row.padding` / `badge.gap` | 4096 px まで（マイナスは 0 扱い） |
| `label.size` / `badge.textSize` | 512 まで |
| ラベルの文字数（`label.text`、`labelText` の各値） | 64 文字まで |
| `flashMs` | 0〜60000（範囲外は自動で丸めます） |
| フォントファイル | 拡張子 `.ttf` / `.otf` / `.ttc` のみ、30MB まで（条件に合わないときは Windows 標準フォントを使います） |
| SVG ファイル | 1 ファイル 1MB まで |
| `elements` | 1 つ以上必須（空や書き忘れはエラー） |
| ファイルの場所（`src` / `normal` / `pressed` / `fill` / `font` / `row.background` / `arrow.src` / `badge.src`） | スキンフォルダの中だけ。`C:\...` のような絶対パスや、`../` でフォルダの外に出るパスはエラー（`font` の場合は Windows 標準フォントを使います） |

> **フォントについての注意**：文字の描画に使っているライブラリ（stb_truetype）は、壊れたフォントファイルを完全には見分けられません。壊れたフォントを入れると OBS が落ちる可能性があるため、`fonts/` には **OFL などで配布されている正規のフォントファイルを、配布元から入手したそのままの形で** 入れてください。自分で編集・変換したフォントや、出どころの分からないフォントは入れないでください。

---

## 2. 入力表示用 `layout.json` の書き方

OBS のソース **「Overlay for Gamer（入力表示）」**（`ofg_input_overlay`）で使うスキンです。
`type` が `"keyboard"` または `"gamepad"` のスキンが一覧に表示されます（マウスは `"keyboard"` に含めます）。

### 2.1 トップレベル項目

| 項目 | 型 | 必須 | 説明 |
|---|---|---|---|
| `id` | 文字列 | 必須 | スキンの識別子。英数字・ハイフン推奨。フォルダ名と一致させる（省略時はフォルダ名が使われるが、明記すること） |
| `name` | 文字列 | 必須 | OBS の「スキン」一覧に表示される名前 |
| `type` | 文字列 | 必須 | `"keyboard"` または `"gamepad"` |
| `width` | 整数 | 必須 | 大きさ 100% のときのソースの幅（px、1 以上） |
| `height` | 整数 | 必須 | 大きさ 100% のときのソースの高さ（px、1 以上） |
| `font` | 文字列 | 任意 | ラベル文字に使うフォントの相対パス（例：`"fonts/MPLUS1-Bold.ttf"`。`.ttf` / `.otf` / `.ttc`、30MB まで）。省略時・見つからない場合・条件に合わない場合は、Windows 標準フォントを `YuGothM.ttc` → `YuGothR.ttc` → `YuGothB.ttc` → `meiryo.ttc` → `segoeui.ttf` の順で自動使用します |
| `elements` | 配列 | 必須 | 描画する部品のリスト。**書いた順番に描画**されます（後ろに書いた要素ほど手前に重なります） |

### 2.2 `elements` で使える部品（`kind`）

すべての要素に共通で `kind`、`x`、`y`、`w`、`h`（px、左上原点）を指定します。
画像パス（`src` / `normal` / `pressed` / `fill`）はスキンフォルダからの相対パスで、`.svg` または `.png` が使えます。

#### ① `kind: "image"`（装飾・背景）

入力に反応しない固定画像です。コントローラー本体や背景ボードに使います。

| 項目 | 型 | 必須 | 説明 |
|---|---|---|---|
| `kind` | 文字列 | 必須 | `"image"` |
| `x`, `y`, `w`, `h` | 整数 | 必須 | 位置とサイズ（px） |
| `src` | 文字列 | 必須 | 画像ファイルの相対パス（`.svg` / `.png`） |

#### ② `kind: "button"`（ボタン・キー・マウスクリック・ホイール）

指定した `input` が押されている間だけ `normal` から `pressed` に切り替わります。`label` を指定すると中央に文字を描画します。

| 項目 | 型 | 必須 | 説明 |
|---|---|---|---|
| `kind` | 文字列 | 必須 | `"button"` |
| `input` | 文字列 | 必須 | 反応させる入力名（例：`"key.W"`, `"mouse.left"`, `"pad.south"`） |
| `x`, `y`, `w`, `h` | 整数 | 必須 | 位置とサイズ（px） |
| `normal` | 文字列 | 必須 | 通常時の画像パス |
| `pressed` | 文字列 | 必須 | 押下時の画像パス |
| `label` | オブジェクト | 任意 | ボタン中央に描く文字設定（後述） |
| `flashMs` | 整数 | 任意 | ホイール入力（`mouse.wheel_up` / `mouse.wheel_down`）を「押された扱い」にする時間（ミリ秒）。既定値：`120` |

#### ③ `kind: "stick"`（アナログスティック）

スティックの傾き（X・Y：-1.0〜1.0）に応じて、画像を最大 `travel` px 動かします。OBS プロパティの「スティックの遊び」（デッドゾーン）より小さい傾きは 0 として扱われます。

| 項目 | 型 | 必須 | 説明 |
|---|---|---|---|
| `kind` | 文字列 | 必須 | `"stick"` |
| `input` | 文字列 | 必須 | `"pad.left_stick"` または `"pad.right_stick"` |
| `x`, `y`, `w`, `h` | 整数 | 必須 | 中心位置（傾き 0 のとき）の矩形（px） |
| `travel` | 整数 | 必須 | 最大移動量（px、1 以上） |
| `normal` | 文字列 | 必須 | 通常時の画像パス |
| `pressed` | 文字列 | 必須 | 押し込み時の画像パス |
| `pressInput` | 文字列 | 任意 | 押し込み判定に使う入力名（通常は `"pad.l3"` または `"pad.r3"`）。押されている間は `pressed` 画像に切り替わります |
| `label` | オブジェクト | 任意 | スティック中央に描く文字設定 |

#### ④ `kind: "trigger"`（アナログトリガー）

`normal` 画像を描画し、その上に `fill` 画像を押し込み量（0.0〜1.0）の割合だけ部分描画（ゲージ表示）します。

| 項目 | 型 | 必須 | 説明 |
|---|---|---|---|
| `kind` | 文字列 | 必須 | `"trigger"` |
| `input` | 文字列 | 必須 | `"pad.lt"` または `"pad.rt"` |
| `x`, `y`, `w`, `h` | 整数 | 必須 | 位置とサイズ（px） |
| `normal` | 文字列 | 必須 | 背景（未押下時）の画像パス |
| `fill` | 文字列 | 必須 | 押し込み量に応じて伸びるゲージ画像パス |
| `direction` | 文字列 | 任意 | ゲージが伸びる向き：`"up"`（下→上、既定）／`"down"`（上→下）／`"left"`（右→左）／`"right"`（左→右） |
| `label` | オブジェクト | 任意 | 中央に描く文字設定（トリガー値が 0.5 を超えると `pressedColor` に切り替わります） |

#### `label` オブジェクト（`button` / `stick` / `trigger` 共通）

| 項目 | 型 | 必須 | 説明 |
|---|---|---|---|
| `text` | 文字列 | 必須 | 表示する文字（UTF-8。日本語も可） |
| `size` | 整数 | 任意 | 文字サイズ（px、既定：`16`）。ソースの「大きさ(%)」に連動して拡大縮小されます |
| `color` | 文字列 | 任意 | 通常時の文字色。`#ffffff` や `"{{text}}"` のようにテーマ変数が使えます（既定：`"#ffffff"`） |
| `pressedColor` | 文字列 | 任意 | 押下時の文字色。省略時は `color` と同じ色が使われます |

### 2.3 入力表示用 `layout.json` の実例

```json
{
  "id": "xbox-basic",
  "name": "パッド風（非対称）",
  "type": "gamepad",
  "width": 640,
  "height": 440,
  "elements": [
    {
      "kind": "trigger",
      "input": "pad.lt",
      "x": 116, "y": 14, "w": 78, "h": 42,
      "normal": "parts/trigger_bg.svg",
      "fill": "parts/trigger_fill.svg",
      "direction": "up",
      "label": { "text": "LT", "size": 14, "color": "{{text}}", "pressedColor": "{{textOn}}" }
    },
    {
      "kind": "image",
      "x": 0, "y": 0, "w": 640, "h": 440,
      "src": "parts/body.svg"
    },
    {
      "kind": "stick",
      "input": "pad.left_stick",
      "x": 136, "y": 156, "w": 64, "h": 64,
      "travel": 20,
      "normal": "parts/stick.svg",
      "pressed": "parts/stick_on.svg",
      "pressInput": "pad.l3"
    },
    {
      "kind": "button",
      "input": "pad.south",
      "x": 454, "y": 210, "w": 44, "h": 44,
      "normal": "parts/face.svg",
      "pressed": "parts/face_on.svg",
      "label": { "text": "A", "size": 20, "color": "{{text}}", "pressedColor": "{{textOn}}" }
    }
  ]
}
```

マウスホイールを使う場合の記述例：

```json
{
  "kind": "button",
  "input": "mouse.wheel_up",
  "x": 472, "y": 46, "w": 24, "h": 24,
  "normal": "parts/wheel_up.svg",
  "pressed": "parts/wheel_up_on.svg",
  "flashMs": 120
}
```

---

## 3. 入力履歴用 `layout.json` の書き方

OBS のソース **「Overlay for Gamer（入力履歴）」**（`ofg_input_history`）で使うスキンです。
`type` に `"history"` を指定します。入力履歴では `width` / `height` は使わず、OBS プロパティの「並べ方（縦／横）」と「最大表示数」からソースサイズが自動計算されます。

### 3.1 全項目一覧

| セクション | 項目 | 型 | 必須 | 説明 |
|---|---|---|---|---|
| トップレベル | `id` | 文字列 | 必須 | スキンの識別子（フォルダ名と一致させる） |
| | `name` | 文字列 | 必須 | OBS の「スキン」一覧に表示される名前 |
| | `type` | 文字列 | 必須 | `"history"` 固定 |
| | `font` | 文字列 | 任意 | バッジ文字用フォントの相対パス（省略時は Windows 標準フォントにフォールバック） |
| `row` | `height` | 整数 | 必須 | 1 行の高さ（px、1 以上） |
| | `gap` | 整数 | 任意 | 行と行の間の余白（px、0 以上、既定：`4`） |
| | `padding` | 整数 | 任意 | 行の内側の余白（px、0 以上、既定：`6`） |
| | `background` | 文字列 | 任意 | 1 行の背景画像パス（省略可。省略すると背景なし） |
| | `maxWidth` | 整数 | 必須 | 1 行の最大幅（px、1 以上）。横並び時は 1 マスの幅になります |
| `arrow` | `src` | 文字列 | 必須 | **上向き（↑）の矢印画像パス**（1 枚だけ用意すれば OK） |
| | `size` | 整数 | 必須 | 矢印 1 辺のサイズ（px、正方形、1 以上） |
| `badge` | `src` | 文字列 | 必須 | ボタンバッジの背景画像パス。SVG 内で `{{badge}}` 変数を使う |
| | `width` | 整数 | 必須 | バッジの幅（px、1 以上） |
| | `height` | 整数 | 必須 | バッジの高さ（px、1 以上） |
| | `gap` | 整数 | 任意 | バッジ同士の間隔（px、0 以上、既定：`4`） |
| | `textSize` | 整数 | 任意 | バッジ内文字サイズ（px、既定：`18`） |
| | `textColor` | 文字列 | 任意 | バッジ内文字色。`{{badgeText}}` のように変数可（既定：`"#ffffff"`） |
| `labelText` | （マップ） | オブジェクト | 任意 | アクションキーごとの表示名の上書き（例：`{"LP": "LP", "AUTO": "Auto"}`）。省略したキーは OBS のロケール表示名（弱P・中P など）が使われます |

### 3.2 矢印の自動回転とバッジ色の仕組み

- **矢印は上向き 1 枚だけ用意する**：
  `arrow.src` に上向き（↑）の矢印を 1 枚用意するだけで、プラグインが描画時に **45° 刻みで自動回転** して 8 方向（↑ ↗ → ↘ ↓ ↙ ← ↖）を描画します。
- **アクション別バッジ色（`badge_<ACTION>` とフォールバック）**：
  `badge.src` の SVG の塗りに `fill="{{badge}}"` と書いておくと、プラグインは各アクションを読み込む際にテーマの `badge_<ACTION>`（例：`badge_LP`, `badge_HK`, `badge_SP`）を探します。
  - `badge_<ACTION>` が定義されていれば、その色で `{{badge}}` を置き換えます。
  - 定義されていないアクションは、テーマの `badge` の値にフォールバックします。

### 3.3 入力履歴用 `layout.json` の実例

```json
{
  "id": "history-basic",
  "name": "入力履歴ベーシック",
  "type": "history",
  "row": {
    "height": 40,
    "gap": 4,
    "padding": 6,
    "background": "parts/row_bg.svg",
    "maxWidth": 320
  },
  "arrow": {
    "src": "parts/arrow_up.svg",
    "size": 34
  },
  "badge": {
    "src": "parts/badge.svg",
    "width": 60,
    "height": 30,
    "gap": 4,
    "textSize": 18,
    "textColor": "{{badgeText}}"
  },
  "labelText": {}
}
```

---

## 4. テーマ（`themes/*.json`）と `{{変数}}` の仕組み

### 4.1 テーマファイルの書き方

`themes/` フォルダ内に `.json` ファイルを置くと、**拡張子を除いたファイル名**がテーマ ID になります。
`default.json` は最初に選ばれる標準テーマとして、OBS の「カラー」一覧の先頭に表示されます。

```json
{
  "name": "ネオンサイバー",
  "vars": {
    "body": "#0f1024",
    "bodyInner": "#171936",
    "bodyBorder": "#3b3f7a",
    "socket": "#090a17",
    "button": "#1d2045",
    "buttonBorder": "#4c5299",
    "stickCap": "#252957",
    "stickRing": "#5a62b5",
    "accent": "#00f0ff",
    "accentGlow": "#00f0ff",
    "accentBorder": "#b8fbff",
    "text": "#f0f4ff",
    "textOn": "#07171c"
  }
}
```

| 項目 | 型 | 必須 | 説明 |
|---|---|---|---|
| `name` | 文字列 | 必須 | OBS の「カラー」一覧に表示される名前 |
| `vars` | オブジェクト | 必須 | `変数名: 値` の文字列マップ（SVG の色や JSON の文字色として展開される） |

### 4.2 使える色コードの形式

ラベル色（`label.color` / `label.pressedColor` / `badge.textColor`）やバッジ色では以下の 16 進数形式が使えます。

- `#RGB`（例：`#fff`）
- `#RGBA`（例：`#fff8`）
- `#RRGGBB`（例：`#00e5ff`）
- `#RRGGBBAA`（例：`#00e5ffcc`）

※ SVG 内では nanosvg が扱える `#RRGGBB` 形式を使うのが最も確実です（透明度は `fill-opacity` / `stroke-opacity` 属性で指定してください）。

### 4.3 `{{変数}}` の置換と未定義変数の挙動

- SVG ファイル内のテキスト（例：`fill="{{accent}}"`）および `layout.json` の色指定（`label.color`、`label.pressedColor`、`badge.textColor`）に `{{変数名}}` と書くと、スキン読み込み時にテーマの `vars` の値で置き換えられます。
- **未定義の変数が使われていた場合**：
  - OBS 実行時：OBS を落とさず、ログに `[overlay-for-gamer] Undefined theme variable '{{変数名}}' ... (using #ff00ff)` の警告を出し、**目立つマゼンタ色（`#ff00ff`）** に置き換えて描画します。
  - 読み込みチェックテスト（`test-skins`）：**エラー（FAIL）** として検出されます。

---

## 5. 使える入力名・アクションキー一覧

### 5.1 キーボード（`key.*`）

Windows Raw Input で読み取ります。左右の Shift / Ctrl / Alt は MakeCode と E0 フラグで区別されます。

| カテゴリ | 入力名 |
|---|---|
| アルファベット | `key.A` 〜 `key.Z` |
| 上段数字 | `key.0` 〜 `key.9` |
| 主なキー | `key.Esc` `key.Tab` `key.CapsLock` `key.Space` `key.Enter` `key.Backspace` |
| 修飾キー（左右区別） | `key.LShift` `key.RShift` `key.LCtrl` `key.RCtrl` `key.LAlt` `key.RAlt` `key.LWin` `key.RWin` |
| ファンクション | `key.F1` 〜 `key.F12`（`key.F13` 〜 `key.F24` も対応） |
| 矢印・ナビゲーション | `key.Up` `key.Down` `key.Left` `key.Right` `key.Insert` `key.Delete` `key.Home` `key.End` `key.PageUp` `key.PageDown` |
| システム・ロック | `key.Apps` `key.PrintScreen` `key.ScrollLock` `key.Pause` `key.NumLock` |
| テンキー | `key.Numpad0` 〜 `key.Numpad9` `key.NumpadEnter` `key.NumpadAdd` `key.NumpadSubtract` `key.NumpadMultiply` `key.NumpadDivide` `key.NumpadDecimal` |
| 記号キー | `key.Minus` `key.Equal` `key.LBracket` `key.RBracket` `key.Backslash` `key.Semicolon` `key.Quote` `key.Grave` `key.Comma` `key.Period` `key.Slash` `key.Oem102` |
| 日本語キーボード | `key.Convert` `key.NonConvert` `key.Kana` |

### 5.2 マウス（`mouse.*`）

| 入力名 | 対応する操作 |
|---|---|
| `mouse.left` | 左クリック |
| `mouse.right` | 右クリック |
| `mouse.middle` | 中クリック（ホイール押し込み） |
| `mouse.x1` | サイドボタン（手前 / 戻る） |
| `mouse.x2` | サイドボタン（奥 / 進む） |
| `mouse.wheel_up` | ホイール上回転（`flashMs` ミリ秒間だけ押下扱い） |
| `mouse.wheel_down` | ホイール下回転（`flashMs` ミリ秒間だけ押下扱い） |

### 5.3 ゲームパッド（`pad.*`）

Xbox でも DualSense でも同じスキン設定が使えるよう、ボタン名は「位置」で統一されています。

| 入力名 | Xbox | DualSense | 補足 |
|---|---|---|---|
| `pad.south` | A | × | 下ボタン |
| `pad.east` | B | ○ | 右ボタン |
| `pad.west` | X | □ | 左ボタン |
| `pad.north` | Y | △ | 上ボタン |
| `pad.lb` / `pad.rb` | LB / RB | L1 / R1 | バンパー |
| `pad.lt` / `pad.rt` | LT / RT | L2 / R2 | アナログ（0.0〜1.0）。ボタン扱いのときは 0.5 超で押下 |
| `pad.back` | ビュー | クリエイト | 左中央ボタン |
| `pad.start` | メニュー | オプション | 右中央ボタン |
| `pad.guide` | Xbox ボタン | PS ボタン | 中央ガイドボタン |
| `pad.l3` / `pad.r3` | L / R スティック押し込み | L / R スティック押し込み | `kind: "stick"` の `pressInput` に指定 |
| `pad.dpad_up` / `pad.dpad_down` / `pad.dpad_left` / `pad.dpad_right` | 十字キー上下左右 | 十字キー上下左右 | |
| `pad.left_stick` / `pad.right_stick` | 左 / 右スティック | 左 / 右スティック | アナログ（X・Y：-1.0〜1.0）。`kind: "stick"` の `input` に指定 |

※ DualSense のタッチパッド・ジャイロ・ライトバーは対象外です。

### 5.4 入力履歴アクションキー一覧（`badge_<ACTION>` / `labelText` 用）

入力履歴スキンのテーマ変数 `badge_<ACTION>` や `layout.json` の `labelText` で使える内部キーです。

| 操作タイプ | 内部キー | 既定の日本語表示名 | テーマ変数名 |
|---|---|---|---|
| クラシック | `LP` | 弱P | `badge_LP` |
| | `MP` | 中P | `badge_MP` |
| | `HP` | 強P | `badge_HP` |
| | `LK` | 弱K | `badge_LK` |
| | `MK` | 中K | `badge_MK` |
| | `HK` | 強K | `badge_HK` |
| モダン | `L` | 弱 | `badge_L` |
| | `M` | 中 | `badge_M` |
| | `H` | 強 | `badge_H` |
| | `SP` | SP | `badge_SP` |
| | `AUTO` | アシスト | `badge_AUTO` |
| 共通 | `DP` | パリィ | `badge_DP` |
| | `DI` | インパクト | `badge_DI` |
| | `THROW` | 投げ | `badge_THROW` |

---

## 6. SVG のルール（nanosvg の制約とデザインのコツ）

このプラグインは軽量・高速な **nanosvg** で SVG を読み込み時に 1 回だけ画像化（ラスタライズ）します。
ブラウザほど高機能ではないため、以下のルールを必ず守ってください。

### 6.1 使えるもの・使えないもの

| 使える | 使えない（無視される／テストで FAIL） |
|---|---|
| `<path>`, `<rect>`, `<circle>`, `<ellipse>`, `<line>`, `<polyline>`, `<polygon>`, `<g>` | `<text>`（文字は必ず `layout.json` の `label` で描く） |
| `fill`, `stroke`, `stroke-width`, `fill-opacity`, `stroke-opacity`, `opacity`, `stroke-linecap`, `stroke-linejoin` | `<filter>`（ぼかし・ドロップシャドウ・グロー等のフィルター全般） |
| 線形グラデーション（`<linearGradient>`）、円形グラデーション（`<radialGradient>`） | `<clipPath>`, `<mask>` |
| `transform`（`translate`, `rotate`, `scale` 等） | `<style>` による CSS クラス（属性に直接書く） |
| `width`, `height`, `viewBox` | `<image>`（外部画像の埋め込み・読み込み） |

### 6.2 光る表現（グロー）の書き方

`<filter>` が使えないため、**半透明の太い線（`stroke-opacity`）を下に重ねる**ことでネオン・発光表現を作ります。

```xml
<!-- data/skins/xbox-basic/parts/face_on.svg の実例 -->
<svg xmlns="http://www.w3.org/2000/svg" width="44" height="44" viewBox="0 0 44 44">
  <!-- 下層：半透明の太い線で光のにじみを表現 -->
  <circle cx="22" cy="22" r="19" fill="none" stroke="{{accentGlow}}" stroke-width="5" stroke-opacity="0.35" />
  <!-- 上層：本体の塗りと明るい枠線 -->
  <circle cx="22" cy="22" r="19" fill="{{accent}}" stroke="{{accentBorder}}" stroke-width="2" />
</svg>
```

### 6.3 その他のベストプラクティス

- **`width` / `height` / `viewBox` を必ず書く**：`layout.json` の要素サイズ（`w` / `h`）と同じ比率の `viewBox` にすると綺麗に描画されます。
- **図形を 1 つ以上入れる**：空の SVG（`shapes == 0`）はエラーになります。
- **文字を SVG に入れない**：ボタンの文字（「A」「W」「SHIFT」など）はすべて `layout.json` の `label` で描画してください。
- **拡大してもぼやけない設計**：SVG は「要素サイズ × ソースの大きさ(%)」で読み込み時に画像化されます。OBS 上で大きく表示したいときは、OBS の赤枠ドラッグではなく、ソースのプロパティの **「大きさ (%)」**（25〜400%）を使います。

---

## 7. 新しいスキンを作る手順

既存の同梱スキン（`data/skins/xbox-basic` など）をベースにコピーして作るのが最も安全で速いです。

### ステップ 1：既存スキンをコピーする

開発リポジトリ内で試す場合は `dev/skins/` にコピーします（`data/skins/` は配布物のため直接変更しません）。

```powershell
# プロジェクトのルートフォルダで実行
Copy-Item -Recurse data\skins\xbox-basic dev\skins\xbox-neon-sample
```

※ すでに OBS にプラグインが入っていて自分の環境だけで試したい場合は、`%APPDATA%\obs-studio\plugin_config\overlay-for-gamer\skins\` にコピーしても構いません。

### ステップ 2：`layout.json` の `id` と `name` を変更する

コピー先（例：`dev/skins/xbox-neon-sample/layout.json`）を開き、フォルダ名に合わせて `id` と `name` を書き換えます。

```json
{
  "id": "xbox-neon-sample",
  "name": "パッド風（ネオンサンプル）",
  "type": "gamepad",
  ...
```

### ステップ 3：`parts/` と `themes/` を差し替える

- `parts/*.svg` をオリジナルのデザインに差し替えます（色には `{{body}}`、`{{accent}}` などの変数を使う）。
- `themes/default.json`（および追加テーマ）の `vars` を、SVG で使ったすべての変数名と一致させます。
- 必要に応じて `layout.json` の要素位置（`x`, `y`, `w`, `h`）や `label` を調整します。
- `LICENSE.txt` を自分のスキンのライセンス（有料スキンなら独自の利用規約）に書き換えます。

### ステップ 4：読み込みチェックテストを実行する

[9. 読み込みチェック（テスト）の実行方法](#9-読み込みチェックテストの実行方法) のコマンドを実行し、JSON・SVG・テーマ変数にミスがないか確認します。

### ステップ 5：OBS で見た目と動作を確認する

1. 作成したスキンフォルダを `%APPDATA%\obs-studio\plugin_config\overlay-for-gamer\skins\` にコピーします（OBS プロパティの **「スキンフォルダを開く」** ボタンから開けます）。
2. OBS のソースプロパティで **「スキンを再読み込み」** ボタンを押します（OBS の再起動は不要です）。
3. 「スキン」と「カラー」を切り替えて、通常時・押下時・拡大時（大きさ 200%〜300%）の表示を確認します。
4. 読み込みエラーがある場合は、ソースには何も描画されず（OBS は落ちません）、プロパティの一番上に **「エラー：…」** が表示され、OBS ログにも `[overlay-for-gamer]` 付きで詳細が出ます。

---

## 8. 色違いテーマの作り方

デザインの形は変えずにカラーバリエーション（「1 スキン × 5 色」など）を増やす場合は、**`themes/` フォルダに新しい JSON を 1 つ足すだけ**です。

1. `themes/default.json` をコピーして、新しい名前（例：`themes/neon.json`）で保存します。
2. `"name"` を表示名に変更し、`"vars"` の色コードだけを書き換えます（変数名のキーはすべて残してください）。

例：`themes/neon.json`

```json
{
  "name": "ネオンサイバー",
  "vars": {
    "body": "#0f1024",
    "bodyInner": "#171936",
    "bodyBorder": "#3b3f7a",
    "socket": "#090a17",
    "button": "#1d2045",
    "buttonBorder": "#4c5299",
    "stickCap": "#252957",
    "stickRing": "#5a62b5",
    "accent": "#00f0ff",
    "accentGlow": "#00f0ff",
    "accentBorder": "#b8fbff",
    "text": "#f0f4ff",
    "textOn": "#07171c"
  }
}
```

3. OBS のプロパティで **「スキンを再読み込み」** を押すと、「カラー」一覧に「ネオンサイバー」が追加されます。

---

## 9. 読み込みチェック（テスト）の実行方法

このプロジェクトには、スキンの JSON・SVG・テーマ変数を自動検証するテストツール `test-skins` が含まれています。

### 9.1 同梱スキン全体＋ロジックのテスト（プロジェクト標準）

プロジェクトのルートフォルダで以下を実行します。

```powershell
cmake --build --preset windows-x64 --config RelWithDebInfo
ctest --test-dir build_x64 -C RelWithDebInfo --output-on-failure
```

### 9.2 自作・開発中スキンを個別にチェックする

`test-skins.exe` に `--skin <スキンフォルダ>` を渡すと、任意のスキンフォルダ（複数指定可）を検証できます。
`test-skins.exe` は `obs.dll` を使うため、実行前に `.deps` の DLL パスを一時的に `PATH` に追加してください。

```powershell
# プロジェクトのルートフォルダで実行
$obsBins = @((Resolve-Path ".deps\bin\64bit" -ErrorAction SilentlyContinue), (Resolve-Path ".deps\obs-deps-*\bin" -ErrorAction SilentlyContinue)) | Where-Object { $_ } | ForEach-Object { $_.Path }
$env:PATH = ($obsBins -join ";") + ";" + $env:PATH
.\build_x64\tests\RelWithDebInfo\test-skins.exe --skin dev\skins\xbox-neon-sample
```

### 9.3 テストが自動チェックする項目

- `LICENSE.txt` と `layout.json` の存在・JSON 構文の妥当性
- `layout.json` の `id` がフォルダ名と一致していること、`name`・`type`・サイズ指定が正しいこと
- `themes/` に `default.json` が存在すること（同梱スキンは `light.json` も必須）
- すべての要素が参照する画像ファイルが存在すること
- SVG に禁止タグ（`<text>`, `<filter>`, `<clipPath>`, `<mask>`, `<style>`, `<image>`）が含まれていないこと
- すべてのテーマで `{{変数}}` が漏れなく置換でき、未定義変数が残らないこと
- 変数置換後の SVG を `nanosvg` がエラーなくパースでき、幅・高さが正かつ図形が 1 つ以上あること
- `label.color` / `label.pressedColor` / `badge.textColor` / `badge_<ACTION>` が有効な 16 進数カラーコードであること

---

## 10. 有料スキン（BOOTH 等）に入れてよいもの・いけないもの

### 10.1 ライセンスの扱い

| 対象 | ライセンス | 補足 |
|---|---|---|
| プラグイン本体・同梱スキン（`data/skins/`） | **GPL-2.0-or-later** | GitHub 等でソース・素材を公開 |
| 有料スキン（BOOTH 等で別配布） | **独自の利用規約** | プラグイン本体とは別配布とし、スキンフォルダ内の `LICENSE.txt` に購入者向けの利用規約（配信利用可・再配布禁止など）を明記する |

※ 同梱スキン（GPL）の SVG や JSON をそのままコピーして有料スキンに流用すると GPL の条件が及ぶ可能性があるため、有料スキン用の `parts/` や `layout.json` はゼロから自作したオリジナル素材で構成してください。

### 10.2 入れてよいもの

- 自分で制作（または AI で完全オリジナル生成）した SVG / PNG 画像
- 再配布が許可されたフォント（**SIL Open Font License (OFL)** や **Apache 2.0** など）
  - フォントを `fonts/` に同梱する場合は、そのフォントのライセンス文書（`OFL.txt` 等）も必ず同梱してください。
  - 配布元から入手したフォントファイルを **そのまま** 入れてください（`.ttf` / `.otf` / `.ttc`、30MB まで）。編集・変換したフォントは、壊れていると OBS が落ちる原因になります（[1.3](#13-読み込みの制限obs-を守るための上限) 参照）。
- 独自の利用規約を書いた `LICENSE.txt`

### 10.3 入れてはいけないもの（厳禁）

- **再配布できないフォント**：
  - Windows 標準フォント（游ゴシック、メイリオ、Segoe UI など）のファイルをコピーして同梱すること（省略すれば自動で Windows 側のフォントが使われるため同梱不要です）
  - 商用フォントや、再配布を禁止しているフリーフォント
- **他社のロゴ・登録商標・特徴的なボタン記号**：
  - PlayStation の **○△×□** ボタン記号や PS ロゴ、Xbox ロゴ、Nintendo ロゴなど
  - 同梱の `ps-basic` のように、位置を示す点やオリジナルの記号で表現してください
  - 「Xbox」「DualSense」などの機種名は、商品ページや説明文で「対応機種」として言及するだけにとどめ、スキン名や絵柄は「〜風」のオリジナルデザインにしてください
- **`univrsal/input-overlay` からの流用**：
  - 画像・SVG・プリセット・JSON・コードの流用・参考コピーは一切禁止です
- **第三者の著作権・権利を侵害する素材**（ゲームの公式アイコン、キャラクター画像、他作者の素材など）
