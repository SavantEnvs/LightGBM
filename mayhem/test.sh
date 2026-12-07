#!/usr/bin/env bash
#
# mayhem/test.sh — runs LightGBM's own C++ GoogleTest suite (testlightgbm) and its C API pytest suite
# (tests/c_api_test, against lib_lightgbm.so), both built by mayhem/build.sh with normal flags, and
# reports their summed counts as CTRF. exit 0 = pass. PATCH-grade oracle: after an agent patches the source, the grader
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

RUNNER="$SRC/build/mayhem-out/testlightgbm"
[ -x "$RUNNER" ] || { echo "test runner $RUNNER missing: mayhem/build.sh did not build it" >&2; emit_ctrf "gtest+pytest" 0 1 0; exit 1; }
PYDEPS=/opt/toolchains/deps/py-testdeps-1/site
PY=python3
[ -d "$PYDEPS/pytest" ] || { echo "pytest deps $PYDEPS missing from the image" >&2; emit_ctrf "gtest+pytest" 0 1 0; exit 1; }
[ -f "$SRC/lib_lightgbm.so" ] || { echo "$SRC/lib_lightgbm.so missing: mayhem/build.sh did not build it" >&2; emit_ctrf "gtest+pytest" 0 1 0; exit 1; }

# 1) Upstream C++ GoogleTest suite. It reads examples/ relative to the repo root (testutils.cpp), so
#    run it from $SRC.
log=$(mktemp)
"$RUNNER" 2>&1 | tee "$log"
rc=${PIPESTATUS[0]}
total=$(sed -n 's/^\[==========\] \([0-9]*\) tests\? from .* ran\..*/\1/p' "$log" | tail -1)
g_passed=$(sed -n 's/^\[  PASSED  \] \([0-9]*\) tests\?\..*/\1/p' "$log" | tail -1)
g_skipped=$(sed -n 's/^\[  SKIPPED \] \([0-9]*\) tests\?,.*/\1/p' "$log" | tail -1)
rm -f "$log"
: "${total:=0}" "${g_passed:=0}" "${g_skipped:=0}"
g_failed=$(( total - g_passed - g_skipped ))
# A crash or a run with no tests is a failure, never a pass.
if [ "$rc" -ne 0 ] && [ "$g_failed" -le 0 ]; then g_failed=1; fi
if [ "$total" -eq 0 ]; then g_failed=1; fi

# 2) Upstream C API pytest suite (tests/c_api_test: dataset from file/CSR/CSC, binary save/load,
#    training, model save/load, predict-for-file), which loads $SRC/lib_lightgbm.so through ctypes.
#    No .pytest_cache / __pycache__ left in the tree.
junit=$(mktemp)
PYTHONPATH="$PYDEPS" PYTHONDONTWRITEBYTECODE=1 "$PY" -m pytest -p no:cacheprovider -v --junitxml="$junit" tests/c_api_test
prc=$?
read -r p_passed p_failed p_skipped < <("$PY" -I - "$junit" <<'PYEOF' || echo "0 1 0"
import sys, xml.etree.ElementTree as ET
t = f = e = s = 0
for ts in ET.parse(sys.argv[1]).getroot().iter("testsuite"):
    t += int(ts.get("tests", 0)); f += int(ts.get("failures", 0))
    e += int(ts.get("errors", 0)); s += int(ts.get("skipped", 0))
print(t - f - e - s, f + e, s)
PYEOF
)
rm -f "$junit"
: "${p_passed:=0}" "${p_failed:=1}" "${p_skipped:=0}"
if [ "$prc" -ne 0 ] && [ "$p_failed" -le 0 ]; then p_failed=1; fi
if [ $(( p_passed + p_failed + p_skipped )) -eq 0 ]; then p_failed=1; fi

echo "gtest: passed=$g_passed failed=$g_failed skipped=$g_skipped; pytest: passed=$p_passed failed=$p_failed skipped=$p_skipped"
emit_ctrf "gtest+pytest" $(( g_passed + p_passed )) $(( g_failed + p_failed )) $(( g_skipped + p_skipped ))
