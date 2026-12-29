# 7. Microcontrollers

[Back to the overview](../README.md) | Previous: [Building and credits](6-Building-And-Credits.md)

The **MC creator** builds a microcontroller from nothing or opens one you have, and runs it without the game.

![The microcontroller creator](images/mc-creator.png)

* [Start](#start)
* [Building](#building)
* [Lua](#lua)
  * [Suggestions and mistakes](#suggestions-and-mistakes)
* [Projects](#projects)
  * [Classes and sections](#classes-and-sections)
* [Libraries and LifeBoatAPI](#libraries-and-lifeboatapi)
* [Trying it out](#trying-it-out)
  * [HTTP requests](#http-requests)
* [Saving](#saving)
* [How close it is to the game](#how-close-it-is-to-the-game)

## Start

* **New** starts an empty board, **Open...** opens a file. Or double-click one on the *Files* page, or drop it on the window.
* To change one that sits in a vehicle, open the vehicle with **Edit blocks**, click the microcontroller and press **Open its microcontroller**.
* `examples\Touch Example.xml` has a button, a slider and a graph to play with. `examples\Http Example.xml` sends values to an HTTP listener and shows its answer.

## Building

The list on the left has every element of the game, and the nodes for the outside of the board. Click one to add it. Or right-click an empty spot on the board and type its name.

| Do this | What happens |
|---|---|
| Drag from a dot to another | Connects them. Only matching colors fit |
| Drag a wire off an input | Takes it off |
| Click a Lua script | Opens its code in full size |
| Click, Shift + click | Selects one, or more |
| Drag an empty spot | Selects everything in the frame |
| Middle or right drag, wheel | Moves the board, zooms |
| Ctrl C, Ctrl V, Ctrl D | Copy, paste, duplicate |
| Delete | Removes what is selected |
| Ctrl A, F | Selects everything, shows the whole board |
| Ctrl Z, Ctrl Y | Undo, redo |

**Settings** on the right has everything about the selected element, and what goes in and comes out right now. With nothing selected it is the board: name, description, size, and where each node sits. Drag a node there to move it.

## Lua

A click on a Lua element opens its script in full size, with the monitor beside it. **Board**, **Split** and **Code** at the top switch between the elements, both at once and the code. With Split on, a click leaves the board where it is and shows the script below it.

![A project with a class in the code editor](images/mc-code.png)

Changes run about a second after you stop typing. While a line is half typed, the last version that worked goes on. If the script stops with an error, the message is below the code. A click on it goes to the line, also when it is in another file. `debug.log(...)` writes to the **Log** tab on the right.

### Suggestions and mistakes

The editor knows every function the game gives a microcontroller script, everything in the `libraries` folder, and your own code.

| Do this | What happens |
|---|---|
| Type, or Ctrl + Space | Suggests names. Up and Down choose, Enter or Tab takes one, Escape closes the list |
| Take a name out of a library or another file | Also adds the `require` line it needs |
| Type inside the ( ) of a call | Shows the parameters, the one you are at, and the values it can have |
| Rest the mouse on a name | Its type, its description, and what a global holds in the running board |
| F12 or Ctrl + click | Goes to where it is defined |
| F8 | Goes to the next problem |
| Ctrl + F, F3 | Finds and replaces |
| Tab, Shift + Tab, Ctrl + / | Indents lines, takes that back, makes them comments |

Mistakes are underlined: names that are never set, functions the game does not have, `screen` outside of `onDraw`, sections that don't work. The most important one is below the code, often with a button that fixes it. The number next to it lists them all.

Types come from what you assign and from `---@class`, `---@field`, `---@param`, `---@return`, `---@type`, `---@generic` and `---@alias`, written the way the Lua extension of Visual Studio Code reads them. Lua does not check types when it runs, and neither does the editor: they only make the suggestions better.

The scripts of addons on the *Files* page have the same editor, with `server`, `matrix`, `property`, the callbacks and `g_savedata`.

## Projects

A project is a folder with the board and its Lua files, for scripts that are too large for one file. **Project > New project...** makes one out of the board that is open, or out of a new one.

```
Documents\Stormworks Microcontrollers\My Radar
    project.txt         which file belongs to which Lua element
    board.xml           the board
    src\
        Main.lua        the script of the Lua element
        Utilities.lua
        FCS\
            Vehicle.lua
```

* `require("FCS.Vehicle")` loads `src\FCS\Vehicle.lua`. Files of the project come before libraries of the same name. Gray files in the list are loaded by no script yet.
* **+ File** and **+ Class** add files. Right-click one to rename, move or delete it. Renaming also changes the `require` lines, and does so on the disk at once. Deleted files go to the recycle bin.
* Every Lua element you add to the board gets a file of its own. To run another file in it, pick one in the list above the code, or under *File* when the element is selected on the board. The same file can run in several elements.
* **Use files** above the code ticks which other files the open one loads, and writes the `require` line for you.
* A file may give something back at its end (`return Vehicle`), and be loaded as `local Vehicle = require("FCS.Vehicle")`. `FCS/Vehicle.lua` works too.
* **Save** (Ctrl + S) writes the project. The Lua files are overwritten, without a `.bak`. **Build** saves, then joins the files into one script for each Lua element and puts the finished microcontroller into `data\microprocessors`, where the workbench finds it.
* The files are plain text, so you can use another editor or Git with them too. Changes from outside show up by themselves.
* Undo at the top is for the board. In the code, Ctrl + Z undoes typing.

### Classes and sections

**+ Class** asks for a name, the table it goes into and its fields, and writes the file:

```lua
require("Utilities")
FCS = FCS or {}

---@section Vehicle 1 VEHICLECLASS
---@class Vehicle
---@field X number
---@field Y number
FCS.Vehicle = {
	---@section New
	---A new FCS.Vehicle
	---@param self Vehicle
	---@param x number?
	---@param y number?
	---@return Vehicle
	New = function(self, x, y)
		return Utilities.CopyObject(self, {
			X = x or 0,
			Y = y or 0
		})
	end,
	---@endsection
}
---@endsection VEHICLECLASS
```

After `car = FCS.Vehicle:New(1, 2)`, typing `car.` suggests `X`, `Y` and `New`.

Sections keep the script small, by the same rules as in LifeBoatAPI: what is between `---@section` and `---@endsection` is left out of the game's file if no code outside of it uses the name.

* For one function: `---@section New` and `---@endsection`.
* Around a class, which has other sections in it: `---@section Vehicle 1 VEHICLECLASS` and `---@endsection VEHICLECLASS`. *Vehicle* is the name other code uses, *1* is how often it has to be used, and *VEHICLECLASS* tells which end belongs to it.
* `---@section VEHICLECLASS` alone looks right but is never left out, because the name also stands in its own end line. The editor marks it.

## Libraries and LifeBoatAPI

`require("name")` works here, although the game does not have it. When you save, the library goes into the script, and the parts that nothing uses are left out.

* **Libraries > Get LifeBoatAPI from GitHub** downloads [LifeBoatAPI](https://github.com/nameouschangey/Stormworks_LifeBoatAPI_MC) by Nameous Changey from its own page: vectors, touch buttons, animations, colors and more. Then click it in the same menu to add the `require` line. It is not part of this package, because its page names no license that would allow that.
* Your own `.lua` files go into the `libraries` folder. `libraries\mylib.lua` is `require("mylib")`.
* The game allows 8192 characters. With all of LifeBoatAPI required and little used, about 800 characters are added.
* **Shorten** leaves out comments and needless spaces in the game's file.

If a library was put in or a script was shortened outside of a project, the version you wrote is kept in the `sources` folder next to the program. It comes back when you open the file here. On another PC, or if that folder is gone, you see the version that is in the file.

## Trying it out

* **Run**, **Pause**, **Step** and **Restart**, from 1/10 to 16 times the real speed.
* **Inputs and outputs** sets every input of the board: switches, buttons to hold, numbers, and all 32 channels of a composite. The values on the wires show on the board.
* The **monitor** shows what `onDraw` draws, in the usual sizes or one of your own. Click and drag on it to touch it. *Touch* sets the input that gets the touch: the size on numbers 1 and 2, the first touch on numbers 3 and 4 and on/off 1, the second on numbers 5 and 6 and on/off 2, as the game's monitors do it.

### HTTP requests

`async.httpGet(port, request)` really sends, to programs on your own PC like in the game: the [HTTP listeners](5-HTTP-Listeners.md) of this program, or your own server. The answer comes back in `httpReply(port, request, reply)`.

* The **Log** tab counts what was sent and answered on each port, and shows the last answer.
* **Listen** adds a listener for a port that has none. **Show** opens it on the *HTTP* page. The board goes on running there, so you can watch its values arrive and change the reply.
* As in the game: one request at a time, at most one answer each tick, `connect(): Connection refused` if nobody listens, `timeout` after a second. An address with a line break or tab in it is not sent, and `httpReply` can't read inputs or set outputs, so keep the answer in a variable.
* If the same board also runs in the game, both send to the same port.

## Saving

**Save** writes a file the game can load. In `data\microprocessors`, where the window starts, it is in the list of every microcontroller at the workbench. The old version is kept as `.bak`. For one out of a vehicle the button is **Put into the vehicle**. Save the vehicle after that.

## How close it is to the game

The simulator was compared with the game's own server: the same boards with every logic, number and composite element ran on both, 95 outputs for 340 ticks, and every value was the same. That includes the delay: each element adds one tick. The functions Lua has, how errors behave, and the answers and timing of `async.httpGet` were compared too. A board with one of every element, written by the creator, loaded in the game with all its elements and wires.

What is different or missing:

* The monitor is close, not exact to the pixel. Letters and round shapes can be off by a pixel, and the maps of `screen.drawMap` only show roughly where land is, and only while a world is open.
* Audio is not simulated, and video that comes in from a camera is empty.
* A script that runs too long stops here after a set number of steps. The game stops it after 1000 ms.
* Values from the vehicle are what you set by hand. The physics behind them is not simulated.
