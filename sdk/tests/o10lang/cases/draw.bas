' О10.4 o10lang: рисование, мышь и клавиши в CANVAS, звук (docs/BASIC.md 8) над поддельной машиной (msb_fake.c)
w = WINDOW("Рисунок", 200, 100, RESIZE)
c = CANVAS(w, 0, 0, 24, 12)
big = CANVAS(w, 30, 0, 100, 60, WIDE + TALL)
b = BUTTON(w, 140, 70, 50, 20, "ОК")
BOX c, 0, 0, 24, 12, RGB(0, 0, 255)
CIRCLE c, 6, 6, 4, RGB(255, 0, 0)
CIRCLE c, 17, 6, 3, RGB(0, 128, 0), FILL
LINE c, 1, 10, 22, 1
PSET c, 12, 6, HSV(60, 100, 100)
TEXT c, 2, 2, "Hi", RGB(1, 2, 3), 16
TEXT c, 2, 2, "По умолчанию"
PRINT HEX$(RGB(300, -5, 128)); " "; HEX$(HSV(120, 100, 50)); " "; HEX$(HSV(-60, 100, 100)); " "; HEX$(HSV(0, 0, 100)); " "; HEX$(HSV(150, 100, 100))
SLEEP 0.01
' маленький холст очищен и снова: прямоугольники с отрицательной стороной, круг радиуса 0, точки за краем
CLS c, RGB(0, 0, 0)
BOX c, 10, 8, -6, -4, RGB(255, 255, 255), FILL
CIRCLE c, 20, 3, 0, RGB(255, 0, 0)
PSET c, -1, 0, RGB(0, 255, 0): PSET c, 24, 0, RGB(0, 255, 0): PSET c, 23, 11, RGB(0, 255, 0)
LINE c, -5, -5, 30, 30, RGB(0, 0, 255)
CLS big, RGB(200, 200, 200)
CIRCLE big, 50, 30, 20, RGB(0, 0, 0)
CIRCLE big, 20, 20, 6
WAIT EVENT e
PRINT e.kind = PRESSED; e.source = c; e.x; e.y; e.value
WAIT EVENT e
PRINT e.kind = DRAGGED; e.x; e.y
WAIT EVENT e
PRINT e.kind = RELEASED; e.value
WAIT EVENT e
PRINT e.kind = KEY; " "; e.key$; " "; e.value; " "; e.source = c
FOCUS big
WAIT EVENT e
PRINT e.kind = KEY; " "; e.key$; " "; e.value; " "; e.source = big
SAVEIMAGE c, "draw.ppm"
OPEN "draw.ppm" FOR INPUT AS #1: LINE INPUT #1, l$: LINE INPUT #1, m$: CLOSE #1: PRINT l$; " "; m$
SUB Bad(what)
  TRY
    SELECT CASE what
      CASE 1: PSET c, 1, 1, &H1000000
      CASE 2: PSET c, 1, 1, -1
      CASE 3: TEXT c, 1, 1, "а", 0, 9
      CASE 4: TEXT c, 1, 1, "а", 0, 25
      CASE 5: PSET b, 1, 1
      CASE 6: IMAGE c, 0, 0, "нет.png"
      CASE 7: BEEP 10, 100
      CASE 8: BEEP 440, -1
      CASE 9: PLAY "нет.mod"
      CASE 10: CIRCLE c, 1, 1, -1
      CASE 11: SAVEIMAGE c, "/нет/a.ppm"
      CASE 12: PSET w, 1, 1
      CASE 13: BOX c, 1, 1, 2, 2, 0, 5
      CASE 14: PLAY "draw.ppm"
    END SELECT
    PRINT what; ": без ошибки"
  CATCH e
    PRINT what; ": "; e; " (код "; ERR; ")"
  END TRY
END SUB
FOR i = 1 TO 14: Bad i: NEXT
BEEP 440, 100
OPEN "draw.mod" FOR OUTPUT AS #1: CLOSE #1
PLAY "draw.mod"
PLAY "draw.mod"
PLAY STOP
KILL "draw.mod"
CLS c
BOX c, 0, 0, 3, 3, FILL
BOX c, 3, 0, 3, 3, RGB(255, 0, 0), FILL
BOX c, 6, 0, 4, 4
CIRCLE c, 14, 4, 2, FILL
SLEEP 0.01
KILL "draw.ppm"
CLS
PRINT "конец"
