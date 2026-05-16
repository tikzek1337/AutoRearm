#!/usr/bin/env bash
set -euo pipefail

cmake -S . -B build-mingw -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw64.cmake
cmake --build build-mingw --config Release
printf '\nDone. EXE location: build-mingw/AutoRearm.exe\n'
