#!/bin/bash
# О31: the signed description of a released system for the server, beside the catalogue: build/store/ (system.txt, files/).
# The releases before it in build/release/ that have the Catalogue of programs are its bases: from them only what differs is fetched.
#   mksysstore.sh <key.pem> <build, YYMMDDNN: build/release/malvina-<build> of mkrelease.sh>
# What is new in it, for people: sdk/os/news.txt (two lines in English, "ru " and the same in Russian).
set -e
KEY=${1:?the private key}; BUILD=${2:?the build}
SDK=$(cd "$(dirname "$0")/.." && pwd)
ROOT=$(cd "$SDK/.." && pwd)
export MTOOLS_SKIP_CHECK=1
case $(realpath "$KEY") in "$ROOT"/build/*) ;; "$ROOT"/*) echo "mksysstore: the key is inside the repository"; exit 1;; esac
python3 "$SDK/tools/mkcatalog.py" --pub "$KEY" | cmp -s - "$SDK/apps/catalog/key.h" || { echo "mksysstore: not the key of sdk/apps/catalog/key.h"; exit 1; }
BASE=()
for d in "$ROOT"/build/release/malvina-*/malvina/disk.img; do
	b=${d%/malvina/disk.img}; b=${b##*-}
	[ "$b" -lt "$BUILD" ] || continue
	mdir -b -i "$d" ::Programs/Catalog.mvx > /dev/null 2>&1 && BASE+=("$d")
done
python3 "$SDK/tools/mksystem.py" "$ROOT/build/release/malvina-$BUILD/malvina/disk.img" "$ROOT/build/store" --key "$KEY" --news "$SDK/os/news.txt" --base "${BASE[@]}"
SHOW=$(sed -n 's/^show //p' "$ROOT/build/store/system.txt" | head -1)        # О34: the Catalogue shows os/changes.txt as its releases
TOP=$(sed -n 's/^= \([^ ]*\) .*/\1/p' "$SDK/os/changes.txt" | head -1)
[ "$SHOW" = "$TOP" ] || { echo "mksysstore: sdk/os/changes.txt begins with $TOP, the system is $SHOW: add its release there (as in os/news.txt)"; exit 1; }
