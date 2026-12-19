#!/usr/bin/env python3
"""О21.9 o21tictac: the rules of noughts and crosses written another way, against tthost --rules:
"<kind> <moves,> <where one may go,> <state> <the winner> <what the next move takes away or ->" a line."""
import sys


def threes(has):
    """has: (x, y) -> truth, 3 x 3"""
    rows = [[(x, y) for x in range(3)] for y in range(3)] + [[(x, y) for y in range(3)] for x in range(3)]
    rows += [[(k, k) for k in range(3)], [(k, 2 - k) for k in range(3)]]
    return any(all(has(*p) for p in r) for r in rows)


def play(kind, moves):
    n = 9 if kind == 2 else 3
    xy = lambda t: (ord(t[0]) - 97, n - int(t[1]))      # noqa: E731
    name = lambda x, y: chr(97 + x) + str(n - y)        # noqa: E731
    marks = [[], []]
    for i, t in enumerate(moves):
        marks[i % 2].append(xy(t))
        if kind == 1:
            marks[i % 2] = marks[i % 2][-3:]
    side = len(moves) % 2
    taken = set(marks[0]) | set(marks[1])
    free = [(x, y) for y in range(n) for x in range(n) if (x, y) not in taken]
    fade = name(*marks[side][0]) if kind == 1 and len(marks[side]) == 3 else '-'
    if kind < 2:
        won = [s for s in (0, 1) if threes(lambda x, y: (x, y) in marks[s])]
        state = 1 if won else 2 if not free else 3 if kind == 1 and len(moves) >= 100 else 0
    else:
        own = {}
        for fy in range(3):
            for fx in range(3):
                for s in (0, 1):
                    if threes(lambda x, y: (fx * 3 + x, fy * 3 + y) in marks[s]):
                        own[fx, fy] = s
        dead = {(fx, fy) for fx in range(3) for fy in range(3) if (fx, fy) in own or not any((x // 3, y // 3) == (fx, fy) for x, y in free)}
        won = [s for s in (0, 1) if threes(lambda x, y: own.get((x, y)) == s)]
        free = [(x, y) for x, y in free if (x // 3, y // 3) not in dead]
        if moves:
            x, y = xy(moves[-1])
            if (x % 3, y % 3) not in dead:
                free = [p for p in free if (p[0] // 3, p[1] // 3) == (x % 3, y % 3)]
        state = 1 if won else 2 if len(dead) == 9 else 0
    return sorted(name(*p) for p in free), state, won[0] if won else -1, fade


def main():
    bad = n = 0
    ends = {}
    for line in sys.stdin:
        k, moves, may, state, win, fade = line.split()
        moves = [] if moves == '-' else moves.split(',')
        want = play(int(k), moves)
        n += 1
        if want[1]:                         # over: where one may go does not matter
            ends[k, want[1]] = ends.get((k, want[1]), 0) + 1
            want = (sorted(may.split(',')),) + want[1:3] + (fade,)
        if (sorted(may.split(',')) if may != '-' else [], int(state), int(win), fade) != (want[0] if want[0] != ['-'] else [], *want[1:]):
            bad += 1
            if bad < 5:
                print(line.strip(), 'not', want)
    print('ttrules: %d positions, %d wrong; ends %s' % (n, bad, ' '.join('%s:%d %d' % (*k, v) for k, v in sorted(ends.items()))))
    return 1 if bad or n < 1000 or len(ends) < 6 else 0


if __name__ == '__main__':
    sys.exit(main())
