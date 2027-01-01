# 更新履歴 / Changelog

## 0.11.0 Beta 8

[配布ファイル / Assets](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases/tag/0.11.0-beta8) · [操作ガイド](docs/guide.ja.md#feature-marks) · [Guide](docs/guide.en.md#feature-marks)

ダブルでも相手の左右のHP欄から、初めて場に出た順に1〜4の番号を付けます。同時に認識した場合は画面左が先です。名前とアイコンの変化からメガシンカを推定し、画像と黄色のMで表示します。ドックで番号を押し直したり、番号付きのアイコンを右クリックしてMを切り替えたりできます。

In Doubles, both opposing HP bars now determine the order of first appearance (1–4). Simultaneous detections are numbered from left to right. A changed portrait with the same name can trigger a Mega Evolution badge and updated image. Click to adjust marks or right-click a numbered icon to toggle the M.

## 0.11.0 Beta 7

[配布ファイル / Assets](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases/tag/0.11.0-beta7)

[相手の選出の操作ガイド](docs/guide.ja.md#feature-marks) · [Opponent picks guide](docs/guide.en.md#feature-marks)

シングルではHP欄のアイコンから相手の初登場順を自動表示します。ドック、ホットキー、Stream Deckで番号を修正できます。日本語のメガシンカ表示を確認できると画像が切り替わり、黄色のMが付きます。通常の見せ合い画面から映像の倍率と位置を試合ごとに補正します。ダブルの印付けは手動です。「へんしん」は自動判定の対象外です。<br>
In singles, the kit numbers opposing Pokémon as they first appear in the HP bar. Correct the order from the dock, hotkeys or Stream Deck. Japanese Mega Evolution messages can trigger an updated portrait and a yellow M. The kit estimates scale and position at each standard Team Preview. Doubles use manual marks. Transform is unsupported.

## 0.11.0 Beta 6

[2026-12-13 JST · 配布ファイル / Assets](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases/tag/0.11.0-beta6)

[対戦履歴の使い方](docs/guide.ja.md#feature-battle-history) · [PNG guide](docs/guide.en.md#feature-battle-history)

個人配信で勝敗を入力すると、構築・選出・勝敗を1枚のPNGに保存できます。保存先を選択でき、対戦相手の名前は初期設定では保存されません。<br>
Personal streams can now save a PNG of both teams, pick order, marked opponents and the result. Choose where to save it. The opponent’s name is excluded by default.

## 0.11.0 Beta 5

[2026-12-13 JST · 配布ファイル / Assets](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases/tag/0.11.0-beta5)

チャンピオンズ対戦配信キットの初回配布版です。OBS Studio の表示言語に応じて日本語または英語で利用できます。<br>
This is the first distribution of Champions Battle Broadcast Kit. The interface follows the OBS Studio language and is available in Japanese and English.

| 機能 / Feature | 概要 / Summary |
| --- | --- |
| 配信シーン<br>Broadcast scenes | 個人配信と大会用のシーンを作成し、名前モザイクや技選択欄・ゲーム全体のカバーを設定できます。<br>Create personal or tournament scenes, mask the opponent’s name and configure separate covers for the move menu and full game frame. |
| 選出一覧<br>Team lists | 両チームの6匹を表示します。個人配信では確定した選出順と、読み取れた味方の持ち物も表示します。日本語以外の認識は試験対応です。<br>Show both teams of six. Personal streams also show confirmed pick order and captured held items. Recognition in languages other than Japanese is experimental. |
| 個人配信<br>Personal streams | 企画名、カウンター、勝敗、RTA タイマーまたは時計を表示し、コメント欄を追加できます。<br>Display a challenge title, counter, results, elapsed time or local time and a live chat overlay. |
| 大会運営<br>Tournaments | 次戦の下書き、BO1・BO3 の得点管理、左選手・右選手・観戦の映像切り替えに対応します。<br>Prepare the next match, score BO1 or BO3 sets and switch between both player feeds and a spectator feed. |
| 配信まとめ<br>Stream Summary | 見どころと勝敗入力時の時刻をまとめてコピーし、チャプターや進行ログを保存できます。<br>Copy highlights and numbered battle timestamps, save chapters and export an event log. |
| 操作<br>Controls | OBS のホットキーと Stream Deck に対応し、15キー用の2ページのプロファイルが付属します。<br>Use OBS hotkeys or Stream Deck with the included two-page profile for 15-key devices. |

Windows x64 は EXE と ZIP、macOS は Apple シリコン・Intel 共通の PKG を配布しています。Stream Deck 用プラグインは別途インストールしてください。<br>
Windows x64 is available as an EXE installer or ZIP archive. The universal macOS PKG supports Apple silicon and Intel. Install the Stream Deck plugin separately.

[導入手順 / Installation](README.md#installation) · [機能一覧 / Features](README.md#features) · [既知の制限 / Known limitations](README.md#known-limitations)
