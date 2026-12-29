#!/bin/bash
# Builds the PC test runner. Run inside WSL (Ubuntu): bash tools/host_build.sh [asan]
cd "$(dirname "$0")/.." || exit 1
F="-O2 -g"
O=work/faith_host
if [ "$1" = asan ]; then F="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer"; O=work/faith_asan; fi
mkdir -p "$O.o"
for f in vm inst path gfx fn snd post bot plat_host; do
  gcc $F -DBOT -Wall -Wextra -Wno-unused-parameter -Wno-misleading-indentation -std=gnu11 -c src/$f.c -o "$O.o/$f.o" || touch "$O.o/fail" &
done
wait
if [ -e "$O.o/fail" ]; then rm "$O.o/fail"; exit 1; fi
gcc $F "$O.o"/*.o -lz -lm -o $O && echo built $O
