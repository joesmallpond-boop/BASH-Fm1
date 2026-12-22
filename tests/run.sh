#!/bin/sh
# every test: FM1_BASE = fm1-base's clone (its plat.h), BASH = the BASH repository (its core, to compare with)
set -e; cd "$(dirname "$0")/.."; T=$(mktemp -d); F="-DPLAT_HOST -w -Isim -Iapp -I$FM1_BASE/include"
gcc -O1 -std=gnu99 $F -fsanitize=address,undefined tests/live_test.c -o "$T/live"; "$T/live"
gcc -O1 -std=gnu99 $F -fsanitize=address,undefined tests/alone_test.c -o "$T/alone"; "$T/alone"
[ -z "$BASH_REPO" ] || { gcc -O1 -std=gnu99 $F -c tests/parity_fw.c -o "$T/fw.o"; g++ -O1 -std=c++20 -I"$BASH_REPO/core/include" tests/parity.cpp "$BASH_REPO/core/src/Sequencer.cpp" "$BASH_REPO/core/src/Scale.cpp" "$T/fw.o" -o "$T/parity"; "$T/parity"; }
