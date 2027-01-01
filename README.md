<a id="日本語"></a><a id="english"></a>
<a id="チャンピオンズ対戦配信キット"></a>
<a id="champions-battle-broadcast-kit"></a>
# チャンピオンズ対戦配信キット / Champions Battle Broadcast Kit

[機能一覧 / Features](#features) · [インストール / Installation](#installation) · [初期設定 / Initial setup](#initial-setup) · [運用例 / Examples](#example-workflows) · [操作ガイド / Guides](#guides-and-support) · [日本語のみ](README.ja.md) · [English only](README.en.md)

『ポケモンチャンピオンズ』の見せ合いから両チームの6匹をOBSに自動表示し、勝敗を入力すると選出と結果をPNGに残せる無料の非公式プラグインです。<br>
A free, unofficial OBS Studio overlay for Pokémon Champions. Show both teams automatically at Team Preview and save your picks and result as a PNG when you log a battle.

**[最新版をダウンロード（ベータを含む）](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases)** · [0.11.0 Beta 8 のファイル](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases/tag/0.11.0-beta8) · [更新履歴](CHANGELOG.md)<br>
**[Download the latest build, including betas](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases)** · [0.11.0 Beta 8 assets](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases/tag/0.11.0-beta8) · [Changelog](CHANGELOG.md)

**Beta 8** ｜ ダブルでも相手の初登場順を **1・2・3・4** と自動表示します。番号は手動で修正できます。[メガシンカと位置補正の使い方](docs/guide.ja.md#feature-marks)<br>
**Beta 8** · In Doubles, the kit now numbers opponents **1, 2, 3, 4** in order of first appearance. You can correct the order manually. [Mega Evolution and capture alignment](docs/guide.en.md#feature-marks)

[Windows x64 EXE](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases/download/0.11.0-beta8/obs-champions-battle-broadcast-kit-0.11.0-beta8-windows-x64-setup.exe) · [Windows x64 ZIP](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases/download/0.11.0-beta8/obs-champions-battle-broadcast-kit-0.11.0-beta8-windows-x64.zip) · [macOS PKG](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases/download/0.11.0-beta8/obs-champions-battle-broadcast-kit-0.11.0-beta8-macos-universal.pkg) · [Stream Deck](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases/download/0.11.0-beta8/com.champions-battle-broadcast-kit.deck.streamDeckPlugin) · [SHA-256](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases/download/0.11.0-beta8/CHECKSUMS.txt)

**OBS 31以降 ＋ Switchのキャプチャ映像** ｜ Windows 10/11 x64（EXE / ZIP、Beta 7はWindows 11 VMで起動確認済み）・macOS 12以降（PKG、OBSの対応OSも要確認）。[動作環境](#動作環境)<br>
**OBS 31+ and a Switch capture feed** | Windows 10/11 x64 (EXE / ZIP, Beta 7 launch tested in a Windows 11 VM) or macOS 12+ (PKG, check OBS compatibility). [Requirements](#requirements)

OBSを終了 → AssetsからOSに合うファイルを導入 → ［ドック］でキットを開き、［設定・テスト］でシーンを作成。[導入手順](#インストール手順) · [初期設定](#初期設定) · [よくある質問](#よくある質問) · [English](README.en.md)<br>
Quit OBS → install the file for your OS under Assets → open the kit in Docks and create a scene in Setup / Test. [Installation](#installation) · [Initial setup](#initial-setup) · [FAQ](#faq) · [日本語](README.ja.md)

| 日本語 / Japanese | 英語 / English |
| --- | --- |
| ![個人配信の例。上に企画名と勝敗、右にコメント、下に両チームの6匹](docs/images/ja/stream-personal.jpg) | ![Personal stream with the title and results above the game, sample chat on the right and both teams below](docs/images/en/stream-personal.jpg) |

図1　テスト用OBSの出力例です。ポケモンは図形、名前とコメントは架空です。大会では選手名・得点・配信映像も切り替えられます。<br>
Figure 1. OBS output using test footage with shapes and fictional names and chat. For tournaments you can switch player names, scores and feeds.

<a id="機能一覧"></a>
<a id="features"></a>
## 機能一覧 / Features

機能名を選ぶと、操作ガイドの該当箇所が開きます。<br>
Select a feature to open its instructions in the guide.

<a id="個人配信大会に共通する機能"></a>
<a id="personal-and-tournament-streams"></a>
### 個人配信・大会に共通する機能 / Personal and tournament streams

| 機能<br>Feature | できること<br>What you can do |
| --- | --- |
| [シーン作成・点検](docs/guide.ja.md#feature-setup)<br>[Scene setup and checks](docs/guide.en.md#feature-setup) | 個人・大会用の配置を自動作成。既存シーンにも用途を割り当て、元映像の映り込みを点検。<br>Create a personal or tournament layout, assign roles to existing scenes and check for exposed raw feeds. |
| [ゲーム音声](docs/guide.ja.md#feature-audio)<br>[Game audio](docs/guide.en.md#feature-audio) | 公開用ゲーム映像から元の音声を出力。別入力で音を取り込む場合はオフに設定。<br>Play audio from the selected game feed or turn it off when using a separate audio source. |
| [名前モザイク](docs/guide.ja.md#feature-mosaic)<br>[Name mosaic](docs/guide.en.md#feature-mosaic) | 選出・確定後・様子を見る・対戦メッセージ・結果の相手名を隠し、箇所ごとに位置と大きさを調整。<br>Mask the opponent’s name at preview, confirmation, battle status, messages and results. Adjust each area separately. |
| [選択カバー](docs/guide.ja.md#feature-cover)<br>[Selection cover](docs/guide.en.md#feature-cover) | 技選択欄とゲーム全体に画像・無音ループ動画・透過表示を個別設定。プレビューして手動で切り替え。<br>Set separate images, silent video loops or transparent covers for the move menu and whole game. Preview and toggle them on cue. |
| [選出一覧](docs/guide.ja.md#feature-teams)<br>[Team lists](docs/guide.en.md#feature-teams) | 両チームの6匹を自動表示。確定後は自分の先発からシングル3匹・ダブル4匹を順に配置。<br>Show both teams of six. Confirmed picks move to the front in order, three in Singles or four in Doubles. |
| [認識範囲・並べ方](docs/guide.ja.md#feature-alignment)<br>[Detection and layout](docs/guide.en.md#feature-alignment) | ゲームの枠と判定位置を確認。左右別に横一列・縦一列・2段・3段や控えの薄い表示を設定。<br>Check the game area and detection guides. Choose a row, a column, two rows or three rows per team and dim unselected slots. |
| [ゲームの表示言語](docs/guide.ja.md#feature-languages)<br>[Game languages](docs/guide.en.md#feature-languages) | 日本語で検証済み。他言語は試験対応で、未検証の場面の映像を募集中。<br>Verified in Japanese. Other languages are experimental. Sample footage is welcome. |
| [コメント欄](docs/guide.ja.md#feature-chat)<br>[Live chat](docs/guide.en.md#feature-chat) | YouTube・Twitch・Kick の URL からコメントを表示。ツイキャスや外部ビューアの表示用 URL にも対応。<br>Show YouTube, Twitch or Kick chat from a stream or channel URL. Use overlay URLs for TwitCasting and chat viewers. |
| [企画名・条件](docs/guide.ja.md#feature-title)<br>[Title and rules](docs/guide.en.md#feature-title) | 企画名と達成条件、大会名と部門などを表示。空欄でもバーを表示。<br>Show a challenge and its rules or an event and division. The bar stays visible when blank. |
| [表示のカスタマイズ](docs/guide.ja.md#feature-style)<br>[Appearance](docs/guide.en.md#feature-style) | 文字を変形せずにバーの幅を変更。フォント、色、枠、背景画像もソース別に設定。<br>Change bar width without stretching text. Customize fonts, colours, frames and background images per source. |
| [ホットキー](docs/guide.ja.md#feature-hotkeys)<br>[Hotkeys](docs/guide.en.md#feature-hotkeys) | カバー・モザイク、印付け、一覧消去、勝敗、加点、見どころなど19操作をキーに割り当て。<br>Bind 19 actions including masks, covers, marks, list clearing, results, points and highlights. |
| [Stream Deck 連携](docs/streamdeck.ja.md)<br>[Stream Deck controls](docs/streamdeck.en.md) | 状態が見えるキーで操作。15キー用の個人配信・大会ページと個別割り当てに対応。<br>Use keys with live status, a two-page 15-key profile for personal and tournament use, or custom assignments. |
| [配信ごとのリセット](docs/guide.ja.md#feature-reset)<br>[Reset for a new stream](docs/guide.en.md#feature-reset) | 個人配信・大会運営・配信まとめをタブごとに初期化。続きの配信では前回の値を引き継ぎ。<br>Reset personal, tournament or summary settings by tab, or keep existing values to continue a series. |

モザイクと選択カバーが掛かるのは OBS の出力映像です。配信・録画・会場スクリーンでは情報を隠しながら、プレイヤーは手元のテレビでゲーム画面全体を確認できます。<br>
The mosaic and selection cover apply to OBS output. You can hide information on stream, in recordings and on the venue screen while players see the full game on their own TVs.

**コメント欄と企画名を大会でも表示するには**　大会用シーンを選び、OBS の［ソース］→［＋］から［コメント欄（対戦配信）］と［企画名・条件（対戦配信）］のうち、表示するソースを追加します。コメントの URL と企画名・条件文は、それぞれのソースの［プロパティ］で設定できます。配信者用シーンには、作成時に両方が配置されます。<br>
**To show chat and a title at a tournament**, select the tournament scene. Under **Sources → +** in OBS, add **Comments (Battle Broadcast)**, **Challenge Title and Rules (Battle Broadcast)** or both. Enter the chat URL, title and rules in the respective source **Properties**. The streamer scene includes both sources by default.

<a id="個人の成績企画進行を記録する機能"></a>
<a id="personal-stream-tools"></a>
### 個人の成績・企画進行を記録する機能 / Personal stream tools

個人配信では、試合中の表示に加えて、配信後に見返すための対戦履歴を残せます。<br>
Keep a post-battle record alongside the overlays you use during play.

| 機能<br>Feature | できること<br>What you can do |
| --- | --- |
| [持ち物](docs/guide.ja.md#feature-items)<br>[Held items](docs/guide.en.md#feature-items) | 見せ合いで取得した道具を味方の右下に重ね、選出順に合わせて移動。<br>Show captured item icons on your Pokémon and keep each item with its holder when picks reorder. |
| [相手の選出](docs/guide.ja.md#feature-marks)<br>[Opponent marks](docs/guide.en.md#feature-marks) | シングル・ダブルで登場順を自動表示。メガシンカは黄色のMで表示。番号は手動で修正可能。<br>Singles and Doubles automatically show the order of appearance and a yellow M for Mega Evolution. Correct marks manually. |
| [カウンター](docs/guide.ja.md#feature-counter)<br>[Counter](docs/guide.en.md#feature-counter) | 通算勝数などを自由に命名し、加算・訂正。<br>Name a running total, increment it or correct its value. |
| [今日の勝敗](docs/guide.ja.md#feature-record)<br>[Today’s record](docs/guide.en.md#feature-record) | 勝ち・負け・引き分けを集計。直前の取り消し、訂正、新しい集計の開始に対応。<br>Track wins, losses and draws. Undo the last entry, correct totals or start a fresh tally. |
| [対戦履歴（PNG）](docs/guide.ja.md#feature-battle-history)<br>[Battle history (PNG)](docs/guide.en.md#feature-battle-history) | 勝敗入力時に日時・成績・両チームの6匹・選出順・相手に付けた印を1枚の画像に保存。保存先を変更でき、相手名は初期設定で非表示。<br>Save each result, local time, record, both teams, your picks and marked opponents in one image. Choose a folder. Opponent names are off by default. |
| [RTA タイマー・時計](docs/guide.ja.md#feature-timer)<br>[RTA timer and clock](docs/guide.en.md#feature-timer) | 24時間を超える計測、一時停止、途中からの再開、PC の現在時刻表示に対応。<br>Time runs beyond 24 hours, pause or resume from a set value, or show the computer’s local time. |

**対戦履歴の保存**　初期設定では、勝敗入力時にピクチャ内の `CBKit` にPNGを保存します。保存先の変更と自動保存の停止は［個人配信］→［今日の勝敗］から行えます。相手名の保存は初期設定でオフです。<br>
**Battle images** are saved as PNGs in the `CBKit` folder in Pictures when you log a result. To change the folder or turn off automatic saving, open **Personal Stream → Today’s Record**. Opponent names are excluded by default.

| 日本語 / Japanese | 英語 / English |
| --- | --- |
| ![対戦履歴の保存例。青い番号は自分の選出順、赤い番号は手動で印を付けた相手の登場順](docs/images/ja/battle-history.png) | ![A saved battle image. Blue numbers show your picks in order. Red numbers show the opposing Pokémon you marked.](docs/images/en/battle-history.png) |

<a id="オフライン大会用の機能"></a>
<a id="offline-tournament-tools"></a>
### オフライン大会用の機能 / Offline tournament tools

| 日本語 / Japanese | 英語 / English |
| --- | --- |
| ![大会配信の例。上段に両選手の名前と得点、中央にゲーム映像、下段に両チームのポケモンが並ぶ](docs/images/ja/stream-tournament.jpg) | ![Tournament stream with player names and scores above the game and both teams below](docs/images/en/stream-tournament.jpg) |

| 機能<br>Feature | できること<br>What you can do |
| --- | --- |
| [大会の映像入力](docs/guide.ja.md#feature-inputs)<br>[Tournament feeds](docs/guide.en.md#feature-inputs) | 1台の OBS で左右の選手映像から選出を読み取り、会場プロジェクターにも出力。<br>Read both players’ teams in one OBS instance and send the broadcast to a venue projector. |
| [配信視点の切り替え](docs/guide.ja.md#feature-views)<br>[Feed switching](docs/guide.en.md#feature-views) | 左選手・右選手・別途登録した観戦映像を切り替えても、両選手の映像から読み取りを継続。<br>Switch between either player and a separate spectator feed while reading both player inputs. |
| [次の試合の準備](docs/guide.ja.md#feature-draft)<br>[Next-match draft](docs/guide.en.md#feature-draft) | 選手名・ラウンド・形式を手入力または表から貼り付け。下書きを自動保存し、合図で配信に反映。<br>Type or paste players, round and format. The draft saves automatically and goes live on cue. |
| [対戦カード](docs/guide.ja.md#feature-scores)<br>[Match card](docs/guide.en.md#feature-scores) | 未確定でも空枠を表示。BO1・BO3 の加点、取り消し、得点訂正、左右入れ替え。<br>Show an empty card before a match. Score BO1 or BO3, undo points, correct scores and swap sides. |
| [大会ソフト連携](docs/guide.ja.md#feature-external)<br>[Tournament integration](docs/guide.en.md#feature-external) | 対応ソフトから次戦の下書きと得点を受信。手動採点と外部採点を切り替え。<br>Receive drafts and scores from compatible software. Choose local or external scoring. |

<a id="配信後の整理書き出し"></a>
<a id="chapters-and-export"></a>
### 配信後の整理・書き出し / Chapters and export

| 機能<br>Feature | できること<br>What you can do |
| --- | --- |
| [見どころの記録](docs/guide.ja.md#feature-highlights)<br>[Highlights](docs/guide.en.md#feature-highlights) | 配信・録画中にワンタッチで時刻を保存。対応する録画にはチャプターも追加。<br>Mark a moment while streaming or recording. Supported recordings also get an embedded chapter. |
| [試合開始・シーン切り替え](docs/guide.ja.md#feature-automatic)<br>[Automatic timestamps](docs/guide.en.md#feature-automatic) | 大会の試合開始と、用途を設定したシーンへの切り替えを自動記録。<br>Automatically log match starts and switches to scenes with assigned roles. |
| [配信まとめ](docs/guide.ja.md#feature-chapters)<br>[Stream Summary](docs/guide.en.md#feature-chapters) | 見どころと「1戦目」「2戦目」などの時刻を YouTube 用にコピー、またはテキストで保存。<br>Copy highlights and numbered battle timestamps for YouTube or save them as a text file. |
| [チャプター編集](docs/guide.ja.md#feature-edit)<br>[Chapter editing](docs/guide.en.md#feature-edit) | 採用する場面や見出しを選び、冒頭カットに合わせて時刻を一括補正。<br>Choose which entries to use, edit titles and offset timestamps after trimming the video. |
| [履歴・書き出し](docs/guide.ja.md#feature-export)<br>[History and export](docs/guide.en.md#feature-export) | 過去の配信・録画から概要欄の下書きや勝敗付きの時刻をコピーし、進行ログを CSV 保存。<br>Reopen a stream or recording, copy a description draft or battle times with results, and export a CSV event log. |

画面例ではポケモンを図形で表しています。個人配信の右側には架空のコメントを表示しています。<br>
The sample screens use shapes for Pokémon and fictional chat messages on the right of the personal stream.

<a id="動作環境"></a>
<a id="requirements"></a>
## 動作環境 / Requirements

| 項目<br>Component | 条件<br>Requirement |
| --- | --- |
| OBS Studio | 31 以降（現行ベータは macOS の OBS 33.0.3 で確認）。OBS の表示言語が日本語の場合は日本語、それ以外の場合は英語で表示します。<br>Version 31 or later. The current beta was checked with OBS 33.0.3 on macOS. The kit's interface is Japanese when OBS is set to Japanese and English otherwise. |
| macOS | キットは12以降（Appleシリコン・Intel）。OBS本体の要件も満たしてください。[macOS 12ではOBS 32.1.2まで](https://obsproject.com/kb/macos-versions)。<br>The kit targets 12+ (Apple silicon and Intel). Your Mac must also support the installed OBS version. [On macOS 12, use OBS 32.1.2 or earlier](https://obsproject.com/kb/macos-versions). |
| Windows | Windows 10／11（x64）向け。Beta 7ではWindows 11の仮想環境でOBS 33.1.0への導入とドックの表示を確認しました。実機は未確認です。<br>Windows 10 or 11 (x64). Beta 7 installation and dock display were tested in OBS 33.1.0 on a Windows 11 VM. Physical hardware remains untested. |
| ゲーム映像<br>Game input | Nintendo Switch の『ポケモンチャンピオンズ』を、キャプチャボードから 1920×1080 または 1280×720（16:9）で取り込みます。選出一覧は日本語の選手映像で検証済みです。他言語は試験対応です。名前モザイクの位置は日本語表示で測定しています。他の言語で遊ぶ場合は、プレビューで位置を確認してください。<br>The Nintendo Switch version of *Pokémon Champions*, captured at 1920×1080 or 1280×720 in a 16:9 frame. Team recognition was verified with Japanese player-view recordings. Other game languages have experimental support. The name-mosaic positions were measured on the Japanese display. Check them in the preview if you play in another language. |

<a id="入れ方"></a><a id="install"></a>

<a id="インストール手順"></a>
<a id="installation"></a>
## インストール手順 / Installation

[リリース一覧](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases)から、お使いのOSに合うファイルを入手します。<br>
Choose the package for your operating system on the [Releases page](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases).

**初めての方へ**　一覧の一番上の版を開き、Assetsが閉じていれば展開します。通常はEXEかPKGのどちらか1つです。Source code、`-source.tar.gz`、Stream Deck用のファイルは基本操作には不要です。WindowsのEXEは未署名、macOSのPKGは未署名・未公証です。<br>
**First install** Open the top release and expand Assets. Choose one EXE or PKG. Skip Source code, `-source.tar.gz` and the optional Stream Deck download for basic use. The Windows EXE is unsigned. The macOS PKG is unsigned and not notarized.

入手元が不明な場合は開かないでください。照合する場合は同じ版の `CHECKSUMS.txt` を開き、ダウンロード先でWindowsならPowerShellの `Get-FileHash -Algorithm SHA256 "ファイル名"`、Macならターミナルの `shasum -a 256 "ファイル名"` を実行します。引用符の中を実際のファイル名に替え、同じ名前の行と値が一致しなければ使用を中止します。<br>
Only open files from a source you trust. To check your file, open the same release’s `CHECKSUMS.txt`. In the download folder, run `Get-FileHash -Algorithm SHA256 "filename"` in PowerShell or `shasum -a 256 "filename"` in Mac Terminal, replacing the quoted name with your file’s name. Stop if the value differs from the matching line.

<a id="macos"></a>

<a id="macos-へのインストール"></a>
<a id="install-on-macos"></a>
### macOS へのインストール / Install on macOS

**初回インストール時の警告**　現在の macOS 版は Developer ID で未署名で、Apple の公証を受けていません。初めて `.pkg` を開くと、macOS が開発元を確認できないなどの警告を表示し、インストールを止めることがあります。<br>
**First-install warning.** The macOS installer has no Developer ID signature or Apple notarization. When you first open the `.pkg`, macOS may say it cannot verify the developer and block installation.

1. OBS Studio を終了し、ファイル名の末尾が `-macos-universal.pkg` のインストーラーを開きます。<br>Quit OBS Studio. Open the installer whose name ends in `-macos-universal.pkg`.
2. macOS に止められた場合は、このプロジェクトのリリース一覧から入手した `.pkg` であることを確認し、［システム設定］→［プライバシーとセキュリティ］→［このまま開く］を選びます。macOS 12 では［システム環境設定］→［セキュリティとプライバシー］→［一般］にあります。インストーラーが開いたら、画面の案内に従います。[Apple の案内](https://support.apple.com/ja-jp/102445)<br>If macOS blocks it, verify that you downloaded the `.pkg` from this project's Releases page. Choose **System Settings → Privacy & Security → Open Anyway**. On macOS 12, look under **System Preferences → Security & Privacy → General**. Follow the installer instructions once it opens. [Apple's instructions](https://support.apple.com/en-us/102445)
3. OBS を起動し、［ドック］→［チャンピオンズ対戦配信キット］を開きます。<br>Start OBS Studio and open **Docks → Champions Battle Broadcast Kit**.

<a id="windows"></a>

<a id="windows-へのインストール"></a>
<a id="install-on-windows"></a>
### Windows へのインストール / Install on Windows

通常は **インストーラー版（EXE）** を使用します。手動で配置する場合は **ZIP 版** を選びます。<br>
Use the **EXE installer** for guided setup or the **ZIP archive** for manual installation.

<a id="インストーラー版exe"></a>
<a id="installer-exe"></a>
#### インストーラー版（EXE） / Installer (EXE)

1. OBS Studio を終了し、ファイル名の末尾が `-windows-x64-setup.exe` のインストーラーを開きます。<br>Quit OBS Studio and open the installer whose name ends in `-windows-x64-setup.exe`.
2. 管理者権限の確認が出たら許可し、画面の案内に従います。Windows の表示言語が日本語なら日本語、それ以外では英語で表示します。<br>Approve administrator access if prompted and follow the wizard. It opens in Japanese when the Windows display language is Japanese and in English for all other display languages.
3. OBS を起動し、［ドック］→［チャンピオンズ対戦配信キット］を開きます。<br>Start OBS Studio and open **Docks → Champions Battle Broadcast Kit**.

<a id="手動配置版zip"></a>
<a id="manual-installation-zip"></a>
#### 手動配置版（ZIP） / Manual installation (ZIP)

1. OBS を終了し、`-windows-x64.zip` を「すべて展開」で解凍します。<br>Quit OBS and use **Extract All** on the `-windows-x64.zip` file.
2. 中の `obs-champions-battle-broadcast-kit` フォルダーを丸ごと次の場所にコピーします。通常版は `C:\ProgramData\obs-studio\plugins\`、OBS 33 以降のポータブル版は OBS のルートにある `plugins\` です。<br>Copy the entire `obs-champions-battle-broadcast-kit` folder into `C:\ProgramData\obs-studio\plugins\` for a regular installation. For portable OBS 33 or later, use the `plugins\` folder in the root of the portable installation.
3. コピーしたフォルダーの直下に同名の DLL と `bin`、`data` があることを確認します。OBS を起動して［ドック］→［チャンピオンズ対戦配信キット］を開きます。<br>Check that the copied folder directly contains the matching DLL, `bin` and `data`. Start OBS and open **Docks → Champions Battle Broadcast Kit**.

ZIP 版を更新するときは OBS を終了し、手動配置したフォルダーを新しいものに置き換えます。解除するときはこのフォルダーだけを取り除きます。[OBS のプラグイン配置ガイド](https://obsproject.com/kb/legacy-plugin-developer-info)<br>
To update, quit OBS and replace the folder you copied. To uninstall, remove that folder. [OBS plugin locations](https://obsproject.com/kb/legacy-plugin-developer-info)

<a id="更新とアンインストール"></a>
<a id="update-and-uninstall"></a>
## 更新とアンインストール / Update and uninstall

- **更新**　OBS を終了し、新しいバージョンを同じ手順でインストールします。今日の勝敗・カウンター・見どころ・RTA タイマーの記録と設定は引き継がれます。<br>**Update** Quit OBS and install the new version the same way. Your records (today's tally, counters, highlights, the RTA timer) and settings are kept.
- **アンインストール（macOS）**　OBS を終了し、`~/Library/Application Support/obs-studio/plugins/` から `obs-champions-battle-broadcast-kit.plugin` を削除します。<br>**Uninstall on macOS** Quit OBS and delete `obs-champions-battle-broadcast-kit.plugin` from `~/Library/Application Support/obs-studio/plugins/`.
- **アンインストール（Windows EXE 版）**　OBS を終了し、Windows の設定にあるアプリ一覧から「Champions Battle Broadcast Kit」をアンインストールします。<br>**Uninstall on Windows (EXE)** Quit OBS and uninstall **Champions Battle Broadcast Kit** from the app list in Windows Settings.
- **記録の削除**　記録は OBS の `plugin_config/obs-champions-battle-broadcast-kit` フォルダーに残ります（macOS は `~/Library/Application Support/obs-studio/`、Windows は `%APPDATA%\obs-studio\` の中）。記録も消す場合は、このフォルダーを削除します。 事前にバックアップしてください。保存済みPNGは別の保存先に残ります。<br>**Delete records** Records stay in OBS's `plugin_config/obs-champions-battle-broadcast-kit` folder (on macOS under `~/Library/Application Support/obs-studio/`, on Windows under `%APPDATA%\obs-studio\`). Delete that folder too to remove them. Back up the folder first. Saved PNGs remain in their separate destination.
- **Stream Deck 用プラグイン**　Stream Deck アプリの［環境設定］→［プラグイン］から削除します。<br>**Stream Deck plugin** Remove it in the Stream Deck app under **Preferences → Plugins**.

<a id="初期設定"></a>
<a id="initial-setup"></a>
## 初期設定 / Initial setup

1. **配信シーンを作成します。** OBSの［ドック］→［チャンピオンズ対戦配信キット］→［設定・テスト］で［配信者用のシーンを作る］を押します。大会は［大会用のシーンを作る］を選びます。<br>**Create a scene.** In OBS, open **Docks → Champions Battle Broadcast Kit → Setup / Test**. Choose **Make a scene for streamers** or **Make a scene for tournaments**.
2. **入力を選びます。** Switchの映像が未登録なら［ソース］→［＋］→［映像キャプチャデバイス］で追加します。［ゲーム映像を選ぶ］で指定し、元映像は目のアイコンで非表示にします。「公開用ゲーム映像」は表示したままにします。<br>**Select the input.** If needed, add the Switch capture device via **Sources → + → Video Capture Device**. Select it under **Choose the game input**. Hide the raw source with the eye icon and leave **Public Game View** visible.
3. **配信映像を確認します。** ［設定・テスト］に「要確認 ○件」と表示された場合は、該当項目の案内に従って設定を修正します。「準備ができました」と表示されたら、OBS のプレビューで見せ合い画面から両チームの一覧が表示されること、名前モザイクが相手の名前に重なること、選択カバーが指定の範囲を覆うことを確認します。<br>**Check the output.** If **Setup / Test** shows items to check, follow the instructions for each item. Once it says **Ready**, use the OBS preview to confirm that both lists appear at Team Preview, the mosaic hides the opponent’s name and the cover hides the intended area.

キャプチャボードが選べない場合や、モザイクの位置がずれる場合の対処は、[OBS 操作ガイドの「トラブルシューティング」](docs/guide.ja.md#8-トラブルシューティング)にまとめています。<br>
If you cannot select the capture device or the mosaic is misaligned, see [Troubleshooting in the OBS guide](docs/guide.en.md#troubleshooting).

<a id="よくある質問"></a>
<a id="faq"></a>
## よくある質問 / FAQ

**別アプリや仮想カメラは必要ですか？**　通常の表示には不要です。OBSの中で動きます。Stream Deckや大会ソフトとの連携時だけ、別途WebSocketを設定します。<br>
**Do I need another app or Virtual Camera?** The overlay runs inside OBS. Enable WebSocket only for optional Stream Deck or tournament integrations.

**どこまで自動ですか？**　個人配信では両チームの6匹と自分の選出順を読み取ります。シングル・ダブルともに、相手の登場順をHP欄から読み取ります。勝敗は［本日の集計を開始］後、次の見せ合いに進む前に手入力します。<br>
**What is automatic?** On personal streams the kit reads both teams of six and your pick order. In Singles and Doubles, the kit reads opposing Pokémon from their HP bars. Start a tally and enter each result manually before the next Team Preview.

**6匹が空のままです。**　［設定・テスト］の［選出一覧］をオンにし、黒帯があれば［ゲーム画面の範囲を合わせる］で調整します。見せ合い中に［判定位置を確認］で枠を見比べてください。<br>
**Why are the slots empty?** Enable team lists in Setup / Test, adjust the game area to exclude borders and inspect the detection guides during Team Preview.

**相手の名前が見えます。**　配信中ならまず休憩シーンに切り替えます。元映像が非表示か、名前モザイクがオンかを確認し、位置を調整してテスト録画を見直します。自分の名前や観戦視点は保護しきれません。<br>
**A name is visible. What now?** Switch to a break scene immediately if live. Hide the raw feed, enable and align the mosaic and review a test recording. It does not protect your own name or reliably cover spectator views.

<a id="stream-deck-の接続設定任意"></a>
<a id="stream-deck-setup-optional"></a>
## Stream Deck の接続設定（任意） / Stream Deck setup (optional)

Stream Deck 用プラグインは別ファイルです。OBS 用インストーラーを導入したあと、以下の手順で接続します。<br>
Install the Stream Deck plugin separately after installing the OBS plugin.

| 日本語 / Japanese | 英語 / English |
| --- | --- |
| ![個人配信用のキー配置。相手の6匹を左に、勝敗の記録やカバーの切り替えを右と下に配置している](docs/images/ja/streamdeck-personal.png) | ![Personal Stream Deck layout with six opponent keys on the left and results and cover controls on the right and bottom](docs/images/en/streamdeck-personal.png) |

Elgato Stream Deck を使うと、手元のキーで相手の選出に印を付けたり、大会の得点を更新したりできます。キーには現在の得点やカバーのオン・オフが表示されます。15キー用には、個人配信と大会をページで切り替えるプロファイル「対戦配信 / Battle Broadcast」が付属します。<br>
Use the Elgato Stream Deck keys to mark opposing Pokémon or update tournament scores. The keys show the current scores and whether the cover is on. The included 15-key profile, **対戦配信 / Battle Broadcast**, has separate pages for personal streams and tournaments.

1. OBS の［ツール］→［WebSocket サーバー設定］でサーバーを有効にし、ポートとパスワードを確認します。<br>In OBS, enable the server under **Tools → WebSocket Server Settings**. Note the port and password.
2. Stream Deck アプリ（[7.1以降を推奨](docs/streamdeck.ja.md)）で `com.champions-battle-broadcast-kit.deck.streamDeckPlugin` を開きます。<br>Open `com.champions-battle-broadcast-kit.deck.streamDeckPlugin` with the Stream Deck app ([7.1 or later recommended](docs/streamdeck.en.md)).
3. Stream Deck アプリでキットのキーを選び、「OBS への接続」に接続先・ポート・パスワードを入力します。同じ PC で OBS を使う場合の接続先は `127.0.0.1` です。接続設定は各キーで共通です。<br>Select a kit key in the Stream Deck app. Under **OBS connection (all keys)**, enter the host, port and password. Use `127.0.0.1` when OBS runs on the same computer. All keys share these settings.

プリセットの実機への取り込みは未確認です。各ページのキー配置と個別の割り当て方は、[Stream Deck 操作ガイド](docs/streamdeck.ja.md)をご覧ください。<br>
Importing the preset on a physical device is still unverified. See the [Stream Deck guide](docs/streamdeck.en.md) for the layout of each page and how to assign keys individually.

<a id="運用例"></a>
<a id="example-workflows"></a>
## 運用例 / Example workflows

<a id="個人配信でランクバトルを配信する"></a>
<a id="stream-a-ranked-battle-series"></a>
### 個人配信でランクバトルを配信する / Stream a ranked battle series

新しい配信の準備では［個人配信］の［一括リセット…］で入力と集計を初期化できます。<br>
For a new broadcast, use **Personal Stream → Reset all…** to clear the previous inputs and totals.

配信者用シーンで、通算100勝を目指す企画を配信する例です。企画全体の勝数と、その日の対戦成績を配信画面に表示します。<br>
In this example, the streamer scene shows both the total wins in a 100-win challenge and today’s battle record.

<a id="配信前の準備"></a>
<a id="before-the-stream"></a>
#### 配信前の準備 / Before the stream

1. **企画名とカウンターを設定します。** ［個人配信］の［企画名］に「ランクバトル100勝チャレンジ」、［条件文］に「シングルバトルで通算100勝」と入力します。［カウンター名］は「通算勝数」にし、前回までの勝数があれば［値を訂正］で設定します。その日の成績を新しく集計する場合は、［本日の集計を開始］を押します。<br>**Set the title and counter.** In **Personal Stream**, enter “Ranked Battle 100-Win Challenge” under **Challenge title** and “Reach 100 wins in Singles” under **Rules**. Set **Counter name** to “Total wins”. Use **Correct value** to enter wins from earlier sessions. Select **Start today's tally** to start a fresh daily record.
2. **コメント欄を設定します。** YouTube は今回の配信 URL（YouTube Studio の予約配信画面の URL も可）、Twitch・Kick はチャンネル URL をコピーします。［個人配信］の［コメント欄］で［コピーした URL で表示］を押し、プレビューで表示を確認します。YouTube では配信ごとに URL を更新します。<br>**Connect chat.** Copy the YouTube livestream URL (the scheduled stream’s YouTube Studio URL also works) or your Twitch or Kick channel URL. Select **Personal Stream → Comments → Show copied URL** and check the preview. Update the YouTube URL for each stream.
3. **名前モザイクと選択カバーを確認します。** ドック上部の［名前モザイク］をオンにし、OBS のプレビューで相手のトレーナー名が隠れることを確認します。位置がずれている場合は、［設定・テスト］の［名前を隠す（個人配信）］で対象箇所の［合わせる］を押して調整します。［選択カバー］で［技選択欄だけ］を選び、［範囲を調整］でカバーの位置と大きさを指定します。交代先や選出も隠す場合は［ゲーム枠全体］を選びます。［見え方を試す］で配信前に確認できます。<br>**Check the mosaic and cover.** Turn on **Name mosaic** at the top of the dock and confirm in the OBS preview that it hides the opposing Trainer’s name. If needed, go to **Setup / Test → Hide names (personal stream)** and select **Adjust** for the affected area. Under **Selection cover**, choose **Move menu only** and use **Adjust area** to position and resize the cover. Choose **Whole game frame** to hide switches or team selection as well. Select **Preview** to test before going live.
4. **時間の表示を設定します。** 配信者用シーンには RTA タイマーが入っています。計測は［個人配信］→［RTAタイマー（経過時間）］→［開始］で始めます。現在時刻を表示する場合は、ソースの［プロパティ］→［表示モード］で［時計（現在時刻）］を選びます。<br>**Set the time display.** The streamer scene includes an RTA timer. Select **Personal Stream → RTA timer (elapsed time) → Start** to begin timing. To show the current time, open the source’s **Properties → Display mode** and select **Clock (local time)**.

<a id="対戦中の操作"></a>
<a id="during-battles"></a>
#### 対戦中の操作 / During battles

1. **選出一覧を確認します。** 見せ合い画面が表示されると、自分と相手の6匹が配信画面に並びます。選出確定後は、自分が選んだ3匹（ダブルは4匹）が先発から順に並びます。読み取り結果が誤っている場合は、OBS のホットキー［一覧を消去］を使うと、次の見せ合いまで空の枠に戻ります。<br>**Check both team lists.** Team Preview fills each side with six Pokémon. Once you confirm your picks, your three selected Pokémon (four in Doubles) appear first, starting with the lead. If the capture is wrong, use the **Clear lists** OBS hotkey to return to empty slots until the next Team Preview.
2. **選択中の情報をカバーで隠します。** 技や交代先を選び始める前にドック上部の［選択カバー］を押し、選択を終えたらもう一度押して解除します。交代先や選出画面を隠すときは、事前に［ゲーム枠全体］を設定してください。<br>**Hide your choices.** Press **Selection cover** at the top of the dock before choosing a move or switch. Press it again when done. Select **Whole game frame** in advance to hide switches or team selection.
3. **相手の選出を確認します。** シングル・ダブルともに相手のHP欄から初登場順に番号が付きます。誤った番号はドックの［相手の選出］で外し、正しい順に押し直します。ダブルで同時に認識した2匹は画面左から順に番号が付きます。<br>**Check opposing picks.** In Singles and Doubles, the kit numbers opposing Pokémon as they first appear in the HP bar. Under **Opp. picks** in the dock, clear incorrect marks and select the Pokémon in order. When two are recognized together, the one on the left gets the first number.
4. **見どころと対戦結果を記録します。** 振り返りたい場面では、配信中または録画中に［見どころを記録］を押します。各対戦が終わったら［勝ち］［負け］［引き分け］のいずれかを押し、その日の成績を更新します。この企画では、勝った対戦でカウンターの［+1］も押し、通算勝数を更新します。<br>**Record highlights and results.** Press **Save highlight** while streaming or recording to flag a moment for review. After each battle, press **Won**, **Lost** or **Draw** to update today’s record. For this challenge, also press **+1** on the counter after each win.

選択カバーの切り替えや相手の選出への印付けは、OBS の［設定］→［ホットキー］で「対戦配信」を検索し、キーに割り当てられます。Stream Deck から操作する場合は、個人配信用のページを使用します。[Stream Deck 操作ガイド](docs/streamdeck.ja.md)<br>
To assign keys for the cover or opponent marks, search for “Battle Broadcast” under **Settings → Hotkeys** in OBS. On Stream Deck, use the personal stream page. [Stream Deck guide](docs/streamdeck.en.md)

<a id="配信後のアーカイブ作成"></a>
<a id="prepare-the-archive"></a>
#### 配信後のアーカイブ作成 / Prepare the archive

ドックの［配信まとめ］で対象の配信または録画を選びます。［チャプターをコピー］と［テキストを保存］で「見どころ」「1戦目」「2戦目」の時刻付き一覧を利用できます。見出しの編集、開始時刻と勝敗付きの一覧、概要欄の下書きは［詳細］にあります。<br>
Select the stream or recording in **Stream Summary**. Use **Copy chapters** or **Save text** for timestamps labelled “Highlight”, “Battle 1”, “Battle 2” and so on. Open **Details** to edit titles, view battle start times with results or get a draft video description.

[個人配信の操作を画像で見る](docs/guide.ja.md#3-配信中の操作)<br>
[See the illustrated personal streaming guide](docs/guide.en.md#3-while-you-stream)

<a id="オフライン大会で準決勝を配信する"></a>
<a id="broadcast-a-best-of-three-semifinal"></a>
### オフライン大会で準決勝を配信する / Broadcast a best-of-three semifinal

BO3（2本先取）の準決勝を、1台の配信卓で進行する例です。新しい大会配信は［大会運営］の［一括リセット…］から始められます。試合ごとに対戦カードを準備し、運営の合図で配信画面を切り替えます。<br>
Run a BO3 semifinal (first to two wins) from one broadcast station. For a new tournament stream, start with **Tournament → Reset all…**. Prepare a card for each match and switch the broadcast on the organizer’s cue.

<a id="配信前の準備-1"></a>
<a id="before-the-stream-1"></a>
#### 配信前の準備 / Before the stream

1. **大会用シーンを作成し、映像を登録します。** 1台の配信用 OBSに左右の選手映像を別々に取り込み、［大会の映像入力（左・右・観戦）］で割り当てます。［選出一覧］では大会の読み取り方を選びます。ゲーム内の観戦視点を使う場合は観戦映像を追加します。[キャプチャ2台・会場プロジェクターでの設定手順](docs/guide.ja.md#5-大会での使い方)<br>**Create a tournament scene and assign feeds.** Add the two player feeds separately to one OBS instance. Assign them under **Tournament inputs (left, right, spectator)** and select tournament reading for **Team lists**. Add the spectator feed if you use the in-game spectator view. [Two capture devices and a venue projector](docs/guide.en.md#5-tournaments)
2. **大会名・部門名とコメント欄を設定します。** 必要に応じて、OBS の［ソース］→［＋］から［企画名・条件（対戦配信）］と［コメント欄（対戦配信）］を追加します。各ソースの［プロパティ］で、大会名と部門名、配信先の URL を設定します。<br>**Set the tournament name, division and chat.** If needed, use **Sources → +** in OBS to add **Challenge Title and Rules (Battle Broadcast)** and **Comments (Battle Broadcast)**. Enter the tournament name, division and stream URL in the respective source **Properties**.
3. **映像を隠す範囲を確認します。** 大会用シーンを作成した時点では［名前モザイク］はオフです。観戦視点では、名前モザイクをオンにしても対戦中の名前やメッセージに選手名が残る場合があります。選手名を伏せる場合は、使用する視点で見え方を事前に確認します。選出中のゲーム映像を隠す場合は、［選択カバー］の範囲を［ゲーム枠全体］に設定します。<br>**Check what viewers can see.** The tournament scene starts with **Name mosaic** off. In spectator view, names can remain visible during battle and in messages even with the mosaic on. Check each view you plan to use before streaming anonymously. Set **Selection cover** to **Whole game frame** to hide the game during team selection.

<a id="進行表から次の対戦カードを入力する"></a>
<a id="enter-the-next-match-from-a-spreadsheet"></a>
#### 進行表から次の対戦カードを入力する / Enter the next match from a spreadsheet

前の試合を配信している間に、［大会運営］の［次の試合（下書き）］を開きます。左右の選手名と試合形式は画面上で入力でき、ラウンド名も必要に応じて入力できます。表計算ソフトからまとめて入力する場合は、次の列順で1試合分を用意します。<br>
While the current match is on air, open **Tournament → Next match (draft)**. Enter the left and right players, format and optional round manually, or prepare one spreadsheet row with the columns in this order.

| 1列目 左の選手<br>1. Left player | 2列目 右の選手<br>2. Right player | 3列目 ラウンド<br>3. Round | 4列目 試合形式<br>4. Format |
| --- | --- | --- | --- |
| ミナト<br>Minato | ハルカ<br>Haruka | 準決勝<br>Semifinal | BO3 |

1. 表のデータ行で「ミナト」から「BO3」までの横4セルを選び、コピーします。見出しや他の試合の行は含めません。<br>Copy the four data cells from “Minato” through “BO3”. Exclude the headers and other matches.
2. ［次の試合（下書き）］の［左の選手］欄に貼り付けます。左に「ミナト」、右に「ハルカ」、ラウンドに「準決勝」、試合形式に「BO3（2本先取）」が入ります。1本先取の試合では4列目に「BO1」を指定します。<br>Paste into **Left player** under **Next match (draft)**. This fills in Minato on the left, Haruka on the right, Semifinal as the round and BO3 (first to two wins) as the format. For a single game, use BO1 in the fourth column.
3. 選手名だけを貼り付ける場合は、先頭の2セルをコピーします。ラウンドと試合形式には下書きの現在の値が残るため、試合に合わせて確認してください。<br>To paste names only, copy the first two cells. The draft keeps its current round and format, so check them for this match.

下書きは自動保存されます。入力内容を確認している間も、配信には現在の対戦カードが表示されます。<br>
The draft saves automatically. The current match card stays on air while you review the draft.

<a id="試合の開始と進行"></a>
<a id="start-and-run-the-match"></a>
#### 試合の開始と進行 / Start and run the match

1. **開始の合図で対戦カードを表示します。** ［次の試合を開始 ▶ 配信に出す］を押すと、選手名とラウンドが準決勝の内容に切り替わり、得点は 0–0 になります。座席と表示が逆の場合は、［配信中の試合］の［左右を入れ替える］を押すと、選手名と得点が一緒に入れ替わります。<br>**Show the card on cue.** Select **Start next match ▶ on air** to show the semifinal players and round with a 0–0 score. If the seating is reversed, select **Match on air → Swap sides** to swap both names and scores.
2. **選出一覧と配信映像を確認します。** 選手の見せ合い画面から、両選手のポケモンが配信画面に表示されます。会場の運用に応じて、選出中はドック上部の［選択カバー］をオンにし、映像を出す合図で解除します。［配信に使う映像］で［左の選手］［右の選手］［観戦］を選ぶと、登録済みの映像に切り替えられます。配信映像を観戦に切り替えても、選手映像を登録していれば、選出一覧の読み取りには引き続き選手映像を使用します。観戦映像だけで配信する場合は、選出一覧が正しく表示されるか事前に確認します。<br>**Check the lists and live feed.** The players’ Team Preview screens supply both teams. If required, turn on **Selection cover** at the top of the dock during team selection and remove it on cue. Under **Input on air**, choose **Left player**, **Right player** or **Spectator**. The lists continue to use the assigned player feeds when the spectator feed is on air. If you only have a spectator feed, check both lists before the event.
3. **1戦ごとの得点を更新します。** ミナトが第1戦に勝った場合は、ミナトの［＋1］を押し、1–0 と表示されたことを確認します。直前の加点は［直前の＋1を取り消す］で取り消せます。審判の裁定などで得点を修正する場合は、［得点を直す…］で左右の得点を入力し、［訂正を確定］を押します。<br>**Update the score after each game.** If Minato wins game one, press Minato’s **+1** and check that the score reads 1–0. Use **Undo +1** to reverse the last point. To apply a ruling, select **Fix score…**, enter both scores and press **Apply the correction**.
4. **見どころと試合結果を記録します。** 配信・録画中に振り返りたい場面があれば、［見どころを記録］を押します。どちらかが2本先取したら、大会側の手順で公式結果を登録します。配信終了後は［配信まとめ］で、見どころをチャプターとしてコピーしたり、［進行ログを保存］から CSVを出力したりできます。<br>**Record highlights and the result.** Press **Save highlight** during a stream or recording to flag a moment. Once a player wins two games, register the official result through the tournament’s own procedure. After the stream, use **Stream Summary** to copy highlights as chapters or select **Save event log** to export a CSV file.

Stream Deck の大会用ページでは、加点・取消・映像の切り替えをキーで操作できます。［次の試合を開始］キーは1秒長押しします。[大会運営の操作を画像で見る](docs/guide.ja.md#5-大会での使い方)<br>
Use the tournament page on Stream Deck to add or undo points and switch feeds. Hold **Start next match** for one second. [See the illustrated tournament guide](docs/guide.en.md#5-tournaments)

<a id="既知の制限"></a>
<a id="known-limitations"></a>
## 既知の制限 / Known limitations

ベータ版のため、配信の前に毎回 OBS のプレビューで表示を確認してください。<br>
This is a beta. Check the OBS preview before every broadcast.

- **Windows**　Windows 版は、まだ実機で動作を確認していません。<br>**Windows** The Windows build has not yet been tested on physical hardware.
- **ゲームの表示言語**　日本語以外の選出認識は試験対応です。検証用の映像を募集しています。対象の言語と場面は操作ガイドの［選出一覧］をご覧ください。 [日本語の操作ガイド](docs/guide.ja.md)<br>**Game language** Recognition in other game languages is experimental. See the team lists section for the languages and screens we have checked and the footage we are looking for. [English OBS guide](docs/guide.en.md)
- **選手視点では、自分の名前は表示されます。** 名前モザイクは、相手の名前欄に合わせてあります。<br>**Your own name stays visible in player view.** The mosaic is positioned over the opponent's name areas.
- **観戦視点**　名前モザイクは選手視点の位置に掛かります。観戦画面では、右の選手の名前が隠れるのは VS 画面だけで、対戦中の名前とメッセージは隠れません。確認に使ったのは、英語表示の公式ダブル配信のみです。<br>**Spectator view** The mosaic stays at the player-view positions. On the spectator screen it covers the right player's name only on the VS screen, not during battle or in battle messages. This was checked only against an official doubles broadcast with English text.
- **コメント欄**　2026年12月11日に YouTube・Twitch・Kick の実際のチャットで表示を確認しました。配信サイトがページの構成を変えると、背景・見出し・入力欄が表示される場合があります。特に Kick は構成の変更が多いため、崩れやすくなっています。<br>**Comments** Verified with live YouTube, Twitch, and Kick chats on December 11, 2026. If a platform changes its page, a background, headings, or the message box can appear. Kick changes its page structure most often.
- **Stream Deck のプロファイル**　付属プロファイルの実機への取り込みと、MK.2 以外の15キーの機種での取り込みは、まだ確認していません。<br>**Stream Deck profile** Importing the bundled profile on a physical device, and on 15-key models other than the MK.2, is not yet verified.

<a id="個人情報の取り扱い"></a>
<a id="privacy"></a>
## 個人情報の取り扱い / Privacy

利用統計は収集しません。判定はPC上で行い、記録と対戦画像は指定先に保存します。コメント欄は指定先に接続し、任意のWebSocket連携では接続先と選出画像や得点などをやり取りします。相手名の画像保存を有効にすると、配信用モザイクを掛けてもPNGには元の名前が入ります。<br>
There is no usage telemetry. Detection runs locally. Records and PNGs are written to their configured locations. Chat connects to the specified site. Optional WebSocket integrations can exchange team images and scores with connected clients. If you enable opponent names in PNGs, the original name appears even with the stream mosaic enabled.

<a id="操作ガイドお問い合わせ"></a>
<a id="guides-and-support"></a>
## 操作ガイド・お問い合わせ / Guides and support

| ガイド<br>Guide | 日本語<br>Japanese | 英語<br>English |
| --- | --- | --- |
| OBS の初期設定、配信中の操作、大会進行、配信後のチャプター作成<br>OBS setup, live controls, tournament operation and post-stream chapters | [OBS 操作ガイド](docs/guide.ja.md)<br>[OBS guide (Japanese)](docs/guide.ja.md) | [OBS 操作ガイド（英語）](docs/guide.en.md)<br>[OBS guide](docs/guide.en.md) |
| Stream Deck の接続設定とキー配置<br>Stream Deck setup and key layout | [Stream Deck 操作ガイド](docs/streamdeck.ja.md)<br>[Stream Deck guide (Japanese)](docs/streamdeck.ja.md) | [Stream Deck 操作ガイド（英語）](docs/streamdeck.en.md)<br>[Stream Deck guide](docs/streamdeck.en.md) |

[不具合を報告](https://github.com/turzzy/obs-champions-battle-broadcast-kit/issues/new?template=bug_report.yml) · [機能を要望](https://github.com/turzzy/obs-champions-battle-broadcast-kit/issues/new?template=feature_request.yml) · [セキュリティ報告](SECURITY.md) · [開発者のはてなブログ「ポケモン対戦の教科書」](https://turzzy-poke.hatenablog.com/) · [対戦の振り返り方](https://turzzy-poke.hatenablog.com/entry/improvement-and-review)<br>
[Report a bug](https://github.com/turzzy/obs-champions-battle-broadcast-kit/issues/new?template=bug_report.yml) · [Request a feature](https://github.com/turzzy/obs-champions-battle-broadcast-kit/issues/new?template=feature_request.yml) · [Security](SECURITY.md) · [Developer’s Hatena Blog (Japanese)](https://turzzy-poke.hatenablog.com/) · [How to review a battle (Japanese)](https://turzzy-poke.hatenablog.com/entry/improvement-and-review)

報告には取得したファイル名（ベータ番号）、OS、OBSの版、再現手順と実際の表示を添えてください。配信キー、パスワード、名前、個人のパス、未編集のログは公開しないでください。<br>
Include the downloaded filename (beta number), OS, OBS version, steps and actual behavior. Keep stream keys, passwords, names, personal paths and raw logs private.

<a id="開発へのご支援"></a>
<a id="support-development"></a>
## 開発へのご支援 / Support development

本キットはすべての機能を無料でご利用いただけます。継続的な開発と動作検証のため、開発費や機材のご支援を受け付けています。<br>
All features are free. If you’d like to help with development and testing, you can support the project in two ways.

- [Ko-fi で開発費を支援する](https://ko-fi.com/turzzy)<br>[Contribute to development costs on Ko-fi](https://ko-fi.com/turzzy)
- [Amazon のほしい物リストから機材を贈る](https://www.amazon.jp/hz/wishlist/ls/2FGFGFDEY1FQM?ref_=wl_share)<br>[Send equipment from the Amazon Japan wish list](https://www.amazon.jp/hz/wishlist/ls/2FGFGFDEY1FQM?ref_=wl_share)

Ko-fi はドックの［設定・テスト］→［このプラグインについて］からも開けます。<br>
You can also open Ko-fi from **Setup / Test → About this plugin** in the OBS dock.

<a id="ライセンス"></a>
<a id="license"></a>
## ライセンス / License

Copyright © 2026 turzzy および各貢献者（本プロジェクトの独自部分）。<br>
Copyright © 2026 turzzy and contributors for original project work.

本キットの独自コードは GNU General Public License version 2（GPL-2.0）の条件で利用、改変、再配布できます。第三者のコンポーネントには、それぞれのライセンスが適用されます。配布版に対応するソースコードは、同じバージョンのリリースページから取得してください。 [GPL v2 全文](LICENSE) · [第三者ライセンス一覧](THIRD-PARTY-NOTICES.md) · [リリース一覧](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases)<br>
You may use, modify, and redistribute the kit's original code under the GNU General Public License version 2 (GPL-2.0). Third-party components carry their own licenses. To obtain the source code corresponding to a binary, use the release page for that version. [GPL v2 text](LICENSE) · [Third-party notices](THIRD-PARTY-NOTICES.md) · [Releases](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases)

<a id="保証サポート"></a>
<a id="warranty-and-support"></a>
### 保証・サポート / Warranty and support

本キットは、適用される法令が認める範囲で、現状有姿・無保証で提供します。特定の配信環境での動作、検出の正確性、配信や録画の継続、記録の保存を保証しません。保証の否認と責任の制限は GPL v2 第11条・第12条に従います。法令で制限できない利用者の権利と提供者の責任には、当該法令が適用されます。 [GPL v2 全文](LICENSE)<br>
The kit is provided as is, without warranty, to the extent permitted by applicable law. The project makes no guarantee of compatibility with a particular streaming setup, detection accuracy, uninterrupted streaming or recording, or retention of records. The warranty disclaimer and limitation of liability follow sections 11 and 12 of GPL v2. Rights and liabilities that applicable law makes non-waivable remain in effect. [GPL v2 text](LICENSE)

ご支援は任意です。ご支援に伴う個別サポート、修正、更新の提供は約束していません。<br>
Contributions are voluntary and carry no commitment to provide individual support, fixes, or updates.

<a id="第三者の権利と配信大会"></a>
<a id="third-party-rights-streaming-and-tournaments"></a>
### 第三者の権利と配信・大会 / Third-party rights, streaming, and tournaments

本キットは独立した非公式のファン製ツールです。任天堂、株式会社ポケモン、クリーチャーズ、ゲームフリーク、OBS Project、Elgato、Corsair との提携、公認、後援はありません。本文中のゲーム名や製品名は、対応対象を示すために使用しており、第三者の商標・著作物に関する権利は各権利者に帰属します。<br>
This is an independent, unofficial fan project. It has no affiliation with, endorsement by, or sponsorship from Nintendo, The Pokémon Company, Creatures, GAME FREAK, the OBS Project, Elgato, or Corsair. Game and product names identify what the kit works with. Rights to third-party trademarks and copyrighted works remain with their respective holders.

本キットのライセンスの対象は本キットのコードです。ゲーム映像、音楽、ロゴ、配信素材などの第三者コンテンツの利用・配信・収益化は、各権利者と配信先の条件に従ってください。大会を主催・配信する場合は大会向けのガイドラインも確認してください。 [公式の配信ガイドライン](https://www.pokemonchampions.jp/ja/streaming_guideline/) · [公式のイベントガイドライン](https://www.pokemonchampions.jp/ja/event_guideline/)<br>
The kit's license covers its code. Use, broadcast, and monetization of game footage, music, logos, and other third-party content are subject to the terms of the respective rights holders and the streaming platform. If you organize or broadcast a tournament, also check the event guidelines. [Official streaming guidelines (Japanese)](https://www.pokemonchampions.jp/ja/streaming_guideline/) · [Official event guidelines (Japanese)](https://www.pokemonchampions.jp/ja/event_guideline/)
