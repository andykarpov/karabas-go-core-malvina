#!/bin/sh
# О13: the Malvina book, docs/book/<lang>/NN-*.md -> build/book/malvina-<lang>.pdf (and .html beside it).
#   pandoc: the chapters -> one HTML (docs/book/book.html template, book.css, pictures embedded, table of contents)
#   Chrome headless: the HTML -> PDF (A4, page numbers from book.css @page; no LaTeX)
#   mkbook.sh [build, e.g. 26121601] [lang...]     (default: today's date, ru en)
set -e
SDK=$(cd "$(dirname "$0")/.." && pwd)
ROOT=$(cd "$SDK/.." && pwd)
BOOK=$ROOT/docs/book
OUT=$ROOT/build/book
BUILD=${1:-$(date +%y%m%d)}
[ $# -gt 0 ] && shift
LANGS=${*:-ru en}
command -v pandoc >/dev/null || { echo "mkbook: pandoc is not installed"; exit 1; }
CHROME=$(command -v google-chrome || command -v chromium || true)
[ -n "$CHROME" ] || { echo "mkbook: no Chrome / Chromium"; exit 1; }
mkdir -p "$OUT"
# the cover: the approved boot screen (О8) without its progress bar, its edges fading into the cover's colour
# (book.css --night #0a1b38)
python3 - "$SDK/tests/o8boot/ref/b2.png" "$OUT/cover.png" <<'EOF'
import sys
from PIL import Image
art = Image.open(sys.argv[1]).convert('RGB').crop((60, 40, 740, 430))
w, h = art.size
mask = Image.new('L', (w, h))
def ramp(t):                                      # 0 at the edge, 1 inside, smooth
    t = max(0.0, min(1.0, t))
    return t * t * (3 - 2 * t)
mask.putdata([int(255 * ramp(min(x, w - 1 - x) / (0.18 * w)) * ramp(min(y, h - 1 - y) / (0.2 * h)))
              for y in range(h) for x in range(w)])
Image.composite(art, Image.new('RGB', (w, h), (0x0a, 0x1b, 0x38)), mask).save(sys.argv[2])
EOF
# the diagrams: docs/book/img/<lang>/*.dot (graphviz) -> the .svg beside it, committed with it
for d in "$BOOK"/img/*/*.dot; do
  [ -e "$d" ] || continue
  s=${d%.dot}.svg
  [ "$s" -nt "$d" ] && continue
  command -v dot >/dev/null || { echo "mkbook: graphviz (dot) is not installed"; exit 1; }
  dot -Tsvg "$d" -o "$s"
done
for L in $LANGS; do
  cd "$BOOK/$L"                     # pictures are ../img/… from the chapters
  pandoc --from markdown --to html5 --standalone --embed-resources \
    --template "$BOOK/book.html" --css "$BOOK/book.css" \
    --metadata-file book.yaml -M build="$BUILD" -M cover="$OUT/cover.png" \
    --lua-filter "$BOOK/scale.lua" --toc --toc-depth 2 --resource-path ".:$BOOK:$OUT" \
    -o "$OUT/malvina-$L.html" [0-9][0-9]-*.md
  "$CHROME" --headless --disable-gpu --no-sandbox --no-pdf-header-footer \
    --user-data-dir="$OUT/chrome-profile" \
    --print-to-pdf="$OUT/malvina-$L.pdf" "file://$OUT/malvina-$L.html" 2>/dev/null
  echo "mkbook: $OUT/malvina-$L.pdf"
done
