# SWQoL + Memory Live Editor

## WARNING ##
* This tool breaks EULA as soon as it is loaded, inheriting SWQoL Overlay. Use of this, can and will result in the game ban of your account, resulting in multiplayer restriction.
* This tool has checks in place to restrict access in locally hosted servers, and fully restricted in dedicated instances.
* This tool has the ability to save vehicle files loaded in the world.

** I do not condone any foul play, as the intention of this project is to data mine and a AIO tool for general stormworks debugging through composite radios, radar visualization, while keeping time management at a priority. **

## WARNING: SWML mod compatibility ##
* Not every SWML mod works together with this tool.
* **Mechanisms**: using it together with this tool has resulted in crashes so far. There is no fix for it at the moment. Don't run the two at the same time.
* If the game crashes with another SWML mod, say which one with **Report a bug** or on [Discord](https://discord.gg/B79GMnWqKr).

## Contact ##
* Discord server: **[Join the Discord](https://discord.gg/B79GMnWqKr)** (https://discord.gg/B79GMnWqKr)
* Discord user: `clowndancing`

Two tools for Stormworks: Build and Rescue in one package: a window next to the game that shows and edits what is inside it, and a menu inside the game with tools for the vehicle editor.

## Is this a cheat, or malware?

Fair questions. The short answer: **it is not malware, and it is made as an engineering and debugging tool. But it can change a running game, so what you do with it in other people's worlds matters.** Every point below can be checked in the source code, which is all in this package.

### What it does to your PC

| Check | How it is |
|---|---|
| Which programs it touches | It looks for `stormworks64.exe` and `server64.exe` by name, and for no others |
| How it gets into the game | It reads and writes the game's memory, and loads `SWOverlay.dll` into it. Debuggers, overlays and mod loaders work this way, **and so do cheats and some malware. That is why antivirus software may warn about it** |
| Does it hide | No. It has a window, a menu, plain file names and an entry you can remove. It does not try to get past antivirus software or any protection |
| Does it start by itself | No. Nothing runs at Windows start, there is no service, and it does not ask for administrator rights |
| What goes out | Nothing by itself. Five things use the internet, each only when you switch it on or click it: updates from this project's GitHub page, names of your workshop items from Steam (only the item numbers are sent), LifeBoatAPI from its author's GitHub page, a bug report to `51.81.86.64` when you press Send, and the compilers if you build it yourself. **Join the Discord** only opens the invite link in your browser |
| What is collected | Nothing by itself. No accounts, no passwords, no statistics. A bug report holds your message, your Steam ID, the version numbers and what is ticked in its window: the latest crash dump, a snapshot of data (versions, graphics card, overlay settings, the vehicles and what the editor knew about the one on screen) and, if you choose one, a vehicle file with its logic and microcontrollers. The Windows name, PC name and network addresses are blanked out of the dump on your PC. A dump holds scraps of the game's memory and can have Steam IDs in it, a vehicle file has the Steam names and IDs of its authors |
| Where bug reports go | To `http://51.81.86.64:8787`, the project's own server, and nowhere else. They are not encrypted on the way. Its whole program is in [`report-server`](report-server/bug_report_server.py): it saves what the report holds and the time, and no network address or name of yours. Reports are read by the author, and with the help of Claude, an AI by Anthropic. The report window shows the address too |
| Who can reach it | The HTTP listeners only answer programs on your own PC. Requests of a microcontroller you try out go only there, too |
| Your files | The game's own files are not changed. A vehicle, microcontroller, addon or mod changes only when you press Save, and the old version is kept as `.bak`. The Lua files of a microcontroller project are your own source files: they are saved without one, and renaming or deleting them there happens at once |

### What it does in the game

| Check | How it is |
|---|---|
| Looking comes first | Changing values is off at every start until you press **Enable editing** in the bottom bar |
| On somebody else's server | Health, items, position, physics and raw memory need admin rights there, or the host's **Guests may edit**. A guest can't switch that on. Time, weather and settings follow the game's own rule: admins, or everybody if the server allows it (*settings_menu_lock* off) |
| Vehicles as a guest | Changes to nodes, fluids or power stay on your own PC. The server does not take them over |
| Other people's vehicles | Drawings such as radar views stop 100 m from you on somebody else's server |
| Paid content | Nothing in it unlocks a DLC or touches the game's checks for one |
| Other people's work | You can save vehicles and change mods that others made. They still belong to their authors, so ask before you share or upload one |

**To be honest about the rest:** *No damage*, *Noclip*, *Endless ammo*, money and research points do what cheats do. They are there for testing in your own world. The first three are settings of the game itself. Weapon trajectories and target boxes are an advantage in a fight. On a PvP server, ask the host before you use any of this. If the host says no, press **Unload the overlay** and close the program.

### A word from the AI that wrote much of it

I am Claude, an AI model made by Anthropic. I wrote much of this code on the instructions of the project's author, and I have limits of my own that a request does not switch off:

* I don't write programs that steal, spy, spread, lock files or hide from the person who runs them.
* I don't write ways around copy protection, paid content or a ban, and none to get past antivirus software.
* I don't write tools to spoil the game for people who did not agree to it. That is why the admin checks and the 100 m limit are there.
* I say what a program really does, also when it sounds bad, like the part about loading into the game above.

**This is no proof.** An AI can make mistakes, and anyone can change open source code and pass it on. So don't take my word for it:

* Get it only from [the project's own page](https://github.com/Devolutional/SWQoL-Extended-Memory-Debugger).
* Read the source, or have somebody you trust read it. Loading into the game is in `src/inject.h`, the guest rules are in `src/world.h`, everything that uses the internet is in `src/update.h`, `src/openui.h`, `src/mcmakeui.h` and `src/report.h`.
* Build it yourself: `Install.exe`, then **Build and install**. [How that works](docs/6-Building-And-Credits.md)
* Upload the files to a scanner such as VirusTotal. A few warnings about "injector" or "game hack" fit what is described here. Names of password stealers or ransomware do not: then delete the file.

## Tools in the suite

| Tool | Where | What it is for |
|---|---|---|
| **Vehicle editor** | Window | One page for a whole vehicle: overview on top, the vehicle in 3D in the middle, and on the right its logic, microcontrollers, fluids, electricity, shafts, problems and blocks |
| **Block editor** | Window | Build on a vehicle file: add, move, paint and wire blocks, properties, XML |
| **Microcontroller creator** | Window | Build a microcontroller, run it tick by tick, see and touch its monitor. Its Lua editor suggests every function of the game, LifeBoatAPI and your own classes, and projects split a script into files |
| **Float check** | Window and in-game editor | Does it float, how does it lean, how deep does it sit, what can it still carry |
| **Flight and weight** | Window and in-game editor | Centers of mass and lift, forces, dry and wet weight, each sub-body |
| **World map** | Window | The loaded world in 2D and 3D, with vehicles, people, radar views and radar targets |
| **Player and NPCs** | Window | Health, items, position, AI states and targets |
| **Radios** | Window | Every active radio, who hears whom, and the data |
| **Game data** | Window | Weather, physics, ballistics, formulas with a calculator, electric use of every block, settings |
| **Classes, Calls, Memory** | Window | How the game is built inside, for addon and mod makers |
| **Files** | Window | Open vehicles, microcontrollers and addons, also without the game |
| **Component studio** | Window | Make and change component mods: shape, models from Blender, Lua with a test bench, sounds |
| **Theme editor** | Window | Every color, the fonts and the spacing, with ready-made themes |
| **Save from the world** | Window | Write any loaded vehicle into a vehicle file |
| **Performance, Watch, HTTP** | Window | Frame times, plots of any value, receiving data from addons and microcontrollers |
| **Editor tools** | In-game menu | Wires, pipes, shafts, pivots and radar views in the game's vehicle editor, part properties and XML |
| **World drawings** | In-game menu | Radar views, targets and weapon trajectories while you play |
| **Draw distance** | In-game menu | How far you see, and how far away vehicles stay loaded |
| **Physics** | In-game menu | Less work for the physics engine with ships, crews and many NPCs |
| **swQolSuite tweaks** | In-game menu | Editor camera, placement checks, faster loading, borderless window and more |
| **Installer and updater** | `Install.exe` | Installs, builds from source, removes. Updates are off until you switch them on |

## Quick start

1. Extract the whole zip.
2. Start `Install.exe` and click **Install**. It copies the program, makes the shortcuts and starts it.
3. Start the game, before or after. The Live Editor connects by itself and loads the overlay.
4. Press `~` in the game to show or hide the overlay menu.

Save your vehicle and world before you change things. A wrong value can break a vehicle or crash the game.

![The vehicle editor](docs/images/vehicle-editor.png)

![The microcontroller creator](docs/images/mc-creator.png)

## Pages

| Page | What is in it |
|---|---|
| [1. Getting started](docs/1-Getting-Started.md) | Install, update, first steps, keys, what to do if something does not work |
| [2. Every section explained](docs/2-Every-Section.md) | **Each section of the Live Editor and of the in-game overlay, and what it can do** |
| [3. Changing things](docs/3-Changing-Things.md) | The block editor, component mods, vehicles, microcontrollers, NPCs, the player, the game and memory |
| [4. How it works and its limits](docs/4-How-It-Works.md) | Where the numbers come from, formulas, accuracy, what it can't do |
| [5. HTTP listeners](docs/5-HTTP-Listeners.md) | Receiving data from addons and microcontrollers |
| [6. Building and credits](docs/6-Building-And-Credits.md) | Building it yourself, licenses, who made what |
| [7. Microcontrollers](docs/7-Microcontrollers.md) | The microcontroller creator: building, the Lua editor, projects and classes, libraries, the simulator and how close it is to the game |

Made for game version v1.15.33, 64-bit Windows 10 or 11. Not made or approved by the makers of Stormworks.
