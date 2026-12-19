#!/usr/bin/env python3
"""О21.3 sketch for approval: what of «Дурак» the sheet o21-games.png did not show (in its look):
    o21-durak2.png  J: «Рекорды» — the score against the computer by level and with each net opponent;
                    K: the end of a net game: the opponent offers a rematch (one button joins it);
                    L: the end of a net game whose opponent's cards do not follow from its moves: «нечестно», not counted;
                    M: переводной: the place to drop a card to transfer it; N: a broken game (the opponent's wrong move)
    python3 docs/sketches/o21_durak2.py  ->  docs/sketches/o21-durak2.png"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o21_games as O       # noqa: E402
from o21_games import G, OD, FR, TK, DK, R, B, TXT, ACC, ACC_L, PAGE, LINE, WHITE, DIM, MENUS, ctext  # noqa: E402

HIT = (206, 46, 40)
GREEN = O.GREEN
CW_, CH_ = O.CW_, O.CH_


def end_panel(b, cx, cy, cw, head, line, line2=None, col2=GREEN, b1='Реванш', b2='Мои партии', headcol=TXT):
    bx, by, bw, bh = cx + cw // 2 - 160, cy + 220, 320, 130
    FR.shadow(b, (bx, by, bw, bh))
    TK.rect(b, bx, by, bw, bh, WHITE)
    TK.frame(b, bx, by, bw, bh, LINE, cut=False)
    ctext(b, B, 18, bx + bw // 2, by + 36, head, headcol)
    ctext(b, R, 13, bx + bw // 2, by + 60, line, DIM)
    if line2:
        ctext(b, B, 12, bx + bw // 2, by + 78, line2, col2)
    TK.button(b, bx + 20, by + bh - 42, 130, b1, 'normal', False, default=True)
    TK.button(b, bx + bw - 150, by + bh - 42, 130, b2, 'normal', False)


def net_end(status, head, line, line2=None, col2=GREEN, b1='Реванш', note=None, headcol=TXT, mine=(8, 11)):
    b = O.desk_for('Дурак', ['files', 'term', 'durak'])
    cx, cy, cw, ch = O.durak_win(b, status, 'Дурак — Маша')
    O.who_bar(b, cx, cy, cw, 'Андрей', 'Маша', 'Партия окончена', net=('ok', 'karabas.uk'), turn_me=False)
    O.felt_text(b, cx + 14, cy + 60, note or 'Маша вышла: карт нет, колода пуста.')
    for k, r_ in enumerate(mine):
        G.card(b, cx + 290 + 40 * k, cy + 372, r_, ['♣', '♥'][k % 2])
    O.felt_text(b, cx + 14, cy + ch - 30, 'Андрей · %d карты' % len(mine))
    end_panel(b, cx, cy, cw, head, line, line2, col2, b1, headcol=headcol)
    OD.topbar(b, 'Дурак', MENUS)
    return b


def cell_j():
    b = O.desk_for('Дурак', ['files', 'term', 'durak'])
    cx, cy, cw, ch = O.durak_win(b, 'Подкидной, 36 карт · против: компьютер (обычный)')
    ax, ay, aw, ah = 190, 120, 420, 330
    FR.shadow(b, (ax, ay, aw, ah))
    FR.window(b, DK.STB, ax, ay, aw, ah, 'Рекорды', True, buttons=('close',))
    TK.rect(b, ax + 1, ay + 25, aw - 2, ah - 26, PAGE)
    X, Y = ax + 20, ay + 50
    FR.text(b, B, 13, X, Y, 'Против компьютера', TXT)
    rows = (('Лёгкий', 12, 3), ('Обычный', 7, 6), ('Сильный', 2, 5))
    for k, (lv, w_, l_) in enumerate(rows):
        yy = Y + 24 + 22 * k
        FR.text(b, R, 13, X + 10, yy, lv, TXT)
        FR.text(b, R, 13, X + 140, yy, 'побед %d · поражений %d' % (w_, l_), TXT)
        FR.text(b, R, 13, X + 330, yy, '%d%%' % round(100 * w_ / (w_ + l_)), DIM)
    Y2 = Y + 110
    FR.text(b, B, 13, X, Y2, 'По сети', TXT)
    opp = (('Маша', 3, 4), ('Петя', 5, 1), ('Олег', 0, 2))
    for k, (n, w_, l_) in enumerate(opp):
        yy = Y2 + 24 + 22 * k
        FR.text(b, R, 13, X + 10, yy, n, TXT)
        FR.text(b, R, 13, X + 140, yy, '%d : %d' % (w_, l_), TXT)
    FR.text(b, R, 12, X, Y2 + 104, 'Партии, где карты соперника не сошлись с ходами, не считаются.', DIM)
    TK.button(b, ax + 20, ay + ah - 40, 120, 'Сбросить…', 'normal', False)
    TK.button(b, ax + aw - 110, ay + ah - 40, 96, 'Закрыть', 'normal', False, default=True)
    OD.topbar(b, 'Дурак', MENUS)
    return b


def cell_k():
    return net_end('Подкидной, 36 карт · партия P2D-7KE · Маша · карты соперника проверены: честно',
                   'Вы — дурак!', 'Счёт с этим соперником: 3 : 4 · 14 ходов', 'Маша предлагает реванш', GREEN,
                   'Принять реванш')


def cell_l():
    return net_end('Подкидной, 36 карт · партия P2D-7KE · Маша · карты соперника проверены: НЕЧЕСТНО',
                   'Нечестная партия', 'Карты Маши не сходятся с её ходами', 'Партия не засчитана', HIT, 'Реванш',
                   'Маша вышла: карт нет, колода пуста.', HIT)


def cell_m():
    b = O.desk_for('Дурак', ['files', 'term', 'durak'])
    cx, cy, cw, ch = O.durak_win(b, 'Переводной, 36 карт · против: компьютер (обычный) · Козырь ♦ · в колоде 18')
    for k in range(4):
        G.card(b, cx + 230 + 30 * k, cy + 12, 0, '♠', up=False)
    O.felt_text(b, cx + 230, cy + 140, 'Компьютер · 4 карты')
    G.card(b, cx + 52, cy + 200, 0, '♠', up=False)
    O.felt_text(b, cx + 22, cy + 330, 'в колоде 18')
    G.card(b, cx + 200, cy + 180, 8, '♣')          # 9♣ to beat
    sx, sy = cx + 320 + 18, cy + 180              # the place to transfer
    for i in range(0, CW_, 8):
        TK.rect(b, sx + i, sy, 4, 1, (214, 236, 222)); TK.rect(b, sx + i, sy + CH_ - 1, 4, 1, (214, 236, 222))
    for j in range(0, CH_, 8):
        TK.rect(b, sx, sy + j, 1, 4, (214, 236, 222)); TK.rect(b, sx + CW_ - 1, sy + j, 1, 4, (214, 236, 222))
    ctext(b, R, 12, sx + CW_ // 2, sy + CH_ // 2 + 4, 'перевести', (214, 236, 222))
    TK.frame(b, cx + 200 + 18 - 3, cy + 197, CW_ + 6, CH_ + 6, (250, 210, 90), cut=False)
    O.felt_text(b, cx + 200, cy + 335, 'Бьётесь: девятка ♣ — побить или перевести (девятку — на «перевести»)', True, (250, 230, 170))
    hand = ((3, '♥', 1), (5, '♣', 1), (7, '♠', 0), (2, '♦', 1), (10, '♦', 1))
    hx = cx + cw // 2 - (len(hand) - 1) * 44 // 2 - CW_ // 2
    G.card(b, sx + 6, sy + 10, 8, '♥')             # 9♥ dragged over the place
    for k, (r_, s_, ok) in enumerate(hand):
        if k:
            G.card(b, hx + 44 * k, cy + 356 - (14 if ok else 0), r_, s_)
    G.cursor_at(b, sx + 40, sy + 50)
    O.felt_text(b, cx + 14, cy + ch - 30, 'Андрей · 5 карт')
    TK.button(b, cx + cw - 120, cy + ch - 24 - 46, 104, 'Беру', 'normal', True)
    OD.topbar(b, 'Дурак', MENUS)
    return b


def cell_n():
    b = O.desk_for('Дурак', ['files', 'term', 'durak'])
    cx, cy, cw, ch = O.durak_win(b, 'Соперник прислал неверный ход: партию не продолжить (Игра → Сдаться)', 'Дурак — Маша')
    O.who_bar(b, cx, cy, cw, 'Андрей', 'Маша', 'Партия сломана', net=('ok', 'karabas.uk'), turn_me=False)
    for k in range(5):
        G.card(b, cx + 230 + 30 * k, cy + 40, 0, '♠', up=False)
    G.card(b, cx + 200, cy + 180, 6, '♥')
    bx, by, bw = cx + 160, cy + 300, 360
    TK.rect(b, bx, by, bw, 28, (252, 236, 232))
    TK.frame(b, bx, by, bw, 28, HIT, cut=False)
    ctext(b, B, 13, bx + bw // 2, by + 19, 'Соперник прислал неверный ход', HIT)
    hand = ((3, '♥'), (5, '♣'), (7, '♠'), (2, '♦'), (10, '♦'), (11, '♣'))
    hx = cx + cw // 2 - (len(hand) - 1) * 44 // 2 - CW_ // 2
    for k, (r_, s_) in enumerate(hand):
        G.card(b, hx + 44 * k, cy + 356, r_, s_)
    O.felt_text(b, cx + 14, cy + ch - 30, 'Андрей · 6 карт')
    OD.topbar(b, 'Дурак', MENUS)
    return b


def main():
    OD.sheet('О21.3: «Дурак» — что не было на листе о21-games (800×600, 1:1)',
             [('J: «Рекорды…» (меню «Игра»): счёт против компьютера по уровням и с каждым соперником', cell_j()),
              ('K: конец сетевой партии: соперник предложил реванш — одна кнопка входит в него', cell_k()),
              ('L: карты соперника не сошлись с его ходами: «нечестно», партия не засчитана', cell_l()),
              ('M: переводной: куда бросить карту, чтобы перевести (щелчок бьёт)', cell_m()),
              ('N: соперник прислал неверный ход: ходить нельзя, только «Сдаться»', cell_n())],
             [
              'Рекорды хранятся в games.cfg (durak.ai — по уровням, durak.vs.<id> — с соперником, с его последним именем).',
              'Реванш: «Реванш» создаёт новую партию с тем же соперником и правилами; если соперник успел первым,',
              '    кнопка называется «Принять реванш» и сразу входит в его партию (без окна с кодом).',
              'Нечестная партия и сломанная партия в счёт не идут.'],
             'o21-durak2.png')


if __name__ == '__main__':
    main()
