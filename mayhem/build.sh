#!/usr/bin/env bash
#
# mayhem/build.sh — build SPUD's save-file fuzz harnesses and the known-answer dump tool.
#
# SPUD is an Unreal Engine plugin; the engine is neither redistributable nor publicly fetchable, so it
# cannot be cached under /opt/toolchains/deps. The fuzzed surface is the engine-free save-file
# reader/writer, upstream's Source/SPUD/Private/SpudData.cpp compiled unmodified against the
# UE Core stand-in in mayhem/shim (FArchive, FString, TArray, TMap, FText, ...; see shim/CoreMinimal.h).
set -euo pipefail

[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"

INC=(-I"$SRC/mayhem/shim" -I"$SRC/Source/SPUD/Public")
STD=(-std=c++17)
OBJ="$SRC/mayhem/build"
mkdir -p "$OBJ"

# 1) Sanitized fuzz build. The project TU and the shim carry SanCov (-fsanitize=fuzzer-no-link) so
#    Mayhem sees edges in the parser even when SANITIZER_FLAGS is set empty.
FUZZ_CXXFLAGS=($SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link -O1 "${STD[@]}" "${INC[@]}")
$CXX "${FUZZ_CXXFLAGS[@]}" -c "$SRC/Source/SPUD/Private/SpudData.cpp" -o "$OBJ/SpudData.o"
$CXX "${FUZZ_CXXFLAGS[@]}" -c "$SRC/mayhem/shim/ue_shim.cpp" -o "$OBJ/ue_shim.o"
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$OBJ/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -x c -c "$STANDALONE_FUZZ_MAIN" -o "$OBJ/standalone_main.o"

for h in fuzz_spud_load fuzz_spud_info; do
    $CXX "${FUZZ_CXXFLAGS[@]}" -c "$SRC/mayhem/harnesses/$h.cc" -o "$OBJ/$h.o"
    $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE \
        "$OBJ/$h.o" "$OBJ/SpudData.o" "$OBJ/ue_shim.o" "$OBJ/lsan_off.o" -o "/mayhem/$h"
    $CXX $SANITIZER_FLAGS $DEBUG_FLAGS \
        "$OBJ/$h.o" "$OBJ/SpudData.o" "$OBJ/ue_shim.o" "$OBJ/lsan_off.o" "$OBJ/standalone_main.o" \
        -o "/mayhem/$h-standalone"
done

# 2) Known-answer dump tool with normal flags (no sanitizers, no -gdwarf-3): the test.sh oracle.
$CXX -O2 $COVERAGE_FLAGS "${STD[@]}" "${INC[@]}" \
    "$SRC/Source/SPUD/Private/SpudData.cpp" "$SRC/mayhem/shim/ue_shim.cpp" "$SRC/mayhem/oracle/spud_dump.cc" \
    -o /mayhem/spud_dump
