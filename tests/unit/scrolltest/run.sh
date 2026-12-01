#!/bin/sh
# Build tests/unit/scrolltest (a Hako app) and run it from RAM on the unit (nothing is written to
# its disk). Watch the unit's screen: README.md says what each phase should look like.
# Run from the Shuttle checkout's root. Takes turns on the unit (devlease elz1).
set -e
cd "$(dirname "$0")/../../.."
GCC6X=${HAKO_GCC:-hako/third_party/tic6x}/bin/tic6x-elf-gcc
out=work/scrolltest
mkdir -p $out
$GCC6X -march=c674x -O2 -std=gnu99 -Ihako/sdk -ffunction-sections -fdata-sections \
    -DAPP_BUILD='"scrolltest"' -DHAKO_VERSION='"test"' -Wall -Wno-unused-function \
    -nostartfiles -T hako/sdk/gcc/app.ld -Wl,--gc-sections -Wl,--no-warn-rwx-segments \
    -Wl,--defsym=APP_ORIGIN=0xC1800000 -Wl,--defsym=APP_LENGTH=0x02700000 \
    -o $out/app.out hako/sdk/gcc/crt0.S hako/sdk/gcc/start.c tests/unit/scrolltest/main.c -lm
python3 -I hako/tools/bin/hako pack $out/app.out $out/APP.BIN
[ "$1" = "--build" ] && exit 0
HAKO_LOCK=${HAKO_LOCK:-/home/programming/tools/devlease.py:elz1} python3 -I hako/tools/bin/hako run $out/APP.BIN
