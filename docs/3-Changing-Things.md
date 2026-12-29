# 3. Changing things

[Back to the overview](../README.md) | Previous: [Every section explained](2-Every-Section.md) | Next: [How it works and its limits](4-How-It-Works.md)

* [Building in the block editor](#building-in-the-block-editor)
* [Saving a vehicle from the world](#saving-a-vehicle-from-the-world)
* [Component mods](#component-mods)
* [Changing the running game](#changing-the-running-game)

## Building in the block editor

Open a vehicle with **Edit blocks** in the vehicle editor, or from the *Files* page. You work on the vehicle's file. The one in the game stays as it is until you press **Replace in game** or spawn it again.

| Tool | What it does |
|---|---|
| Select | Click a block, Ctrl-click for more. The panel on the right has everything about it |
| Add blocks | Pick a block of the game or of a mod, then click where it goes. Turn and flip it first if you like |
| Paint | Click blocks to color them |

| Key | |
|---|---|
| Arrows, Page Up, Page Down | Move the selected blocks |
| X, Y, Z | Turn them |
| Delete | Remove them |
| Ctrl C, Ctrl V | Copy, also into another vehicle |
| Ctrl Z, Ctrl Y | Undo, redo |

For each block:

* **Properties**: name, settings, colors, and any other value the block can save
* **Internal state**: what it starts with when it spawns, such as a battery's charge or a button that is already on
* **Open its microcontroller**, for a microcontroller: opens it in the MC creator, and saving there puts it back into the vehicle
* **Wires**: its logic nodes and what they are connected to. Connect, disconnect, or jump to the block at the other end
* **XML**: the block as text. *Use this XML* puts it in

**Check** looks for blocks inside each other, wires that lead nowhere and blocks from mods you don't have.

**Save** keeps the file as it was in a `.bak` next to it, once per start of the program. Everything the editor does not know is left as it is.

**Spawn in game** puts it 12 m next to you, **Replace in game** spawns it in place of the one you opened. Both work in your own world with at least one addon running. A copy called "LiveEditor ..." goes to your saved vehicles for that, because the game can only spawn from there.

## Saving a vehicle from the world

Any vehicle that is loaded can be written into a vehicle file: one you forgot to save, one an addon spawned, or one in a server you joined.

1. Pick the vehicle at the top of the vehicle editor and press **Save as file...**, or right-click it in the list. On the *World map* it is the *Save* button.
2. Choose a name. In `data\vehicles`, where the window starts, the game finds it at every workbench.

The game's own function writes it, the one it saves worlds with. So the file has everything: blocks, paint, properties, microcontrollers with their scripts, and wires. Switches and values are as they were at that moment. **Open in the block editor** does the same without a file.

* You have to be in the world, and the vehicle has to be loaded: go near it.
* Blocks of mods you don't have are missing in it.
* It works next to mods that change how the game writes vehicles, such as *physics_fixes* of SWML. The vehicle is then written by the game's plain function, without the mod's part in it.
* The author names are missing: the game drops them when a vehicle spawns. Other people's builds are still theirs, so ask before you share or upload one.

## Component mods

Make a new component in the [Component studio](2-Every-Section.md#component-studio), or pick one there and change it.

* **Save** puts it into a mod of your own, in `%APPDATA%\Stormworks\data\mods`, next to the original. **Save as...** lets you choose the mod and the key. Turn the mod on when you start a world, under Mods.
* **Over the original**, under *Save as...*, changes the mod itself and keeps the old file as `.bak`. Good for your own mods. A workshop mod is put back by Steam with its next update, and everybody who plays with you needs the same file. The game's own blocks can only be saved as a mod.
* A mod is read when the world starts. Load the world again after each change.
* In multiplayer everybody needs the same mod.
* Most mods belong to their authors. Ask before you upload a changed one.

## Changing the running game

Press **Enable editing** in the bottom bar first, or F2. It counts for every page.

* It is off every time the Live Editor starts. It stays on when the game restarts.
* On somebody else's server it depends on what you change, see [As a guest](#as-a-guest-on-somebody-elses-server).
* Values you **hold** or **keep** are let go when you switch it off or close the Live Editor.
* A wrong value can break a vehicle or crash the game. Save first.

### As a guest on somebody else's server

**Hosts:** tick **Guests may edit** on the *Player* page. Everybody who joins becomes an admin, and their Live Editor unlocks by itself. Admins can also kick and ban, so use it with people you know. Switching it off takes back the rights it gave. It works in a world you host from the game, and on your dedicated server with the Live Editor on the server's PC.

**Your own server on your own PC:** nothing is locked. **Edit on the server** goes from your game to the server itself, where vehicles, NPCs, money and everything else can be changed for everybody. **Back to the game** returns. It counts as yours if `server64.exe` runs on this PC and has you in its list of players.

**Without either**, as a guest: your PC only has a copy of the world. So a change either goes to the server, or only you see it.

| What | Who can | Where it changes |
|---|---|---|
| Vehicles: nodes, microcontrollers, internal state, fluids, electric, torque, radios | Everybody | Only on your PC. The server's next update of a value puts it back, unless you hold it |
| Time, weather, wind, settings | Admins, and everybody if the server's *settings_menu_lock* is off. This is the game's own rule | On the server, for everybody |
| Your health, breath, warmth, items and position, health and items of NPCs | Admins | On the server, for everybody |
| Physics constants, weapons, other values of your character, raw memory | Admins | Only on your PC |
| NPC AI and targets, money, research points, rights, putting vehicles into the world | Only the host | |

Without the Live Editor, the host makes you an admin by typing `?add_admin` and your number in the chat. The page shows the number. The server itself does not check rights for health, items and positions, so this program does.

To change a vehicle for everybody, edit its file in the block editor, save it, and spawn it at a workbench. Or let the host use the Live Editor: in the host's own world everything can be changed.

### Vehicles, the player and the game

* **Block inputs and outputs** (Logic, Properties, Radios, and the *Inputs* button on Fluids, Electric and Torque): works like on the Microcontrollers tab. An input stays at what you set, no matter what is wired to it. An output passes your value on to everything wired to it. Outputs that nothing reads can't be set.
* **Internal state**: what a block or microcontroller element remembers from tick to tick. Use the **State** button on the Logic tab, or *Internal state* in Properties and on the Microcontrollers tab. Names come from the game's save code. *Unnamed* adds the values the game's code uses without a name, and *Changing* shows only those that move, to find out what they do. A value the game works out every tick goes back at once unless you tick **Keep**. Pointers, list sizes and the block's place are left out, because changing them crashes the game.
* **Fluids**: *Change* sets the litres of each fluid and the temperature of a pipe run, tank or room, or fills and empties it. **Electric**: charge of each battery, or the whole circuit. **Torque**: speed of a shaft or modular engine. The game moves on from there, unless you tick **Keep**.
* **Player**: *Breath*, *Warmth*, *Dryness* and *Radiation* change by themselves, so keep them if they should stay. *No damage*, *Noclip* and *Endless ammo* are the game's own settings and count for everybody.
* **Settings, physics constants, time and weather** act at once. The game saves settings and constants with the world. **Reset all** puts the physics back to normal.
* **Weapons** counts for every gun in the world, and lasts until the game is restarted.
* Money and research points are saved with the world too.

### Microcontrollers and NPCs

This is about the ones running in the game. To build one or change its file, use the [MC creator](7-Microcontrollers.md).

**Microcontrollers**: click an element. *Inputs and outputs* lists its ports and settings.

* Click a number to type, or drag it. Decimals work everywhere. Click an on/off to switch it. *Channels* opens the 32 numbers and 32 on/offs of a composite, and each can be set on its own while the others go on.
* What you set is held, and shown in orange, until you press **Let go**. The game applies it at the start of every tick, so nothing in between sees the old value.
* Changing an output changes what everything wired to it receives. The element still works out its own result, shown under *Value now*.
* Elements that take something from the vehicle or give something to it work the same way, so you can feed a board test values or drive a node by hand.
* Settings such as properties, constants, limits and memory change at once and last until the vehicle is spawned again. Your saved vehicle and its wiring are never touched. Texts, video and audio can't be changed.

**NPCs**: click an NPC, then use the *Change* tab.

* **Health** with Heal, Knock out and Kill. Heal also brings back a dead NPC. **Revivable for** is the time it has left while it is down.
* **AI**, **AI state**, **Target**, **Destination**, **Team** and **Attacks teams** are the same values that addons set with `server.setAIState`, `setAITarget` and so on. What a state does depends on the seat. NPCs on foot pick their own target from the teams they attack.
* **Position** moves it, **Large**, **Small** and **Outfit** are what it carries. These and the health go through the game's own functions, so physics and other players in your game follow. Position and outfit need a loaded NPC, one near a player.
* **Keep** writes a value over and over, against an addon or the game changing it. If an addon sets it every tick as well, it can flicker between the two.
* **Undo** and **Changes** work as on the Memory page. A move can't be undone.

### Memory

* Double-click a hex, whole number or decimal value and type a new one. Enter writes it, Escape cancels.
* Right-click a row for other types (byte, 16 and 64 bit, double, text, a row of bytes) and for **Hold it**, which keeps writing the value. The game sets many values again every tick, so those only stay changed while held.
* **Undo** puts the last value back, **Changes** lists everything you wrote. Holding stops by itself when the block or vehicle is gone.
* On somebody else's server it needs admin rights there. It never writes to the game's code or constants. (The Weapons page does change its two tables, and only those.)
* A wrong value, above all a changed pointer (8-byte values under "Points to"), can crash the game. Save first.
