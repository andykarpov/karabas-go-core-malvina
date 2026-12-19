#!/usr/bin/env python3
"""О21.8 o21nardy: the rules of long backgammon written a second time, from the words in docs/PLAN.md and the slow way
(every order of every step, one board of 24 places), against ndcore.c.

  ndhost --rules | ndrules.py

A line: "<w / b> <white 24..0> <black 24..0> <a> <b> | <ends>": the position, the dice, every different end of the turn as
ndcore.c gives it (the mover's 24..0, sorted; by all the sequences of nd_step until nd_ready)."""
import sys


def play(mine, his, dice, head):
    """all the maximal turns' ends. A place: the mover's number; his are given by the mover's numbers too, his way order apart"""
    best, out, seen = [0], {}, set()

    def legal(m, d, f, hd):
        t = f - d
        if m[f] == 0 or (f == 24 and hd == 0):
            return False
        if t < 1:
            if sum(m[7:]):
                return False
            return t == 0 or sum(m[f + 1:]) == 0
        if his[t]:
            return False
        n = m[:]
        n[f] -= 1
        n[t] += 1
        way = [12 - k if k < 12 else 36 - k for k in range(24)]      # his way: from his head (my 12) down to 1, then 24 .. 13
        for s in range(19):                                          # six places one after another on it
            if all(n[q] for q in way[s:s + 6]) and not (hisoff or any(his[q] for q in way[s + 6:])):
                return False
        return True

    def go(m, left, hd, used):
        key = (tuple(m), tuple(left), hd)
        if key in seen:
            return
        seen.add(key)
        moved = False
        for d in sorted(set(left)):
            for f in range(1, 25):
                if legal(m, d, f, hd):
                    n = m[:]
                    n[f] -= 1
                    n[max(0, f - d)] += 1
                    l = left[:]
                    l.remove(d)
                    moved = True
                    go(n, l, hd - (f == 24), used + [d])
        if not moved:
            out.setdefault(len(used), {}).setdefault(tuple(m), set()).add(tuple(used))

    hisoff = his[0]
    a, b = dice
    go(mine[:], [a] * 4 if a == b else [a, b], head, [])
    k = max(out)
    ends = out[k]
    if k == 1 and a != b:
        big = {m: u for m, u in ends.items() if (max(a, b),) in u}
        ends = big or ends
    return sorted(ends)


def main():
    n = bad = passes = one = 0
    for line in sys.stdin:
        pos, ends = line.rstrip('\n').split('|')
        s, w, bl, a, b = pos.split()
        w, bl = ([int(x, 16) for x in t][::-1] for t in (w, bl))
        me, o = (w, bl) if s == 'w' else (bl, w)
        his = [o[0]] + [0] * 24
        for q in range(1, 25):                  # his point q is my (q + 11) % 24 + 1
            his[(q + 11) % 24 + 1] = o[q]
        a, b = int(a), int(b)
        want = play(me, his, (a, b), 2 if me[24] == 15 and a == b and a in (3, 4, 6) else 1)
        got = sorted(tuple(int(x, 16) for x in t)[::-1] for t in ends.split())
        n += 1
        passes += want == [tuple(me)]
        one += len(want) == 1
        if want != got:
            bad += 1
            if bad < 5:
                print('ndrules: %s: %d ends, not %d' % (pos, len(got), len(want)))
    print('ndrules: %d positions and throws, %d without a move, %d with one end only: %d wrong' % (n, passes, one, bad))
    return bad != 0 or n < 100


if __name__ == '__main__':
    sys.exit(main())
