#!/bin/sh
# Cross-compile on Linux with mingw-w64, or run in an MSYS2 MINGW64 shell on Windows.
set -e
cd "$(dirname "$0")"
CXX=${CXX:-x86_64-w64-mingw32-g++-posix}; command -v $CXX >/dev/null || CXX=g++
CC=${CC:-x86_64-w64-mingw32-gcc-posix}; command -v $CC >/dev/null || CC=gcc
WINDRES=${WINDRES:-x86_64-w64-mingw32-windres}; command -v $WINDRES >/dev/null || WINDRES=windres
Z="-DZYDIS_STATIC_BUILD -DZYCORE_STATIC_BUILD -Izydis"
$WINDRES src/app.rc -O coff -o app.res.o
[ zydis.o -nt zydis/Zydis.c ] || $CC -c -O2 -ffunction-sections -fdata-sections $Z zydis/Zydis.c -o zydis.o
mkdir -p lua/out; for f in lua/*.c; do o=lua/out/$(basename "$f" .c).o; [ "$o" -nt "$f" ] || $CC -c -O2 "$f" -o "$o"; done
$CXX -std=c++17 -O2 -s -municode -mwindows ${CHECKS:--DNDEBUG} $Z -Iimgui -Isrc src/main.cpp imgui/*.cpp zydis.o lua/out/*.o app.res.o -Wl,--gc-sections -o "SWQoL + Memory Live Editor.exe" -static -ld3d11 -ldxgi -ld3dcompiler_47 -ldwmapi -lgdi32 -limm32 -lpsapi -lshell32 -lole32 -lws2_32 -lcomdlg32 -ladvapi32 -lwinhttp -luuid
[ -n "$NOSETUP" ] || $CXX -std=c++17 -O2 -s -w -municode -mwindows -DNDEBUG -Iimgui -Isrc src/setup.cpp imgui/*.cpp app.res.o -Wl,--gc-sections -o Install.exe -static -ld3d11 -ldxgi -ld3dcompiler_47 -ldwmapi -lgdi32 -limm32 -lshell32 -lole32 -ladvapi32 -lwinhttp -luuid
rm -f app.res.o
