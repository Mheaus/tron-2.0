#!/bin/bash
# Runs the unit tests of tests/ on a Linux build (the targets build only on Linux).
#   tools/build/run-tests.sh <build dir>
# Each test runs in its own empty folder: testRegMgr writes LithTech.reg.json in the current folder.
# testDynRes returns 0 even if it cannot load the library, so the script checks its output.
set -euo pipefail

build=$(cd "${1:?usage: run-tests.sh <build dir>}" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
failed=0

run() {
  local name=$1
  shift
  mkdir -p "$work/$name"
  if (cd "$work/$name" && "$@") > "$work/$name.log" 2>&1; then
    echo "ok   $name"
  else
    echo "FAIL $name"
    sed 's/^/     /' "$work/$name.log"
    failed=$((failed + 1))
  fi
}

# Loads the string table of tests/DynResDLL and compares each string with the .rc file.
dynres() {
  "$build/OUT/testDynRes" "$build/tests/DynResDLL/libtestCRes.so" > out.txt
  cat out.txt
  grep -qx 'TestStringLoader: 1.0' out.txt &&
    grep -qx 'StingLoader TestResource dynamic Sharable Object' out.txt &&
    grep -qx 'Chapter One: The lost souls.' out.txt
}

run testRandGen "$build/OUT/testRandGen"
run testRegMgr "$build/OUT/testRegMgr"
run testDynRes dynres
run testServerQuery "$build/OUT/testServerQuery"
run testClientMsgRules "$build/OUT/testClientMsgRules"
run testLightCycleTrail "$build/OUT/testLightCycleTrail"
run testResourceName "$build/OUT/testResourceName"

if [ "$failed" -gt 0 ]; then
  echo "run-tests: $failed test(s) failed"
  exit 1
fi
echo "run-tests: all tests passed"
