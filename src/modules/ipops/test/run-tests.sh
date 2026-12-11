#!/usr/bin/env bash
#
# Start kamailio with test.cfg, wait for the result line of the checks, stop
# kamailio. Exit status 0 if all checks gave the expected answer.

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$DIR" || exit 2

KAMAILIO="${KAMAILIO:-${DIR}/../../../../src/kamailio}"
MODULES_DIR="${MODULES_DIR:-${DIR}/../../../../src/modules}"
LOG="${LOG:-/tmp/kam_ipops_test.log}"
PIDFILE="/tmp/kam_ipops_test.pid"

rm -f "$LOG" "$PIDFILE"
"$KAMAILIO" -DD -E -P "$PIDFILE" -w /tmp -Y /tmp/kam_ipops_test_run \
	-L "$MODULES_DIR" -f test.cfg \
	> "$LOG" 2>&1 &
KPID=$!

for _ in $(seq 1 30); do
	grep -q "ipops-test: result" "$LOG" && break
	sleep 0.5
done

kill "$KPID" 2> /dev/null
wait "$KPID" 2> /dev/null

grep "ipops-test:" "$LOG" | sed -e 's/^.*ipops-test: /ipops-test: /'

if grep -q "ipops-test: result ok" "$LOG"; then
	exit 0
fi
echo "ipops test failed, see $LOG"
exit 1
