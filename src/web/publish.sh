#!/bin/bash
# О73.3: the emulator for karabas.uk: publish.sh <karabas-go-promo, a branch of it>. Nothing is sent anywhere: the program goes to
# static/malvina/<id>/ of the site (id: of its contents, so a browser never mixes two versions), the pieces of the disk and the
# instruments stay in build/web/site/files and go to the server's store by the command printed at the end, before the site.
set -e
P=${1:?the folder of karabas-go-promo}
W=$(cd "$(dirname "$0")" && pwd); S=$W/../../build/web/site
test -f "$P/hugo.toml"
make -s -C "$W"
F=(emu.js ui.js gm.js card.js worklet.js malvina.js malvina.wasm synth.js synth.wasm disk.json LICENSES.txt)
ID=$(cd "$S" && sha256sum "${F[@]}" | sha256sum | cut -c1-12)
mkdir -p "$P/static/malvina" "$P/assets/malvina"
find "$P/static/malvina" -mindepth 1 -maxdepth 1 -type d -regex '.*/[0-9a-f]+' -exec rm -r {} +
mkdir "$P/static/malvina/$ID"
(cd "$S" && cp "${F[@]}" "$P/static/malvina/$ID/")
cp "$S/emu.css" "$P/assets/malvina/emu.css"
printf '# written by src/web/publish.sh of karabas-go-core-malvina\nid: "%s"\nshow: "%s"\n' "$ID" "$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["show"])' "$S/disk.json")" > "$P/data/malvina.yaml"
echo "the site: $ID, $(du -sh "$P/static/malvina/$ID" | cut -f1); the store: $(ls "$S/files" | wc -l) files, $(du -sh "$S/files" | cut -f1)"
echo "the store first: rsync -rtv --ignore-existing --chmod=D755,F644 build/web/site/files/ SERVER:/var/www/malvina-store/files/"
