# 1. Getting started

[Back to the overview](../README.md) | Next: [Every section explained](2-Every-Section.md)

## Install

1. Extract the whole folder anywhere, for example to your Downloads folder. Nothing goes into the game's folder.
2. Start `SWQoL + Memory Live Editor.exe`.
3. Start the game, or leave it running. The bottom left shows a green dot and `stormworks64.exe` when it is connected.

The overlay loads by itself: right away if the game is running, otherwise once the game has finished starting. **Overlay running** at the bottom of the sidebar shows that it worked.

## Coming from SWMemDebugger

This is the same program under a new name. To keep your settings, copy these files from the old folder next to the new `.exe`, if you have them: `settings.txt`, `http_listeners.txt`, `function_names.txt`. The overlay's own settings are in the game's folder and carry over by themselves.

Close the game before you replace an old `SWOverlay.dll`.

## First steps

1. Load a world and spawn a vehicle.
2. Pick it at the top of the window, or on the **Overview** page.
3. Open **Block map** and click a block. The **Inspector** on the right shows all its data.
4. Press `~` in the game and open a vehicle at a workbench to use the overlay's editor pages.

## Finding your way

* The sidebar has four groups: **Vehicle**, **World**, **Code** and **Tools**. The Vehicle pages all show the vehicle picked at the top.
* The **Inspector** opens on the right when you select a block.
* **Export** writes JSON or CSV to an `exports` folder next to the `.exe`.
* **Settings** (bottom left): color, size of everything, how often values are read, small sidebar.

| Key | What it does |
|---|---|
| Ctrl K | Go to any page, block, class or function by name |
| F5 | Search the whole memory again. Also finds vehicles outside the world, such as the one open in the vehicle editor |
| Space | Pause and continue |
| Escape | Close a popup |
| ~ (in the game) | Show or hide the overlay menu |
| Ctrl + your "Camera Set Origin" button (in the vehicle editor) | Select the block under the mouse for the overlay |

## If something does not work

| What you see | What to do |
|---|---|
| "Access denied" | Start the program as administrator |
| `SWOverlay.dll` was not found | Extract the whole folder again. Antivirus software often removes files that load into a game. If you don't trust the file, [build it yourself](6-Building-And-Credits.md) |
| The overlay is an older version | Close the game, then extract all files again |
| Overlay off | Open **Game overlay** and press **Load now** |
| swQolSuite is already loaded | Press Eject in its window first. The overlay has all its features, and only one of the two can run |
| A vehicle is missing | Press F5. Vehicles the game has not loaded, because they are far away, have no blocks to read |
| A tweak is missing or off | See **Problems** and **Settings** in the overlay menu. Another mod may already change the same thing |
| Wrong names or values after a game update | The program was made for v1.15.33. The bottom bar shows a warning if the game's layout changed |

To stop the overlay from loading by itself, untick **Load automatically** on the *Game overlay* page.
