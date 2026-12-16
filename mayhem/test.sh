#!/usr/bin/env bash
#
# mayhem/test.sh — known-answer tests for SPUD's save-file reader/writer (built by mayhem/build.sh).
# Upstream's own tests (Source/SPUDTest) are UE automation tests that need the engine, so the oracle is
# /mayhem/spud_dump over upstream's SpudData.cpp:
#   * each committed sample save (mayhem/spud-load/testsuite/*.sav) is fully loaded and its dump is
#     diffed against mayhem/oracle/expected/<name>.txt;
#   * each sample's header-only read (--info) is diffed against <name>.info.txt;
#   * a save built through the writer API is written, re-read and re-written (--roundtrip); the dump and
#     the byte-identical rewrite are diffed against roundtrip.txt.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"
: "${SRC:=/mayhem}"
cd "$SRC"

emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

DUMP=/mayhem/spud_dump
EXP="$SRC/mayhem/oracle/expected"
if [ ! -x "$DUMP" ]; then
  echo "missing $DUMP — run mayhem/build.sh first" >&2
  emit_ctrf "spud-kat" 0 1 0
  exit 1
fi

passed=0 failed=0
check() {  # check <name> <expected file> <cmd...>
  local name="$1" exp="$2"; shift 2
  local got
  got="$("$@" 2>&1)"
  if [ -f "$exp" ] && [ -s "$exp" ] && diff -u "$exp" - <<<"$got"; then
    echo "PASS $name"; passed=$((passed + 1))
  else
    echo "FAIL $name"; failed=$((failed + 1))
  fi
}

for f in "$SRC"/mayhem/spud-load/testsuite/*.sav; do
  n="$(basename "$f" .sav)"
  check "load-$n" "$EXP/$n.txt" "$DUMP" "$f"
  check "info-$n" "$EXP/$n.info.txt" "$DUMP" --info "$f"
done
check "roundtrip" "$EXP/roundtrip.txt" "$DUMP" --roundtrip

if [ $((passed + failed)) -lt 5 ]; then
  echo "expected at least 5 cases, ran $((passed + failed))" >&2
  failed=$((failed + 1))
fi
emit_ctrf "spud-kat" "$passed" "$failed" 0
