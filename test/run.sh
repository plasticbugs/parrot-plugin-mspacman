#!/bin/sh
# test/run.sh -- the plugin on a Mac, on models of the console, the card and
# the pads: the starter kit's test/host, which builds the plugin's own
# src/pacman (its main() and all) for the Mac and runs it with a script of
# inputs. Then the lists it sent are played to the real Z80 kernel in
# headless MAME, whose picture must be the model's.
#
#   PARROTCART_KIT=path/to/kit MSPACMAN_ZIP=path/to/mspacman.zip test/run.sh [test ...]
#
# PARROTCART_KIT is a checkout of the starter kit
# (https://github.com/plasticbugs/parrot-plugin-template): its test/host,
# tools/mkcard.sh (card images, with hdiutil) and tools/mame-replay.sh.
# MSPACMAN_ZIP is MAME's mspacman set: it goes only onto the card images made
# under $TMPDIR. The MAME step needs mame, sjasmplus and the ColecoVision
# BIOS, coleco.zip, in MAME_ROMPATH's folder; NO_MAME=1 leaves it out.
#
# The tests (default: all):
#   mspacman       the set in /ARCADE, a coin and a one-player game: 3 lives
#   mspacman-dips  the settings page (keypad 3, lib/dips). The plugin is
#                  built with DIPS_NO_CREATE, so it writes only into an
#                  mspacman.dip the menu made (firmware 1.14: 16 zero bytes):
#                  - with that file: the page shows MAME's settings, lives set
#                    to 5 and the page closed with 3; the file then holds
#                    them, the board started again, and a game has 5 lives;
#                    the page opened again and closed with nothing changed:
#                    the game carries on, its picture whole again
#                  - the same card again, the page left shut: 5 lives
#                  - a card with no mspacman.dip, the page left shut: 3 lives
#                    and no file made
#                  - no mspacman.dip and lives set to 5 on the page: the page
#                    says NOT SAVED: GET FIRMWARE 1.14, the game has 5
#                    lives, and no file is made
# The lives are counted in the snaps (test/lives.py). Every picture is in
# $TMPDIR/parrotcart-test/<test>/*.png.
#
# Known, and the same with 0.1.7's lists: a game list is 60,036 T by
# gbkernel.asm's header (PMCV_LIST_T), and by MAME's costs, where a PSG
# byte takes a cycle less, some come out a few T short of a frame. The
# model says so once and fails the run for it, and MAME waits for the next
# frame after most of them. This script says so and goes on; anything else
# the model fails fails the run.
set -e
here=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$here/.." && pwd)
[ -n "${PARROTCART_KIT:-}" ] || { echo "test/run.sh: set PARROTCART_KIT to a checkout of the starter kit" >&2; exit 2; }
kit=$(cd "$PARROTCART_KIT" && pwd)
[ -x "$kit/test/host/build.sh" ] || { echo "test/run.sh: $kit has no test/host/build.sh" >&2; exit 2; }
out=${TMPDIR:-/tmp}/parrotcart-test
mkdir -p "$out"
tests="mspacman mspacman-dips"
for want in "$@"; do
    case " $tests " in *" $want "*) ;; *) echo "test/run.sh: no test called \"$want\". The tests: $tests" >&2; exit 2 ;; esac
done
wanted() { [ -z "$ONLY" ] && return 0; case " $ONLY " in *" $1 "*) return 0 ;; esac; return 1; }
ONLY="$*"
[ -n "${MSPACMAN_ZIP:-}" ] || { echo "test/run.sh: set MSPACMAN_ZIP to MAME's mspacman.zip" >&2; exit 2; }
command -v hdiutil >/dev/null 2>&1 || { echo "test/run.sh: the card images need a Mac's hdiutil" >&2; exit 2; }
status=0

have_mame=1
[ -n "${NO_MAME:-}" ] && have_mame=0
command -v mame >/dev/null 2>&1 && command -v sjasmplus >/dev/null 2>&1 || have_mame=0
. "$kit/tools/mame/bios.sh"
if [ $have_mame = 1 ] && ! bios_check; then
    have_mame=0
    echo "(no MAME step:"; printf '%s\n' "$bios_why" | sed 's/^/  /'; echo ")"
fi
[ $have_mame = 1 ] || echo "(no MAME step: NO_MAME is set, or mame, sjasmplus or the BIOS isn't here)"

