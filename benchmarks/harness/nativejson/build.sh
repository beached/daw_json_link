#!/bin/bash
# build.sh <gcc|clang>: daw, glaze and nlohmann parts with that compiler; simdjson part always gcc 16 (static reflection)
# run: taskset -c 2 ./nj_<cc> [twitter|citm|canada|cities|apache|find_tweet|amazon|amazon_large|all] [lib] [p|w]   (from a directory holding the json files (test_data))
set -e
cd "$(dirname "$0")"
source ../deps.sh
if [ "$1" = clang ]; then CC=$CLANG; else CC=$G; fi
FL="-O3 -march=${MARCH:-native} -DNDEBUG"
# threads on for simdjson's threaded iterate_many (amazon_cellphones)
SJT="-DSIMDJSON_THREADS_ENABLED=1"
[ -f sj.o ] || $G -std=c++26 -freflection $FL $SJT -I$SJ -c sj_part.cpp -o sj.o &
[ -f sjlib.o ] || $G -std=c++26 $FL $SJT -I$SJ -c $SJ/simdjson.cpp -o sjlib.o &
$CC -std=c++23 $FL $DAW -c daw_part.cpp -o daw_$1.o &
$CC -std=c++23 $FL $DAW -DNJ_DAW_SIMD -c daw_part.cpp -o daws_$1.o &
$CC -std=c++23 $FL $GLZ -c glz_part.cpp -o glz_$1.o &
$CC -std=c++23 $FL $NL -c nl_part.cpp -o nl_$1.o &
$G -std=c++23 $FL -DNJ_SJ -c main.cpp -o main.o &
wait
$G main.o daw_$1.o daws_$1.o glz_$1.o nl_$1.o sj.o sjlib.o -o nj_$1 -static-libstdc++ -static-libgcc -pthread
