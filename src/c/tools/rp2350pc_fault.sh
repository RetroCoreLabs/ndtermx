#!/bin/sh
# rp2350pc_fault.sh - look up the addresses of each FAULT line in a board log in the ELF of the
# build that crashed.
#
# The board logs "FAULT before restart: pc <hex> lr <hex> build <id>" (ndtermx-rp2350pc/fault.c),
# and every build keeps its ELF as build-rp2350pc/elf/ndtermx_rp2350pc-<id>.elf
# (ndtermx-rp2350pc/keep_elf.cmake). This prints, for pc and lr, the routine and the source line.
# A FAULT line without a build id (made before 9 December 2026) or whose ELF is gone is said so,
# and not looked up in another build: its addresses would be wrong.
#
# Usage: src/c/tools/rp2350pc_fault.sh [log file]   (default: rp2350pc.log in the repo root)
# Needs arm-none-eabi-addr2line.
cd "$(dirname "$0")/../../.." || exit 1
LOG="${1:-rp2350pc.log}"
ELF_DIR="src/c/build-rp2350pc/elf"

if [ ! -f "$LOG" ]; then
    echo "no log file: $LOG"
    exit 1
fi
# The log is written on Windows: strip the CR of each CRLF line end, or it ends up in the build id.
grep -a "FAULT before restart" "$LOG" | tr -d '\r' | while IFS= read -r line; do
    echo "$line"
    pc=$(echo "$line" | sed -n 's/.* pc \([0-9a-fA-F]*\).*/\1/p')
    lr=$(echo "$line" | sed -n 's/.* lr \([0-9a-fA-F]*\).*/\1/p')
    id=$(echo "$line" | sed -n 's/.* build \([^ ]*\).*/\1/p')
    if [ -z "$id" ]; then
        echo "  no build id in the line: not looked up"
        continue
    fi
    elf="$ELF_DIR/ndtermx_rp2350pc-$id.elf"
    if [ ! -f "$elf" ]; then
        echo "  no kept ELF for build $id ($elf)"
        continue
    fi
    for what in pc lr; do
        eval addr=\$$what
        echo "  $what $addr:"
        arm-none-eabi-addr2line -f -i -C -e "$elf" "0x$addr" | sed 's/^/    /'
    done
done
grep -a -A1 "FAULT before restart" "$LOG" | grep -a "cfsr" || true
