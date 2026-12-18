#!/bin/bash
# run_threaded.sh <nj binary> [rounds]: the threaded amazon rows, on every CPU, for both documents.
# The rows run alternately for several rounds (default 3), and for each row the round with the
# middle median is printed, so one slow or fast moment of the machine does not decide a row.
# Run from a directory holding amazon_cellphones.ndjson (test_data); append the output to the
# results file of the binary's compiler. Rows the binary does not have (sj* in a clang build) are
# skipped by plot.py anyway.
set -e
NJ=${1:?usage: run_threaded.sh <nj binary> [rounds]}
ROUNDS=${2:-3}
LIBS="dawt dawst sjt sjmt"
TMP=$(mktemp)
trap 'rm -f "$TMP"' EXIT
for d in amazon amazon_large; do
	# the document line ("# amazon ... N threads") names the thread count for plot.py
	taskset -c 0-"$(( $(nproc) - 1 ))" "$NJ" "$d" none | grep "^# $d [0-9]" || true
	for r in $(seq "$ROUNDS"); do
		for l in $LIBS; do
			taskset -c 0-"$(( $(nproc) - 1 ))" "$NJ" "$d" "$l" | grep -v '^#' >> "$TMP"
		done
	done
	for l in $LIBS; do
		# field 7 is the median in us; take the middle of the rounds
		grep -E "^$d +$l " "$TMP" | sort -k7,7n | awk '{ a[NR] = $0 } END { if( NR ) print a[int( ( NR + 1 ) / 2 )] }'
	done
	: > "$TMP"
done
