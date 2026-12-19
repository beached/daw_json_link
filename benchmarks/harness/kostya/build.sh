#!/bin/bash
# build.sh <gcc|clang>; every part, simdjson included, is built with that compiler
# python3 gen.py kostya.json && taskset -c 2 ./k_<cc> [lib]
set -e
cd "$(dirname "$0")"
source ../deps.sh
if [ "$1" = clang ]; then CC=$CLANG; else CC=$G; fi
FL="-O3 -march=${MARCH:-native} -DNDEBUG -std=c++23"
[ -f sjlib_$1.o ] || $CC $FL -I$SJ -c $SJ/simdjson.cpp -o sjlib_$1.o &
$CC $FL -I$SJ -c sj_k.cpp -o sj_$1.o &
for p in daw daws dawsi; do $CC $FL $DAW -c ${p}_k.cpp -o ${p}_$1.o & done
$CC $FL $GLZ -c glz_k.cpp -o glz_$1.o &
$CC $FL $NL -c nl_k.cpp -o nl_$1.o &
$G $FL -c main_k.cpp -o main.o &
wait
$G main.o daw_$1.o daws_$1.o dawsi_$1.o glz_$1.o nl_$1.o sj_$1.o sjlib_$1.o -o k_$1 -static-libstdc++ -static-libgcc
