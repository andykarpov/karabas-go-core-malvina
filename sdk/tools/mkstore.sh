#!/bin/bash
# О24: the signed catalogue of programs for the server: build/store/ (catalog.txt, files/). The key is outside the
# repository; its public half must be the one in Catalog.mvx (apps/catalog/key.h).
#   mkstore.sh <key.pem> [<catalog.txt published before> [<the packages to publish, e.g. devices,settings> [<an older catalog.txt>]]]
#   with the third the other packages stay as published (tools/mkcatalog.py --only); a package "outside" (valley: built in
#   ../zx-valley) is taken anew only when named there; the fourth (О34): an older catalogue, its versions kept as "old" for the
#   systems the latest does not run on (once: then the one published before carries them)
set -e
KEY=${1:?the private key}
SDK=$(cd "$(dirname "$0")/.." && pwd)
ROOT=$(cd "$SDK/.." && pwd)
case $(realpath "$KEY") in "$ROOT"/build/*) ;; "$ROOT"/*) echo "mkstore: the key is inside the repository"; exit 1;; esac
python3 "$SDK/tools/mkcatalog.py" --pub "$KEY" | cmp -s - "$SDK/apps/catalog/key.h" || { echo "mkstore: not the key of sdk/apps/catalog/key.h"; exit 1; }
make -s -C "$SDK" o6img-parts "$ROOT/build/sdk/o4/plasma.mvx" "$ROOT/build/sdk/o4/videotex.mvx" "$ROOT/build/sdk/o4/bbs.mvx" "$ROOT/build/sdk/o4/news.mvx" "$ROOT/build/sdk/o4/mesh.mvx" "$ROOT/build/sdk/o4/telega.mvx" "$ROOT/build/sdk/o4/tnfs.mvx" "$ROOT/build/sdk/o4/share.mvx" "$ROOT/build/sdk/o4/mail.mvx" "$ROOT/build/sdk/o4/demo_shick.mvx" "$ROOT/build/sdk/o4/demo_lora.mvx"      # О46, О49, О57, О58: not in the demo image
make -s -C "$ROOT/megademo" > /dev/null      # Shick Megademo itself
make -s -C "$ROOT/lora" > /dev/null          # The Lora itself
make -s -C "$SDK/ext/malvina-workshop" SDK="$SDK" build/Workshop.mvx
python3 "$SDK/tools/mkcatalog.py" "$SDK/packages" "$ROOT/build/store" --root "$ROOT" --key "$KEY" ${2:+--prev "$2"} ${3:+--only "$3"} ${4:+--hist "$4"} --os-changes "$SDK/os/changes.txt"
