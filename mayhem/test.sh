#!/usr/bin/env bash
#
# mayhem/test.sh — RUN this repo's OWN functional test suite (already built by mayhem/build.sh).
# exit 0 = pass. EDIT per repo. PATCH-grade oracle: after an agent patches the source, the grader
# rebuilds (build.sh) then runs this. DELETE this file if the repo has no meaningful tests.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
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

B="$SRC/build-tests"
[ -x "$B/primesieve" ] && [ -f "$B/CTestTestfile.cmake" ] || { echo "build-tests missing: run mayhem/build.sh" >&2; emit_ctrf "ctest+primesieve-cli" 0 1; exit 1; }

passed=0; failed=0

# 1) Upstream's own test programs (test/*.cpp, each checks known answers).
ctest_out=$(cd "$B" && ctest --output-on-failure -j"$MAYHEM_JOBS" 2>&1); echo "$ctest_out" | tail -5
summary=$(echo "$ctest_out" | grep -E '[0-9]+% tests passed, [0-9]+ tests? failed out of [0-9]+' | tail -1)
if [ -n "$summary" ]; then
  total=$(echo "$summary" | sed -E 's/.*out of ([0-9]+).*/\1/')
  nfail=$(echo "$summary" | sed -E 's/.* ([0-9]+) tests? failed.*/\1/')
  passed=$((passed + total - nfail)); failed=$((failed + nfail))
else
  echo "FAIL: no ctest summary"; failed=$((failed + 1))
fi

# 2) Known-answer checks through the primesieve CLI (stdout compared).
expect() {  # expect <expected stdout> <args...>
  local want="$1"; shift
  local got; got=$("$B/primesieve" "$@" 2>&1 | tr '\n' ' ' | sed 's/ *$//')
  if [ "$got" = "$want" ]; then passed=$((passed + 1)); echo "PASS: primesieve $*"
  else failed=$((failed + 1)); echo "FAIL: primesieve $* -> '$got' (want '$want')"; fi
}
expect "50847534"        1e9 -c -q
expect "455052511"       1e10 -c -q
expect "27412679"        1e10 -c2 -q
expect "1613"            1e10 -c6 -q
expect "15485863"        -n 1e6 -q
expect "2 3 5 7 11 13 17 19 23 29" 30 -p
expect "4294967311 4294967357 4294967371 4294967377 4294967387 4294967389" "2^32+5" -d 100 -p
expect "18446744073709551521 18446744073709551533 18446744073709551557" 18446744073709551515 18446744073709551615 -p
expect "(3, 5) (5, 7) (11, 13) (17, 19) (29, 31)" 3 40 -p2
expect "203280221"       "2^32" -c -q
expect "22801763489"     1e9 -n -q

emit_ctrf "ctest+primesieve-cli" "$passed" "$failed" 0
