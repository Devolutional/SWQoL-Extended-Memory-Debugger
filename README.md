# SWQoL + Memory Live Editor

## WARNING ##
* This tool breaks EULA as soon as it is loaded, inheriting SWQoL Overlay. Use of this, can and will result in the game ban of your account, resulting in multiplayer restriction.
* This tool has checks in place to restrict access in locally hosted servers, and fully restricted in dedicated instances.
* This tool has the ability to save vehicle files loaded in the world.

** I do not condone any foul play, as the intention of this project is to data mine and a AIO tool for general stormworks debugging through composite radios, radar visualization, while keeping time management at a priority. **

Two tools for Stormworks: Build and Rescue in one package:

* **Memory Live Editor** (`SWQoL + Memory Live Editor.exe`): a window next to the game. It shows everything inside a running game live, and most of it can be changed: vehicles, logic, Lua, fluids, power, NPCs, players, radios, game settings and raw memory. It also opens and edits saved vehicles, microcontrollers, addons and component mods, shows the world in 3D, and can save any vehicle in the world as a file.
* **SWQoL overlay** (`SWOverlay.dll`): a menu inside the game. It adds tools to the vehicle editor, draws radars and weapon trajectories in the world, sets draw distances, and has all swQolSuite tweaks.

## Quick start

1. Extract the whole zip.
2. Start `Install.exe` and click **Install**. It copies the program, makes the shortcuts and starts it.
3. Start the game, before or after. The Live Editor connects by itself and loads the overlay.
4. Press `~` in the game to show or hide the overlay menu.

The Live Editor only reads until you tick **Allow editing**, or press **Record calls** on the Calls page. The overlay does change the running game, but no game files. Saved vehicles, microcontrollers, addons and mods only change when you press **Save**. Save your vehicle and world before you change things.

## Pages

| Page | What is in it |
|---|---|
| [1. Getting started](docs/1-Getting-Started.md) | Install, update, first steps, keys, what to do if something does not work |
| [2. Every section explained](docs/2-Every-Section.md) | **Each section of the Live Editor and of the in-game overlay, and what it can do** |
| [3. Changing things](docs/3-Changing-Things.md) | Building in the block map, component mods, editing files, vehicles, microcontrollers, NPCs, the player, the game and memory |
| [4. How it works and its limits](docs/4-How-It-Works.md) | Where the numbers come from, formulas, accuracy, what it can't do |
| [5. HTTP listeners](docs/5-HTTP-Listeners.md) | Receiving data from addons and microcontrollers |
| [6. Building and credits](docs/6-Building-And-Credits.md) | Building it yourself, licenses, who made what |

Made for game version v1.15.33, 64-bit Windows 10 or 11.
