' О10.4 o10ui: SAVEIMAGE (PNG) и IMAGE на машине: холст 40 x 30 сохранён, загружен в другой со сдвигом;
' холст на вкладке «Б» нарисован один раз: показан, вкладка «А», снова «Б» — он на месте
w = WINDOW("Сохранить", 160, 100)
t = TABS(w, 0, 44, 160, 56, "А|Б")
PAGE t, 2
d = CANVAS(w, 10, 74, 40, 16)
PAGE t, 0
CLS d, RGB(0, 160, 0)
t.value = 1
a = CANVAS(w, 0, 0, 40, 30)
b = CANVAS(w, 50, 0, 60, 40)
CLS a, RGB(255, 0, 0)
BOX a, 10, 5, 20, 10, RGB(0, 0, 255), FILL
PSET a, 39, 29, RGB(0, 255, 0)
SAVEIMAGE a, "/ram/s.png"
CLS b, RGB(0, 0, 0)
IMAGE b, 5, 5, "/ram/s.png"
TRY
  IMAGE b, 0, 0, "/ram/нет.png"
CATCH e
  PRINT "нет: "; e
END TRY
DO: WAIT EVENT e: LOOP UNTIL e.kind = CLOSED
