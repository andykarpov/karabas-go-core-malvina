#!/disk/System/Bin/basic
' О10.3 эскиз 4: рисование и анимация. Узор из кругов, ползунок, число, выпадающий список, таймер.
' WAIT EVENT e, 40 — ждать событие не дольше 40 мс: нет события — e.kind = TIMEOUT, рисуем следующий шаг.

win  = WINDOW("Узоры", 520, 360, RESIZE)
pic  = CANVAS(win, 12, 12, 336, 336, TALL)
      LABEL(win, 362, 14, 146, 20, "Лепестков")
pet  = SLIDER(win, 362, 36, 146, 20, 6, 2, 12)        ' значение, наименьшее, наибольшее
      LABEL(win, 362, 70, 146, 20, "Шаг, градусы")
stp  = NUMBER(win, 362, 92, 80, 24, 3, 1, 30)
      LABEL(win, 362, 126, 146, 20, "Цвет")
col  = DROP(win, 362, 148, 146, 24, "Синий|Зелёный|Красный|Радуга")
grid = CHECK(win, 362, 184, 146, 20, "сетка")
bar  = PROGRESS(win, 362, 290, 146, 14, 360, BOTTOM)
go   = BUTTON(win, 362, 316, 70, 28, "Пуск", DEFAULT + BOTTOM)
clr  = BUTTON(win, 438, 316, 70, 28, "Чисто", BOTTOM)

a = 0: running = FALSE
Wipe

DO
  WAIT EVENT e, IIF(running, 40, 0)                   ' 0 — ждать без предела
  SELECT CASE e.source
    CASE go
      running = NOT running
      go.text = IIF(running, "Стоп", "Пуск")
    CASE clr, grid
      Wipe
  END SELECT
  IF e.kind = TIMEOUT AND running THEN Advance
LOOP UNTIL e.kind = CLOSED

SUB Wipe
  CLS pic, RGB(255, 255, 255)
  IF grid.value THEN
    FOR i = 0 TO 336 STEP 24
      LINE pic, i, 0, i, 335, RGB(232, 236, 242)
      LINE pic, 0, i, 335, i, RGB(232, 236, 242)
    NEXT
  END IF
  a = 0: bar.value = 0
END SUB

SUB Advance                                              ' один шаг узора: круг на лепестке
  t = a * PI / 180
  r = 140 * ABS(SIN(pet.value * t / 2))
  x = 168 + r * COS(t): y = 168 + r * SIN(t)
  SELECT CASE col.value
    CASE 0: c = RGB(60, 90, 200)
    CASE 1: c = RGB(40, 150, 90)
    CASE 2: c = RGB(210, 60, 50)
    CASE ELSE: c = HSV(a, 70, 90)
  END SELECT
  CIRCLE pic, x, y, 6, c
  a = a + stp.value
  bar.value = a MOD 361
  IF a >= 360 THEN running = FALSE: go.text = "Пуск"
END SUB