# the plugin for the Mac, once: its sources as CMakeLists.txt has them, Ms.
# Pac-Man's board (PM_MS)
echo "the Mac build"
if ! "$kit/test/host/build.sh" "$top/src/pacman" "$out/mspacman-host" --src ../starwars/swzip.c \
        --src ../../lib/dips/dips.c --src ../../lib/dips/dipscard.c --include ../../lib --include ../../test/host \
        --define 'CVPLUGIN_NEED0="/ARCADE/mspacman.zip"' --define DIPS_NO_CREATE --define PM_MS=1 2>"$out/mspacman-build.log"; then
    echo "  FAILED:"; sed 's/^/    /' "$out/mspacman-build.log" | head -20; exit 1
fi
if grep -v '^ld: warning' "$out/mspacman-build.log" | grep -q 'warning:'; then
    echo "  FAIL: warnings:"; grep 'warning:' "$out/mspacman-build.log" | sed 's/^/    /' | head; status=1
fi

# run NAME [pattern ...] -- the plugin with PC_* (the card, the script, the
# end) from the environment; the log must match each pattern (grep -E)
run() {
    name=$1; shift
    o=$out/$name
    rm -rf "$o"; mkdir -p "$o"
    echo "$name"
    PC_OUT=$o PC_NEED0=/ARCADE/mspacman.zip PC_BACK_TO_BACK=1 "$out/mspacman-host" >"$o/run.txt" 2>&1 || true
    unset PC_CARD PC_SCRIPT PC_END
    grep -E '^ +[0-9]+ ms, ' "$o/run.txt" | sed 's/ -- FAILED$//; s/^ */  /'
    if grep '^ *[0-9]* FAIL ' "$o/log.txt" | grep -qv 'MAME.s costs, [0-9]* T less than a frame'; then
        echo "  FAIL in the model:"; grep '^ *[0-9]* FAIL ' "$o/log.txt" | sed 's/^ */    /' | head -5; status=1
    elif grep -q 'T less than a frame' "$o/log.txt"; then
        echo "  (known: lists a few T short of a frame by MAME's costs, as 0.1.7's)"
    fi
    for want in "$@"; do
        grep -Eq -- "$want" "$o/log.txt" || { echo "  FAIL: nothing in $o/log.txt matches: $want"; status=1; }
    done
    python3 -I "$top/tools/png256.py" check "$o/screen.png" >/dev/null || { echo "  FAIL: screen.png isn't a 256x192 picture"; status=1; }
    [ $have_mame = 1 ] || return 0
    if "$kit/tools/mame-replay.sh" "$o/lists.bin" "$o" 120 >"$o/mame.log" 2>&1 &&
       python3 -I "$top/tools/png256.py" same "$o/screen.png" "$o/mame-256x192.png" >>"$o/mame.log" 2>&1; then
        echo "  MAME: the real kernel shows the same picture ($(grep -o '[0-9]* of [0-9]* lists run' "$o/mame.log"))"
        if ! grep -q 'replay: 0 lists took longer' "$o/mame.log"; then
            echo "  FAIL in MAME: $(grep 'longer than' "$o/mame.log")"; status=1
        fi
        grep -q ' 0 of them followed by a wait' "$o/mame.log" ||
            echo "  (known: $(grep -o '[0-9]* lists back to back, [0-9]* of them followed by a wait' "$o/mame.log"), as 0.1.7's)"
    else
        echo "  FAIL in MAME:"; tail -3 "$o/mame.log" | sed 's/^/    /'; status=1
    fi
}

# lives NAME SNAP N -- the snap shows N lives
lives() {
    n=$(python3 -I "$here/lives.py" "$out/$1/$2.png" 2>&1) || true
    if [ "$n" = "$3" ]; then echo "  $2.png: $n lives"; else echo "  FAIL: $2.png shows $n lives, not $3"; status=1; fi
}

# card NAME [dip] -- a card image with the set in /ARCADE (and the menu's
# mspacman.dip, 16 zeros), in $out/card-NAME.cdr
card() {
    tree=$out/tree-$1
    rm -rf "$tree"; mkdir -p "$tree/ARCADE" "$tree/PLUGINS/ARCADE"
    cp "$MSPACMAN_ZIP" "$tree/ARCADE/mspacman.zip"
    [ "${2:-}" != dip ] || head -c 16 /dev/zero > "$tree/ARCADE/mspacman.dip"
    "$kit/tools/mkcard.sh" "$tree" "$out/card-$1.cdr" fat32 mbr >/dev/null
}

