# 1. Getting started

[Back to the overview](../README.md) | Next: [Every section explained](2-Every-Section.md)

## Install

1. Extract the whole zip anywhere, for example to your Downloads folder.
2. Start `Install.exe` and click one of the two buttons:
   * **Install** uses the finished files. It takes a second.
   * **Build and install** makes both files from the source code on your PC first. The first time takes 5 to 15 minutes and 3 GB, because it downloads the compilers.
3. Start the game, or leave it running. The bottom left shows a green dot and `stormworks64.exe` when it is connected.

![The installer while it builds](images/installer.png)

The window shows every step. If one fails, it says why, and **Try again** goes on from there. *Show details* has everything the compilers said. Nothing goes into the game's folder and no administrator rights are needed. The program goes to `%LOCALAPPDATA%\Programs`, or to the folder you choose. Windows may warn about an unknown publisher, because the file is not signed.

You can also skip the installer and start `SWQoL + Memory Live Editor.exe` right in the extracted folder. To remove the program, start `Install.exe` again and click *Remove it from this PC*.

The overlay loads by itself: right away if the game is running, otherwise once the game has finished starting. **Overlay running** at the bottom of the sidebar shows that it worked.

## Updating

**By itself:** tick **Update by itself from GitHub** in `Install.exe`, or in the Live Editor under **Settings** (bottom left). It is off until you do.

* At every start it looks for a newer release on [GitHub](https://github.com/Devolutional/SWQoL-Extended-Memory-Debugger/releases), downloads it, checks it against GitHub's checksum and puts it in place. Then click **Restart** at the bottom of the window. Restart the game too, for the new overlay.
* `Install.exe` with the option on installs the newest release right away. *Build and install* always uses the source code in its own folder.
* **Look for an update** in the settings does it once, without switching anything on.
* Off means off: the program does not look for updates. Your settings and vehicles are not sent anywhere either way.

**By hand:** Extract the new zip next to the old folder and start its `Install.exe`. Settings are kept: the ones of an installed version stay, and otherwise they are taken from an older folder next to the new one, also from SWMemDebugger. The compilers of an older folder are used again too.

Restart the game afterwards, so that it loads the new overlay.

## First steps

1. Load a world and spawn a vehicle.
2. Open **Vehicle editor** and pick it in the list at the top left.
3. Click a block in the 3D view. **Properties** at the bottom right shows all its data. The tabs above it show its logic, microcontrollers, fluids and more.
4. Press `~` in the game and open a vehicle at a workbench to use the overlay's editor pages.

## Finding your way

* The sidebar has five groups: **Vehicle**, **World**, **Code**, **Files** and **Tools**.
* The **Vehicle editor** has everything about one vehicle on one page. **Overview**, **Tabs** and **Properties** at the top right hide or show its parts. Drag the lines between them to resize. `<<` next to the tabs gives them the whole width, for long tables.
* **MC creator** builds and tests microcontrollers. See [Microcontrollers](7-Microcontrollers.md).
* **Export** writes JSON or CSV to an `exports` folder next to the `.exe`.
* **Join the Discord** and **Report a bug** (bottom left): get help, or say what went wrong.
* **Settings** (bottom left): theme, size of everything, how often values are read, small sidebar.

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
| `Install.exe` says a file is missing | Start it from the extracted folder, not from inside the zip |
| The game crashes with SWML mods | *Mechanisms* has resulted in crashes so far. Remove it while you use this tool |
| A vehicle is missing | Press F5. Vehicles the game has not loaded, because they are far away, have no blocks to read |
| A tweak is missing or off | See **Problems** and **Settings** in the overlay menu. Another mod may already change the same thing |
| Wrong names or values after a game update | The program was made for v1.15.33. The bottom bar shows a warning if the game's layout changed |

To stop the overlay from loading by itself, untick **Load automatically** on the *Game overlay* page.
