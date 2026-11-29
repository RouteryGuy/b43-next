#!/bin/sh
# Scores b43's LCN40-PHY against the HP 2230's BCM43142 attach capture, from
# the PHY init through wl's first MAC enable, as ../phy_lcn/gates.sh does for
# the LCN-PHY: the capture decoded by mmio2ops, the board values from its
# SROM through ../sprom/decode_r8, b43_phy_init() run with its reads served
# from the window, ../unit/cmp_skip.py --bus --rmw on the two streams.
#
#   ./gates.sh --min-block 8 --gap-tol 2
#
# The window runs from wl's first PHY operation after its ucode upload to
# the op before its first MAC enable. Then each of the 14 channels' first
# switch of wl's scans, flow switch after the init's: from wl's write of the
# channel to the SHM to its release of the forced HT clock, which ends the
# PHY's part of every switch. GATE_TMP keeps the window's ops, the decoded
# SROM and b43's traces.
set -u
REPO=$(cd "$(dirname "$0")/../.." && pwd)
. "$REPO/test/paths.sh"
cd "$(dirname "$0")"

B=
while [ $# -gt 0 ]; do
	case $1 in
	--min-block|--gap-tol) B="$B $1 $2"; shift 2 ;;
	*) break ;;
	esac
done
[ -n "$B" ] || { echo "usage: $0 --min-block N --gap-tol M"; exit 2; }

BOARD=$TRACES/bcm43142-rev1/hp-2230
T=${GATE_TMP:-$(mktemp -d)}
mkdir -p "$T"
[ -n "${GATE_TMP:-}" ] || trap 'rm -rf "$T"' EXIT

make -s -C ../sprom decode_r8 decode_r9 decode_r10 || exit 2
for d in decode_r8 decode_r9 decode_r10; do
	../sprom/$d "$BOARD/srom.txt" || exit 2
done > "$T/nvram.txt"
export LCN_NVRAM=$T/nvram.txt

ops=$T/attach.ops
zcat "$BOARD/traces/mmio-attach/attach.txt.gz" > "$T/attach.txt"
PYTHONPATH=$TRACE_TOOLS/src python3 -m b43trace.bus.mmio2ops "$T/attach.txt" \
	-o "$ops" 2>/dev/null || exit 2

first=$(awk '/ OBJ\.BULKW .* sel=0x0$/ { u = 1 }
	u && / (PHY|RAD)\./ { print substr($2, 2); exit }' "$ops")
last=$(awk -v i="$first" '{ n = substr($2, 2) + 0 }
	n > i && / MAC\.MCTRL val=0x[0-9a-f]*[13579bdf] *$/ { print n - 1; exit }' "$ops")

echo "== attach, ops $first:$last, channel ${LCN_CHANNEL:-1}, 20 MHz"
./lcn40-trace full "$ops" "$first" "$last" -o "$T/attach.trace"
python3 ../unit/cmp_skip.py "$ops" "$T/attach.trace" "$first:$last" \
	--board hp-2230 --bus --rmw $B | grep -A2 '^raw '
grep -E ' (PHY|RAD)\.' "$ops" > "$T/attach.phy.ops"
grep -E ' (PHY|RAD)\.' "$T/attach.trace" > "$T/attach.phy.trace"
python3 ../unit/cmp_skip.py "$T/attach.phy.ops" "$T/attach.phy.trace" \
	"$first:$last" --board hp-2230 --bus --rmw $B | grep -A2 '^raw ' |
	sed '1s/^raw      /PHY+radio/'

# Each channel's first switch after the init: from wl's write of the channel
# to the SHM to the op before its release of the forced HT clock
python3 - "$ops" "$last" > "$T/switches" <<'PY'
import sys
last, start, seen = int(sys.argv[2]), 0, set()
for line in open(sys.argv[1]):
    f = line.split()
    if len(f) < 6:
        continue
    n = int(f[1][1:])
    if n <= last:
        continue
    if f[3:5] == ['OBJ.WR', 'addr=0x00a0'] and f[6:7] == ['sel=0x10000']:
        start, ch = n + 1, int(f[5].split('=')[1], 16) & 0xff
    elif f[3:5] == ['REG.WR', 'off=0x01e0'] and start:
        if ch not in seen:
            seen.add(ch)
            print(start, n - 1, ch)
        start = 0
PY
printf '\n%-8s %-14s %s\n' channel ops PHY+radio
sort -k3 -n "$T/switches" | while read sfirst slast ch; do
	LCN_PRIME=full:$first:$last LCN_CHANNEL=$ch \
		./lcn40-trace switch "$ops" "$sfirst" "$slast" \
		-o "$T/sw$ch.trace" 2>/dev/null
	grep -E ' (PHY|RAD)\.' "$T/sw$ch.trace" > "$T/sw$ch.phy.trace"
	printf '%-8s %-14s %s\n' "$ch" "$sfirst:$slast" "$(python3 ../unit/cmp_skip.py \
		"$T/attach.phy.ops" "$T/sw$ch.phy.trace" "$sfirst:$slast" \
		--board hp-2230 --bus --rmw $B | sed -n 's/^raw *: //p' |
		cut -d' ' -f1-3)"
done
