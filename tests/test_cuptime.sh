#!/bin/bash
# SPDX-License-Identifier: MIT
set -euo pipefail

BIN="${1:-./cuptime}"

if [[ ! -x "$BIN" ]]; then
	echo "Binary not found or not executable: $BIN" >&2
	exit 1
fi

TMPDIR=$(mktemp -d)
trap 'rm -rf "$TMPDIR"' EXIT

DB="$TMPDIR/test.db"

STEP=0
TOTAL_STEPS=$(grep -c '^[[:space:]]*step "' "$0")
STEP_WIDTH=${#TOTAL_STEPS}
CURRENT_STEP=""

step() {
	((++STEP))
	CURRENT_STEP=$(printf "[%*d/%d] %s" "$STEP_WIDTH" "$STEP" "$TOTAL_STEPS" "$1")
	echo "$CURRENT_STEP"
}

run() {
	printf "%s" "$*" > "$TMPDIR/.last_cmd"
	: > "$TMPDIR/.last_out"
	"$@" 2>&1 | tee "$TMPDIR/.last_out"
}

on_error() {
	local rc=$?
	echo "" >&2
	echo "=== TEST FAILED (exit code $rc) ===" >&2
	[[ -n "$CURRENT_STEP" ]]      && echo "Step:    $CURRENT_STEP" >&2
	[[ -s "$TMPDIR/.last_cmd" ]] && echo "Command: $(<"$TMPDIR/.last_cmd")" >&2
	if [[ -s "$TMPDIR/.last_out" ]]; then
		echo "Output:" >&2
		sed 's/^/  /' "$TMPDIR/.last_out" >&2
	fi
}
trap on_error ERR

assert_contains() {
	local haystack="$1"
	local needle="$2"
	local label="$3"
	if ! grep -Fq -- "$needle" <<< "$haystack"; then
		printf "assert_contains (%s): expected '%s'" "$label" "$needle" > "$TMPDIR/.last_cmd"
		printf "%s" "$haystack" > "$TMPDIR/.last_out"
		return 1
	fi
}

assert_fails() {
	local label="$1"
	shift
	printf "%s (expected failure: %s)" "$*" "$label" > "$TMPDIR/.last_cmd"
	: > "$TMPDIR/.last_out"
	if "$@" > "$TMPDIR/.last_out" 2>&1; then
		return 1
	fi
}

# Build a deterministic reference database matching the current host boot_id
# so read-only invocations reconcile the live boot cleanly without mutating history.
LIVE_BOOT_ID=$(tr -d '\r\n' < /proc/sys/kernel/random/boot_id 2>/dev/null || echo "00000000-0000-0000-0000-000000000004")

# First seed the live boot via -x so reconcile_live_boot matches the final row
run "$BIN" -x -f "$DB" >/dev/null

LIVE_ROW=$(sqlite3 "$DB" "SELECT btime, uptime, rntime, slptime, offbtime, kernel FROM tuptime LIMIT 1;")
IFS='|' read -r LIVE_BTIME LIVE_UP LIVE_RN LIVE_SLP LIVE_OFF LIVE_KRN <<< "$LIVE_ROW"

# Scale historical uptimes relative to LIVE_UP so ordering tests remain deterministic
# regardless of how long the test machine has currently been running.
B1_UP=$((LIVE_UP + 1000))
B2_UP=$((LIVE_UP + 3000))
B3_UP=$((LIVE_UP + 2000))

B3_OFF=$((LIVE_BTIME - 300))
B3_BT=$((B3_OFF - B3_UP))
B2_OFF=$((B3_BT - 1500))
B2_BT=$((B2_OFF - B2_UP))
B1_OFF=$((B2_BT - 500))
B1_BT=$((B1_OFF - B1_UP))

sqlite3 "$DB" <<SQL
DELETE FROM tuptime;
INSERT INTO tuptime (bootid, btime, uptime, rntime, slptime, offbtime, endst, downtime, kernel) VALUES
  ('11111111-1111-1111-1111-111111111111', $B1_BT, $B1_UP, $((B1_UP - 200)), 200, $B1_OFF, 1, 0, 'Linux-6.1.0-test'),
  ('22222222-2222-2222-2222-222222222222', $B2_BT, $B2_UP, $B2_UP, 0, $B2_OFF, 0, 500, 'Linux-6.6.0-test'),
  ('33333333-3333-3333-3333-333333333333', $B3_BT, $B3_UP, $((B3_UP - 500)), 500, $B3_OFF, 1, 1500, 'Linux-6.12.0-test'),
  ('$LIVE_BOOT_ID', $LIVE_BTIME, $LIVE_UP, $LIVE_RN, $LIVE_SLP, $LIVE_OFF, -1, 300, '$LIVE_KRN');
SQL

# [1/n]
step "Testing basic CLI flags (-v, -h, compact, compat)..."
OUT_V=$(run "$BIN" -v)
assert_contains "$OUT_V" "cuptime version " "-v output"
run "$BIN" -h >/dev/null

OUT_COMPACT=$(run "$BIN" -f "$DB" --color=never)
assert_contains "$OUT_COMPACT" "Startups:  4 (2 ok, 1 bad)" "compact summary counts"

OUT_ONELINE=$(run "$BIN" -1 -f "$DB" --color=never)
[[ $(wc -l <<< "$OUT_ONELINE") -eq 1 ]]
assert_contains "$OUT_ONELINE" "up " "oneline prefix"
assert_contains "$OUT_ONELINE" "| 4 boots (2 ok, 1 bad)" "oneline summary"

OUT_COMPAT=$(run "$BIN" -C -f "$DB" --color=never)
assert_contains "$OUT_COMPAT" "System startups:      4" "compat startups"
assert_contains "$OUT_COMPAT" "System shutdowns:     2 ok  +  1 bad" "compat shutdowns"

# [2/n]
step "Testing table, list, CSV, and JSON formats..."
OUT_TABLE=$(run "$BIN" -t -p -k -b -f "$DB" --color=never)
assert_contains "$OUT_TABLE" "No." "table header"
assert_contains "$OUT_TABLE" "Linux-6.6.0-test" "table kernel"

OUT_LIST=$(run "$BIN" -l -p -f "$DB" --color=never)
assert_contains "$OUT_LIST" "Startup:   1" "list startup 1"
assert_contains "$OUT_LIST" "Shutdown:  BAD" "list BAD shutdown"

OUT_CSV=$(run "$BIN" -c -D ';' -f "$DB")
assert_contains "$OUT_CSV" "No.;Startup Date;Uptime;Shutdown Date;End;Downtime" "csv header"

OUT_JSON=$(run "$BIN" -j -p -k -b -s -f "$DB")
python3 -m json.tool <<< "$OUT_JSON" >/dev/null
assert_contains "$OUT_JSON" '"startups": 4' "json startups"
assert_contains "$OUT_JSON" '"ok_shutdowns": 2' "json ok_shutdowns"
assert_contains "$OUT_JSON" '"bad_shutdowns": 1' "json bad_shutdowns"

# [3/n]
step "Testing filters (--end, --since, --until, -n, -r)..."
OUT_BAD=$(run "$BIN" -c -b -f "$DB" --end bad)
LINES_BAD=$(wc -l <<< "$OUT_BAD")
[[ "$LINES_BAD" -eq 2 ]]
assert_contains "$OUT_BAD" "22222222-2222-2222-2222-222222222222" "--end bad record"
assert_contains "$OUT_BAD" ",BAD," "--end bad status"

OUT_LIMIT=$(run "$BIN" -c -f "$DB" -n 2)
LINES_LIMIT=$(wc -l <<< "$OUT_LIMIT")
[[ "$LINES_LIMIT" -eq 3 ]]

# [4/n]
step "Testing sorting (-o / --order)..."
FIRST_UP=$(run "$BIN" -c -f "$DB" -o u | sed -n '2p' | cut -d',' -f1)
[[ "$FIRST_UP" == "2" ]]

FIRST_UP_REV=$(run "$BIN" -c -f "$DB" --until "$B3_OFF" -o u -r | sed -n '2p' | cut -d',' -f1)
[[ "$FIRST_UP_REV" == "1" ]]

FIRST_DOWN=$(run "$BIN" -c -f "$DB" -o d | sed -n '2p' | cut -d',' -f1)
[[ "$FIRST_DOWN" == "3" ]]

B1_DOWN=$(run "$BIN" -c -f "$DB" -o d | awk -F',' '$1 == "1" { print $6 }')
[[ "$B1_DOWN" == "-" ]]

ORDER_END_1=$(run "$BIN" -c -f "$DB" -o e | sed -n '2p' | cut -d',' -f1)
ORDER_END_2=$(run "$BIN" -c -f "$DB" -o e | sed -n '3p' | cut -d',' -f1)
[[ "$ORDER_END_1" == "4" && "$ORDER_END_2" == "2" ]]

# [5/n]
step "Testing -o combined with -n (top N)..."
TOP1_UP=$(run "$BIN" -c -s -f "$DB" -o uptime -n 1)
[[ $(wc -l <<< "$TOP1_UP") -eq 2 ]]
assert_contains "$TOP1_UP" "${B2_UP}s" "top 1 uptime value"

# [6/n]
step "Testing graceful shutdown recording (-g)..."
DB_GRACE="$TMPDIR/grace.db"
run "$BIN" -x -f "$DB_GRACE" >/dev/null
run "$BIN" -g -f "$DB_GRACE" >/dev/null
ENDST_GRACE=$(sqlite3 "$DB_GRACE" "SELECT endst FROM tuptime LIMIT 1;")
[[ "$ENDST_GRACE" == "1" ]]

# [7/n]
step "Testing crash/power-loss detection (stale endst = -1 -> BAD)..."
DB_CRASH="$TMPDIR/crash.db"
sqlite3 "$DB_CRASH" <<SQL
CREATE TABLE tuptime (bootid TEXT,btime INTEGER,uptime INTEGER,rntime INTEGER,slptime INTEGER,offbtime INTEGER,endst INTEGER,downtime INTEGER,kernel TEXT);
INSERT INTO tuptime VALUES ('00000000-0000-0000-0000-000000000099', $((LIVE_BTIME - 2000)), 1200, 1200, 0, $((LIVE_BTIME - 800)), -1, 0, 'Linux-crash-test');
SQL
OUT_CRASH=$(run "$BIN" -c -s -f "$DB_CRASH")
assert_contains "$OUT_CRASH" ",BAD,-" "stale running boot marked BAD"
grep -Eq ',RUN,80[0-9]s' <<< "$OUT_CRASH"

# [8/n]
step "Testing time-window clamping (--since / --until mid-boot)..."
CLAMP_START=$((B2_BT + 100))
CLAMP_END=$((B2_BT + 600))
OUT_CLAMP=$(run "$BIN" -c -s -f "$DB" --since "$CLAMP_START" --until "$CLAMP_END")
[[ $(wc -l <<< "$OUT_CLAMP") -eq 2 ]]
assert_contains "$OUT_CLAMP" ",500s," "clamped uptime equals 500s"

# [9/n]
step "Testing CSV escaping and tab delimiter (-D '\\t')..."
DB_ESC="$TMPDIR/esc.db"
sqlite3 "$DB_ESC" <<SQL
CREATE TABLE tuptime (bootid TEXT,btime INTEGER,uptime INTEGER,rntime INTEGER,slptime INTEGER,offbtime INTEGER,endst INTEGER,downtime INTEGER,kernel TEXT);
INSERT INTO tuptime VALUES ('11111111-1111-1111-1111-111111111111', $((LIVE_BTIME - 500)), 200, 200, 0, $((LIVE_BTIME - 300)), 1, 0, 'Linux,custom "quoted" kernel');
SQL
OUT_ESC=$(run "$BIN" -c -k -f "$DB_ESC")
assert_contains "$OUT_ESC" '"Linux,custom ""quoted"" kernel"' "csv quoting and escaping"
OUT_TAB=$(run "$BIN" -c -D '\t' -f "$DB_ESC")
assert_contains "$OUT_TAB" $'No.\tStartup Date\tUptime' "tab delimiter header"

# [10/n]
step "Testing read-only failure on non-existent database..."
MISSING_DB="$TMPDIR/does_not_exist.db"
assert_fails "missing db read-only" "$BIN" -f "$MISSING_DB"
[[ ! -e "$MISSING_DB" ]]

# [11/n]
step "Testing nested directory creation and idempotent sync (-x)..."
DEEP_DB="$TMPDIR/nested/sub/dir/sync.db"
run "$BIN" -x -f "$DEEP_DB" >/dev/null
run "$BIN" -x -f "$DEEP_DB" >/dev/null
ROW_COUNT=$(sqlite3 "$DEEP_DB" "SELECT count(*) FROM tuptime;")
[[ "$ROW_COUNT" == "1" ]]

# [12/n]
step "Testing color controls (NO_COLOR vs --color and --color=always)..."
OUT_NOCOLOR=$(NO_COLOR=1 run "$BIN" -t --color=auto -f "$DB")
[[ "$OUT_NOCOLOR" != *$'\033['* ]]
OUT_COLOR_OMITTED=$(NO_COLOR=1 run "$BIN" -t --color -f "$DB")
[[ "$OUT_COLOR_OMITTED" == *$'\033['* ]]
OUT_FORCECOLOR=$(NO_COLOR=1 run "$BIN" -t --color=always -f "$DB")
[[ "$OUT_FORCECOLOR" == *$'\033['* ]]

# [13/n]
step "Testing combined filter + sort + limit (--end ok -o u -n 1)..."
OUT_COMBO=$(run "$BIN" -c -s -f "$DB" --end ok -o u -n 1)
[[ $(wc -l <<< "$OUT_COMBO") -eq 2 ]]
assert_contains "$OUT_COMBO" "${B3_UP}s" "longest OK boot selected"

# [14/n]
step "Testing decimals (-e) and raw seconds (-s)..."
OUT_DEC0=$(run "$BIN" -e 0 -f "$DB" --color=never)
assert_contains "$OUT_DEC0" "%" "decimals 0 output"
OUT_DEC4=$(run "$BIN" -e 4 -f "$DB" --color=never)
assert_contains "$OUT_DEC4" "." "decimals 4 output"

# [15/n]
step "Testing default decimal precision (3 default, 2 in compat)..."
OUT_DEF_PCT=$(run "$BIN" -1 -f "$DB" --color=never)
grep -Eq 'total [0-9]+\.[0-9]{3}%' <<< "$OUT_DEF_PCT"

OUT_COMPAT_PCT=$(run "$BIN" -C -f "$DB" --color=never)
grep -Eq 'System uptime: +[0-9]+\.[0-9]{2}%' <<< "$OUT_COMPAT_PCT"

OUT_COMPAT_OVERRIDE=$(run "$BIN" -C -e 4 -f "$DB" --color=never)
grep -Eq 'System uptime: +[0-9]+\.[0-9]{4}%' <<< "$OUT_COMPAT_OVERRIDE"

# [16/n]
step "Testing invalid option handling..."
assert_fails "invalid order" "$BIN" -f "$DB" -o invalid
assert_fails "mutually exclusive formats" "$BIN" -f "$DB" -t -l
assert_fails "mutually exclusive formats 2" "$BIN" -f "$DB" -1 -j
assert_fails "since after until" "$BIN" -f "$DB" --since 1h --until 7d
assert_fails "negative limit" "$BIN" -f "$DB" -n 0
assert_fails "unknown flag" "$BIN" -f "$DB" --unknown-flag

echo "All $STEP test groups passed successfully!"
