# 3. Changing things

[Back to the overview](../README.md) | Previous: [Every section explained](2-Every-Section.md) | Next: [How it works and its limits](4-How-It-Works.md)

Tick **Allow editing** first.

* It is off every time the Live Editor starts.
* It does not work on somebody else's server.
* Values you **hold** or **keep** are let go when you untick it or close the Live Editor.
* A wrong value can break a vehicle or crash the game. Save first.

## Vehicles, the player and the game

* **Block inputs and outputs** (Logic nodes, the Inspector, Radios, and the *Inputs* button on Fluids, Electric and Torque): works like on the Microcontrollers page. An input stays at what you set, no matter what is wired to it. An output passes your value on to everything wired to it. Outputs that nothing reads can't be set.
* **Internal state**: what a block or microcontroller element remembers from tick to tick. Use the **State** button on Logic nodes, *Internal state* in the Inspector, or the tab of that name on the Microcontrollers page. Names come from the game's save code. *Unnamed* adds the values the game's code uses without a name, and *Changing* shows only those that move, to find out what they do. A value the game works out every tick goes back at once unless you tick **Keep**. Pointers, list sizes and the block's place are left out, because changing them crashes the game.
* **Fluids**: *Change* sets the litres of each fluid and the temperature of a pipe run, tank or room, or fills and empties it. **Electric**: charge of each battery, or the whole circuit. **Torque**: speed of a shaft or modular engine. The game moves on from there, unless you tick **Keep**.
* **Player**: *Breath*, *Warmth*, *Dryness* and *Radiation* change by themselves, so keep them if they should stay. *No damage*, *Noclip* and *Endless ammo* are the game's own settings and count for everybody.
* **Settings, physics constants, time and weather** act at once. The game saves settings and constants with the world. **Reset all** puts the physics back to normal.
* **Weapons** counts for every gun in the world, and lasts until the game is restarted.
* Money and research points are saved with the world too.

## Microcontrollers and NPCs

**Microcontrollers**: click an element. *Inputs and outputs* lists its ports and settings.

* Drag a number, or double-click it to type. Click an on/off to switch it. *Channels* opens the 32 numbers and 32 on/offs of a composite, and each can be set on its own while the others go on.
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

## Memory

* Double-click a hex, whole number or decimal value and type a new one. Enter writes it, Escape cancels.
* Right-click a row for other types (byte, 16 and 64 bit, double, text, a row of bytes) and for **Hold it**, which keeps writing the value. The game sets many values again every tick, so those only stay changed while held.
* **Undo** puts the last value back, **Changes** lists everything you wrote. Holding stops by itself when the block or vehicle is gone.
* It does not work on somebody else's server, and never writes to the game's code or constants. (The Weapons page does change its two tables, and only those.)
* A wrong value, above all a changed pointer (8-byte values under "Points to"), can crash the game. Save first.
