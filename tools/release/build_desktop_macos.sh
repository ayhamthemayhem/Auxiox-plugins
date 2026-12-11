#!/bin/sh
# Release build of the desktop plugins for macOS: configure and build desktop/ (universal), render the
# MPC reference audio, run every desktop test (the cores, the editor self-test, the null test of each
# VST3 against the MPC references), sign, and zip each plugin's VST3, AU and standalone app.
#
#   tools/release/build_desktop_macos.sh <out folder> [Name ...]   (default: every plugin of the suite)
#
# Writes <out>/Auxiox-<Name>-<version>-macos.zip.
#
# Signing: without the variables below the bundles keep their ad-hoc signature (enough on the Mac that
# builds them; a downloaded copy is quarantined by macOS, see INSTALL.txt). With them, each bundle is
# signed with a Developer ID and notarised, so downloads open without warnings:
#   MACOS_SIGN_IDENTITY   "Developer ID Application: <name> (<team id>)", in the keychain
#   APPLE_ID, APPLE_TEAM_ID, APPLE_APP_PASSWORD   (an app-specific password) for notarytool
# The CI workflow imports the certificate from secrets first (.github/workflows/release.yml).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
SUITE=$(cd "$HERE/../.." && pwd)
DESKTOP="$SUITE/desktop"
PY=${PYTHON:-python3}
[ $# -ge 1 ] || { echo "usage: $0 <out folder> [Name ...]"; exit 2; }
mkdir -p "$1"
OUT=$(cd "$1" && pwd)
shift
NAMES=${*:-$("$PY" "$HERE/suite.py" plugins)}
REPO_URL=${AUXIOX_SOURCE_URL:-https://github.com/${GITHUB_REPOSITORY:-ayhamthemayhem/auxiox-plugins}}

cd "$DESKTOP"
cmake --preset mac
TARGETS="auxiox_core_check auxiox_render_desktop auxiox_skin_snapshot"
for P in $NAMES; do TARGETS="$TARGETS Auxiox${P}_All"; done
cmake --build --preset mac-release --target $TARGETS

"$SUITE/tools/reference/render_all.sh" $NAMES > /dev/null
FILTER="core_check"
for P in $NAMES; do FILTER="$FILTER|_$P\$"; done
ctest --preset mac -R "$FILTER" --output-on-failure

STAGE="$OUT/.macos-staging"
for P in $NAMES; do
  V=$("$PY" "$HERE/suite.py" version "$P")
  ART="$DESKTOP/build/mac/Auxiox${P}_artefacts/Release"
  DIR="$STAGE/Auxiox-$P-$V-macos"
  rm -rf "${STAGE:?}"
  mkdir -p "$DIR/LICENSES"
  for B in "VST3/Auxiox $P.vst3" "AU/Auxiox $P.component" "Standalone/Auxiox $P.app"; do
    ditto "$ART/$B" "$DIR/$(basename "$B")"
  done
  if [ -n "$MACOS_SIGN_IDENTITY" ]; then
    for B in "$DIR"/*.vst3 "$DIR"/*.component "$DIR"/*.app; do
      codesign --force --deep --options runtime --timestamp --sign "$MACOS_SIGN_IDENTITY" "$B"
    done
    GATE="These builds are signed with a Developer ID and notarised by Apple."
  else
    GATE="These builds are not notarised by Apple. If macOS blocks them after a download, remove the download
quarantine once, in Terminal:
  xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/\"Auxiox $P.vst3\"
  xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/\"Auxiox $P.component\""
  fi
  for B in "$DIR"/*.vst3 "$DIR"/*.component "$DIR"/*.app; do codesign --verify --deep --strict "$B"; done
  SUMMARY=$("$PY" -c "import json,sys; print(json.load(open(sys.argv[1]))['description'])" "$SUITE/$P/plugin.json")
  "$PY" - "$HERE/INSTALL-macOS.txt" "$DIR/INSTALL.txt" "$P" "$V" "$SUMMARY" "$GATE" "$REPO_URL" <<'EOF'
import sys
src, dst, name, version, summary, gate, source = sys.argv[1:]
text = open(src).read()
for k, v in (("@NAME@", name), ("@VERSION@", version), ("@SUMMARY@", summary), ("@GATEKEEPER@", gate), ("@SOURCE@", source)):
    text = text.replace(k, v)
open(dst, "w").write(text)
EOF
  cp "$SUITE/LICENSE" "$DIR/LICENSES/MIT.txt"
  cp "$SUITE/LICENSES/AGPL-3.0.txt" "$DIR/LICENSES/AGPL-3.0.txt"
  cp "$SUITE/AuxioxModules/ui/fonts/OFL.txt" "$DIR/LICENSES/OFL-TitilliumWeb.txt"
  ZIP="$OUT/Auxiox-$P-$V-macos.zip"
  rm -f "$ZIP"
  ( cd "$STAGE" && ditto -c -k --norsrc --noextattr --noqtn --keepParent "Auxiox-$P-$V-macos" "$ZIP" )
  if [ -n "$MACOS_SIGN_IDENTITY" ] && [ -n "$APPLE_ID" ]; then
    xcrun notarytool submit "$ZIP" --apple-id "$APPLE_ID" --team-id "$APPLE_TEAM_ID" --password "$APPLE_APP_PASSWORD" --wait
    for B in "$DIR"/*.vst3 "$DIR"/*.component "$DIR"/*.app; do xcrun stapler staple "$B"; done
    rm -f "$ZIP"
    ( cd "$STAGE" && ditto -c -k --norsrc --noextattr --noqtn --keepParent "Auxiox-$P-$V-macos" "$ZIP" )
  fi
  echo "macOS: $ZIP"
done
rm -rf "${STAGE:?}"
