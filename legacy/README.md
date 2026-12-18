# Overlay for Gamer Legacy

> **OBS 33 以降を使っている人は本家（[Overlay for Gamer](https://github.com/Bansho0000/OverlayforGamer_Release)）を使ってください。** この版は OBS 33 以降では読み込まれません。

Overlay for Gamer Legacy は、[Overlay for Gamer](https://github.com/Bansho0000/OverlayforGamer_Release)（本家）を OBS Studio 30.0 〜 32.x で動かすための版です。機能・スキン・設定画面は本家と同じです。

OBS Studio で、キーボード・マウス・ゲームパッドの入力を画面に表示するプラグインです。
OBS にプラグインを入れるだけで使えます。別のアプリを起動する必要はありません。

- **入力表示**：キーボードやパッドのイラストに、押したキー・ボタン、スティックやトリガーの動きをそのまま映します
- **入力履歴**：パッドの方向入力（8 方向の矢印）とボタン入力を、新しい順に並べて表示します

入力を記録したり、ネットワークに送ったりすることはありません。

## 動作環境

- Windows 10 / 11（64bit）
- OBS Studio 30.0 〜 32.x（OBS 33 以降では読み込まれません。本家を使ってください）

## 導入手順

### 1. ダウンロードする

[Releases ページ](https://github.com/Bansho0000/OverlayforGamer_Release/releases) から、最新版の `overlay-for-gamer-legacy-<バージョン>-windows-setup.exe` をダウンロードします。

> ページの上のほうにある緑の「Code」ボタンからダウンロードできるのはソースコードです。プラグインとしては使えません。必ず Releases からダウンロードしてください。

### 2. OBS を終了する

OBS Studio が起動していたら終了してください。
（起動したままインストーラーを開くと、終了するよう案内が出ます）

### 3. インストーラーを実行する

ダウンロードした `setup.exe` をダブルクリックし、「インストール」→「完了」を押します。
入れる場所（`C:\ProgramData\obs-studio\plugins\overlay-for-gamer-legacy`）はインストーラーが自動で決めるので、フォルダを選ぶ必要はありません。

- **「Windows によって PC が保護されました」と表示されたら**：「詳細情報」を押し、出てきた「実行」を押してください。電子署名（作者を証明する有料の証明書）のない個人制作ソフトなので表示されます。
- **「このアプリがデバイスに変更を加えることを許可しますか？」と表示されたら**：「はい」を押してください。OBS のプラグインフォルダに書き込むために必要です。

### 4. OBS を起動してソースを追加する

1. OBS Studio を起動します。
2. 「ソース」の欄の「＋」ボタンを押します。
3. 一覧から次のどちらかを選びます。
   - **Overlay for Gamer（入力表示）**
   - **Overlay for Gamer（入力履歴）**
4. 名前を付けて「OK」を押すと、設定画面（プロパティ）が開きます。「スキン」で表示したいデザインを選び、「OK」を押します。

キーやボタンを押して、画面の表示が変われば導入は完了です。

<details>
<summary><sub>インストーラーを使わずに、フォルダをコピーして入れる場合（zip）</sub></summary>

<sub>

1. Releases から `overlay-for-gamer-legacy-<バージョン>-windows.zip` をダウンロードし、OBS を終了します。
2. zip を右クリックして「すべて展開」を選びます。
3. 中にある `overlay-for-gamer-legacy` フォルダを、`C:\ProgramData\obs-studio\plugins\` にコピーします。
   - `ProgramData` は隠しフォルダです。エクスプローラーのアドレスバーにこのパスを貼り付けて Enter を押すと開けます。
   - `plugins` フォルダがなければ、自分で作ってください。
4. `C:\ProgramData\obs-studio\plugins\overlay-for-gamer-legacy\bin\64bit\overlay-for-gamer-legacy.dll` と `C:\ProgramData\obs-studio\plugins\overlay-for-gamer-legacy\data\` があれば正しく入っています。

</sub>
</details>

## 使い方のポイント

### 同梱のスキン

| スキン | 内容 |
| --- | --- |
| `ow-wasd` | キーボード（WASD まわり）とマウス |
| `ow-wasd-liquid-glass` | `ow-wasd` のリキッドグラス（半透明ガラス風）版 |
| `fps-wide` | 広範囲 FPS 用キーボード（ESC・1〜6・Q〜T・A〜G・Z〜B・M など）とマウス |
| `fps-wide-liquid-glass` | `fps-wide` のリキッドグラス（半透明ガラス風）版 |
| `ow-wasd-keyboard` / `ow-wasd-keyboard-liquid-glass` | キーボード狭域（通常版／透過版、WASD まわり） |
| `fps-wide-keyboard` / `fps-wide-keyboard-liquid-glass` | キーボード広域（通常版／透過版、ESC・1〜6・Q〜T・A〜G・Z〜B・M など） |
| `keyboard-65` / `keyboard-65-liquid-glass` | キーボード65%（通常版／透過版、隙間の少ないコンパクト配列） |
| `mouse-only` / `mouse-only-liquid-glass` | マウス単体（通常版／透過版、ボタン・ホイール・移動表示） |
| `arrows-space` | スペースキーと方向キー（↑↓←→）だけ |
| `arrows-space-liquid-glass` | `arrows-space` のリキッドグラス（半透明ガラス風）版 |
| `xbox-basic` / `xbox-basic-liquid-glass` | Xbox 風のパッド（通常版／透過版） |
| `ps-basic` / `ps-basic-liquid-glass` | PlayStation 風のパッド（通常版／透過版） |
| `history-basic` | 入力履歴用（方向の矢印とボタン） |

色は、プロパティの「カラー」で変えられます。入力履歴用を除くスキンには、次の 16 色があります（通常版はダークとライト、透過版は 1 種類ずつ）。

赤・ワインレッド・オレンジ・ゴールド・黄・黄緑・緑・ミント・水色・青・紺・紫・ラベンダー・桜・マゼンタ・銀

### 大きさの変え方

大きさは、プロパティの「**大きさ (%)**」で変えてください。
プレビュー画面で枠を引っ張って拡大すると、絵がぼやけます。「大きさ (%)」で変えれば、その大きさで描き直すので、くっきり表示されます。

### パッドの選び方

パッドを何台かつないでいる場合は、プロパティの「使うパッド」で使うパッドを選んでください。

### 入力履歴の設定

- 「操作タイプ」で「クラシック」と「モダン」を切り替えられます。
- ボタンの割り当て（10 個）は自由に変えられます。クラシックとモダンで別々に保存されるので、切り替えても設定は消えません。
- 「初期値に戻す」を押すと、表示中の操作タイプの割り当てが最初の状態に戻ります。
- 「並べ方」で縦（新しいものが上）か横（新しいものが左）かを選べます。

## スキンを追加する

配布されているスキンや、自分で作ったスキンを追加できます。

1. Overlay for Gamer のソースをダブルクリックして、プロパティを開きます。
2. 「**スキンフォルダを開く**」を押します。
   （場所：`%APPDATA%\obs-studio\plugin_config\overlay-for-gamer-legacy\skins\`）
3. 開いたフォルダに、スキンのフォルダ（中に `layout.json` が入っているもの）をコピーします。
   スキンがいくつも入ったフォルダ（スキンパックを展開したフォルダなど）は、フォルダごと入れても大丈夫です（2 段下まで探します）。
4. 「**スキンを再読み込み**」を押すと、「スキン」の一覧に出てきます。OBS を再起動する必要はありません。

スキンの作り方は [スキン作成ガイド](Docs/skin-guide.md) を見てください。

## アップデート

1. OBS を終了します。
2. 新しいバージョンの `setup.exe` を実行します。古いバージョンのファイルは自動で入れ替わります。

zip で入れた場合も、そのまま `setup.exe` を実行すれば入れ替わります。zip のまま更新したい場合は、`C:\ProgramData\obs-studio\plugins\overlay-for-gamer-legacy` フォルダを削除してから、新しい zip を同じ手順で入れてください。

追加したスキンは別の場所（`%APPDATA%` の中）にあるので、アップデートしても消えません。

## OBS を 33 以降に上げたとき

この版は OBS 33 以降では読み込まれません。OBS を 33 以降に上げたら、本家に入れ替えてください。

1. OBS を終了します。
2. 下の「アンインストール」の手順で、Overlay for Gamer Legacy をアンインストールします。
3. 本家（[Overlay for Gamer](https://github.com/Bansho0000/OverlayforGamer_Release)）を、本家の説明どおりに入れます。
4. 追加したスキンがある場合は、`%APPDATA%\obs-studio\plugin_config\overlay-for-gamer-legacy\skins\` の中のスキンのフォルダを、`%APPDATA%\obs-studio\plugin_config\overlay-for-gamer\skins\` へ移します。

シーンに置いたソースと、その設定はそのまま使えます。入れ直す必要はありません。

## アンインストール

1. OBS を終了します。
2. Windows の「設定」→「アプリ」→「インストールされているアプリ」で「Overlay for Gamer Legacy」を探し、「…」→「アンインストール」を押します。
   - zip で入れた場合は、`C:\ProgramData\obs-studio\plugins\overlay-for-gamer-legacy` フォルダを削除します。
3. 追加したスキンも消したい場合は、`%APPDATA%\obs-studio\plugin_config\overlay-for-gamer-legacy` フォルダも削除します（アンインストールでは消えません）。

## うまくいかないとき

### 「＋」の一覧に Overlay for Gamer が出てこない

- フォルダの場所を確認してください。`C:\ProgramData\obs-studio\plugins\overlay-for-gamer-legacy\bin\64bit\overlay-for-gamer-legacy.dll` にファイルがあれば正しい場所です。
- zip から手で入れた場合は、`overlay-for-gamer-legacy` フォルダの中に、もう一つ `overlay-for-gamer-legacy` フォルダができていないか確認してください（展開したときによく起きます）。迷ったら `setup.exe` で入れ直すのが確実です。
- OBS のバージョンが 30.0 〜 32.x か確認してください（OBS のメニュー「ヘルプ」→「バージョン情報」）。OBS 33 以降では、この版は読み込まれません。本家を使ってください。

### ゲーム中だけ入力が反応しない

ゲームが「管理者として実行」で起動していると、Windows の仕組みにより、普通に起動した OBS では入力を受け取れません。
OBS のアイコンを右クリックして「管理者として実行」で OBS を起動してください。

### ウイルス対策ソフトに警告される

このプラグインはキーボードやマウスの入力を読み取るため、ウイルス対策ソフトに警告されることがあります。
入力をファイルに記録したり、ネットワークに送ったりはしていません。ソースコードは [GitHub](https://github.com/Bansho0000/OverlayforGamer_Release) ですべて公開しています。

### 同じパッドが 2 つ表示される

Steam を起動していると、同じパッドが 2 台として見つかることがあります。プロパティの「使うパッド」で、使うほうを選んでください。

### 不具合を報告したい

[Issues](https://github.com/Bansho0000/OverlayforGamer_Release/issues) に書き込んでください。次の情報があると調べやすくなります。

- OBS のバージョン
- 何をしたら、何が起きたか
- OBS のログ（OBS のメニュー「ヘルプ」→「ログファイル」→「現在のログファイルをアップロード」で出る URL）

## ライセンス

GNU General Public License v2.0 or later（GPL-2.0-or-later）。詳しくは [LICENSE](LICENSE) を見てください。

ソースコード：https://github.com/Bansho0000/OverlayforGamer_Release/tree/main/legacy
