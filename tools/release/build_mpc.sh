#!/bin/sh
# Release build of the MPC plugins: build (native + 32-bit ARM + 64-bit ARM), test (the SDK's host
# simulator, each plugin's acceptance test, the shared modules' tests: tools/check_all.sh), then zip
# each with the SDK's packager (the plugin folder, INSTALL.txt and the plugin's README).
#
#   tools/release/build_mpc.sh <out folder> [Name ...]     (default: every plugin of the suite)
#
# Writes <out>/Auxiox-<Name>-<version>-mpc.zip. Runs from anywhere inside an SDK checkout whose
# plugins/ folder is this repository.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
SUITE=$(cd "$HERE/../.." && pwd)
SDK=$(cd "$SUITE/.." && pwd)
PY=${PYTHON:-python3}
[ $# -ge 1 ] || { echo "usage: $0 <out folder> [Name ...]"; exit 2; }
mkdir -p "$1"
OUT=$(cd "$1" && pwd)
shift
NAMES=${*:-$("$PY" "$HERE/suite.py" plugins)}

"$SUITE/tools/check_all.sh" $NAMES

STAGE="$OUT/.mpc-staging"
rm -rf "${STAGE:?}"
mkdir -p "$STAGE"
cd "$SDK"
for P in $NAMES; do
  V=$("$PY" "$HERE/suite.py" version "$P")
  "$PY" tools/package.py "plugins/$P" --out "$STAGE" > /dev/null
  ZIP=$(ls "$STAGE"/*-"$V"-mpc.zip)
  mv "$ZIP" "$OUT/Auxiox-$P-$V-mpc.zip"
  echo "MPC: $OUT/Auxiox-$P-$V-mpc.zip"
done
rmdir "$STAGE"
