#!/bin/sh
# Builds and tests the whole suite: for each plugin the SDK build (native + arm32 + arm64),
# the SDK's host simulator, and the plugin's acceptance test; then the shared modules' tests.
# Run from anywhere inside the SDK checkout. Exit code 0 = everything passed.
# Skins are not regenerated here (see docs/getting-started.md, "Regenerate the screens").
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/.." && pwd)
SDK=$(cd "$REPO/.." && pwd)
PY=${PYTHON:-python3}
CXX=${CXX:-c++}
cd "$SDK"
fail=0
for P in ${*:-Adept Athanor Azoth Calcinator}; do
  echo "=== $P: build"
  "$PY" tools/build.py "plugins/$P" || { fail=1; continue; }
  echo "=== $P: host simulator"
  lib=$(ls plugins/$P/build/native/*.dylib plugins/$P/build/native/*.so plugins/$P/build/native/*.dll 2>/dev/null | head -1)
  .sdk-tools/host_sim "$lib" test --wav "plugins/$P/build/test.wav" || fail=1
  echo "=== $P: acceptance test"
  if "$CXX" -std=c++17 -O2 -Iframework -Iplugins/$P/src "plugins/$P/tests/acceptance_test.cpp" -o "plugins/$P/build/acceptance_test"; then
    "plugins/$P/build/acceptance_test" > "plugins/$P/build/acceptance_test.log" 2>&1 || fail=1
    grep FAIL "plugins/$P/build/acceptance_test.log" || true; tail -1 "plugins/$P/build/acceptance_test.log"
  else fail=1; fi
done
mkdir -p plugins/AuxioxModules/build
for T in plugins/AuxioxModules/tests/*_test.cpp; do
  name=$(basename "$T" .cpp)
  echo "=== AuxioxModules: $name"
  if "$CXX" -std=c++17 -O2 -Iframework "$T" -o "plugins/AuxioxModules/build/$name"; then
    "plugins/AuxioxModules/build/$name" > "plugins/AuxioxModules/build/$name.log" 2>&1 || fail=1
    grep FAIL "plugins/AuxioxModules/build/$name.log" || true; tail -1 "plugins/AuxioxModules/build/$name.log"
  else fail=1; fi
done
[ $fail -eq 0 ] && echo "ALL PASSED" || { echo "SOMETHING FAILED (see above)"; exit 1; }
