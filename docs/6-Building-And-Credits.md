# 6. Building and credits

[Back to the overview](../README.md) | Previous: [HTTP listeners](5-HTTP-Listeners.md)

**Windows 10 or 11 (64-bit):** double-click `build.bat`. The first run downloads the compilers (about 300 MB) into a `tools` folder next to it and builds `SWQoL + Memory Live Editor.exe` and `SWOverlay.dll`. Later runs only build. Visual Studio is not needed and nothing is installed in Windows. `build.bat app` or `build.bat overlay` builds just one of the two. Close the Live Editor and eject the overlay first, or Windows will not let the files be replaced.

* Compilers: w64devkit 1.23.0 (GCC 14) and Rust nightly-2024-12-03. The versions are fixed and the downloads are checked against known hashes.
* Delete `tools` and `overlay\target` to get the disk space back (about 2.5 GB).

**Linux:** `build.sh` for the Live Editor, `overlay/build-mingw.sh` for the overlay (rename `swqols.dll` to `SWOverlay.dll`). Both need mingw-w64, the overlay also rustup.

## Credits and licenses

* **Overlay**: [swQolSuite](https://github.com/PieKing1215/swQolSuite) by PieKing1215, continued by [HvTcCore](https://github.com/HvTcCore/swQolSuite) (v0.2.3-XG.4), with Editor Tools and other changes added. MIT or Apache-2.0, see `overlay/LICENSE-MIT` and `overlay/LICENSE-APACHE`. The list of changes is in `overlay/README.md`. Report problems with this copy to whoever gave it to you, not to the swQolSuite authors.
* **Illegal Property Editor**: from [SWRIPE](https://github.com/MaxPain09/Stormworks-Realtime-Illegal-Property-Editor) by MaxPain09, as ported in swQolSuite.
* **Dear ImGui** 1.91.8: MIT, see `imgui/LICENSE.txt`
* **Zydis** 4.1.0: MIT, see `zydis/LICENSE.txt`

Not made or approved by the makers of Stormworks.
