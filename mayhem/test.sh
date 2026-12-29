#!/usr/bin/env bash
#
# mayhem/test.sh — RUN the known-answer self-test that mayhem/build.sh built (normal flags, no
# sanitizers). Asserts request bytes, parsed status/body/headers and error codes; fails if the
# program is neutered (no PASS lines / no summary).
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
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

# 1) Upstream's CMock/Unity suite (test/unit-test), built by build.sh: run it with ctest and count the
# Unity result lines of each test executable ("<k>: <n> Tests <f> Failures <i> Ignored" under ctest -V).
UNIT=/mayhem/build/unit
if [ ! -d "$UNIT" ] || ! command -v ctest >/dev/null; then
  echo "missing $UNIT or ctest (mayhem/build.sh should have built the upstream unit tests)" >&2
  emit_ctrf "cmake-ctest" 0 1 0
  exit 1
fi
uout=$(cd "$UNIT" && ctest --output-on-failure -V 2>&1) || true
echo "$uout" | tail -40
up=0; uf=0; us=0
while read -r n f i; do
  up=$(( up + n - f - i )); uf=$(( uf + f )); us=$(( us + i ))
done < <(grep -E '^[0-9]+: [0-9]+ Tests [0-9]+ Failures [0-9]+ Ignored' <<<"$uout" | awk '{print $2, $4, $6}')
if ! grep -q 'tests passed' <<<"$uout" && ! grep -q 'tests failed' <<<"$uout"; then uf=$(( uf + 1 )); fi
if grep -q '\*\*\*Failed\|Test *#[0-9]*:.*Failed' <<<"$uout"; then uf=$(( uf + 1 )); fi
[ "$up" -ge 60 ] || uf=$(( uf + 1 ))   # far fewer assertions than upstream's suite: it did not really run

# 2) Our known-answer self-test (an addition: end-to-end bytes through HTTPClient_Send).
RUNNER=/mayhem/build/corehttp_selftest
if [ ! -x "$RUNNER" ]; then
  echo "missing $RUNNER (mayhem/build.sh should have built it)" >&2
  emit_ctrf "cmake-ctest" "$up" $(( uf + 1 )) "$us"
  exit 1
fi
out=$("$RUNNER" 2>&1) || true
echo "$out"
p=$(grep -c '^PASS ' <<<"$out" || true)
f=$(grep -c '^FAIL ' <<<"$out" || true)
if ! grep -q '^SELFTEST passed=' <<<"$out" || [ "$p" -lt 10 ]; then
  f=$(( f + 1 ))   # no summary / too few assertions ran: the program was not really executed
fi
emit_ctrf "cmake-ctest" $(( up + p )) $(( uf + f )) "$us"
