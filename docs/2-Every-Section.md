# 2. Every section explained

[Back to the overview](../README.md) | Previous: [Getting started](1-Getting-Started.md) | Next: [Changing things](3-Changing-Things.md)

* **[Part A: Memory Live Editor](#part-a-memory-live-editor)**, the window next to the game
  * [Vehicle](#vehicle): Vehicle editor, MC creator
  * [World](#world): World map, Player, NPCs, Radios, Game data
  * [Code](#code): Classes, Calls, Memory
  * [Modding](#modding): Component studio
  * [Files](#files): Files
  * [Tools](#tools): Performance, Game overlay, Watch, HTTP, Theme editor
* **[Part B: in-game overlay](#part-b-in-game-overlay)**, the menu inside the game
  * [Vehicle editor](#vehicle-editor): Vehicle, Selected part, All parts, Paint, Flight, Radars
  * [In the world](#in-the-world): Radars and weapons, Draw distance, Physics
  * [Game](#game): Editor options, Loading and maps, Window, Experimental
  * [Overlay](#overlay): Settings, Problems

---

# Part A: Memory Live Editor

"Can change" needs **Enable editing**, the button in the bottom bar (or F2). It counts for every page and is off every time you start the program. Next to it: **Undo**, the list of your **Changes**, and **Let go of all** for held values.

Rest the mouse on any button, box or field to see what it does. The **?** next to a page's name explains the page. A click on any number lets you type, decimals included.

## Vehicle

### Vehicle editor

Everything about one vehicle on one page.

![The vehicle editor](images/vehicle-editor.png)

| Part | What is there |
|---|---|
| Top | **Overview**: every vehicle in the world, and what the chosen one is made of |
| Middle | **The vehicle in 3D**, with switches for what is drawn on it |
| Right | **Tabs**: Logic, Microcontrollers, Fluids, Electric, Torque, Problems, Blocks |
| Bottom right | **Properties** of the block you selected |

Drag the lines between the parts to resize them. The buttons at the top right hide or show a part, and `<<` next to the tabs gives them the whole width.

#### Overview

The vehicles are sorted into groups: yours, other players, NPC, base and map, addons and missions, other.

* Vehicle ID (the same `vehicle_id` addon scripts use), blocks, mass, bodies, wires and microcontrollers
* Position and speed of each body, what the vehicle is made of, and who is on board
* **Radar**: which radars have the vehicle on their composite right now, on which ID, and with what distance, azimuth, elevation and age. Below that, the targets of the vehicle's own radars. Click one to see it in the 3D world
* **Save as file...** writes any vehicle in the world into a vehicle file, also one you never saved. See [Saving a vehicle from the world](3-Changing-Things.md#saving-a-vehicle-from-the-world)
* Right-click a vehicle in the list for *Mark as mine*, *Show on map*, *Save as vehicle file*, *Copy ID* and *Show in memory*

#### The 3D view

The game's own block models and paint. Drag to turn, right-drag to move, wheel to zoom, click to select. Top, side and front view are in the first list, and *Cut* looks inside.

| Switch | What it draws |
|---|---|
| Real shapes | The game's models. Off: one cube for each voxel |
| Paint | The colors of the vehicle |
| Wires | Every logic wire |
| Pipes | Every pipe run and shaft, see below |
| Flight | The forces on the vehicle, see below |
| Radar FOV | The field of view of every radar, where it points now, and its targets. Click a target to follow it in the 3D world. *Length* and *only radars that are on* are next to it |
| Float check | Whether it floats, in the corner, see below |

**Float check** says if the vehicle floats, how far it leans and to which side, what it weighs with its fluids, what the closed hull can carry, how much more it can take, and how deep it sits. It is worked out for calm water. Bodies that are joined by pivots or hinges count together. It is in the block editor and in the game's own editor too.

![Float check](images/float-check.png)

**Pipes** draws every pipe run and shaft through the blocks, in the block editor too:

* Fluids have the color of what is in them, with the pressure. In a file it goes by the tanks and by what engines, manifolds and valves expect there.
* Pumps are part of the run: the pipes on both sides count as one, with the lowest and highest pressure.
* Shafts show their RPS and what drives them. The ringed block is the engine, motor or tank.
* Point at a run for everything on it, or click it. That leaves only this run bright, draws the logic wires of its valves, pumps, clutches and engines, and lists what each input gets right now.

![Pipes and shafts with their logic](images/pipes.png)

**Flight** draws the forces: lift and drag on each hull face, wings, rotors, propellers, jets and rockets. It marks the centers of mass, lift and thrust, and tells you if the air holds the nose steady or turns it away. Use it live, or for a speed and angle you set.

**Sub-bodies** lists the main body and everything a pivot, hinge or track carries: dry and wet weight, center of mass and center of lift. Tick a body to mark its centers in the picture, or **All sub-bodies** for every one. All are off at first. Wet counts the fluids that are in it right now.

![Weight and centers of each sub-body](images/sub-bodies.png)

**Edit blocks** opens the vehicle in the block editor: add, remove, move, turn and paint blocks, and change each block's properties, XML, internal state and wires. See [Building in the block editor](3-Changing-Things.md#building-in-the-block-editor).

![Block editor](images/block-editor.png)

#### Logic

Every logic input and output with its live value and what it is wired to. Filter by type, or show only wired or active ones.

* **Can change:** inputs and outputs, live. A set input ignores its wire until you let it go.
* **State** opens what the block remembers between ticks.
* Right-click a node to plot it on the **Watch** page.

#### Microcontrollers

Every element inside each microcontroller, with settings, inputs and outputs, live out of the game.

* **Lua script**: the loaded script with syntax colors and its length. Copy it or save it as a file.
* **Can change:** inputs, outputs, each composite channel, properties, constants and internal state. Your saved vehicle is not touched.

#### Fluids

Every pipe run with contents, pressure, temperature and flow at each port, plus tanks, custom tanks and rooms. Also lists fluid ports that lead nowhere.

* **Can change:** litres of each fluid and the temperature. Fill or empty with one click.

#### Electric

Every circuit with charge, drain, time until empty, its batteries, sources and consumers.

* **Can change:** the charge of one battery or of the whole circuit.

#### Torque

Every shaft with RPS and inertia, what drives it, what slows it, and how far each clutch is engaged. Modular engines are listed with the push they give, best push at this RPS, loss, temperature and advice on fuel and air.

* **Can change:** the speed of a shaft or a modular engine.

#### Problems

Checks the vehicle every 2 seconds for NaN or infinite values, overlapping blocks, wires between mismatched nodes, scripts close to 8192 characters and unconnected inputs.

#### Blocks

A searchable list of every block: name, custom name, engine class, definition, body, position, mass and memory address. *Hide plain blocks* leaves only the working parts. Click a block to select it.

### MC creator

Builds microcontrollers and runs them without the game: place and wire elements, write Lua, set the inputs, step tick by tick, and touch the monitor with the mouse. A click on a Lua script opens the code editor, with suggestions, parameter help and marked mistakes. Projects split a script into files and classes. It has [a page of its own](7-Microcontrollers.md).

![The microcontroller creator](images/mc-creator.png)

## World

### World map

In **3D**: the land and buildings of the loaded seed, the sea, and every loaded vehicle and person at its real size, moving live. Vehicles are built from their real blocks. People and animals are simple figures that face the way they look, and a line shows where the eyes of the selected one point.

Drag to turn, right-drag to move, Shift + right-drag for up and down, wheel to zoom, double-click to go there. *Layers* sets how far the land is drawn and whether buildings show. **Map** is the flat map.

![The world in 3D](images/world-3d.png)

Both show vehicles, players, NPCs, animals, objects, fires, zones, volcanoes, oil, storms and shells in flight with where they will land. The flat map can also show wind, rain, fog or temperature.

* **Radar targets**: in 3D, a box where a radar says its target is, with ID, distance, azimuth and elevation, the path it took in the last minute (orange), and where it will be in 3 seconds (blue). The list on the right has them under *Radar targets*. Choose one for all its data, and tick **Follow** to stay with it. It also shows the fields of view of the radars.

![Radar targets in the 3D world](images/radar-targets.png)

* **Layers** switches each kind on and off.
* Click anything for its data. Right-click for a marker, distances and coordinates.
* Works in single player, as host, and when you join somebody else's server. As a guest you see what that server lets you see, see [Limits](4-How-It-Works.md#on-somebody-elses-server).

### Player

You, or another player in your world.

* **Can change:** health, breath, warmth, dryness, radiation, position, what you carry, outfit, money, research points, rights, and every named field of your character
* *No damage*, *Noclip* and *Endless ammo* switches. They count for everybody.
* **Guests may edit** (as host): opens your world to the Live Editors of everybody who joins

![Player page](images/player.png)

### NPCs

Every NPC with the vehicle and seat it is in, AI state, target, health, distance to you, and whether it is hostile, able to attack or attacking.

* **Can change:** health (heal, knock out, kill, revive), AI state, target, destination, team, position and items
* **Behavior** records how long each state lasted and how far away you were when it began.

![NPCs page](images/npc-edit.png)

### Radios

Every active radio, grouped by frequency: transmitting or receiving, signal strength, who hears whom, and the data. Click one for all 32 numbers and 32 on/offs in both directions, and for the reason why another radio does or does not reach it.

* **Can change:** data, frequency, transmit and range.
* *Save CSV* writes everything to a file.

### Game data

Values of the whole game, in sections on the left. Rest the mouse on one to see what it is for.

| Section | What it is |
|---|---|
| Clock and load | Ticks per second, time of day, seed, money, how much the physics has to do |
| Weather | Weather at a place, and setting it |
| Vehicle physics | Forces and speeds of the selected vehicle |
| Ballistics | Data of every gun, range tables and a firing calculator. *Copy as Lua* gives you the calculation for a microcontroller |
| Formulas | How the game calculates: electricity, modular engines, torque, fluids, water, air, weapons, radar, radio, world. Each one is explained in plain words, with what every name in it means (size, ln, charge, AFR ...). Type your numbers, and it gives the result |
| Electric use | What every block takes and gives per tick, idle and working, and how long a battery lasts. Mods included |
| Settings | The game's own settings |
| Physics constants | Gravity, air and water drag, friction and more. *Reset all* puts them back |
| Weapons | The values of each ammo type. Counts for every gun until the game is restarted |
| Game rules | Fixed rules of the game, for looking up |
| Values in files | Values from the game's data files |
| Addresses | Memory addresses of the main objects |

![Formulas](images/formulas.png)

* **Can change:** time, weather, settings, physics constants and weapons

## Code

For addon, mod and tool makers.

### Classes

Every class in the game: what it is built on, its fields with offset, type and live value, and its functions with parameters, return type and code. Give functions and fields your own names. *Save as text* writes a class like a C++ struct.

### Calls

Press **Record calls** to see which game functions run on which block, how often, and where they are called from.

### Memory

Raw bytes of any object, with field names and the functions that use each field. Changes light up, and pointers can be followed.

* **Can change:** any value. Double-click to type, right-click for other types and **Hold it**. **Undo** and **Changes** keep track.

![Memory page during a recording](images/memory-calls.png)

## Modding

### Component studio

Makes components for the game and opens those of the game and of every mod you are subscribed to. The list on the left has your mods first.

* **New component** starts with a plain block, a ready-made script (gadget, motor, tank, thruster, turning part, sensor) or a copy of any other component.
* **Shape**: add and remove cells in 3D, choose the face of each side, and let shafts or pipes through
* **Nodes**: logic nodes with their kind, label and cell
* **Model**: brings in `.obj` and `.ply` files, for example from Blender, and writes models out as `.obj`
* **Script**: the Lua of the component, with suggestions for the game's `component`, `matrix` and `parser` functions
* **Test** runs the script here, with inputs you set, and draws the models it turns or moves
* **Files**, **Settings** and **XML**: sounds, everything packed into it, every value of the block
* The button at the top says what is wrong with it, and repairs most of it.

How to save and use it: [Changing things](3-Changing-Things.md#component-mods).

![Component studio](images/component-mods.png)

## Files

Works without the game running, too.

### Files

Every vehicle, microcontroller and addon on this PC: your own, the workshop ones you are subscribed to, and those that come with the game. *Open a file...* or dropping one on the window opens any other.

* **Vehicles** open in the vehicle editor. The summary lists blocks, mass, cost, microcontrollers, and the mods it needs.
* **Microcontrollers** open in the MC creator.
* **Addons**: edit `script.lua` in the same editor as the scripts of microcontrollers, with suggestions for `server`, and look through locations and what spawns there.
* **Steam names** asks Steam for the titles of your workshop items. Only the item numbers are sent.

## Tools

### Performance

The game's F1 graph, live: what every part of a frame cost, one graph per game thread, ticks per second, processor and memory. *Freeze* holds it to look at a slow frame.

![Performance page](images/performance.png)

### Game overlay

Load the overlay, and change its draw distances and world drawings from this window.

### Watch

Live plots of any node or value. Add them with a right-click on the other pages.

### HTTP

Receives what addons (`server.httpGet`) and microcontrollers (`async.httpGet`) send. It lists requests, plots each parameter and sends back a reply you write. See [HTTP listeners](5-HTTP-Listeners.md).

### Theme editor

Every color of the window, the corners, the spacing and the fonts. Changes show at once.

* Pick a ready-made theme, or **From two colors...** to make one out of a background and an accent.
* Click anything in the preview on the right to get to its color. **Hard to read** marks text that is too close to its background, a click repairs it.
* **Save as...** keeps it in the *themes* folder next to the program. **Copy** and **Paste** pass a theme on as text.

---

# Part B: in-game overlay

Press `~` in the game. Pages on the left, the chosen page on the right.

![The overlay menu](images/overlay-menu.png)

## Vehicle editor

These pages need a vehicle open at a workbench. Nothing is drawn while the vehicle is out of sight: in the microcontroller editor, and in the views to load, save or share. **Undo** at the top goes back up to 64 steps for changes made in this menu.

### Vehicle

Parts, voxels, bodies, wires, size, dry and wet mass, and the centers of mass and lift. *Dry* is the blocks alone, *wet* adds the fluids in the tanks.

| Switch | What it draws |
|---|---|
| Will It Float? | A check in the top right corner: whether the vehicle floats, how it leans, how deep it sits and what the hull can still carry. On at first |
| Selection Box | A box around the selected part |
| Selected Wires | The wires of the selected part, through blocks |
| All Wires | Every wire of the vehicle |
| Fluid Pipes | Every pipe run with a fluid, through the blocks, in the color of what is in it |
| RPS Shafts | Every pipe run that passes on RPS, with the engine or motor that drives it (ringed) |
| Pivots & Hinges | The area each pivot or hinge swings its sub-body through, with its axis and limits |
| Numbers on Screen | The numbers of this page in a corner, also while the menu is hidden |

Select a pipe, or a valve, pump, engine or clutch on it, and only that run stays bright, together with the logic wires that go into the blocks on it.

![Fluid Pipes and RPS Shafts, here on a test drawing of a vehicle](images/overlay-pipes.png)

### Selected part

Everything about one block. Select it with **Ctrl + "Camera Set Origin"**, or on the *All parts* page.

* Rename it
* **Move and rotate**: by blocks, or quarter turns. Wires follow. A blocked move changes nothing.
* **Properties**: change the saved settings, on this block or on every block of its type. Not limited to the game's slider range.
* **XML**: the block as the game saves it, to edit as text. With **Live** on, changes go in while you type.
* **Logic nodes**: where each wire goes

### All parts

A searchable list of every part by name, type or custom name, sorted by name or mass. Click one to select it.

### Paint

The colors in use. Replace one color on the whole vehicle, or color a single part.

### Flight

Dry and wet mass with their centers, and the lift in level flight for a direction, speed and nose angle you set. It tells you how much of the weight the lift carries. Switches: *Center of Mass*, *Center of Lift*.

The table of **sub-bodies** has dry and wet weight, centers and lift of each body. Its **Show** boxes (off at first) mark the center of mass of a body on the vehicle, and its lift while *Center of Lift* is on. **All Sub-Bodies** marks every one.

A body that nothing joins to the main body spawns as a vehicle of its own. It is listed as *not joined*, and the centers of the vehicle leave it out.

### Radars

Every radar with width, height, pitch, effective range and sweep.

* **Radar FOV** draws the field of view out to the effective range. *Drawn length* shortens it.
* **Ocean Line** draws the water surface, so you can compare the radar's pitch with it. It sits where the vehicle floats, or at a height you set.

## In the world

### Radars and weapons

Drawn on spawned vehicles while you play, up to the distance set with *Drawn up to* (100 m to 20 km).

| Switch | What it draws |
|---|---|
| Radar FOV | The field of view of every radar, as plain lines |
| Only Radars That Are On | Off at first. Leaves out the FOV, direction and targets of radars that are switched off or have no power. *On* means *Activate* is on and it has electricity. The first radars have no *Activate*, so they only need electricity |
| Radar Direction and Sweep | Where each radar points right now, with angle and speed |
| Radar Targets | Boxes around vehicles a radar should pick up. Green: in the beam now. Yellow: within its sweep. The text shows the ID slot the radar has it on, the channel numbers of that slot, and its distance, azimuth, elevation and age |
| Weapon Trajectories | Where each gun and rocket launcher would hit, for the way it points and its ammo |

**Text** has a switch for each kind of text: radar numbers, sweep numbers, target name and distance, target strength, radar ID and data, weapon names, impact numbers. One switch at the top hides all of it, the lines stay. The editor drawings have the same switches for radar FOV, ocean line, pivots, wires and marks.

Hills and buildings are not checked. On somebody else's server, other people's vehicles are only drawn within 100 m.

### Draw distance

Sliders for how far you can see. Nothing changes until you move one, and *Game's own* puts it back.

| Slider | The game's own | Range |
|---|---|---|
| View distance | Your View Distance setting, 20 km at most | 1 to 60 km |
| Vehicles stay loaded | 1900 m | 1.9 to 20 km |
| Vehicle parts | 750 m | 0.1 to 10 km |
| Trees | 500, 1000 or 1500 m by Tree Quality | 0.1 to 6 km |

**Vehicles stay loaded** is the one for your radars. The game takes a vehicle out of the world when you are 2100 m away, and its radars stop with it. With this slider they keep running. It works in single player and when you host.

More distance costs frame rate.

### Physics

For busy worlds. All switches are off at first, and nothing is left behind when you switch them off again.

| Switch | What it does |
|---|---|
| Keep contacts that don't change | The game works out from scratch where two things touch, several times per tick. With this, that is done once they moved half a millimetre against each other. For turrets on their hull, crews in their seats, NPCs on the floor and vehicles on the ground |
| Skip useless hitbox checks | The game tests the limbs of every NPC against each other. Nothing uses the result, so this leaves it out. Works for NPCs that stand, walk or sit. Shots hit as before |
| Let NPCs rest while they stand still | Somebody who does not move is worked out in full every 16th time only, and at once when something pushes, hits or moves them |

The first two belong together: use both. [What this saves, and how it works](4-How-It-Works.md#physics). It helps where the world runs on your PC, not on a dedicated server you joined.

## Game

The tweaks of swQolSuite. "On" means switched on after the first start.

### Editor options

| Tweak | At first | What it does |
|---|---|---|
| Camera speed | | Base speed of the editor camera, and its Shift and Ctrl multipliers |
| Disable Placement Support Check | On | Place parts such as pipes without support on a side |
| Disable Merge Check | On | Merge subgrids that don't touch |
| Show Hidden Components | On | Shows parts the game hides. Reload the save to apply |
| Unlock Microcontroller Size | Off | Raises the size limits of microcontrollers, up to 64 |
| Placement Transform Editing | On | A grid of numbers to edit the rotation matrix of the part you are placing |
| Shift Copies Transform | On | Shift while picking a part with Ctrl+Click also copies its rotation |
| Component Transform Capture | Off | Edit the rotation of a part that is already placed. Experimental |

### Loading and maps

| Tweak | At first | What it does |
|---|---|---|
| Fast Main Menu Fade | On | Shorter fade into the main menu |
| Skip Loading Finish Animation | On | Skips the progress bar running to 100% |
| Map Sleep | 0 ms | The wait the game adds to the map screen (the game's own is 10 ms) |
| Multithreaded Loading | Off | Loads worlds faster, about 40% according to its author. Experimental |

### Window

| Tweak | At first | What it does |
|---|---|---|
| Disable Minimize on Lost Focus | On | The fullscreen game stays open when you tab out |
| Force Borderless Fullscreen | On | Borderless instead of exclusive fullscreen. Toggle fullscreen to apply |

### Experimental

May crash the game. Save first.

| Tweak | At first | What it does |
|---|---|---|
| SWRIPE - Illegal Property Editor | Off | Sets properties of a part past the editor's limits. Turn on *Capture Mode* (F3), then select a part |
| Dev Mode | Off | The developer tools in the main menu. Open a save and quit to the menu to apply |

## Overlay

### Join the Discord

At the bottom of the left bar. It opens the project's Discord server, https://discord.gg/B79GMnWqKr, in your browser. The program itself sends nothing. The author is `clowndancing` there.

### Report a bug

At the bottom of the left bar. Write what went wrong, tick what should go with it and press **Send**. It works while the game runs, after the game has crashed, and after this program has crashed and was started again.

| Option | What is sent |
|---|---|
| Latest crash dump | The newest `.dmp` in the game's folder or in `%LOCALAPPDATA%\CrashDumps`, or the one this program writes when it crashes itself (`app_crash.dmp`), up to 20 MB. One that is older than a day is not ticked: it is from an earlier crash |
| Snapshot of data | Versions, graphics card, overlay settings, a list of the vehicles, and the vehicle on screen with its blocks, last node values, microcontrollers and problems. It is kept while the program runs. After a crash of the game it is the state from before |
| Vehicle | A file of your choice, with its saved ones listed newest first. **Vehicle file** is the whole `.xml`, in which the game writes the names and Steam IDs of the authors. **Logic** is a table of its nodes and what they are wired to. **Microcontrollers** are all of them, with their scripts |

The report is marked with your Steam ID, which the window shows (that of the account signed in to Steam, or else of the last one used), and with the versions of the program, the overlay and the game. Nothing more is sent. Before a dump leaves your PC, the Windows name, the PC name and network addresses in it are overwritten. Steam IDs in it are not. Your message is sent as you wrote it.

For the snapshot the program writes `last_session.json` next to itself about once a minute, and deletes it when you close it. Nobody gets it unless you send a report.

Reports go to `http://51.81.86.64:8787`, the project's own server, without encryption on the way. It saves what the report holds and the time, but no network address and no name of yours. Its program is in `report-server`. To send yours somewhere else, write another address into `report_server.txt` next to the program.

### Settings

Save or load all settings, go back to the overlay's defaults, or switch every change off with *Back to the unchanged game*. *Unload the overlay* takes it out of the game. It also lists tweaks left off because another mod already changes the same thing.

### Problems

What did not work, and why. Only shown if there is something.
