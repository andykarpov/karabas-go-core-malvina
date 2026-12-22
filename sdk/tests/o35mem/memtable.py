#!/usr/bin/env python3
"""О35: the table of o35mem's output (run.sh): KB per program, sorted by what it takes."""
import sys
K = lambda b: f'{int(b) / 1024:7.1f}'
rows, fill, base, end = [], [], None, None
for l in open(sys.argv[1], encoding='utf-8', errors='replace'):
    w = l.split()
    if not w:
        continue
    if w[0] == 'MEMBASE':
        base = list(map(int, w[1:]))
    elif w[0] == 'MEM' and len(w) == 15:
        rows.append([w[1]] + list(map(int, w[2:])))
    elif w[0] == 'FILL':
        fill.append([w[1]] + list(map(int, w[2:])))
    elif w[0] == 'MEMSTOPPED':
        stopped = int(w[1])
    elif w[0] == 'MEMEND':
        end = list(map(int, w[1:]))
print(f'SRAM {int(base[0]) // 1024} KB, free on the desktop {K(base[1]).strip()} KB (largest {K(base[2]).strip()}); '
      f'video {int(base[3]) // 1024} KB, free {K(base[4]).strip()} KB')
print('KB: file = the .mvx; image = code + data; bss; stacks (deepest used); owned = SRAM its tasks own (image + bss + stacks + heap);')
print('heap = owned - image - bss - stacks; system = the rest of the drop (libraries, records); kept = the drop after its end')
print(f'{"program":12} {"file":>7} {"image":>7} {"bss":>7} {"stacks":>7} {"(used)":>7} {"heap":>7} {"owned":>7} {"system":>7} '
      f'{"drop":>7} {"vram":>7} {"kept":>7} tasks')
tot = [0] * 4
for r in sorted(rows, key=lambda r: -r[10]):
    n, isz, bss, stk, flen, tasks, own, stacks, used, vram, ds, dv, kept, ok = r
    heap = own - isz - bss - stacks
    print(f'{n:12} {K(flen)} {K(isz)} {K(bss)} {K(stacks)} {K(used)} {K(heap)} {K(own)} {K(ds - own)} {K(ds)} {K(dv)} {K(kept)} '
          f'{tasks:5}{"" if ok else "  DID NOT START"}')
    tot[0] += isz; tot[1] += bss; tot[2] += stacks; tot[3] += max(heap, 0)
s = sum(tot)
print(f'all of them: image {K(tot[0]).strip()}, bss {K(tot[1]).strip()}, stacks {K(tot[2]).strip()}, heap {K(tot[3]).strip()} KB '
      f'(of their own SRAM: image {100 * tot[0] // s} %, bss {100 * tot[1] // s} %, stacks {100 * tot[2] // s} %, heap {100 * tot[3] // s} %)')
print('all started, none stopped:')
for f in fill:
    print(f'  {f[0]:12} {"runs" if f[1] else "NOT STARTED"}  SRAM free {K(f[2])} (largest {K(f[3])})  video free {K(f[4])}')
print(f'all stopped: SRAM free {K(stopped).strip()} KB; one more started and stopped (libraries nobody uses go): ', end='')
print(f'SRAM free {K(end[0]).strip()} KB, video free {K(end[1]).strip()} KB')
