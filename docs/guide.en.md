# Champions Battle Broadcast Kit — OBS guide

[日本語](guide.ja.md) · [Stream Deck guide](streamdeck.en.md)

This guide covers initial setup, personal streaming, tournaments and stream summaries. [Installation instructions](../README.md#installation)

> These examples were captured in a test installation of OBS with illustrated game screens, fictional names and sample live chat. The chat on the right illustrates a YouTube stream. Its appearance varies by platform and viewer.

## Contents

1. [What you get](#1-what-you-get)
2. [First setup (three steps)](#2-first-setup-three-steps)
3. [While you stream](#3-while-you-stream)
4. [Copy and save chapters](#4-copy-and-save-chapters)
5. [Tournaments](#5-tournaments)
6. [Hotkeys](#6-hotkeys)
7. [Changing the look](#7-changing-the-look)
8. [Troubleshooting](#troubleshooting)

## 1. What you get

![Personal stream with title, timer and results above the game, live chat on the right and both teams below](images/en/stream-personal.jpg)

The streamer scene places these sources:

- **Top row**: your challenge title and rules, RTA timer, counter, and today's record.
- **Middle**: the game. Your opponent's name is covered by a mosaic.
- **Bottom left**: your six. Once you lock in, your picks move to the front in order and the rest are dimmed.
- **Bottom right**: your opponent's six. The Pokémon they send out get numbers in the order they appeared.
- **Right side**: the chat overlay, shown after you enter a stream URL.

> The mosaic and the cover only apply to the stream, the recording and venue screens. What you see on your own TV or monitor is never changed.

<a id="feature-setup"></a>

## 2. First setup (three steps)

In OBS, open the **Docks** menu and choose **Champions Battle Broadcast Kit**. The first time, the **Setup / Test** tab opens with the steps listed in order.

![The Setup / Test tab: Setup 0 / 3 done, step 1 "Make a battle scene" open](images/en/dock-setup-start.png)

### Step 1 — Make a battle scene

Click **Make a scene for streamers**. A new scene, "Battle (streamer)", is created with everything shown in section 1. For a tournament, click **Make a scene for tournaments** instead ([section 5](#5-tournaments)).

The streamer layout puts the title, RTA timer, counter, and today's record across the top. The team lists are anchored at the two bottom corners. Each template includes its own background image.

You can move and resize everything later in OBS's preview.

**Using existing scenes** Open **Setup / Test → When needed → Scene roles**. Assign **Battle**, **Commentary**, **Break** or **Results** to each scene. Choose **None** to remove a role. In each battle scene, add **Sources → + → Public Game View (Battle Broadcast)**.

In **Personal Stream → Scene to set up**, select the role and check **Caption**, **Source** and **Record source** before editing. If a role has no matching source, the list can include sources from other scenes. Switch the live scene in OBS.

### Step 2 — Choose the game input

Choose the OBS source that shows your Switch (your capture card, usually a **Video Capture Device**).

- If you haven't added your capture card to OBS yet, add it first: **Sources → + → Video Capture Device**.
- Then **hide that capture source** by clicking its eye icon. Only the processed **Public Game View** should go out on stream.

<a id="feature-audio"></a>

### Route game audio

In **Public Game View → Properties**, leave **Play the input's audio from this source** on to hear the selected game feed. If another audio source carries the same sound, turn it off here. Make a short recording to check for doubled audio. At a tournament, check the mixer after switching feeds.

### Step 3 — Check the stream video

This check runs on its own. If it says something needs checking, follow the reason it gives (usually the capture source from step 2 is still visible). When everything is fine, it says **Ready**.

![The Setup / Test tab with all three steps done](images/en/dock-setup-done.png)

Before going live, check the OBS preview to confirm that the processed game feed, team lists, and cover appear as intended.

After changing the layout, select **Check again**. Once the raw input is hidden, preview every battle scene to check name and move coverage.

<a id="feature-reset"></a>

### Start a fresh broadcast

For a continuing series, edit the existing values. For a new broadcast, select **Reset all…** at the top right of the relevant tab and review the confirmation.

| Tab | What changes |
| --- | --- |
| Personal Stream | Clears titles, rules, chat URLs, counters, results and team lists across the scene collection. Stops and zeroes the RTA timer |
| Tournament | Archives the current match and resets the draft, scores, format, scoring source and feed choice |
| Stream Summary | Waits for the next stream or recording. Previous entries remain available in **Session** |

Resetting Personal Stream or Tournament also prepares Stream Summary for the next output. To start only a new daily record, use **Start today's tally**.

## 3. While you stream

The top of the dock always shows the **Name mosaic** and **Selection cover** buttons. Green means it is active on stream right now.

![The Personal Stream tab: the two buttons on top, the opponent's six, the challenge title, counter and today's record](images/en/dock-personal.png)

<a id="feature-mosaic"></a>

### Hide your opponent's name (name mosaic)

Before going live, check that **Name mosaic** is on. It covers the opponent's name on Team Preview, the ready screen after picks are confirmed, the battle status screen, the start of each of the first two lines of battle messages, and the results screen.

| Mosaic on (normal) | Mosaic off |
| --- | --- |
| ![Mosaic over the name](images/en/mosaic-on.jpg) | ![The name is visible](images/en/mosaic-off.jpg) |

All enabled areas are covered at the same time, even when no name is visible. The default areas leave the upper-left corner of the game clear.

- Check the positions before going live. Turning **Name mosaic** off reveals names. Turn it back on after the check.
- If a mosaic is in the wrong place, go to **Setup / Test → When needed → Hide names (personal stream)** and click **Adjust** next to that place to move the frame.
- Use the arrows to adjust the position and size in 0.05% steps. Turn off **Keep aspect ratio** to change width and height independently.

The Team Preview name area is always masked while the mosaic is on. Select other areas with their checkboxes. **Reset all to default** restores all positions. Your own name remains visible.

<a id="feature-cover"></a>

### Hide the game while you choose (selection cover)

Press **Selection cover** (or its hotkey) before you start picking moves or Pokémon. By default a ten-second video loops with **Choosing** displayed at the centre. Press it again when you're done.

![Selection cover on: the game area is hidden and shows "Choosing"](images/en/stream-cover.jpg)

- In **Setup / Test → Selection cover → Choose images or videos…**, configure **Whole frame cover** and **Move menu cover** separately. Choose an **Image file** or **Video file (loop)** and browse for the asset.
- The cover preserves the asset's aspect ratio and crops around the center to fill the area. Videos loop without audio. Choose **Transparent with Choosing label** to reveal the sources underneath.
- Under **Setup / Test → Selection cover → Area to hide**, choose **Move menu only** and use **Adjust area** to position and size the cover. Select **Whole game frame** to hide the entire game feed. Use **Preview** to verify the result.

<a id="feature-teams"></a>

### Both teams, automatically (team lists)

Both lists populate when the kit recognizes the Team Preview. Recognition was verified with Japanese player-view recordings. When the picks are locked in and the "getting ready" screen shows, your list is reordered: your three (four in Doubles) first, the others after them.

<a id="feature-languages"></a>

### Game languages and test coverage

Recognition in other game languages is experimental. The kit uses card positions and numbers, so there is no game-language setting to configure. Team Preview was checked against reference images in English, German, Korean, French, Italian, European Spanish, and Traditional Chinese. English confirmation screens were also checked. Before going live, check the team lists and name mosaic in your game language.

**Help us test more game languages.**

- **Team Preview and pick confirmation** — Latin American Spanish and Simplified Chinese
- **Pick confirmation** — German, Korean, French, Italian, European Spanish, and Traditional Chinese

Share a short player-view recording or screenshot showing both team columns. Include the game language and battle format (Singles or Doubles). Hide Trainer names and account details before sharing. [GitHub Issues](https://github.com/turzzy/obs-champions-battle-broadcast-kit/issues)

<a id="feature-items"></a>

### Held items

In personal streams, held items captured during Team Preview appear in the lower-right corner of each Pokémon and follow it when the list is reordered. Items are unavailable if the item slots were hidden or capture started after confirmation. Tournament lists omit held items.

<a id="feature-alignment"></a>

### Adjust detection and layout

1. In **Setup / Test → Team lists**, enable automatic display. Choose your own feed for a personal stream or the two player feeds for a tournament.
2. Use **Set the game screen area** to exclude black bars and borders. Align both tournament inputs to the same position and aspect ratio.
3. At Team Preview, select **Check detection areas**. Cyan marks the opponent, green your team, pink the pick order and yellow the game area. This local preview is never saved.
4. Use **Opponent's arrangement** and **Your arrangement** to select one row, one column, two rows or three rows independently. Each side starts with six empty slots. After a wrong capture, use the **Clear lists** OBS hotkey to return to empty slots until the next Team Preview.

In **Properties** for **Your Pokémon** or **Opponent’s Six**, toggle **Dim the Pokémon not chosen** to control how unselected slots appear.

<a id="feature-marks"></a>

### Mark the Pokémon your opponent brings out

In Singles and Doubles, the kit compares opposing HP bar icons with the six Pokémon from Team Preview and numbers them in order of first appearance. Returning Pokémon keep their numbers. In Doubles, the kit numbers up to four opponents. When it recognizes two at once, it numbers the left one first.

The kit measures uniform scale and offset from the six opponent cards on the standard Team Preview screen and applies both to the HP bar, Mega Evolution messages and icon crops throughout that battle. During a battle, select **Check detection areas** to see the scale and offset (at 1920×1080), the HP bar in cyan and the portrait area in pink. Both are measured again at the next Team Preview.

- **Corrections** — Click to unmark a slot, then click the correct slots in order. A slot you unmark stays excluded from automatic marking for the rest of the battle.
- **Mega Evolution** — Singles uses the Japanese battle message and HP bar. Doubles assumes Mega Evolution after three consecutive readings match a known name but none of the original icons. The icon updates and gains a yellow M. Its number stays the same. Right-click a numbered button to add the badge manually or restore the original image.
- **Illusion** — The visible Pokémon gets the number until its identity is revealed. In Singles, the kit attempts to correct the number if the HP bar remains visible during the reveal. Check the marks after switches under Illusion or after Transform.

- Once three (four in Doubles) are marked, the rest are dimmed.
- **Clear** removes all current marks.
- Marks are cleared automatically at the next Team Preview.

<a id="feature-record"></a>

### Today's record

On your first day, click **Start today's tally** in the **Personal Stream** tab. After each battle, click **Won**, **Lost** or **Draw** once.

- Select **Undo last** to remove the most recent result.
- To start from an existing record (say 58–20), or if you forgot to click, use **Correct the record…** and type the numbers.
- The record carries on past midnight. Click **Start today's tally** again only when you want to start over.

<a id="feature-battle-history"></a>

### Save a battle as a PNG

![A saved battle image. Blue numbers show your picks in order. Red numbers show the opposing Pokémon you marked.](images/en/battle-history.png)

In Personal Stream, the kit saves one image per result when a team list is available. You can use this without streaming or recording.

1. Under **Today's Record**, **Save battle image with result** is on by default. Files go to the `CBKit` folder in your system Pictures folder. To choose another location, go to **Save settings… → Change…**.
2. The kit reads your picks from the confirmation screen. In Singles and Doubles, check the automatic marks and correct them in OBS or on Stream Deck. The image keeps both teams in their original order, numbers your picks and the opponents you marked, and includes any held items captured for your team.
3. Before clearing the lists or starting the next Team Preview, select **Won**, **Lost** or **Draw** in OBS, with a hotkey or on Stream Deck. Select **Open folder** to view the image.

A filename such as `CBKit_2026-12-13_21-35-08_WIN.png` uses the local date and time you entered the result. A numeric suffix prevents overwriting files with the same name.

**The opponent's Trainer name is excluded by default.** To include it, enable the option in **Save settings…** before Team Preview. The name appears unblurred in the saved image even when hidden on stream. Check the image before sharing it.

No image is saved if both lists are unavailable or tournament capture is selected. If saving fails, the result still counts. Undoing a result, correcting totals or resetting the stream leaves existing images intact. Delete unwanted images from the folder.

<a id="challenge-title-and-counter"></a>

<a id="feature-title"></a>

### Title and rules

In **Personal Stream**, check **Scene to set up** and **Caption**. Enter “Road to 100 wins” under **Challenge title** and “Swap a team member after each loss” under **Rules**. The bar stays visible when both fields are blank. For tournaments, add **Sources → + → Challenge Title and Rules (Battle Broadcast)** and enter the event and division in **Properties**.

<a id="feature-counter"></a>

### Counter

Choose **Source**, enter a **Counter name** such as “Total wins” and press **+1** to increment it. To resume from a previous total or fix a mistake, enter the correct value and select **Correct value**. Recording **Won** does not increment this counter.

<a id="feature-timer"></a>

### RTA timer

The streamer template includes **RTA Timer (Battle Broadcast)**. Use **Sources → +** to add it to another scene.

- **Elapsed time** starts, pauses, and resets from **Personal Stream → RTA timer (elapsed time)**. Use **Set elapsed time** to choose a starting value. The timer can display more than 24 hours.
- **Local time** uses the clock on the computer running OBS. In the source's **Properties → Display mode**, select **Clock (local time)** for a 24-hour `HH:mm:ss` display.

Each source stores its own display mode. Add a separate source to show elapsed time and local time together.

For a running start, use **Set elapsed time** and enter a value such as `1:30:00`. Select **Pause** and **Resume** to take a break. Resetting to zero also stops the timer.

<a id="feature-chat"></a>

### Chat

Copy your stream's URL and click **Show copied URL** under **Comments** in the Personal Stream tab. Your chat appears in the Comments box on the right of the scene.

| Platform | What to paste |
| --- | --- |
| YouTube | The stream's URL (the YouTube Studio live page URL works too). It changes every stream, so paste it each time |
| Twitch, Kick | Your channel URL. Paste it once and it keeps working |
| TwitCasting | The page's display URL for streaming software (配信画面に表示するための URL) |
| Niconico Live, TikTok and others | The overlay URL of a chat viewer such as OneComme |

Long YouTube usernames and messages wrap to fit the chat area. Check the OBS preview before streaming.

**Check the overlay**

1. Use **Open YouTube Studio** to find the current stream URL. If you paste it into the field manually, press **Show**. Applying a URL in the dock updates every chat source.
2. For a tournament, add **Sources → + → Comments (Battle Broadcast)** and move it clear of the game. Set a source-specific URL in its **Properties**.
3. Adjust **Width**, **Height** and **Text size**. Check a real message after going live. Select **Reload** if the pre-stream page persists. For external chat viewers, set fonts and backgrounds in the viewer.

<a id="feature-highlights"></a>

### Save highlights

While streaming or recording, click **Save highlight** to keep the current time. A supported recording also gets a chapter named "Highlight". If your hands are busy, put it on a hotkey or a foot pedal ([section 6](#6-hotkeys)).

A paused recording cannot receive a marker. Embedding chapters requires OBS and a recording format with chapter support. Use **Open Stream Summary** to check the saved timestamps.

<a id="feature-chapters"></a>

## 4. Copy and save chapters

Open **Stream Summary** and choose the stream or recording. Use **Copy chapters** to paste only the timestamps and titles into a YouTube comment or description. **Save text** saves the same list as a .txt file.

![Stream Summary showing numbered battles, a highlight, and the copy and save buttons](images/en/dock-summary.png)

```text
00:00 Stream start
01:24 Highlight
08:36 Battle 1
16:52 Battle 2
```

Manual markers appear as **Highlight** by default. Wins, losses and draws add **Battle 1**, **Battle 2**, and so on at the time each result was entered. Numbering starts over for each stream or recording.

Previously saved results are included. Undoing a result removes its timestamp. Editing a tally directly changes the total without adding a timestamp.

<a id="feature-automatic"></a>

### Automatic timestamps

During a stream or recording, the kit logs tournament match starts and switches to scenes with assigned roles. If you start outside a Battle scene, the first switch to Battle is included automatically. Select other scene changes in **Details**. Review scoring changes in the event log.

<a id="feature-edit"></a>

### Choose chapters, titles and timing

1. In **Stream Summary → Session**, choose the stream or recording. Open **Details** and uncheck **Use** for markers to omit.
2. Enter a **Shared title** such as “Final” for the same moment in a stream and recording. **This video's title** takes priority for the selected video. Use a single line of up to 120 characters.
3. If you trimmed the first 30 seconds, set **Video time offset (s)** to `-30`. A marker at `01:24` becomes `00:54`. Check the adjusted times and preview before copying.
4. **Reset video adjustments…** clears the selected video’s custom titles and offset.

Numbered battle entries are generated from results. The **Use** checkbox and title fields apply only to editable markers.

<a id="feature-export"></a>

### Reopen a session and export

Reopen earlier streams or recordings in **Session**. Use **Copy chapters** for just the timestamps and titles, or **Save text** for the same list in a file. For other formats, open **Details**.

| Action | Use |
| --- | --- |
| Copy description draft | Prepare a video description with chapters |
| Copy battle times | Review battle start times and results |
| Save event log | Review the sequence of events in a CSV file |

**Copy battle times** estimates the start of the first battle as `00:00` and each later start as the previous result’s entry time. Late entries shift the estimate. The description draft includes the title, rules, match cards shown on air and chapters.

The kit exports time notes if it cannot verify the duration or recording layout, if there are fewer than three lines including the start, or if any chapter lasts less than ten seconds. The length check includes the final chapter. Split recordings use cumulative times for all files joined in order.

## 5. Tournaments

For streaming an offline tournament from one broadcast desk.

![The tournament scene: both players and the score on top, the game in the middle, both teams below](images/en/stream-tournament.jpg)

<a id="feature-inputs"></a>

### Setup

1. Connect the two player feeds to one OBS computer using two capture devices. Connect the venue projector and the operator's monitor to the computer's display outputs.
2. Create a tournament scene. Under **When needed → Tournament inputs (left, right, spectator)**, assign both player feeds. Choose either player to go on air. To show the in-game spectator view, register that feed as a separate source.
3. Turn on automatic **Team lists** and select the tournament reading mode. The two team lists keep reading their respective players' feeds when the feed on air switches.
4. Use an OBS fullscreen projector to show the tournament Program output to the venue. Keep the OBS controls on the operator's monitor. [OBS projector guide](https://obsproject.com/kb/power-of-projectors)

Team lists read Singles or Doubles Team Preview. When using a game language other than Japanese, check both inputs before broadcasting. Align the game image in both player feeds. The game screen area setting applies to both inputs.

<a id="feature-views"></a>

### Switch player and spectator views

Two capture devices let you project either player’s feed with both teams. In-game spectator view requires its own input.

1. In **Tournament → Input on air**, select a registered **Left player**, **Right player** or **Spectator** feed.
2. Show Team Preview on both player feeds and confirm both lists are ready. Keep both inputs connected when switching to spectator view.
3. Tournament scenes start with name mosaic off. The mosaic and cover keep the same positions across views. Check every view before an anonymous stream because spectator names may remain visible.

<a id="feature-draft"></a>

### Prepare the next match from a spreadsheet

Type names in **Next match (draft)** or copy only the data row from a spreadsheet and paste it into **Left player**.

| Left player | Right player | Round | Format |
| --- | --- | --- | --- |
| Minato | Haruka | Semifinal | BO3 |

Pasting just the two names keeps the draft’s previous round and format. **Swap sides** in the draft affects only the next match. Check that the draft has saved, or select **Retry** after a failed save. The current match stays on air until you start the next one.

<a id="feature-scores"></a>

### Running matches

Use **Reset all…** at the upper right of **Tournament** before a new stream. It archives the current match and resets the draft, scores, match format, scoring source, and video feed.

![The Tournament tab: the match on air and the next match draft](images/en/dock-tournament.png)

1. Under **Next match (draft)**, enter both players, the round and the format (BO1 or BO3). You can type the names, paste them from a spreadsheet, or supply them through a tournament integration. The draft appears in the operator's dock.
2. On cue, click **Start next match ▶ on air**. The match card on top switches to the new match at 0–0. With no match on air, the card stays visible with empty fields.
3. After each game, click **+1** for the winner. Select **Undo +1** to reverse the last point.
4. You can type the next match while this one is on air.

- If left and right are the wrong way round on stream, click **Swap sides** under **Match on air**.
- Use **Fix score…** and **Apply the correction** to enter both scores directly.

BO1 ends at one win and BO3 at two. If Minato wins game one, add a point on the left and check for 1–0. To correct the result, enter both scores in **Fix score…** and select **Apply the correction**. **Swap sides** in the live match swaps both names and scores.

<a id="feature-external"></a>

### Use a tournament integration

1. In OBS **Tools → WebSocket Server Settings**, check the connection details and enter them in software that supports this kit’s integration.
2. Review the incoming draft. If it conflicts with your edits, select **Load the external draft** or **Keep the draft being typed**. On cue, select **Start next match ▶ on air**.
3. Under **Settings and records → Points come from**, select **Tournament software (automatic, external)**. This disables local point buttons. To resume manual scoring, choose **This dock (the [+1] buttons)** and check both scores.

Integrations use OBS WebSocket `CallVendorRequest` with vendor `obs-champions-battle-broadcast-kit`, `schemaVersion` `1` and `stationId` `main`. Send a draft with `SetNextMatch`, check the live match with `GetCurrentMatch` and update points with `SetScore`.

<a id="feature-hotkeys"></a>

## 6. Hotkeys

Open OBS **Settings → Hotkeys** and type **Battle Broadcast** in the filter to see only this plugin's actions. Set keys for what you use and click **Apply**. All are empty at first.

We suggest **Ctrl+Shift+Alt** (on a Mac, **Control+Shift+Option**) plus a letter, which rarely clashes with games or other apps.

| Action | Suggested key (Ctrl+Shift+Alt+) |
| --- | --- |
| Toggle name mosaic | N |
| Toggle selection cover | S |
| Save highlight | M |
| Clear lists | X |
| Won / Lost / Draw | W / L / D |
| Undo last (record) | Z |
| Counter +1 | C |
| Opponent's pick (1st–6th from left) | 1–6 |
| Clear opponent's pick marks | 0 |
| Point to left / Point to right (tournament) | Q / P |
| Undo last point (tournament) | U |

For a Stream Deck, see the [Stream Deck guide](streamdeck.en.md). Any device that can send a key press — a foot pedal, a macro pad — works too.

<a id="feature-style"></a>

## 7. Changing the look

The challenge title, counter, today's record, match card and RTA timer can be restyled: right-click the source in OBS → **Properties** to change colours, fonts, frame and background image. **Defaults** puts them back.

You can rename the match card and other sources in the OBS **Sources** list.

The title bar's background stays visible when the title and conditions are empty. To change the width of a bar and retain the shape of its text, edit **Width** in its source properties. To stretch the entire source horizontally in the preview, hold `Shift` and drag the centre handle on either side of its red frame. This also stretches the text.

Increase **Text size (%)** and **Height** for larger text. Set both background ends to the same colour for a solid fill or make both transparent to remove the fill. For text alone, also remove the image, turn off the diagonal highlight and set the border width to zero. Preview the longest expected player name or title to check the fit.

Under **Appearance**, adjust text outlines, border colour and width, corner radius, the diagonal highlight and the background image. Some sources also offer number fonts, italics, shadows or separate backgrounds for the two players.

## Troubleshooting

| Problem | What to do |
| --- | --- |
| The dock isn't there | Look for **Champions Battle Broadcast Kit** in the **Docks** menu. If the kit is missing after restarting OBS, verify the installation path and your OS and OBS versions |
| The game stays hidden | If **Selection cover** is green, turn it off. Otherwise, read the reason shown in the dock |
| The opponent's name was visible | Switch OBS to a break scene right away. Then check that **Name mosaic** is on (green) and in the right place |
| The teams don't appear | Check that **Setup / Test → Team lists** is on, and that the game fills the frame at 16:9 |
| The teams are wrong | Use the **Clear lists** OBS hotkey. The lists return at the next Team Preview |
| The counter or record buttons don't work | Check that the scene on air (Program) contains the counter or Today's Record |
| No battle times in Stream Summary | Only results clicked while streaming or recording have times |
| Can't choose the capture card in step 2 | Add it first: **Sources → + → Video Capture Device**. Then hide it with its eye icon |
| An unexpected area such as the upper-left corner is covered | Before going live, toggle **Name mosaic** off. If the block disappears, open **Hide names (personal stream)** and choose **Adjust → Reset to default → Apply** for the affected area. If it remains, check the original feed and OBS filters. Turn the mosaic back on and verify the opponent’s name is hidden on both Team Preview and the ready screen. |
| The mosaic is in the wrong place | Check that the game fills the frame at 16:9 (black borders or zoom shift it). If an area is still off, fix it with **Adjust** in **Setup / Test → When needed → Hide names (personal stream)** |
| The comments box shows a background or an input box | Paste the URL again and check the preview. If the issue persists, report the platform and the elements that appeared |

Still stuck? [Report a bug](https://github.com/turzzy/obs-champions-battle-broadcast-kit/issues/new?template=bug_report.yml) with versions and steps. Share only relevant log lines after removing names, paths and credentials.

## Support development

If the kit helps your broadcasts, you can support development on [Ko-fi](https://ko-fi.com/turzzy), also available from **Setup / Test → About this plugin → Support development (Ko-fi)**. Contributions fund development and testing equipment. All features are available regardless of whether you contribute.

---

This is an independent, unofficial fan project. The README links to the rights holders' streaming and tournament guidelines. [Copyright and license](../README.md#license)
