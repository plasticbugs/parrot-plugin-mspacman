#!/bin/sh
# test/run.sh -- the SDK's checks that run on the Mac:
#   1. cvusb_test: the USB readers (keyboards, mice, pads, MIDI both ways,
#      a MIDI device's descriptors) and cvinput.h's player 1
#   2. test_cvreadme.py: the README converter, rule by rule
#   3. the pad table: mkpadtable.py's binary of padtable.txt read back to
#      lines and made again, the same bytes; cvpadtab_test: the reader
#      (cvpadtab.c) given tables it mustn't believe, entries it must skip,
#      ops it may pass over, and 10,000 tables with bytes changed at random
#      (../padtest/test/run.sh checks the Switch 2 Pro entry against sw2pro.c)
# The parts that need the cart (TinyUSB, the timer, the port's choice) are
# tried on the console with ../../featuretest. Output in $TMPDIR/sdk-test.
set -e
here=$(cd "$(dirname "$0")/.." && pwd)
out=${TMPDIR:-/tmp}/sdk-test
mkdir -p "$out"
cd "$here"
cc -O2 -std=c11 -Wall -Wextra -Wno-missing-field-initializers -fsanitize=address,undefined -I. -DCVUSB_PADS=1 \
    test/cvusb_test.c cvusb_keys.c cvusb_midi.c hidpad.c swpro.c -o "$out/cvusb_test"
"$out/cvusb_test"
python3 -I test/test_cvreadme.py
python3 -I mkpadtable.py padtable.txt --bin "$out/padtable.bin"
python3 -I mkpadtable.py --dump "$out/padtable.bin" > "$out/padtable-dump.txt"
python3 -I mkpadtable.py "$out/padtable-dump.txt" --bin "$out/padtable-again.bin"
cmp "$out/padtable.bin" "$out/padtable-again.bin"
cc -O1 -std=c11 -Wall -Wextra -Wno-missing-field-initializers -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I. test/cvpadtab_test.c cvpadtab.c -o "$out/cvpadtab_test"
"$out/cvpadtab_test" "$out/padtable.bin"
echo "sdk: all checks passed"
