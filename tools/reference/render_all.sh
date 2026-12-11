#!/bin/sh
# Renders the reference audio of all four plugins (every built-in program) into reference/<Plugin>/.
# Run from anywhere; needs a C++17 compiler. The WAVs are git-ignored; manifest.json is committed.
# See docs/sound-reference.md.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)            # this repository (the SDK's plugins/ folder)
SDK=$(cd "$REPO/.." && pwd)                # the MPC Plugin SDK checkout
CXX=${CXX:-c++}
[ -f "$SDK/framework/mpc_plugin.h" ] || { echo "SDK framework not found at $SDK/framework (clone this repo as the SDK's plugins/ folder)"; exit 1; }
for P in ${*:-Adept Athanor Azoth Calcinator}; do
  mkdir -p "$REPO/$P/build" "$REPO/reference/$P"
  "$CXX" -std=c++17 -O2 -I"$SDK/framework" \
    -DAUX_PLUGIN_SRC="\"../../$P/src/$P.cpp\"" -DAUX_PLUGIN_CLASS="$P" \
    "$HERE/render_reference.cpp" -o "$REPO/$P/build/render_reference"
  "$REPO/$P/build/render_reference" "$REPO/reference/$P"
done
