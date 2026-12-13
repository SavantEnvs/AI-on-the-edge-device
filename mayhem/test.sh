#!/usr/bin/env bash
#
# mayhem/test.sh: run the host self-test built by mayhem/build.sh (known-answer checks of the
# upstream wlan.ini parser/rewriter, config.ini reader and ZIP/OTA extraction) plus upstream's own
# host-portable Unity test (openmetrics), and emit CTRF.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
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

# run_suite <name> <binary> <summary-tag>: run one runner, add its counts to P/F. A missing runner,
# a missing summary line or a non-zero exit with no failure counted is a failure.
P=0; F=0
run_suite() {
  local name="$1" runner="$2" tag="$3" out rc line p f
  if [ ! -x "$runner" ]; then
    echo "test.sh: $runner missing (mayhem/build.sh should have built it)" >&2
    F=$((F + 1)); return
  fi
  out="$("$runner" 2>&1)"; rc=$?
  printf '%s\n' "$out"
  line="$(printf '%s\n' "$out" | grep -E "^$tag passed=[0-9]+ failed=[0-9]+\$" | tail -1)"
  if [ -z "$line" ]; then
    echo "test.sh: $name printed no summary (exit $rc)" >&2
    F=$((F + 1)); return
  fi
  p="$(sed -E 's/.*passed=([0-9]+).*/\1/' <<<"$line")"
  f="$(sed -E 's/.*failed=([0-9]+).*/\1/' <<<"$line")"
  [ "$rc" -eq 0 ] || [ "$f" -gt 0 ] || f=1
  P=$((P + p)); F=$((F + f))
}

# 1) mayhem/tests/selftest.cpp: known-answer checks of wlan.ini, config.ini, ZIP/OTA extraction,
#    the zip-slip guard and image decode/encode.
run_suite selftest "$SRC/mayhem/out/selftest" SELFTEST
# 2) Upstream's own Unity test code/test/components/openmetrics/test_openmetrics.cpp, unmodified.
run_suite upstream-unity "$SRC/mayhem/out/upstream_unity" UNITY
emit_ctrf "aiedge-selftest+unity" "$P" "$F"
