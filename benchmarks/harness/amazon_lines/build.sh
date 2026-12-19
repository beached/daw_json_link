#!/bin/bash
# build.sh <gcc|clang>: the per-line breakdown, daw and simdjson in one binary, with that compiler
# run: taskset -c 2 ./al_<cc> [mode|all] [iters]   (from a directory holding amazon_cellphones.ndjson)
set -e
cd "$(dirname "$0")"
source ../deps.sh
if [ "$1" = clang ]; then CC=$CLANG; else CC=$G; fi
FL="-std=c++23 -O3 -march=${MARCH:-native} -DNDEBUG"
$CC $FL -I$SJ -c $SJ/simdjson.cpp -o sjlib_$1.o &
$CC $FL $DAW -I$SJ -c amazon_lines.cpp -o al_$1.o &
wait
$CC al_$1.o sjlib_$1.o -o al_$1