detach() { hdiutil detach -quiet "$1" 2>/dev/null || { sleep 1; hdiutil detach -quiet -force "$1"; }; }
# dip NAME -- the card's /ARCADE/mspacman.dip in hex, or "none"
dip() {
    mnt=$out/mnt-mspacman
    mkdir -p "$mnt"
    hdiutil attach -quiet -readonly -nobrowse -mountpoint "$mnt" "$out/card-$1.cdr"
    if [ -e "$mnt/ARCADE/mspacman.dip" ]; then od -An -tx1 "$mnt/ARCADE/mspacman.dip" | tr -d ' \n'; else echo none; fi
    detach "$mnt"
}
# fsck NAME -- macOS's fsck of the card the plugin wrote to
fsck() {
    dev=$(hdiutil attach -nomount -readonly "$out/card-$1.cdr" | awk '$1 ~ /s[0-9]+$/ {d = $1} END {print d}')
    if fsck_msdos -n "$dev" >"$out/fsck-$1.log" 2>&1; then echo "  macOS: fsck clean"; else echo "  FAIL: fsck_msdos"; status=1; fi
    detach "${dev%s*}"
}

# the board takes about 6 s from power on to the attract mode (its RAM
# and ROM checks, then the test grid), and coins only count after that
if wanted mspacman; then
    card mspacman
    PC_CARD=$out/card-mspacman.cdr PC_END=16000 PC_SCRIPT="8000:key=* 8150:key= 9000:key=1 9150:key=
        10200:snap=start 11000:joy=left 12000:joy=up 13000:joy=right 14000:joy= 15500:snap=play" \
        run mspacman 'note "Ms. Pac-Man"' 'note "MS [0-9]+/s'
    lives mspacman start 3
fi

# 5 lives (Lives is the page's first line; right once: 3 to 5) is DSW1
# 0x4D as MAME's port reads it (bit 7, which no switch has, stays the
# plugin's): the file is "DIPS", 1, one port, 0x4D, zeros and its check byte
want_dip=4449505301014d0000000000000000c1
if wanted mspacman-dips; then
    card dips dip
    # the page opened as the board starts, lives 5, closed with 3; then a
    # coin and a game; then the page again, closed with nothing changed
    PC_CARD=$out/card-dips.cdr PC_END=18000 PC_SCRIPT="2000:key=3 2100:key= 2500:snap=page 2600:joy=right 2700:joy=
        3000:snap=changed 3300:key=3 3400:key= 10000:key=* 10150:key= 11000:key=1 11150:key= 12200:snap=lives
        14500:snap=play 15000:key=3 15100:key= 15500:snap=again 16000:key=3 16100:key= 16600:snap=back" \
        run mspacman-dips 'note "MS [0-9]+/s'
    lives mspacman-dips lives 5
    lives mspacman-dips play 4
    lives mspacman-dips back 4
    got=$(dip dips)
    if [ "$got" = "$want_dip" ]; then echo "  macOS: /ARCADE/mspacman.dip is $got (lives 5)"
    else echo "  FAIL: /ARCADE/mspacman.dip is $got, not $want_dip"; status=1; fi
    fsck dips
    if grep -q 'settings not saved' "$out/mspacman-dips/log.txt"; then echo "  FAIL: the plugin says it didn't save"; status=1; fi
    # the same card again, the page left shut: 5 lives from the start
    PC_CARD=$out/card-dips.cdr PC_END=11000 PC_SCRIPT="8000:key=* 8150:key= 9000:key=1 9150:key= 10200:snap=lives" \
        run mspacman-dips-kept 'note "MS [0-9]+/s'
    lives mspacman-dips-kept lives 5
    # a card without mspacman.dip (an older menu), the page left shut: 3
    # lives, and no file made
    card none
    PC_CARD=$out/card-none.cdr PC_END=11000 PC_SCRIPT="8000:key=* 8150:key= 9000:key=1 9150:key= 10200:snap=lives" \
        run mspacman-dips-none 'note "MS [0-9]+/s'
    lives mspacman-dips-none lives 3
    got=$(dip none)
    if [ "$got" = none ]; then echo "  macOS: no mspacman.dip"; else echo "  FAIL: an mspacman.dip appeared: $got"; status=1; fi
    # no mspacman.dip and lives set to 5 on the page: not saved (and the
    # page says why), the game has 5 lives, still no file
    card older
    PC_CARD=$out/card-older.cdr PC_END=14000 PC_SCRIPT="2000:key=3 2100:key= 2600:joy=right 2700:joy= 3000:snap=page
        3300:key=3 3400:key= 10000:key=* 10150:key= 11000:key=1 11150:key= 12200:snap=lives" \
        run mspacman-dips-older 'note "Ms. Pac-Man: settings not saved"' 'note "MS [0-9]+/s'
    lives mspacman-dips-older lives 5
    got=$(dip older)
    if [ "$got" = none ]; then echo "  macOS: no mspacman.dip"; else echo "  FAIL: an mspacman.dip appeared: $got"; status=1; fi
    fsck older
fi
[ $status = 0 ] && echo "all passed" || echo "SOME FAILED"
exit $status
