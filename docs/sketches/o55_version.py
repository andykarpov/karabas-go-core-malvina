import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import o8_boot as B
FR = B.FR
W = 800
def base(n):
    b = B.boot('portrait', False)
    B.bar(b, *B.BAR, 0.8)
    t = 'Звук…'
    FR.text(b, FR.REG, 14, W // 2 - FR.width(FR.REG, 14, t) // 2, B.STEP_Y, t, B.STEP_COL)
    if n:                                                    # the user, 2026-12-24: in the middle, between the motto and the bar
        FR.text(b, FR.REG, 14, W // 2 - FR.width(FR.REG, 14, n) // 2, 424, n, B.STEP_COL)
    return b
B.O.sheet('О55: версия Malvina OS на экране загрузки', [('По центру между девизом и полосой', base('Версия 0.22')), ('Как сейчас', base(''))],
  ['Версию рисует сама система (её номер — в ядре), поэтому она верна и для системы, обновлённой через «Каталог».', 'Появляется вместе с шагом «Звук…» (80 % полосы) и остаётся до рабочего стола. ПЗУ и битовые потоки не меняются.'], 'o55-version.png')
