# 6. Building and credits

[Back to the overview](../README.md) | Previous: [HTTP listeners](5-HTTP-Listeners.md) | Next: [Microcontrollers](7-Microcontrollers.md)

**Windows 10 or 11 (64-bit):** start `Install.exe` and click **Build and install**. The first run downloads the compilers (about 300 MB) into a `tools` folder next to it, builds `SWOverlay.dll` and `SWQoL + Memory Live Editor.exe`, and installs them. Later runs only build. Visual Studio is not needed and nothing is installed in Windows.

`Install.exe` runs `build.bat`. That file also works by itself, without the window: double-click it, or use `build.bat app` or `build.bat overlay` to build just one of the two.

* Compilers: w64devkit 1.23.0 (GCC 14) and Rust nightly-2024-12-03. The versions are fixed and the downloads are checked against known hashes.
* Delete `tools` and `overlay\target` to get the disk space back (about 2.5 GB).

**Linux:** `build.sh` for the Live Editor and `Install.exe`, `overlay/build-mingw.sh` for the overlay (rename `swqols.dll` to `SWOverlay.dll`). Both need mingw-w64, the overlay also rustup.

## Publishing a new version

The update option looks at the newest release of the repository named in `src/version.h`.

1. Raise `APP_VERSION` in `src/version.h` and build.
2. Make a release on GitHub. Its tag has to be that same number, such as `2.2`. A tag without a number at the start is not seen as a version.
3. Attach the finished `.zip` to the release, with `SWQoL + Memory Live Editor.exe` and `SWOverlay.dll` in it. Without a `.zip`, both files are taken from the repository as it is at that tag, so commit them before you make the release.

Drafts and pre-releases are not offered to anybody.

## Taking bug reports

`report-server` has a small web server that saves what people send with **Report a bug**. [How to set it up](../report-server/README.md). The program sends to `http://51.81.86.64:8787`. If you publish your own version, put the address of your own server into `REPORT_SERVER` in `src/version.h`, and into the README.

## Credits and licenses

* **Overlay**: [swQolSuite](https://github.com/PieKing1215/swQolSuite) by PieKing1215, continued by [HvTcCore](https://github.com/HvTcCore/swQolSuite) (v0.2.3-XG.4), with Editor Tools and other changes added. MIT or Apache-2.0, see `overlay/LICENSE-MIT` and `overlay/LICENSE-APACHE`. The list of changes is in `overlay/README.md`. Report problems with this copy to whoever gave it to you, not to the swQolSuite authors.
* **Illegal Property Editor**: from [SWRIPE](https://github.com/MaxPain09/Stormworks-Realtime-Illegal-Property-Editor) by MaxPain09, as ported in swQolSuite.
* **Dear ImGui** 1.91.8: MIT, see `imgui/LICENSE.txt`
* **Zydis** 4.1.0: MIT, see `zydis/LICENSE.txt`
* **Lua** 5.3.6 (the simulator runs scripts with it): MIT, Copyright (C) 1994-2020 Lua.org, PUC-Rio. The license is at the end of `lua/lua.h`
* **LifeBoatAPI** by [Nameous Changey](https://github.com/nameouschangey/Stormworks_LifeBoatAPI_MC) is not in this package. The microcontroller creator downloads it from its author's page when you ask for it
* [Stormworks Mod Lua Documentation](https://github.com/Cuh4/StormworksModLuaDocumentation) by Cuh4: the names and parameters of the functions for component scripts

Not made or approved by the makers of Stormworks.
