# Champions Battle Broadcast Kit

A free, unofficial OBS Studio overlay for Pokémon Champions. Show both teams automatically at Team Preview and save your picks and result as a PNG when you log a battle.

**[Download the latest build, including betas](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases)** · [0.11.0 Beta 8 assets](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases/tag/0.11.0-beta8) · [Changelog](CHANGELOG.md)

**Beta 8** · In Doubles, the kit now numbers opponents **1, 2, 3, 4** in order of first appearance. You can correct the order manually. [Mega Evolution and capture alignment](docs/guide.en.md#feature-marks)

[Windows x64 EXE](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases/download/0.11.0-beta8/obs-champions-battle-broadcast-kit-0.11.0-beta8-windows-x64-setup.exe) · [Windows x64 ZIP](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases/download/0.11.0-beta8/obs-champions-battle-broadcast-kit-0.11.0-beta8-windows-x64.zip) · [macOS PKG](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases/download/0.11.0-beta8/obs-champions-battle-broadcast-kit-0.11.0-beta8-macos-universal.pkg) · [Stream Deck](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases/download/0.11.0-beta8/com.champions-battle-broadcast-kit.deck.streamDeckPlugin) · [SHA-256](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases/download/0.11.0-beta8/CHECKSUMS.txt)

**OBS 31+ and a Switch capture feed** | Windows 10/11 x64 (EXE / ZIP, Beta 7 launch tested in a Windows 11 VM) or macOS 12+ (PKG, check OBS compatibility). [Requirements](#requirements)

Quit OBS → install the file for your OS under Assets → open the kit in Docks and create a scene in Setup / Test. [Installation](#installation) · [Initial setup](#initial-setup) · [FAQ](#faq) · [日本語](README.ja.md)

![Personal stream with the title and results above the game, sample chat on the right and both teams below](docs/images/en/stream-personal.jpg)

Figure 1. OBS output using test footage with shapes and fictional names and chat. For tournaments you can switch player names, scores and feeds.

## Features

Select a feature to open its instructions in the guide.

### Personal and tournament streams

| Feature | What you can do |
| --- | --- |
| [Scene setup and checks](docs/guide.en.md#feature-setup) | Create a personal or tournament layout, assign roles to existing scenes and check for exposed raw feeds. |
| [Game audio](docs/guide.en.md#feature-audio) | Play audio from the selected game feed or turn it off when using a separate audio source. |
| [Name mosaic](docs/guide.en.md#feature-mosaic) | Mask the opponent’s name at preview, confirmation, battle status, messages and results. Adjust each area separately. |
| [Selection cover](docs/guide.en.md#feature-cover) | Set separate images, silent video loops or transparent covers for the move menu and whole game. Preview and toggle them on cue. |
| [Team lists](docs/guide.en.md#feature-teams) | Show both teams of six. Confirmed picks move to the front in order, three in Singles or four in Doubles. |
| [Detection and layout](docs/guide.en.md#feature-alignment) | Check the game area and detection guides. Choose a row, a column, two rows or three rows per team and dim unselected slots. |
| [Game languages](docs/guide.en.md#feature-languages) | Verified in Japanese. Other languages are experimental. Sample footage is welcome. |
| [Live chat](docs/guide.en.md#feature-chat) | Show YouTube, Twitch or Kick chat from a stream or channel URL. Use overlay URLs for TwitCasting and chat viewers. |
| [Title and rules](docs/guide.en.md#feature-title) | Show a challenge and its rules or an event and division. The bar stays visible when blank. |
| [Appearance](docs/guide.en.md#feature-style) | Change bar width without stretching text. Customize fonts, colours, frames and background images per source. |
| [Hotkeys](docs/guide.en.md#feature-hotkeys) | Bind 19 actions including masks, covers, marks, list clearing, results, points and highlights. |
| [Stream Deck controls](docs/streamdeck.en.md) | Use keys with live status, a two-page 15-key profile for personal and tournament use, or custom assignments. |
| [Reset for a new stream](docs/guide.en.md#feature-reset) | Reset personal, tournament or summary settings by tab, or keep existing values to continue a series. |

The mosaic and selection cover apply to OBS output. You can hide information on stream, in recordings and on the venue screen while players see the full game on their own TVs.

**To show chat and a title at a tournament**, select the tournament scene. Under **Sources → +** in OBS, add **Comments (Battle Broadcast)**, **Challenge Title and Rules (Battle Broadcast)** or both. Enter the chat URL, title and rules in the respective source **Properties**. The streamer scene includes both sources by default.

### Personal stream tools

Keep a post-battle record alongside the overlays you use during play.

| Feature | What you can do |
| --- | --- |
| [Held items](docs/guide.en.md#feature-items) | Show captured item icons on your Pokémon and keep each item with its holder when picks reorder. |
| [Opponent marks](docs/guide.en.md#feature-marks) | Singles and Doubles automatically show the order of appearance and a yellow M for Mega Evolution. Correct marks manually. |
| [Counter](docs/guide.en.md#feature-counter) | Name a running total, increment it or correct its value. |
| [Today’s record](docs/guide.en.md#feature-record) | Track wins, losses and draws. Undo the last entry, correct totals or start a fresh tally. |
| [Battle history (PNG)](docs/guide.en.md#feature-battle-history) | Save each result, local time, record, both teams, your picks and marked opponents in one image. Choose a folder. Opponent names are off by default. |
| [RTA timer and clock](docs/guide.en.md#feature-timer) | Time runs beyond 24 hours, pause or resume from a set value, or show the computer’s local time. |

**Battle images** are saved as PNGs in the `CBKit` folder in Pictures when you log a result. To change the folder or turn off automatic saving, open **Personal Stream → Today’s Record**. Opponent names are excluded by default.

![A saved battle image. Blue numbers show your picks in order. Red numbers show the opposing Pokémon you marked.](docs/images/en/battle-history.png)

### Offline tournament tools

![Tournament stream with player names and scores above the game and both teams below](docs/images/en/stream-tournament.jpg)

| Feature | What you can do |
| --- | --- |
| [Tournament feeds](docs/guide.en.md#feature-inputs) | Read both players’ teams in one OBS instance and send the broadcast to a venue projector. |
| [Feed switching](docs/guide.en.md#feature-views) | Switch between either player and a separate spectator feed while reading both player inputs. |
| [Next-match draft](docs/guide.en.md#feature-draft) | Type or paste players, round and format. The draft saves automatically and goes live on cue. |
| [Match card](docs/guide.en.md#feature-scores) | Show an empty card before a match. Score BO1 or BO3, undo points, correct scores and swap sides. |
| [Tournament integration](docs/guide.en.md#feature-external) | Receive drafts and scores from compatible software. Choose local or external scoring. |

### Chapters and export

| Feature | What you can do |
| --- | --- |
| [Highlights](docs/guide.en.md#feature-highlights) | Mark a moment while streaming or recording. Supported recordings also get an embedded chapter. |
| [Automatic timestamps](docs/guide.en.md#feature-automatic) | Automatically log match starts and switches to scenes with assigned roles. |
| [Stream Summary](docs/guide.en.md#feature-chapters) | Copy highlights and numbered battle timestamps for YouTube or save them as a text file. |
| [Chapter editing](docs/guide.en.md#feature-edit) | Choose which entries to use, edit titles and offset timestamps after trimming the video. |
| [History and export](docs/guide.en.md#feature-export) | Reopen a stream or recording, copy a description draft or battle times with results, and export a CSV event log. |

The sample screens use shapes for Pokémon and fictional chat messages on the right of the personal stream.

## Requirements

| Component | Requirement |
| --- | --- |
| OBS Studio | Version 31 or later. The current beta was checked with OBS 33.0.3 on macOS. The kit's interface is Japanese when OBS is set to Japanese and English otherwise. |
| macOS | The kit targets 12+ (Apple silicon and Intel). Your Mac must also support the installed OBS version. [On macOS 12, use OBS 32.1.2 or earlier](https://obsproject.com/kb/macos-versions). |
| Windows | Windows 10 or 11 (x64). Beta 7 installation and dock display were tested in OBS 33.1.0 on a Windows 11 VM. Physical hardware remains untested. |
| Game input | The Nintendo Switch version of *Pokémon Champions*, captured at 1920×1080 or 1280×720 in a 16:9 frame. Team recognition was verified with Japanese player-view recordings. Other game languages have experimental support. The name-mosaic positions were measured on the Japanese display. Check them in the preview if you play in another language. |

<a id="install"></a>

## Installation

Choose the package for your operating system on the [Releases page](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases).

**First install** Open the top release and expand Assets. Choose one EXE or PKG. Skip Source code, `-source.tar.gz` and the optional Stream Deck download for basic use. The Windows EXE is unsigned. The macOS PKG is unsigned and not notarized.

Only open files from a source you trust. To check your file, open the same release’s `CHECKSUMS.txt`. In the download folder, run `Get-FileHash -Algorithm SHA256 "filename"` in PowerShell or `shasum -a 256 "filename"` in Mac Terminal, replacing the quoted name with your file’s name. Stop if the value differs from the matching line.

<a id="macos"></a>

### Install on macOS

**First-install warning.** The macOS installer has no Developer ID signature or Apple notarization. When you first open the `.pkg`, macOS may say it cannot verify the developer and block installation.

1. Quit OBS Studio. Open the installer whose name ends in `-macos-universal.pkg`.
2. If macOS blocks it, verify that you downloaded the `.pkg` from this project's Releases page. Choose **System Settings → Privacy & Security → Open Anyway**. On macOS 12, look under **System Preferences → Security & Privacy → General**. Follow the installer instructions once it opens. [Apple's instructions](https://support.apple.com/en-us/102445)
3. Start OBS Studio and open **Docks → Champions Battle Broadcast Kit**.

<a id="windows"></a>

### Install on Windows

Use the **EXE installer** for guided setup or the **ZIP archive** for manual installation.

#### Installer (EXE)

1. Quit OBS Studio and open the installer whose name ends in `-windows-x64-setup.exe`.
2. Approve administrator access if prompted and follow the wizard. It opens in Japanese when the Windows display language is Japanese and in English for all other display languages.
3. Start OBS Studio and open **Docks → Champions Battle Broadcast Kit**.

#### Manual installation (ZIP)

1. Quit OBS and use **Extract All** on the `-windows-x64.zip` file.
2. Copy the entire `obs-champions-battle-broadcast-kit` folder into `C:\ProgramData\obs-studio\plugins\` for a regular installation. For portable OBS 33 or later, use the `plugins\` folder in the root of the portable installation.
3. Check that the copied folder directly contains the matching DLL, `bin` and `data`. Start OBS and open **Docks → Champions Battle Broadcast Kit**.

To update, quit OBS and replace the folder you copied. To uninstall, remove that folder. [OBS plugin locations](https://obsproject.com/kb/legacy-plugin-developer-info)

## Update and uninstall

- **Update** Quit OBS and install the new version the same way. Your records (today's tally, counters, highlights, the RTA timer) and settings are kept.
- **Uninstall on macOS** Quit OBS and delete `obs-champions-battle-broadcast-kit.plugin` from `~/Library/Application Support/obs-studio/plugins/`.
- **Uninstall on Windows (EXE)** Quit OBS and uninstall **Champions Battle Broadcast Kit** from the app list in Windows Settings.
- **Delete records** Records stay in OBS's `plugin_config/obs-champions-battle-broadcast-kit` folder (on macOS under `~/Library/Application Support/obs-studio/`, on Windows under `%APPDATA%\obs-studio\`). Delete that folder too to remove them. Back up the folder first. Saved PNGs remain in their separate destination.
- **Stream Deck plugin** Remove it in the Stream Deck app under **Preferences → Plugins**.

## Initial setup

1. **Create a scene.** In OBS, open **Docks → Champions Battle Broadcast Kit → Setup / Test**. Choose **Make a scene for streamers** or **Make a scene for tournaments**.
2. **Select the input.** If needed, add the Switch capture device via **Sources → + → Video Capture Device**. Select it under **Choose the game input**. Hide the raw source with the eye icon and leave **Public Game View** visible.
3. **Check the output.** If **Setup / Test** shows items to check, follow the instructions for each item. Once it says **Ready**, use the OBS preview to confirm that both lists appear at Team Preview, the mosaic hides the opponent’s name and the cover hides the intended area.

If you cannot select the capture device or the mosaic is misaligned, see [Troubleshooting in the OBS guide](docs/guide.en.md#troubleshooting).

## FAQ

**Do I need another app or Virtual Camera?** The overlay runs inside OBS. Enable WebSocket only for optional Stream Deck or tournament integrations.

**What is automatic?** On personal streams the kit reads both teams of six and your pick order. In Singles and Doubles, the kit reads opposing Pokémon from their HP bars. Start a tally and enter each result manually before the next Team Preview.

**Why are the slots empty?** Enable team lists in Setup / Test, adjust the game area to exclude borders and inspect the detection guides during Team Preview.

**A name is visible. What now?** Switch to a break scene immediately if live. Hide the raw feed, enable and align the mosaic and review a test recording. It does not protect your own name or reliably cover spectator views.

## Stream Deck setup (optional)

Install the Stream Deck plugin separately after installing the OBS plugin.

![Personal Stream Deck layout with six opponent keys on the left and results and cover controls on the right and bottom](docs/images/en/streamdeck-personal.png)

Use the Elgato Stream Deck keys to mark opposing Pokémon or update tournament scores. The keys show the current scores and whether the cover is on. The included 15-key profile, **対戦配信 / Battle Broadcast**, has separate pages for personal streams and tournaments.

1. In OBS, enable the server under **Tools → WebSocket Server Settings**. Note the port and password.
2. Open `com.champions-battle-broadcast-kit.deck.streamDeckPlugin` with the Stream Deck app ([7.1 or later recommended](docs/streamdeck.en.md)).
3. Select a kit key in the Stream Deck app. Under **OBS connection (all keys)**, enter the host, port and password. Use `127.0.0.1` when OBS runs on the same computer. All keys share these settings.

Importing the preset on a physical device is still unverified. See the [Stream Deck guide](docs/streamdeck.en.md) for the layout of each page and how to assign keys individually.

## Example workflows

### Stream a ranked battle series

For a new broadcast, use **Personal Stream → Reset all…** to clear the previous inputs and totals.

In this example, the streamer scene shows both the total wins in a 100-win challenge and today’s battle record.

#### Before the stream

1. **Set the title and counter.** In **Personal Stream**, enter “Ranked Battle 100-Win Challenge” under **Challenge title** and “Reach 100 wins in Singles” under **Rules**. Set **Counter name** to “Total wins”. Use **Correct value** to enter wins from earlier sessions. Select **Start today's tally** to start a fresh daily record.
2. **Connect chat.** Copy the YouTube livestream URL (the scheduled stream’s YouTube Studio URL also works) or your Twitch or Kick channel URL. Select **Personal Stream → Comments → Show copied URL** and check the preview. Update the YouTube URL for each stream.
3. **Check the mosaic and cover.** Turn on **Name mosaic** at the top of the dock and confirm in the OBS preview that it hides the opposing Trainer’s name. If needed, go to **Setup / Test → Hide names (personal stream)** and select **Adjust** for the affected area. Under **Selection cover**, choose **Move menu only** and use **Adjust area** to position and resize the cover. Choose **Whole game frame** to hide switches or team selection as well. Select **Preview** to test before going live.
4. **Set the time display.** The streamer scene includes an RTA timer. Select **Personal Stream → RTA timer (elapsed time) → Start** to begin timing. To show the current time, open the source’s **Properties → Display mode** and select **Clock (local time)**.

#### During battles

1. **Check both team lists.** Team Preview fills each side with six Pokémon. Once you confirm your picks, your three selected Pokémon (four in Doubles) appear first, starting with the lead. If the capture is wrong, use the **Clear lists** OBS hotkey to return to empty slots until the next Team Preview.
2. **Hide your choices.** Press **Selection cover** at the top of the dock before choosing a move or switch. Press it again when done. Select **Whole game frame** in advance to hide switches or team selection.
3. **Check opposing picks.** In Singles and Doubles, the kit numbers opposing Pokémon as they first appear in the HP bar. Under **Opp. picks** in the dock, clear incorrect marks and select the Pokémon in order. When two are recognized together, the one on the left gets the first number.
4. **Record highlights and results.** Press **Save highlight** while streaming or recording to flag a moment for review. After each battle, press **Won**, **Lost** or **Draw** to update today’s record. For this challenge, also press **+1** on the counter after each win.

To assign keys for the cover or opponent marks, search for “Battle Broadcast” under **Settings → Hotkeys** in OBS. On Stream Deck, use the personal stream page. [Stream Deck guide](docs/streamdeck.en.md)

#### Prepare the archive

Select the stream or recording in **Stream Summary**. Use **Copy chapters** or **Save text** for timestamps labelled “Highlight”, “Battle 1”, “Battle 2” and so on. Open **Details** to edit titles, view battle start times with results or get a draft video description.

[See the illustrated personal streaming guide](docs/guide.en.md#3-while-you-stream)

### Broadcast a best-of-three semifinal

Run a BO3 semifinal (first to two wins) from one broadcast station. For a new tournament stream, start with **Tournament → Reset all…**. Prepare a card for each match and switch the broadcast on the organizer’s cue.

#### Before the stream

1. **Create a tournament scene and assign feeds.** Add the two player feeds separately to one OBS instance. Assign them under **Tournament inputs (left, right, spectator)** and select tournament reading for **Team lists**. Add the spectator feed if you use the in-game spectator view. [Two capture devices and a venue projector](docs/guide.en.md#5-tournaments)
2. **Set the tournament name, division and chat.** If needed, use **Sources → +** in OBS to add **Challenge Title and Rules (Battle Broadcast)** and **Comments (Battle Broadcast)**. Enter the tournament name, division and stream URL in the respective source **Properties**.
3. **Check what viewers can see.** The tournament scene starts with **Name mosaic** off. In spectator view, names can remain visible during battle and in messages even with the mosaic on. Check each view you plan to use before streaming anonymously. Set **Selection cover** to **Whole game frame** to hide the game during team selection.

#### Enter the next match from a spreadsheet

While the current match is on air, open **Tournament → Next match (draft)**. Enter the left and right players, format and optional round manually, or prepare one spreadsheet row with the columns in this order.

| 1. Left player | 2. Right player | 3. Round | 4. Format |
| --- | --- | --- | --- |
| Minato | Haruka | Semifinal | BO3 |

1. Copy the four data cells from “Minato” through “BO3”. Exclude the headers and other matches.
2. Paste into **Left player** under **Next match (draft)**. This fills in Minato on the left, Haruka on the right, Semifinal as the round and BO3 (first to two wins) as the format. For a single game, use BO1 in the fourth column.
3. To paste names only, copy the first two cells. The draft keeps its current round and format, so check them for this match.

The draft saves automatically. The current match card stays on air while you review the draft.

#### Start and run the match

1. **Show the card on cue.** Select **Start next match ▶ on air** to show the semifinal players and round with a 0–0 score. If the seating is reversed, select **Match on air → Swap sides** to swap both names and scores.
2. **Check the lists and live feed.** The players’ Team Preview screens supply both teams. If required, turn on **Selection cover** at the top of the dock during team selection and remove it on cue. Under **Input on air**, choose **Left player**, **Right player** or **Spectator**. The lists continue to use the assigned player feeds when the spectator feed is on air. If you only have a spectator feed, check both lists before the event.
3. **Update the score after each game.** If Minato wins game one, press Minato’s **+1** and check that the score reads 1–0. Use **Undo +1** to reverse the last point. To apply a ruling, select **Fix score…**, enter both scores and press **Apply the correction**.
4. **Record highlights and the result.** Press **Save highlight** during a stream or recording to flag a moment. Once a player wins two games, register the official result through the tournament’s own procedure. After the stream, use **Stream Summary** to copy highlights as chapters or select **Save event log** to export a CSV file.

Use the tournament page on Stream Deck to add or undo points and switch feeds. Hold **Start next match** for one second. [See the illustrated tournament guide](docs/guide.en.md#5-tournaments)

## Known limitations

This is a beta. Check the OBS preview before every broadcast.

- **Windows** The Windows build has not yet been tested on physical hardware.
- **Game language** Recognition in other game languages is experimental. See the team lists section for the languages and screens we have checked and the footage we are looking for. [English OBS guide](docs/guide.en.md)
- **Your own name stays visible in player view.** The mosaic is positioned over the opponent's name areas.
- **Spectator view** The mosaic stays at the player-view positions. On the spectator screen it covers the right player's name only on the VS screen, not during battle or in battle messages. This was checked only against an official doubles broadcast with English text.
- **Comments** Verified with live YouTube, Twitch, and Kick chats on December 11, 2026. If a platform changes its page, a background, headings, or the message box can appear. Kick changes its page structure most often.
- **Stream Deck profile** Importing the bundled profile on a physical device, and on 15-key models other than the MK.2, is not yet verified.

## Privacy

There is no usage telemetry. Detection runs locally. Records and PNGs are written to their configured locations. Chat connects to the specified site. Optional WebSocket integrations can exchange team images and scores with connected clients. If you enable opponent names in PNGs, the original name appears even with the stream mosaic enabled.

## Guides and support

| Guide | Japanese | English |
| --- | --- | --- |
| OBS setup, live controls, tournament operation and post-stream chapters | [OBS guide (Japanese)](docs/guide.ja.md) | [OBS guide](docs/guide.en.md) |
| Stream Deck setup and key layout | [Stream Deck guide (Japanese)](docs/streamdeck.ja.md) | [Stream Deck guide](docs/streamdeck.en.md) |

[Report a bug](https://github.com/turzzy/obs-champions-battle-broadcast-kit/issues/new?template=bug_report.yml) · [Request a feature](https://github.com/turzzy/obs-champions-battle-broadcast-kit/issues/new?template=feature_request.yml) · [Security](SECURITY.md) · [Developer’s Hatena Blog (Japanese)](https://turzzy-poke.hatenablog.com/) · [How to review a battle (Japanese)](https://turzzy-poke.hatenablog.com/entry/improvement-and-review)

Include the downloaded filename (beta number), OS, OBS version, steps and actual behavior. Keep stream keys, passwords, names, personal paths and raw logs private.

## Support development

All features are free. If you’d like to help with development and testing, you can support the project in two ways.

- [Contribute to development costs on Ko-fi](https://ko-fi.com/turzzy)
- [Send equipment from the Amazon Japan wish list](https://www.amazon.jp/hz/wishlist/ls/2FGFGFDEY1FQM?ref_=wl_share)

You can also open Ko-fi from **Setup / Test → About this plugin** in the OBS dock.

## License

Copyright © 2026 turzzy and contributors for original project work.

You may use, modify, and redistribute the kit's original code under the GNU General Public License version 2 (GPL-2.0). Third-party components carry their own licenses. To obtain the source code corresponding to a binary, use the release page for that version. [GPL v2 text](LICENSE) · [Third-party notices](THIRD-PARTY-NOTICES.md) · [Releases](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases)

### Warranty and support

The kit is provided as is, without warranty, to the extent permitted by applicable law. The project makes no guarantee of compatibility with a particular streaming setup, detection accuracy, uninterrupted streaming or recording, or retention of records. The warranty disclaimer and limitation of liability follow sections 11 and 12 of GPL v2. Rights and liabilities that applicable law makes non-waivable remain in effect. [GPL v2 text](LICENSE)

Contributions are voluntary and carry no commitment to provide individual support, fixes, or updates.

### Third-party rights, streaming, and tournaments

This is an independent, unofficial fan project. It has no affiliation with, endorsement by, or sponsorship from Nintendo, The Pokémon Company, Creatures, GAME FREAK, the OBS Project, Elgato, or Corsair. Game and product names identify what the kit works with. Rights to third-party trademarks and copyrighted works remain with their respective holders.

The kit's license covers its code. Use, broadcast, and monetization of game footage, music, logos, and other third-party content are subject to the terms of the respective rights holders and the streaming platform. If you organize or broadcast a tournament, also check the event guidelines. [Official streaming guidelines (Japanese)](https://www.pokemonchampions.jp/ja/streaming_guideline/) · [Official event guidelines (Japanese)](https://www.pokemonchampions.jp/ja/event_guideline/)
