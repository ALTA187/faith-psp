#!/bin/bash
# Windows builds of the two C helpers (needs mingw-w64). Run from WSL or Linux: bash tools/win_helpers.sh
cd "$(dirname "$0")" || exit 1
mkdir -p bin
for n in qoidec imaenc; do x86_64-w64-mingw32-gcc -O2 -static -s $n.c -o bin/$n.exe || exit 1; done
ls -l bin
