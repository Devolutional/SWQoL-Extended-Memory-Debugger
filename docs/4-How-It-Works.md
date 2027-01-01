# 4. How it works and its limits

[Back to the overview](../README.md) | Previous: [Changing things](3-Changing-Things.md) | Next: [HTTP listeners](5-HTTP-Listeners.md)

Background for the numbers you see. You don't need it to use the program.

* [The 3D view and flight](#the-3d-view-and-flight)
* [Float check](#float-check)
* [Classes, Calls and Memory](#classes-calls-and-memory)
* [World map, NPCs, Radios and Game data](#world-map-npcs-radios-and-game-data)
* [Fluids, Electric and Torque](#fluids-electric-and-torque)
* [Electric use of every block](#electric-use-of-every-block)
* [How much force modular engines give](#how-much-force-modular-engines-give)
* [The in-game overlay](#the-in-game-overlay)
* [On somebody else's server](#on-somebody-elses-server)
* [Limits](#limits)

## The 3D view and flight

Models are read from the game's folder (`rom\meshes`, `rom\data\definitions`), hull blocks from their surfaces in memory. A block without a model there is drawn as cubes. *Real shapes* off shows one cube per voxel. Moving parts are shown at rest.

**Flight** draws and lists the forces on the vehicle, either as it flies now or for a speed, nose angle and slip you set:

* Hull faces by what the air does to them: lifting (green), pressing down (red), braking (orange), and one arrow for every direction the hull has faces in.
* Wings and fins, and every rotor, propeller, jet and rocket with its disc, thrust, RPS, pitch and blades. Point at an arrow for the numbers.
* Center of mass, of lift and of thrust, and how far apart they are.
* What turns the vehicle right now, whether the air turns the nose back or further away for each degree it is off, and what stands out.

Hull, wing and propulsion forces use the game's own formulas. A hovering test helicopter came out at 7.6 kN of thrust for 7.6 kN of weight. Not included: fins turned by logic (they count at rest), the twist a spinning rotor puts on the body, water jets and RCS thrusters. Turning speeds use the weight of the blocks without fluids.

**NPCs and vehicles**: click the vehicle or the seat on the NPCs page to open it in the vehicle editor, with the seat selected. The overview there lists everybody on board.

**Performance** shows the graphs of the game's F1 overlay: the main thread (PRE FRAME, its parts, HARDWARE) and one graph for each of the game's threads with all its named parts, plus F1's numbers for graphics memory and network. It reads the profiler of the game itself, so it needs game build v1.15.33. Click a part to hide it, *Freeze* holds the graph to look at a slow frame. On another build, or with a dedicated server, it shows what is left: frame lengths from the overlay, ticks, processor and memory.

**Pipes and shafts** are traced from the connection faces in the blocks' definitions, the way the game joins them. On test vehicles the runs were the same as the game's own. The same pipe block carries a fluid or a shaft, depending on what it meets.

* Live, contents, pressure and RPS are the game's own numbers. In a file and in the vehicle editor nothing flows yet, so the fluid is worked out: from tanks that are not empty, then from what engines, manifolds, scoops and rockets expect at that port, then on through valves, pumps and filters. If nothing says what it is, it stays "unknown fluid".
* Connections of blocks from mods that are not installed on this PC are not known, so a run ends there.

**Joined bodies**: pivots, hinges, sliders, winches and flexible ammo belts join bodies. Wires and ropes don't, and the game splits those bodies into separate vehicles when they spawn.

**Each sub-body**: dry is the sum of its blocks, wet adds the fluids in its tanks. The game itself makes light sub-bodies heavier in its physics, at least 1/40 of the heaviest one, and corrects gravity for it. The weights shown are the real ones, without that.

## Float check

It builds the same closed skin around each body that the game builds for buoyancy, and compares it with the weight. On the test vehicles the skin had the same size as in the game, or was off by up to 0.5 m². Then it looks for the depth and the lean at which everything is in balance.

* Compared with the game's own physics: a barge with its weight on one side leaned 16.5°, the check said 16. A top-heavy boat leaned about 36°, the check said 35. The depth of a raft was 7 cm off.
* Waves, wind, speed, and water that runs in are not part of it.
* A hull with a hole counts as open, as in the game.
* In a file the tanks count as empty, so it says *Weighs, no fluids*. Live, and in the game's editor, the fluids count.

## Classes, Calls and Memory

**Where it comes from**: class names and what they are built on are stored in the game's exe (about 1960 classes and 23,800 functions). The game does not contain function names, parameters or field types. Those are worked out from the machine code: which registers a function reads, how it uses each value, and which text it uses with it. So:

* A type can be wrong or `?` where the code hardly touches a value, and a parameter that is only passed on may be missing.
* Functions that were worked out have a name (`step`, `load_settings`, `render`...). The others have a number: `fn_68` is place 68 in the class's function table, `sub_42E880` is at that offset in the exe. **Name it** gives a function your own name, right-click a field to name that. The names are saved in `function_names.txt` next to the exe.
* All offsets are read from the running version's exe, so this part also works after a game update. Only the built-in names could then be off.
* `vehicle` and `vehicle_body` have no class name in the game. They are listed with the fields and functions that are known.

**Classes**: *On this vehicle* lists the classes of the selected vehicle's blocks, microcontroller elements and ports. The other choices go through the whole game. *Structure* shows the values of one block live. *Functions* leaves out what a class only inherits and what does nothing, both can be ticked on. Click a function for its parameters, the fields it reads and writes, what it calls, who calls it, and its code. *Save as text* writes a class like a C++ struct.

**Calls**: press **Record calls**. From then on every call is counted with its object, its caller and what it was given. While it records, the game's function tables point at a small counter. Stopping or closing the Live Editor puts them back. If the Live Editor is killed, the next start puts them back.

* Only functions with a place in a function table can be recorded. Others show up as callers.
* *Whole game* counts everything, physics included. *Type checks* shows the "is this a radar?" kind of functions that the game runs all the time.

**Memory**: *Used by* names the functions that read or write each field, with a `*` for writing. During a recording the ones running right now are green, and the panel on the right lists every function running on that block or vehicle, how often, and where it is called from.

## World map, NPCs, Radios and Game data

**The world in 3D** uses the game's own land and building models from `rom\data\tiles` and `rom\meshes`. Land further than 2.5 km away is drawn without buildings, and simplified. Doors, cranes and other moving parts of the land stand still. Vehicles that are not loaded have no blocks in memory, so they show as a dot.

**World map**: drag to move, wheel to zoom, click to select, right-click for a marker, distances and coordinates. *Layers* turns things on and off (the 2000 or so loot spots are off at first). *All* shows the whole seed. Land shapes come from `rom\data\tiles` next to the running game.

**You**: distances and NPC reactions are measured against you and your vehicles. A vehicle counts as yours if you sit in it, press *Mark as mine*, or if a player spawned it from a workbench and it has your name in its author list or you are the only player. Vehicles spawned by addons, scripts or the map never count by themselves, crewed or not. *Came from* in a vehicle's details shows which it is. The game does not store who spawned a vehicle, so with several players a workshop vehicle you spawned has to be marked by hand.

**Radios**: every radio on loaded vehicles, and the radios in players' hands, grouped by frequency: transmitting, receiving, no signal or no power, the signal strength, which radio it hears, and the data it sends or gets. Click one for all 32 numbers and 32 on/off channels in both directions, what is wired to it, its range and power, and why each other radio on the frequency does or does not reach it. *Save CSV* writes everything to a file. The signal comes from the game, and the partner is worked out with the game's own formula: ranges add up, low power and water shorten them, and a listener only gets the strongest sender. On somebody else's server only your own radios are listed.

**NPCs**: seat AI (pilots, gunners, designators) only does what addons tell it with `setAIState` and `setAITarget...`. Armed NPCs on foot pick targets by themselves: the closest living target of a team they attack, within 500 m, in front of them and in sight. The page shows both. *Behavior and distance* sums up, per AI state, how long NPCs were in it, how far away you were when it began, and how often they were after you. Recording starts when you first open World map, NPCs or Game data.

**Ballistics**: muzzle speed, drag and lifetime are read from the running game. The calculator repeats the game's own steps, including gravity that falls off with height, wind, and rounds that disappear below 50 m/s. *Copy as Lua* gives you the same calculation for a microcontroller. Rockets are not included.

Command line: `--dump out.json` writes all vehicles to a file without opening a window, `--inject` loads the overlay, `--pid N` picks a process, `--open FILE` opens a vehicle, microcontroller or addon, `--tab N` opens a tab (9 World, 10 NPCs, 11 Data, 12 Radios, 13 Fluids, 14 Electric, 15 Torque, 16 Classes, 17 Calls, 18 Player, 19 Performance, 20 Game overlay, 21 Files, 22 Component mods, 23 MC creator).

## Fluids, Electric and Torque

They show the vehicle selected at the top. Click a port to select its block, right-click a run, circuit or shaft to plot it on the Watch page or open it on the Memory page.

* A pipe run holds 40 l in total, whether it is one pipe or fifty. Fluid in pipes has no weight.
* Flow is what the port moves per second at 60 ticks: *gives* is into the pipe, *takes* is out of it.
* *Power it gets* is the charge the block sees. The time until empty is measured over the last 8 seconds.
* "Drives it" and "Slows it" compare the blocks on one shaft with each other. The game has no unit for that number.

## Electric use of every block

Read out of the game's code, and measured on a running game for 156 electric blocks. *Game data > Electric use* has the list, *Formulas* the calculations.

* A block takes `amount x charge` each tick, 60 ticks a second. On a half-empty battery it gets half, and works half as well.
* One battery gives at most 10 units per tick. Batteries hold 1,600, 12,800 and 256,000 units.
* The numbers are for a full battery. "From the code" marks the few that were not measured.
* Lua blocks of mods work out their use in their script, so the list can't know it.

## How much force modular engines give

Read out of the game's engine code and measured on a running 24-cylinder engine: the formula matched the game's speed tick by tick, to within 0.2 percent, and the rest was its alternator.

`push = 0.32 x size x RPS x curve x fuel throttle x mixture x exhaust`, the inertia times the RPS gained per tick. This is the same number as "Drives it" on the Torque page.

* size: the blocks it fills: 1 for a 1x1 cylinder, 27 for a 3x3 piston, 125 for a 5x5 piston. Measured with 1x1 cylinders, the pistons run through the same code
* curve: `4(x + 0.5) / (x + 1)² - 1` with x = RPS / 50. It is 1 at standstill and 0.5 at 50 RPS
* mixture: `1 - 2(m - 0.6)²` with `m = (h - AFR) / (h - l)`, `h = 16 + 4t`, `l = 12 - 2t`, t = temperature / 100 (at most 1). Best at 13.6 cold and 14 hot. Outside l to h nothing burns
* exhaust: 0 to 1, how freely the exhaust gets out

| RPS | 1x1 cylinder | 3x3 piston | 5x5 piston |
|---|---|---|---|
| 10 | 3.0 | 82 | 378 |
| 20 | 5.4 | 145 | 669 |
| 30 | 6.9 | 186 | 862 |
| 50 | 8.0 | 216 | 1000 |
| 60 | 7.8 | 210 | 972 |

* Fuel is cut above 60 RPS. Nothing burns below 2 RPS.
* The engine loses 1% of its speed every tick: `0.01 x inertia x RPS`. A flywheel's own inertia is free of that.
* Inertia (`engine_max_force` in the block files) adds up from 1: crankshaft 0.7, 3x1 8, 3x3 15, 5x5 25; cylinder 0.6, 3x3 piston 12, 5x5 piston 15; flywheel 150, 600, 2400.
* Fuel burnt: `0.0024 x size x RPS x throttle` litres a second. Damage starts above 115 °C, and any damage halves the push.

## The in-game overlay

**Radar targets**: a box around every vehicle a radar should pick up, worked out with the game's own rule: inside the field of view, inside the effective range, and heavy enough for the distance. Green is in the beam now, yellow is inside the sweep, so the beam gets there. The number is the signal strength. At most the 8 strongest for each radar.

**Radar ID and data** is what the radar really has on its composite, read from its last scan. For ID slot 1 that is on/off 1 and numbers 1 to 4, for slot 2 on/off 2 and numbers 5 to 8, and so on: distance, azimuth, elevation (both in turns), and the ticks since it was seen. The game's noise is in these numbers, so they jump a little around the real place.

**Weapon trajectories**: the path of every gun and rocket launcher for the way it points, the ammo it holds, the speed of its vehicle and the wind. The label has the ammo, range, flight time and spread. The path ends at sea level, or where the round vanishes or its fuse ends it.

Hills and buildings are not checked for either of them, so a target behind a hill still gets a box.

**Draw distance**

* A longer view distance also thins the clear-weather haze to match. Real fog, rain and storms stay.
* More distance costs frame rate, above all parts and trees.
* **Why radar drawings used to stop about 2 km from your vehicle:** the game unloads it there. Nothing runs on it any more, radars included. *Vehicles stay loaded* moves that distance. Vehicles that are unloaded anyway are drawn as they were.
* It also keeps every other vehicle within the distance running, so a large value costs a lot of processor time in a busy world.
* The distance on the *Radars and weapons* page is only for what the overlay draws. On somebody else's server other people's vehicles stay at 100 m.

**Editor pages**

* Dry is the blocks alone. Wet adds the fluids in the tanks, weighed the way the game does it. That includes custom tanks, if they are closed. What prefab tanks lose to the pipes on them is taken off, with valves closed.
* Lift uses the game's own rules for hull surfaces, wings and fins. Rotors, propellers, jets and rockets are not part of it. Custom (modular) doors count as open holes.
* The game only traces one connected skin per body. If it starts on a small loose part, the hull gives no lift in the game either, and the Flight page says so.
* **XML** on the Selected part page is the block exactly as the game would save it, for every block except microcontrollers. With **Live** on, changes go in while you type, and one undo takes back a whole edit. Properties at their default are left out by the game, so their names are listed below the text. Position (`vp`), rotation (`r`) and the surface count in `sc` cannot be changed there.
* Radar beams end at the "Effective Range" of the radar's menu: range x 0.02 x 0.02 / (FOV X x FOV Y). The first radars have a fixed range.
* **Ocean line** (blue): the water around the vehicle, where it cuts the hull, a line on the water under each beam, and the horizon at the end of it. The white line is level, so the angle between it and the beam is the pitch. It works on vehicles with a radar while Radar FOV is on.
* By itself the water sits where the vehicle floats: wet mass against the space inside the hull, lying level and still. On test hulls from 1.4 to 40 t that was at most 13 cm off. A list or trim is not part of it. For an aircraft, or a vehicle that does not float, untick *Ocean line where the vehicle floats* on the Radars page and type the height.
* The joint drawing reaches to the furthest block of the sub-body, measured from the axis. It shows the turning axis (red), the zero position (white) and the range, or "free" without a limit.
* The oldest radars get their width and direction from logic. The editor shows their widest setting, the world shows the current one.
* Wires follow a moved block. A move into another block changes nothing.
* Save your vehicle before loading or unloading the overlay, or experimenting. A mod like this can crash the game.
* Values are written as typed. Some that the game's menu would not allow can make a vehicle unstable.
* Works next to many SWML mods, but not all: *Mechanisms* has resulted in crashes so far, so don't run it together with this tool. If one of them already changes the same thing, that tweak stays off and the Settings page says so. *Physics Fixes* 0.34.0 and later has the same guard for edited rotations as *Placement Transform Editing*, so the overlay leaves that part to it.
* Editor Tools only start on game build v1.15.33. On another build they say so, and the rest keeps working if its patterns still match.
* Settings are saved to `swEditorOverlay.toml` in the game folder. An existing `swQolSuite.toml` is read as a starting point and never changed.

## Physics

The game's physics engine is Bullet, with double precision. On the test server it made 3 steps in every game tick. Things that are parked go to sleep and cost next to nothing. What costs is everything that stays awake: ships at sea, vehicles with a crew, and NPCs.

* **Contacts:** in every step Bullet works out from scratch where two bodies touch. On a warship at sea none of the 20 pairs of turret and hull moved as much as 0.1 mm against each other from step to step. *Keep contacts that don't change* works a pair out again once the two moved 0.5 mm against each other, or when a shape or the grip changed. In between only the places of the known points are brought up to date. Sensors, which the game reads once per tick, are tested once per tick instead of in each step.
* **Hitboxes:** an NPC is 3 bodies, 3 sensors and about 10 hitboxes on the limbs. Those are all in one collision group, so Bullet tests every limb against the others near it, mostly those of the same NPC. With 100 NPCs that was 87 % of all collision pairs. The result is stored and never read. Shots are ray tests, which don't use these pairs.
* **Rest:** the game wakes the bodies of every NPC in every tick, so they never sleep.

Time of the physics thread per game tick, measured in the game's dedicated server on a test PC. It varies by about a fifth from run to run:

| | The game's own | Contacts kept, hitbox checks skipped |
|---|---|---|
| 49 NPCs seated in a vehicle at sea | 5.4 ms | 1.2 ms |
| 49 NPCs seated in a vehicle on land | 4.0 ms | 1.2 ms |
| 100 NPCs standing | 6.0 ms | 1.1 ms |
| A warship with 20 bodies at sea, nobody on board | 0.8 ms | 0.5 ms |

The hitbox switch also takes about half off the main thread's time with 100 NPCs.

To check that nothing else changes, the same scenes ran with and without it: vehicles dropped on flat and sloped floors, a warship at sea, a drone's flight, and NPCs with a teleport, explosions, a death and the floor removed. The results stayed within what two runs of the unchanged game differ by. A pile of vehicles or a body on the ground lands somewhere else every time, also without it.

* With *Let NPCs rest*, somebody starts to fall up to 0.1 seconds later when the floor vanishes under them.
* NPCs in or on a vehicle that is awake don't rest. Animals are left out of both NPC switches. Ropes are always worked out in full.
* No code of the game is changed. Bullet has places for functions of the game: a filter for pairs, a call before each step, and one for each pair. If another mod uses one of the first two, this stays off and says so.
* The first contacts are compared with what the program expects. If they look different, no contacts are kept, and the page says so.
* This was measured in the dedicated server. The game itself has the same structures in its exe, but it was not measured there.

## On somebody else's server

The Live Editor and the overlay read the world as a guest too, but the server sends a guest less:

* What can be changed there is on [Changing things](3-Changing-Things.md#as-a-guest-on-somebody-elses-server). Changes go to the server as the same requests that the game's own menus send.
* Vehicles and players show up as far as the server's *map_show_vehicles* and *map_show_players* settings allow. What its map hides is only listed within 100 m of you.
* The server does not send who spawned a vehicle, only its author. A vehicle counts as yours if you sit in it, if the author's name is yours, or if you press *Mark as mine*. A workshop vehicle you spawned has to be marked by hand.
* Vehicles out of your loading distance have a place on the map but no blocks.
* *Vehicles stay loaded* has no effect, the server decides that.

This part was tested in pieces: a real server accepted every request, and the way they are sent was checked in the code of the game's exe. It was not tried in a joined game.

## Limits

* Only vehicles the game is simulating exist as objects. Far away, unloaded vehicles have nothing to read.
* Rope nodes are listed, but not who they are connected to.
* Offsets are for v1.15.33. After a game update the tool re-detects the block and vehicle layout, warns in the status bar, and named fields may be wrong until `src/model.h` and `src/fieldmap.inc` are updated.
* Propeller rotors and skis get a separate body of about 10 mass each once the vehicle is spawned. The editor's masses do not include it.
