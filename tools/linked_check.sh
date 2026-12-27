#!/bin/sh
# Runs tests/linked_win.cpp (composed archives read as the game reads them) under Wine, in a prefix of its own: the
# player's is left alone. Usage: tools/linked_check.sh <wine> <game folder>, after build.py.
set -e
cd "$(dirname "$0")/.."
WINE=${1:?wine} GAME=${2:?game folder}
i686-w64-mingw32-g++ -std=c++17 -O2 -Wall -Wextra -municode -static -Ivendor/minhook/include tests/linked_win.cpp src/linked.cpp \
  build/buffer.o build/hook.o build/trampoline.o build/hde32.o -o build/linked_win.exe
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
mkdir "$TMP/files" "$TMP/prefix"
export WINEPREFIX="$TMP/prefix" WINEDEBUG=-all
"$WINE" build/linked_win.exe "Z:$TMP/files" "Z:$GAME/nativePC/arc/DX9/uPlTex0110_1.arc" "Z:$GAME/nativePC/arc/DX9/uPl05SherryEurope.arc"
"$(dirname "$WINE")/wineserver" -k 2>/dev/null || true
