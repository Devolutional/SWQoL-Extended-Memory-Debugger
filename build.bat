@echo off
rem Builds SWQoL + Memory Live Editor.exe and SWOverlay.dll on 64-bit Windows 10 or 11.
rem   build.bat           both, the overlay first
rem   build.bat app       only SWQoL + Memory Live Editor.exe
rem   build.bat overlay   only SWOverlay.dll
rem The compilers are downloaded once into the "tools" folder next to this file. Nothing is installed
rem in Windows. Delete "tools" and "overlay\target" to get the space back.
setlocal
cd /d "%~dp0"
set WHAT=%1
if "%WHAT%"=="" set WHAT=all
set SYS=%SystemRoot%\System32
set TOOLS=%CD%\tools
if defined SWTOOLS set TOOLS=%SWTOOLS%
set GCC=%TOOLS%\w64devkit\bin
if not exist "%TOOLS%" mkdir "%TOOLS%"

rem ---- C++ compiler: w64devkit 1.23.0 (GCC 14), used by both parts
if exist "%TOOLS%\w64devkit.ok" goto have_gcc
echo.
echo === Getting the C++ compiler (73 MB, only once)
set URL=https://github.com/skeeto/w64devkit/releases/download/v1.23.0/w64devkit-1.23.0.zip
set FILE=w64devkit.zip
set HASH=5c7dce6762be3e0dba648a9317790444c0e2f1ef3e677315c115727d7a549539
call :get
if errorlevel 1 goto fail
if exist "%TOOLS%\w64devkit" rmdir /s /q "%TOOLS%\w64devkit"
echo Unpacking...
"%SYS%\tar.exe" -xf "%TOOLS%\w64devkit.zip" -C "%TOOLS%"
if errorlevel 1 goto fail
rem Rust asks for this library by name. This GCC has its contents in libgcc.a.
"%GCC%\ar.exe" cr "%TOOLS%\w64devkit\x86_64-w64-mingw32\lib\libgcc_eh.a"
if errorlevel 1 goto fail
del "%TOOLS%\w64devkit.zip"
echo ok>"%TOOLS%\w64devkit.ok"
:have_gcc
set PATH=%GCC%;%SYS%;%SystemRoot%
if /i "%WHAT%"=="app" goto app

rem ---- Rust: the exact version the overlay needs, kept apart from any Rust you already have
set RUSTUP_HOME=%TOOLS%\rustup
set CARGO_HOME=%TOOLS%\cargo
set RUSTUP_TOOLCHAIN=nightly-2024-12-03-x86_64-pc-windows-gnu
if exist "%TOOLS%\rust.ok" goto have_rust
echo.
echo === Getting the Rust compiler (only once)
set URL=https://static.rust-lang.org/rustup/archive/1.28.2/x86_64-pc-windows-gnu/rustup-init.exe
set FILE=rustup-init.exe
set HASH=ccbfd951d8024856043b3a0c3903a59f39937bce8d3074768b0d3da55f21e817
call :get
if errorlevel 1 goto fail
"%TOOLS%\rustup-init.exe" -y --no-modify-path --profile minimal --default-host x86_64-pc-windows-gnu --default-toolchain nightly-2024-12-03
if errorlevel 1 goto fail
del "%TOOLS%\rustup-init.exe"
echo ok>"%TOOLS%\rust.ok"
:have_rust
set PATH=%CARGO_HOME%\bin;%PATH%
set CC_x86_64_pc_windows_gnu=gcc
set CXX_x86_64_pc_windows_gnu=g++
set CXXSTDLIB_x86_64_pc_windows_gnu=stdc++
set CARGO_TARGET_X86_64_PC_WINDOWS_GNU_LINKER=%GCC%\gcc.exe
set RUSTFLAGS=-C target-feature=+crt-static -C link-args=-static -Awarnings
echo.
echo === Building SWOverlay.dll (a few minutes the first time)
cd overlay
cargo build --release --lib --target x86_64-pc-windows-gnu --target-dir target
if errorlevel 1 goto fail
cd ..
strip -o SWOverlay.new.dll overlay/target/x86_64-pc-windows-gnu/release/swqols.dll
if errorlevel 1 goto fail
call :replace SWOverlay.dll
if errorlevel 1 goto fail
ren SWOverlay.new.dll SWOverlay.dll
if /i "%WHAT%"=="overlay" goto done

