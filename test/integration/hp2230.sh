#!/bin/sh
# b43's whole bring-up on the HP 2230's BCM43142 (LCN40-PHY), its core
# included, against the board's attach capture, an x86 mmiotrace of wl's
# attach and up: probe, up and the station's interface. The firmware is
# wl's, from the same capture; bcma reads the SROM off the chip, as wl does,
# with the words of the board's dump wl does not read (B43_SROM).
#
#   ./hp2230.sh
#
# Prints the score of the window from the capture's start to the op before
# wl's first MAC enable, after its calibrations; b43's trace is cut at its
# own first. Both scores, all the operations and the PHY's, radio's and
# MAC's (PHYSEL below), as cq57.sh. Then the first switch of wl's scans, to
# channel 2, from the MAC's suspend to its enable, which the station's scan
# (B43_SCAN) makes on b43's side: the PHY's, radio's and MAC's operations
# with the forced HT clock and the channel's cookie. It fails if b43 touches
# the PHY or the radio with the MAC enabled. GATE_TMP keeps the working
# files.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
. "$REPO/test/paths.sh"

cd "$HERE"

BOARD=$TRACES/bcm43142-rev1/hp-2230
T=${GATE_TMP:-$(mktemp -d)}
mkdir -p "$T"
[ -n "${GATE_TMP:-}" ] || trap 'rm -rf "$T"' EXIT

zcat "$BOARD/traces/mmio-attach/attach.txt.gz" > "$T/cap.txt"
b43trace bus.mmio2ops "$T/cap.txt" --no-bulk -o "$T/cap.m2o" 2>/dev/null
b43trace bus.fw_from_capture "$T/cap.txt" --format mmiotrace --rev 33 \
	-o "$T/fw" 2>/dev/null

make -s BCM63XX=0 b43-trace >/dev/null 2>&1
B43_BOARD=hp2230 B43_FW_DIR=$T/fw B43_SROM=0x20:$BOARD/srom.txt B43_SCAN=2 \
	B43_READ_ORACLE=$T/cap.m2o B43_CHANNEL=1 \
	B43_TRACE_OUT=$T/b43.trace ./b43-trace 2>"$T/b43.log"

PHYSEL=' (PHY|RAD)\.| MAC\.MCTRL | WRAP\.(RD|WR) +off=0x0408 '
ENABLE='/ MAC\.MCTRL val=0x[0-9a-f]*[13579bdf] *$/'
z=$(awk "$ENABLE { print substr(\$2, 2) - 1; exit }" "$T/cap.m2o")
awk "$ENABLE { exit } { print }" "$T/b43.trace" > "$T/b43.cut"
echo "== attach, ops 1:$z"
python3 ../unit/cmp_skip.py "$T/cap.m2o" "$T/b43.cut" "1:$z" \
	--board hp-2230 --bus --rmw --anchor-values --min-block 8 --gap-tol 2 2>/dev/null |
	grep -A2 '^raw '
grep -E "$PHYSEL" "$T/cap.m2o" > "$T/cap.phy"
grep -E "$PHYSEL" "$T/b43.cut" > "$T/b43.phy"
python3 ../unit/cmp_skip.py "$T/cap.phy" "$T/b43.phy" "1:$z" \
	--board hp-2230 --bus --rmw --anchor-values --min-block 8 --gap-tol 2 2>/dev/null |
	grep -A2 '^raw ' | sed '1s/^raw          /PHY+radio+MAC/'

# Below the AC a PHY or radio access with the MAC enabled is an error, which
# assert_mac_suspended() dumps in a debug build: none in b43's whole run
awk '$2 == "MAC.MCTRL" { en = $3 ~ /[13579bdf]$/; next }
     en && $2 ~ /^(PHY|RAD)\./ { n++; if (!first) first = NR }
     END { if (n) { printf "PHY/radio with the MAC enabled: %d ops, first at line %d\n", n, first; exit 1 } }' \
	"$T/b43.trace"

# The switch: the suspend before the cookie of channel 2 to the next enable
SWSEL="$PHYSEL| REG\.(RD|WR) +off=0x01e0 | OBJ\.(RD|WR) +addr=0x00a0 "
SUSPEND='/ MAC\.MCTRL val=0x[0-9a-f]*[02468ace] *$/'
COOKIE2='/ OBJ\.WR +addr=0x00a0 val=0x0002 /'
window() {
	awk "$SUSPEND { s = NR } $COOKIE2 { print s; exit }" "$1"
}
s=$(window "$T/cap.m2o")
awk -v s="$s" "NR >= s && $ENABLE { print; exit } NR >= s" "$T/cap.m2o" |
	grep -E "$SWSEL" > "$T/cap.sw"
s=$(window "$T/b43.trace")
awk -v s="$s" "NR >= s && $ENABLE { print; exit } NR >= s" "$T/b43.trace" |
	grep -E "$SWSEL" > "$T/b43.sw"
r=$(awk 'NR == 1 { a = substr($2, 2) } END { print a ":" substr($2, 2) }' "$T/cap.sw")
echo "== switch to channel 2, ops $r"
python3 ../unit/cmp_skip.py "$T/cap.sw" "$T/b43.sw" "$r" \
	--board hp-2230 --bus --rmw --min-block 8 --gap-tol 2 2>/dev/null |
	grep -A2 '^raw ' | sed '1s/^raw          /PHY+radio+MAC/'
