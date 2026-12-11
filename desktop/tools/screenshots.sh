#!/bin/sh
# Screenshots of every page of every plugin's desktop editor, drawn offscreen by auxiox_skin_snapshot
# from the same skin files and view code the plugins use (meters and windows live: the core runs over
# a drum loop first). Writes desktop/screenshots/<Name>/NN-<page>.png (1280 x 696), NN-<page>@2x.png
# (2560 x 1392, for high-density screens and the website) and overview.png (every page at half size).
#
# usage: tools/screenshots.sh [Name ...]        (from desktop/, after cmake --build --preset mac-release)
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
DESKTOP=$(cd "$HERE/.." && pwd)
SNAP="$DESKTOP/build/mac/tools/auxiox_skin_snapshot_artefacts/Release/auxiox_skin_snapshot"
[ -x "$SNAP" ] || { echo "build first: cmake --build --preset mac-release --target auxiox_skin_snapshot"; exit 1; }
PY=${PYTHON:-python3}
for P in ${*:-Adept Athanor Azoth Calcinator}; do
  OUT="$DESKTOP/screenshots/$P"
  mkdir -p "$OUT"
  rm -f "${OUT:?}"/*.png
  "$SNAP" "$P" "$OUT" > /dev/null
  "$SNAP" "$P" "$OUT" --scale 2 > /dev/null
  "$PY" - "$OUT" <<'EOF'
import glob, os, sys
from PIL import Image
out = sys.argv[1]
pages = sorted(p for p in glob.glob(os.path.join(out, "[0-9][0-9]-*.png")) if "@" not in p)
cols, w, h, gap = 2, 640, 348, 16
rows = (len(pages) + cols - 1) // cols
sheet = Image.new("RGB", (cols * w + (cols + 1) * gap, rows * h + (rows + 1) * gap), (10, 8, 12))
for i, p in enumerate(pages):
    img = Image.open(p).convert("RGB").resize((w, h), Image.LANCZOS)
    sheet.paste(img, (gap + (i % cols) * (w + gap), gap + (i // cols) * (h + gap)))
sheet.save(os.path.join(out, "overview.png"), optimize=True)
EOF
  echo "$P: $(ls "$OUT" | grep -c '^[0-9][0-9]-.*[^x]\.png$') pages → $OUT"
done
