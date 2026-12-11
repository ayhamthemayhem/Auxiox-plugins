#!/bin/sh
# Null-tests a built desktop plugin against the MPC reference renders (docs/sound-reference.md):
# renders the reference input through the binary at each block size, then compares every program
# with tools/reference/null_test.py (pass = every section's residual below -90 dBFS).
#
# usage: null_test.sh <renderer> <plugin bundle> <Name> <out folder> [block sizes, default 128]
# Exit 77 (ctest: skipped) when the reference WAVs have not been rendered on this machine.
set -e
RENDER=$1; BUNDLE=$2; NAME=$3; OUT=$4; shift 4
HERE=$(cd "$(dirname "$0")" && pwd)
SUITE=$(cd "$HERE/../.." && pwd)
REF="$SUITE/reference/$NAME"
if [ ! -f "$REF/input.wav" ]; then
  echo "No reference renders in $REF: run plugins/tools/reference/render_all.sh $NAME first"
  exit 77
fi
PY=${PYTHON:-python3}
for B in ${*:-128}; do
  echo "=== $NAME, block $B"
  rm -rf "${OUT:?}/b${B:?}"
  mkdir -p "$OUT/b$B"
  "$RENDER" "$BUNDLE" "$REF/input.wav" "$OUT/b$B" --block "$B" --max-block 512 --expect-name "$NAME"
  "$PY" "$SUITE/tools/reference/null_test.py" "$REF" "$OUT/b$B"
done
