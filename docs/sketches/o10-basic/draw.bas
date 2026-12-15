#!/disk/System/Bin/basic
' О10.4 эскиз 6: мышь и клавиши в CANVAS. Рисовать мышью; цвет — щелчок по образцу или клавиши 1–5,
' толщина — + и -, C — чисто, Ctrl+S — сохранить картинку (PNG).
' Мышь в CANVAS: PRESSED (кнопка нажата), DRAGGED (ведут с нажатой), RELEASED; e.x, e.y — внутри CANVAS,
' e.value — кнопка (1 левая, 2 правая). Клавиши — KEY, пока CANVAS в фокусе (щелчок по нему даёт фокус):
' e.key$ — буква или имя клавиши ("LEFT", "ENTER", "F1" …), e.value — Shift 1 + Ctrl 2 + Alt 4.

win  = WINDOW("Рисунок", 600, 420, RESIZE)
MENU win, "Файл", "Сохранить как…|Ctrl+S", "-", "Выход|Ctrl+Q"
pic  = CANVAS(win, 12, 12, 576, 360, WIDE + TALL)
pal  = CANVAS(win, 12, 384, 150, 24, BOTTOM)
info = LABEL(win, 176, 386, 412, 20, "", BOTTOM + WIDE)

DIM colours(4)
colours(0) = RGB(30, 30, 30):  colours(1) = RGB(210, 60, 50): colours(2) = RGB(40, 150, 90)
colours(3) = RGB(60, 90, 200): colours(4) = RGB(240, 180, 40)
nm = SPLIT("чёрный|красный|зелёный|синий|жёлтый", "|")
ink = 0: size = 2
CLS pic, RGB(255, 255, 255)
Palette
FOCUS pic

DO
  WAIT EVENT e
  SELECT CASE e.kind
    CASE PRESSED
      IF e.source = pic THEN x0 = e.x: y0 = e.y: Dot e.x, e.y
      IF e.source = pal THEN ink = MIN(e.x \ 30, 4): Palette
    CASE DRAGGED
      IF e.source = pic THEN Stroke x0, y0, e.x, e.y: x0 = e.x: y0 = e.y
    CASE KEY
      SELECT CASE e.key$
        CASE "1" TO "5": ink = VAL(e.key$) - 1: Palette
        CASE "+": size = MIN(size + 1, 12): Palette
        CASE "-": size = MAX(size - 1, 1): Palette
        CASE "c", "C": CLS pic, RGB(255, 255, 255)
      END SELECT
    CASE MENU
      IF e.value = "Выход" THEN EXIT DO
      f$ = SAVEFILE$("рисунок.png", "Картинка|png")
      IF f$ <> "" THEN SAVEIMAGE pic, f$
  END SELECT
LOOP UNTIL e.kind = CLOSED

SUB Dot(x, y)
  CIRCLE pic, x, y, size \ 2, colours(ink), FILL
END SUB

SUB Stroke(x1, y1, x2, y2)                            ' толстая линия: кружки вдоль неё
  n = MAX(ABS(x2 - x1), ABS(y2 - y1), 1)
  IF size = 1 THEN LINE pic, x1, y1, x2, y2, colours(ink): EXIT SUB
  FOR k = 1 TO n
    Dot x1 + (x2 - x1) * k / n, y1 + (y2 - y1) * k / n
  NEXT
END SUB

SUB Palette                                           ' образцы цвета; выбранный — в рамке
  CLS pal, RGB(244, 245, 247)
  FOR i = 0 TO 4
    BOX pal, i * 30 + 3, 3, 24, 18, colours(i), FILL
    IF i = ink THEN BOX pal, i * 30 + 1, 1, 28, 22, RGB(60, 66, 74)
  NEXT
  info.text = "Цвет: " & nm(ink) & ", толщина " & size & ".  1–5 — цвет, + − толщина, C — чисто"
END SUB
