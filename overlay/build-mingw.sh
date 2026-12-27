#!/bin/sh
# Cross-compiles the DLL on Linux (needs mingw-w64 with posix threads and rustup).
# On Windows with Visual Studio's build tools, plain `cargo build --release` works too.
set -e
cd "$(dirname "$0")"
T=x86_64-pc-windows-gnu
rustup target add $T >/dev/null
export CC_x86_64_pc_windows_gnu=x86_64-w64-mingw32-gcc-posix
export CXX_x86_64_pc_windows_gnu=x86_64-w64-mingw32-g++-posix
export CARGO_TARGET_X86_64_PC_WINDOWS_GNU_LINKER=x86_64-w64-mingw32-gcc-posix
export CXXSTDLIB_x86_64_pc_windows_gnu=static=stdc++
export RUSTFLAGS="-C target-feature=+crt-static -L native=$(dirname "$(x86_64-w64-mingw32-gcc-posix -print-file-name=libstdc++.a)") -C link-args=-static"
exec cargo build --release --target $T "$@"
