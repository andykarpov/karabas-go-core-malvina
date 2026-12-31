#!/usr/bin/env python3
"""О73: the disks for the page: pieces of 64 KB, gzip, named by the SHA-256 of what is served.

mkdisk.py <out dir> <show, e.g. 0.35> <loader.rom> <disk.img> <sd2.img> <dir of mkgm.py> [boot.txt]
  files/<sha256>   the ROM and the pieces (gzip); a piece of zeros has no file
  disk.json        {show, id, piece, rom, disk: {sectors, p: [sha or 0]}, sd2: {...}, boot: [pieces of the disk the start reads],
                    gm: [the synth's instruments: n -> sha or 0]}
boot.txt: the pieces' numbers in the order of the reads (test/node.mjs writes it).
"""
import gzip, hashlib, json, os, sys

PIECE = 65536
out, show, rom, disk, sd2, gm = sys.argv[1:7]
os.makedirs(out + "/files", exist_ok=True)
total = 0


def put(b):
    global total
    z = gzip.compress(b, 9, mtime=0)
    n = hashlib.sha256(z).hexdigest()
    p = f"{out}/files/{n}"
    if not os.path.exists(p):
        with open(p, "wb") as f:
            f.write(z)
    total += len(z)
    return n


def cut(path):
    d = open(path, "rb").read()
    assert len(d) % 512 == 0, path
    return {"sectors": len(d) // 512, "p": [put(d[i:i + PIECE]) if any(d[i:i + PIECE]) else 0 for i in range(0, len(d), PIECE)]}


m = {"show": show, "id": hashlib.sha256(open(disk, "rb").read()).hexdigest()[:16], "piece": PIECE,
     "rom": put(open(rom, "rb").read()), "disk": cut(disk), "sd2": cut(sd2),
     "boot": [int(x) for x in open(sys.argv[7]).read().split()] if len(sys.argv) > 7 else []}
base = total
m["gm"] = [put(open(f"{gm}/{n}.sf3", "rb").read()) if os.path.exists(f"{gm}/{n}.sf3") else 0 for n in range(177)]
with open(out + "/disk.json", "w") as f:
    json.dump(m, f, separators=(",", ":"))
print(f"{sum(1 for x in m['disk']['p'] if x)} pieces of the disk, {base / 1e6:.1f} MB; {sum(1 for x in m['gm'] if x)} instruments, {(total - base) / 1e6:.1f} MB; the start: {len(m['boot'])}")
