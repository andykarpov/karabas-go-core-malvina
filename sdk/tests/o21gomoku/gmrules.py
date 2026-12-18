#!/usr/bin/env python3
"""О21.7 o21gomoku: the rules of gomoku and renju written anew from their definitions (sets of points), against gmcore.c.

  gmhost --rules | gmrules.py

A line a position: 225 characters of the board (. x black o white), 225 of what gmcore.c says of every point: '.' a stone,
else chr(64 + why black may not in renju (0 may, 1 two threes, 2 two fours, 3 six) + 4 * black's five exactly +
8 * white's five or more + 16 * white's five exactly)."""
import sys

N = 15
DIRS = ((1, 0), (0, 1), (1, 1), (1, -1))
IN = {(x, y) for x in range(N) for y in range(N)}


def row(stones, q, d):                  # the unbroken row through q, as a set
    out = {q}
    for s in (1, -1):
        p = (q[0] + s * d[0], q[1] + s * d[1])
        while p in stones:
            out.add(p)
            p = (p[0] + s * d[0], p[1] + s * d[1])
    return out


def around(q, d):                       # the line's points a five through q could use
    return [p for p in ((q[0] + k * d[0], q[1] + k * d[1]) for k in range(-5, 6)) if p in IN]


def ban(black, white, q):
    free = IN - black - white
    if any(len(row(black, q, d)) == 5 for d in DIRS):
        return 0
    if any(len(row(black, q, d)) > 5 for d in DIRS):
        return 3
    b = black | {q}
    fours, threes = set(), 0
    for d in DIRS:
        here = set()
        for p in around(q, d):
            if p in free and p != q:
                r = row(b, p, d)
                if len(r) == 5 and q in r:
                    here.add(frozenset(r - {p}))    # the four stones that wait for their fifth
        fours |= here
        if here:
            continue
        for p in around(q, d):          # a stone more: four in a row, a five at both its ends
            if p not in free or p == q:
                continue
            r = sorted(row(b, p, d))
            if len(r) != 4 or q not in r:
                continue
            bb = b | {p}
            step = (r[1][0] - r[0][0], r[1][1] - r[0][1])
            ends = ((r[0][0] - step[0], r[0][1] - step[1]), (r[3][0] + step[0], r[3][1] + step[1]))
            if all(e in free and e not in bb and len(row(bb, e, d)) == 5 for e in ends) and \
                    not any(len(row(b, p, x)) == 5 for x in DIRS) and not ban(b, white, p):
                threes += 1
                break
    return 2 if len(fours) > 1 else 1 if threes > 1 else 0


def main():
    bad, n, seen = 0, 0, [0] * 4
    for line in sys.stdin:
        board, said = line.split()
        pts = [(i % N, i // N) for i in range(N * N)]
        black = {p for p, c in zip(pts, board) if c == 'x'}
        white = {p for p, c in zip(pts, board) if c == 'o'}
        for p, c, s in zip(pts, board, said):
            if c != '.':
                continue
            why = ban(black, white, p)
            lw = [len(row(white, p, d)) for d in DIRS]
            v = why + 4 * any(len(row(black, p, d)) == 5 for d in DIRS) + 8 * (max(lw) >= 5) + 16 * (5 in lw)
            seen[why] += 1
            if chr(64 + v) != s:
                bad += 1
                if bad < 4:
                    print('gmrules: at', p, 'said', ord(s) - 64, 'is', v, board)
        n += 1
    print('gmrules: %d positions, %d points free, %d two threes, %d two fours, %d six: %d wrong' % (n, *seen, bad))
    return bad > 0 or n < 100 or min(seen) < 20


if __name__ == '__main__':
    sys.exit(main())
