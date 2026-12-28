#!/bin/bash
# Save states of NesNspire 1.1 (NAME.sta) in this version. 1.1's own core and save code, from the repository's tag
# v1.1.0, is built for the PC and saves in the scenes of tests/scenes.txt; then 1.1 and this version each load the
# file into the game newly started, and play on for 120 frames.
#   tests/v11.sh               all the scenes: every file loads, and shows 1.1's picture where 1.1 drew it right
#   tests/v11.sh make SCENE    only writes build/v11/SCENE.sta (tests/frontend/run.sh uses one)
# Skipped where the tag is not there (a copy without the history).
set -u
cd "$(dirname "$0")/.."
export ROMS=${NES_ROMS:-$HOME/nspire/build/nes-testroms} B=$PWD/build/v11 HOST=$PWD/build/host/nes-host
if ! git rev-parse -q --verify "v1.1.0^{commit}" > /dev/null; then echo "v11: skipped (no tag v1.1.0 here)"; exit 0; fi
if [ ! -x $B/v11-host ] || [ tests/v11/make_host.py -nt $B/v11-host ]; then
    rm -rf $B; mkdir -p $B
    git archive v1.1.0 src | tar -x -C $B
    # its DWORD is an unsigned long: 32 bits on the calculator, not here
    sed -i 's/typedef unsigned long  DWORD;/typedef unsigned int   DWORD;/' $B/src/InfoNES_Types.h $B/src/K6502.h
    python3 tests/v11/make_host.py $B/src/ndless/InfoNES_System_Ndless.cpp $B/host.cpp || exit 1
    g++ -O1 -w -fpermissive -I$B/src -o $B/v11-host $B/host.cpp $B/src/InfoNES.cpp $B/src/InfoNES_Mapper.cpp \
        $B/src/InfoNES_pAPU.cpp $B/src/K6502.cpp || exit 1
fi
# Where 1.1 itself drew the scene wrong, or its split a line off, the pictures differ and only the load counts:
# the status bars of smb3-1-1 and kirby-1-1, the split of btoads-1, the candles of cv3-1-01.
export DIFFER=" smb3-1-1 kirby-1-1 btoads-1 cv3-1-01 "
one() {
    local name rom first last input at
    IFS='|' read -r name rom first last input <<< "$1"
    name=${name// /}; rom=${rom// /}; input=${input// /}; at=$(( first + 100 ))
    cd $B
    ./v11-host "$ROMS/$rom" $(( at + 1 )) "$input" -S $at:$name.sta 2> $name.log || { echo "v11: $name: 1.1 did not save"; return 1; }
    [ "$2" = make ] && return 0
    ./v11-host "$ROMS/$rom" 220 "0:" -L 100:$name.sta -p $name-old.ppm 2>> $name.log
    $HOST "$ROMS/$rom" -f 220 -O 100:$name.sta -p $name-new.ppm >> $name.log 2>&1 ||
        { echo "v11: $name: the 1.1 save was not loaded"; return 1; }
    if cmp -s $name-old.ppm $name-new.ppm; then echo "v11: $name ok"
    elif [[ $DIFFER == *" $name "* ]]; then echo "v11: $name ok (loads; 1.1 drew this scene differently)"
    else echo "v11: $name: not the picture 1.1 shows"; return 1; fi
}
export -f one
if [ "${1:-}" = make ]; then one "$(grep "^$2 " tests/scenes.txt)" make; exit; fi
make -s -f tests/Makefile build/host/nes-host > /dev/null || exit 1
# (lagrange: 1.1 does not run that game)
if grep -v '^#\|^lagrange' tests/scenes.txt | grep . | xargs -d '\n' -P 6 -I{} bash -c 'one "$1" all' _ {}; then
    echo "v11: every save of 1.1 loads"
else echo "v11: FAILED"; exit 1; fi
