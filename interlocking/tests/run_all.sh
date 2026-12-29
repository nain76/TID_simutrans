#!/bin/bash
# The whole test suite (Linux headless build): interlocking panel / TID, and the program launcher of the film recorder. Run every test, not a part of them.
#   bash interlocking/tests/run_all.sh <work dir> [screenshot dir]
#   <work dir>: simutrans/ config text script themes font and pak64, with pak64/scenario/il-* linked to
#   interlocking/tests/il-* (see interlocking/PORTING.md, "作業環境を作り直す")
cd "$(dirname "$0")/../.."
WD=$(cd "$1" && pwd); SHOTS=${2:-$WD/shots}; OUT=$WD/test_logs
SIM=build/default/sim; T=interlocking/tests
mkdir -p "$SHOTS" "$OUT"
export NODE_PATH=${NODE_PATH:-$(npm root -g)}
pass=0; fail=0
run() { local name="$1"; shift; if timeout 900 "$@" > "$OUT/$name.txt" 2>&1; then echo "PASS $name"; pass=$((pass+1)); else echo "FAIL $name"; tail -5 "$OUT/$name.txt"; fail=$((fail+1)); fi; }
for t in bridge removed_track two_way run pass tandem coupling coupling_platform rescan marks line; do run $t python3 $T/${t}_test.py --sim $SIM --workdir "$WD"; done
run tandem_relay_P python3 $T/tandem_test.py --sim $SIM --workdir "$WD" --relay --lever P
run coupling_relay python3 $T/coupling_test.py --sim $SIM --workdir "$WD" --relay
run coupling_relay_save python3 $T/coupling_test.py --sim $SIM --workdir "$WD" --relay --save
run coupling_save python3 $T/coupling_test.py --sim $SIM --workdir "$WD" --save
run coupling_auto python3 $T/coupling_test.py --sim $SIM --workdir "$WD" --auto
run coupling_more_mid python3 $T/coupling_more_test.py --sim $SIM --workdir "$WD" --case mid
run coupling_more_depart python3 $T/coupling_more_test.py --sim $SIM --workdir "$WD" --case depart
for t in panel_test panel_custom_test panel_tandem_test panel_via_test panel_line_test panel_line_run_test; do run $t node $T/$t.mjs $SIM "$WD" "$SHOTS"; done
for t in route_via_test panel_traffic_test route_via_browser_test panel_traffic_browser_test line_draft_test; do run $t node $T/$t.mjs; done
for t in aliases_blob_test operations_blob_test network_eta_test; do run $t bash -c "g++ -std=c++14 -O1 -fsanitize=address,undefined -I. $T/$t.cc -o '$OUT/$t' && '$OUT/$t'"; done
run child_process_test bash -c "g++ -std=c++14 -O1 -fsanitize=address,undefined -I. $T/child_process_test.cc sys/child_process.cc -o '$OUT/child_process_test' && '$OUT/child_process_test'"
run panel_schedule python3 $T/schedule_run_test.py --sim $SIM --workdir "$WD"
echo "TOTAL pass=$pass fail=$fail (logs in $OUT)"
[ $fail = 0 ]
