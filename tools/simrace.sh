#!/bin/sh
# Races the AI round a track in the headless emulator, flat out, and
# prints each lap and finish:  tools/simrace.sh <track> [drs] [full] [easy|expert] [round]
# With drs, the player's car (car0) uses DRS to pass.
cd "$(dirname "$0")/.." || exit 1
B=build/llvm-mos/release/RPMegaRacer
exec $B/rp6502-emu $B/RPMegaRacer.rp6502 \
    --headless --phi2 0 --save-file "${TMPDIR:-/tmp}/simrace$$.sav" -- race "$@"
