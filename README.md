# SWQoL + Memory Live Editor

Two tools for Stormworks: Build and Rescue in one package:

* **Memory Live Editor** (`SWQoL + Memory Live Editor.exe`): a window next to the game. It shows everything inside a running game live, and most of it can be changed: vehicles, logic, Lua, fluids, power, NPCs, players, radios, game settings and raw memory.
* **SWQoL overlay** (`SWOverlay.dll`): a menu inside the game. It adds tools to the vehicle editor, draws radars and weapon trajectories in the world, sets draw distances, and has all swQolSuite tweaks.

## Quick start

1. Extract the whole folder. Keep the `.exe` and the `.dll` together.
2. Start `SWQoL + Memory Live Editor.exe`, before or after the game. It connects by itself and loads the overlay.
3. Press `~` in the game to show or hide the overlay menu.

The Live Editor only reads until you tick **Allow editing**, or press **Record calls** on the Calls page. The overlay does change the running game, but no game files. Save your vehicle and world before you change things.

## Pages

| Page | What is in it |
|---|---|
| [1. Getting started](docs/1-Getting-Started.md) | Install, update, first steps, keys, what to do if something does not work |
| [2. Every section explained](docs/2-Every-Section.md) | **Each section of the Live Editor and of the in-game overlay, and what it can do** |
| [3. Changing things](docs/3-Changing-Things.md) | Editing vehicles, microcontrollers, NPCs, the player, the game and memory |
| [4. How it works and its limits](docs/4-How-It-Works.md) | Where the numbers come from, formulas, accuracy, what it can't do |
| [5. HTTP listeners](docs/5-HTTP-Listeners.md) | Receiving data from addons and microcontrollers |
| [6. Building and credits](docs/6-Building-And-Credits.md) | Building it yourself, licenses, who made what |

Made for game version v1.15.33, 64-bit Windows 10 or 11.
