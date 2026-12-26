#!/bin/sh
# stage-licences.sh - the licence texts that go into a release file, beside the programs.
#
#     sh src/c/tools/stage-licences.sh FOLDER pc|board [NAME=FILE ...]
#
# Writes FOLDER/licences/: the licence of ndtermx itself and of the code built into the programs.
# pc: what the PC programs take from this repository (libssh2, SDL_ttf, FreeType, the fonts).
# board: nothing more than ndtermx itself. NAME=FILE adds a text of a package that only the build
# machine has (SDL, OpenSSL, the pico-sdk). A text that is not there stops the script, so a
# release never goes out without one. Used by .github/workflows/build-release.yml.
set -eu

ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
[ $# -ge 2 ] || { echo "usage: stage-licences.sh FOLDER pc|board [NAME=FILE ...]" >&2; exit 2; }
OUT="$1/licences"
KIND="$2"
shift 2

add() { # NAME FILE
    [ -s "$2" ] || { echo "stage-licences.sh: no licence text for $1: $2" >&2; exit 1; }
    cp "$2" "$OUT/$1.txt"
}

mkdir -p "$OUT"
add ndtermx "$ROOT/LICENSE"
case "$KIND" in
pc)
    add libssh2 "$ROOT/src/c/external/libssh2/COPYING"
    add SDL_ttf "$ROOT/src/c/external/SDL_ttf/LICENSE.txt"
    add FreeType "$ROOT/src/c/external/SDL_ttf/external/freetype/LICENSE.TXT"
    add FreeType-FTL "$ROOT/src/c/external/SDL_ttf/external/freetype/docs/FTL.TXT"
    add DejaVu-fonts "$ROOT/src/c/ndtermx/fonts/LICENSE-DejaVu.txt"
    ;;
board) ;;
*)
    echo "stage-licences.sh: pc or board, not $KIND" >&2
    exit 2
    ;;
esac
for pair in "$@"; do
    add "${pair%%=*}" "${pair#*=}"
done
ls "$OUT"
