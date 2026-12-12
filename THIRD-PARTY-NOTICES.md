# Copyright and third-party notices

Copyright © 2026 turzzy and contributors for original project work.

The original code of Champions Battle Broadcast Kit is distributed under the GNU General Public License version 2. The warranty disclaimer and limitation of liability follow sections 11 and 12 of that license, subject to applicable law. Source code corresponding to a binary is available from the release page for its version. [GPL v2 text](LICENSE) · [Releases](https://github.com/turzzy/obs-champions-battle-broadcast-kit/releases)

The following components retain their respective licenses and notices.

| Component | Purpose | License | Distribution |
| --- | --- | --- | --- |
| [OBS Studio](https://github.com/obsproject/obs-studio) (libobs, obs-frontend-api) | The plugin runs inside OBS | GPL-2.0-or-later | No: provided by your OBS |
| [Qt 6](https://www.qt.io/) (Core, Gui, Widgets) | The dock | LGPL-3.0 | No: provided by your OBS |
| [obs-websocket](https://github.com/obsproject/obs-websocket) API header (`third_party/obs-websocket-api/obs-websocket-api.h`) | WebSocket interface for Stream Deck and custom clients | GPL-2.0-or-later | Compiled in |
| [SQLite](https://sqlite.org/) | Records (today's tally, counters, highlights) | Public domain | Uses the platform library if available. The Windows build can compile the official SQLite amalgamation. |
| [Node.js](https://nodejs.org/) | Runs the Stream Deck plugin | MIT | No: provided by the Stream Deck app |


The obs-websocket API header retains the upstream copyright notices for Stephane Lepin (2016–2021) and Kyle Manning (2020–2022). [Upstream project](https://github.com/obsproject/obs-websocket)

This is an independent, unofficial fan project with no affiliation, endorsement, or sponsorship from Nintendo, The Pokémon Company, Creatures, GAME FREAK, the OBS Project, Elgato, or Corsair. References to third-party game and product names identify the supported game or software. Rights to third-party content and trademarks remain with their respective holders.
