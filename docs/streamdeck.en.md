# Champions Battle Broadcast Kit — Stream Deck guide

[日本語](streamdeck.ja.md) · For the OBS side, see the [OBS guide](guide.en.md)

Assign supported broadcast actions to an Elgato Stream Deck. Keys can show the opponent’s Pokémon, today’s record, tournament scores, and the current state of the mosaic or selection cover.

![A 15-key Stream Deck with the opponent's six, Won / Lost, the counter and the name mosaic](images/en/streamdeck-personal.png)

> The Pokémon on these keys are drawn as plain shapes.

## Requirements

- The Champions Battle Broadcast Kit installed in OBS (the OBS plugin)
- Stream Deck app 7.1+ recommended. Beta 6 declares 6.9, but [Node.js 24 is available from 7.1](https://docs.elgato.com/streamdeck/sdk/introduction/plugin-environment/). Startup on 6.9 or 7.0 is uncertain. [Current app requirements](https://help.elgato.com/hc/en-us/articles/34512594204049-Elgato-Stream-Deck-Software-System-Requirements) specify Windows 11 x64 or macOS 13+.
- The Stream Deck plugin `com.champions-battle-broadcast-kit.deck.streamDeckPlugin`, from the [latest release](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases)

## Installation and connection

Install the OBS plugin first, then install the Stream Deck plugin separately.

### 1. Turn on OBS's WebSocket server

In OBS, open **Tools → WebSocket Server Settings**.

1. Check **Enable WebSocket server**.
2. Click **Show Connect Info** and note the **Server Port** and **Server Password**.
3. Click **OK**.

### 2. Install the Stream Deck plugin

Double-click `com.champions-battle-broadcast-kit.deck.streamDeckPlugin`. The Stream Deck app opens and installs it.

The package includes a two-page profile for 15-key devices. Importing the preset on a physical device is pending verification. If the profile is unavailable in the app, assign individual keys using the instructions below.

### 3. Connect to OBS

1. In the Stream Deck app, select any key from this plugin.
2. Under **OBS connection (all keys)**, enter:

| Field | What to enter |
| --- | --- |
| Host | `127.0.0.1` if OBS runs on the same computer; otherwise that computer's IP address |
| Port | The port from step 1 (usually 4455) |
| Password | The password from step 1 |

All keys share credentials via Stream Deck global settings. Keep OBS authentication enabled and prefer the same computer. The connection is unencrypted. Do not expose it to the internet.

## The preset profile (15 keys)

Pick **対戦配信 / Battle Broadcast** from the profile menu at the top right of the Stream Deck app. The first page is for your own stream, the second for tournaments. The bottom-right key of the first page and the middle-left key of the second page move between them. You can rearrange the keys freely afterwards.

### Page 1: personal stream

![Page 1, personal stream](images/en/streamdeck-personal.png)

| Row | Keys |
| --- | --- |
| Top | Opponent 1, 2, 3 · Won · Lost |
| Middle | Opponent 4, 5, 6 · Undo last result · Counter +1 |
| Bottom | Name mosaic · Selection cover · Highlight · Clear marks · ▶ Tournament (next page) |

- Opponent 1–6 follow the same 2-row order as the opponent's list on stream. When the opponent sends out a Pokémon, press its key.
- To clear the team lists, use **Clear lists** on page 2 or assign the corresponding hotkey in OBS.

**Saving a battle image.** Tap each opposing Pokémon as it enters play. Enter the result before clearing the lists. If automatic saving is enabled in OBS, you get one PNG with both teams, your picks, the opponents you marked and the result. Undoing a result leaves the image in place. [Choose a folder and manage Trainer names](guide.en.md#feature-battle-history)

### Page 2: tournament

![Page 2, tournament](images/en/streamdeck-tournament.png)

| Row | Keys |
| --- | --- |
| Top | Left +1 · Feed: left player · Feed: right player · Feed: spectator · Right +1 |
| Middle | ◀ Personal (previous page) · (free) · Undo last +1 · (free) · Start next match |
| Bottom | Name mosaic · Selection cover · Highlight · (free) · Clear lists |

- The +1 keys show the player's name and current score. **Undo** is on a different row to avoid mistakes.
- **Start next match** needs a **one-second hold**; it puts the drafted players on air. A short press does nothing.
- **◀ Personal** goes back to page 1. Page keys work without OBS.

## Reading the keys

| Key | Shows | Press to |
| --- | --- | --- |
| Opponent's Pokémon | The Pokémon read on the Team Preview. Marked ones get a blue frame and the order they came out | Mark it (press again to unmark) |
| Clear marks | How many are marked (e.g. "2/3 marked") | Clear all marks |
| Won / Lost / Draw | Today's record (e.g. "Today 7-3") | Add one result |
| Undo last result | Today's record | Take back the last result |
| Counter +1 | The name and value of the counter in the scene on air | Add 1 |
| Name mosaic | Blue when on; yellow frame when off (names are visible) | Turn it on or off |
| Selection cover | Blue when on, grey when off, with the area it hides (whole frame or moves only) | Turn it on or off |
| Highlight | Blue frame while streaming or recording | Save the current time as a highlight |
| Clear lists | Yellow frame while cleared | Hide the team lists until the next Team Preview |
| +1 (tournament) | Player name and score; yellow frame once the set is decided | Give that player a point |
| Undo last +1 (tournament) | Grey when there is nothing to undo | Take back the last +1 |
| Feed (tournament) | Blue "On air" for the feed being broadcast; "Not set" if not registered | Put that feed on air |
| Start next match (tournament) | The draft's "Left vs Right" | Hold for one second to start |

When a key can't be used right now (no tally started yet, no counter in the scene on air, …) it turns grey and says why.

## Arranging your own keys

Drag keys from **Battle Broadcast** in the action list on the right of the Stream Deck app.

- Place six **Opponent's Pokémon** keys and they take slots 1–6 in the order you place them. Change it with **Opponent slot**.
- Place two **Tournament: +1** keys and they become the left and the right player (**Player**).
- Place four **Today's record** keys and they become Won, Lost, Draw and Undo last (**Enters**).
- Place three **Tournament: Game feed** keys and they become the left player, right player and spectator (**Feed**).

On a 6-key Stream Deck Mini, assign the actions you use most, such as Opponent 1–6 or Won and Lost. The remaining controls are available in the OBS dock.

## Troubleshooting

| The key says | Do this |
| --- | --- |
| OBS not connected | Check that OBS is running, its WebSocket server is on, and the host and port are right |
| Wrong password | Enter the same password as in OBS's WebSocket Server Settings |
| OBS plugin not found | Check that the Champions Battle Broadcast Kit is installed in OBS and up to date |
| Waiting for Team Preview | Nothing is wrong. The opponent's six appear when the Team Preview starts |

---

This is an independent, unofficial fan project with no affiliation, endorsement, or sponsorship from Elgato or Corsair. [Copyright and license](../README.md#license)