:app
echo.
echo === Building SWQoL + Memory Live Editor.exe (about a minute)
windres src/app.rc -O coff -o app.res.o
if errorlevel 1 goto fail
gcc -c -O2 -w -ffunction-sections -fdata-sections -DZYDIS_STATIC_BUILD -DZYCORE_STATIC_BUILD -Izydis zydis/Zydis.c -o zydis.o
if errorlevel 1 goto fail
if exist lua.a del lua.a
set LUABAD=
for %%f in (lua\*.c) do call :lua %%~nf
if defined LUABAD goto fail
if not exist lua.a goto fail
g++ -std=c++17 -O2 -w -s -municode -mwindows -DNDEBUG -Wl,--gc-sections -DZYDIS_STATIC_BUILD -DZYCORE_STATIC_BUILD -Izydis -Iimgui -Isrc src/main.cpp imgui/imgui.cpp imgui/imgui_draw.cpp imgui/imgui_tables.cpp imgui/imgui_widgets.cpp imgui/imgui_impl_dx11.cpp imgui/imgui_impl_win32.cpp imgui/swhook.cpp zydis.o lua.a app.res.o -o LiveEditor.new.exe -static -ld3d11 -ldxgi -ld3dcompiler_47 -ldwmapi -lgdi32 -limm32 -lpsapi -lshell32 -lole32 -lws2_32 -lcomdlg32 -ladvapi32 -lwinhttp -luuid
if errorlevel 1 goto fail
del app.res.o zydis.o lua.a
call :replace "SWQoL + Memory Live Editor.exe"
if errorlevel 1 goto fail
ren LiveEditor.new.exe "SWQoL + Memory Live Editor.exe"

:done
echo.
echo Done. The new files are in %~dp0
if /i "%WHAT%"=="all" echo Keep SWQoL + Memory Live Editor.exe and SWOverlay.dll in the same folder.
if not defined NOPAUSE pause
exit /b 0

:fail
echo.
echo Build failed. The reason is in the lines above.
if not defined NOPAUSE pause
exit /b 1

rem ---- one file of Lua
:lua
gcc -c -O2 -w lua/%1.c -o lua_%1.o
if errorlevel 1 set LUABAD=1
ar qc lua.a lua_%1.o
if errorlevel 1 set LUABAD=1
if exist lua_%1.o del lua_%1.o
exit /b 0

rem ---- makes room for a new file. One that is in use can still be renamed, it goes away next time
:replace
if exist "%~1.old" del /f /q "%~1.old" 2>nul
if not exist "%~1" exit /b 0
del /f /q "%~1" 2>nul
if not exist "%~1" exit /b 0
ren "%~1" "%~1.old"
if not exist "%~1" echo %~1 was in use. Restart it to get the new version.
if not exist "%~1" exit /b 0
echo %~1 is in use. Close the game and SWQoL + Memory Live Editor, then run build.bat again.
exit /b 1

rem ---- downloads URL to tools\FILE and checks it against HASH
:get
"%SYS%\curl.exe" -fL --retry 3 -o "%TOOLS%\%FILE%" "%URL%"
if errorlevel 1 echo Download failed. Check your internet connection.
if errorlevel 1 exit /b 1
"%SYS%\certutil.exe" -hashfile "%TOOLS%\%FILE%" SHA256 | "%SYS%\findstr.exe" /i "%HASH%" >nul
if not errorlevel 1 exit /b 0
echo %FILE% is not the expected file. Run build.bat again.
del "%TOOLS%\%FILE%"
exit /b 1
