import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import o8_boot as B
FR = B.FR
W = 800
GREY = (150, 164, 196)
def base():
    b = B.boot('portrait', False)
    B.bar(b, *B.BAR, 0.8)
    t = 'Звук…'
    FR.text(b, FR.REG, 14, W // 2 - FR.width(FR.REG, 14, t) // 2, B.STEP_Y, t, B.STEP_COL)
    return b
def a():
    b = base(); t = 'Версия 0.22'
    FR.text(b, FR.REG, 13, W // 2 - FR.width(FR.REG, 13, t) // 2, 578, t, (120, 134, 168)); return b
def b_():
    b = base(); t = 'Malvina OS 0.22'
    FR.text(b, FR.REG, 13, W - 16 - FR.width(FR.REG, 13, t), 584, t, (120, 134, 168)); return b
def c():
    b = base()
    x = W // 2 + (FR.width(FR.REG, 56, 'Malvina ') + FR.width(FR.REG, 56, 'OS')) // 2 + 10
    FR.text(b, FR.REG, 20, x, 330, '0.22', GREY); return b
B.O.sheet('О55: версия Malvina OS на экране загрузки', [('A: внизу по центру', a()), ('B: в правом нижнем углу', b_()), ('C: рядом с названием', c())],
  ['Версию рисует сама система (её номер — в ядре), поэтому она верна и для системы, обновлённой через «Каталог».', 'Появляется вместе с шагом «Звук…» (80 % полосы) и остаётся до рабочего стола. ПЗУ и битовые потоки не меняются.'], 'o55-version.png')
