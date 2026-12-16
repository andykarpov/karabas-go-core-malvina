#!/disk/System/Bin/basic
' O10.3 sketch 4: drawing and animation. A pattern of circles, a slider, a number, a drop-down list, a timer.
' WAIT EVENT e, 40: wait for an event at most 40 ms; no event: e.kind = TIMEOUT, the next step is drawn.

win  = WINDOW("Patterns", 520, 360, RESIZE)
pic  = CANVAS(win, 12, 12, 336, 336, TALL)
      LABEL(win, 362, 14, 146, 20, "Petals")
pet  = SLIDER(win, 362, 36, 146, 20, 6, 2, 12)        ' the value, the least, the greatest
      LABEL(win, 362, 70, 146, 20, "Step, degrees")
stp  = NUMBER(win, 362, 92, 80, 24, 3, 1, 30)
      LABEL(win, 362, 126, 146, 20, "Colour")
col  = DROP(win, 362, 148, 146, 24, "Blue|Green|Red|Rainbow")
grid = CHECK(win, 362, 184, 146, 20, "grid")
bar  = PROGRESS(win, 362, 290, 146, 14, 360, BOTTOM)
go   = BUTTON(win, 362, 316, 70, 28, "Start", DEFAULT + BOTTOM)
clr  = BUTTON(win, 438, 316, 70, 28, "Clear", BOTTOM)

a = 0: running = FALSE
Wipe

DO
  WAIT EVENT e, IIF(running, 40, 0)                   ' 0: wait with no limit
  SELECT CASE e.source
    CASE go
      running = NOT running
      go.text = IIF(running, "Stop", "Start")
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

SUB Advance                                              ' one step of the pattern: a circle on a petal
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
  IF a >= 360 THEN running = FALSE: go.text = "Start"
END SUB
