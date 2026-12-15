' О10.3: окна и элементы над поддельной машиной (msb_fake.c; события — ui.ev)
win  = WINDOW("Счётчик", 320, 236, RESIZE)
lbl  = LABEL(win, 16, 16, 288, 20, "Нажато: 0")
who  = FIELD(win, 16, 44, 200, 24, "", "твоё имя")
loud = CHECK(win, 224, 46, 80, 20, "громко")
hist = LIST(win, 16, 76, 288, 92, WIDE + TALL)
ok   = BUTTON(win, 144, 188, 76, 28, "Нажми", DEFAULT + BOTTOM + RIGHT)
quit = BUTTON(win, 228, 188, 76, 28, "Выход", CANCEL + BOTTOM + RIGHT)
PRINT "флаги:"; RIGHT; BOTTOM; WIDE + TALL; RESIZE; " события:"; PRESSED; CLOSED; MENU; TIMEOUT
PRINT RIGHT$("абвгд", 2)
n = 0
DO
  WAIT EVENT e
  SELECT CASE e.source
    CASE ok
      n = n + 1
      lbl.text = "Нажато: " & n
      ADDROW hist, IIF(who.text = "", "кто-то", who.text) & " нажал(а) " & n
    CASE hist
      IF e.kind = ENTERED THEN PRINT "строка "; e.value; ": "; hist.rows(e.value)
    CASE loud
      PRINT "громко: "; loud.value
    CASE win
      IF e.kind = RESIZED THEN PRINT "размер "; e.x; "x"; e.y
  END SELECT
LOOP UNTIL e.kind = CLOSED OR e.source = quit
PRINT "вышли: "; IIF(e.kind = CLOSED, "закрыли", "Выход"); ", строк "; hist.count; ", "; lbl.text
r = hist.rows
PRINT "rows от "; LBOUND(r); " до "; UBOUND(r); ": "; JOIN$(r, ", ")
hist.rows = SPLIT("а|б|в", "|")
hist.value = 1
PRINT hist.text; " "; hist.value; " "; hist.enabled; " "; loud.visible
hist.enabled = FALSE
PRINT hist.enabled

' вкладки, таблица, меню, число, ползунок, выпадающий список
w2 = WINDOW("Расходы", 560, 380)
MENU w2, "Файл", "Открыть…|Ctrl+O", "Сохранить как…|Ctrl+Shift+S", "-", "Выход|Ctrl+Q"
MENU w2, "Справка", "О программе|F1"
pages = TABS(w2, 12, 10, 536, 360, "Список|Итоги", WIDE + TALL)
PAGE pages, 1
cat = DROP(w2, 232, 48, 120, 24, "Еда|Дорога|Дом")
sum = NUMBER(w2, 360, 48, 90, 24, 5, 0, 999)
tab = TABLE(w2, 24, 84, 512, 236, WIDE + TALL)
COLUMN tab, "Дата", 90
COLUMN tab, "Что"
COLUMN tab, "Сумма", 90, RIGHT
PAGE pages, 2
sl = SLIDER(w2, 24, 48, 200, 20, 6, 2, 12)
pr = PROGRESS(w2, 24, 80, 200, 14, 360, BOTTOM)
PAGE pages
r1 = RADIO(w2, 24, 330, 80, 20, "один")
r2 = RADIO(w2, 110, 330, 80, 20, "два")
PRINT "min "; sum.min; " max "; sum.max; " "; cat.text; " "; cat.count; " "; sl.value
ADDROW tab, "16.12.2026", "хлеб", 214
ADDROW tab, "17.12.2026", "такси", 620.5
pr.value = 90
DO
  WAIT EVENT e, 50
  SELECT CASE e.kind
    CASE MENU
      PRINT "меню: "; e.value
      IF e.value = "Сохранить как…" THEN f$ = SAVEFILE$("расходы.csv", "Таблица|csv"): PRINT "файл: «"; f$; "»"
      IF e.value = "Открыть…" THEN f$ = OPENFILE$(): PRINT "файл: «"; f$; "»"
      IF e.value = "О программе" THEN MSGBOX "Расходы", "Пример"
    CASE CHANGED
      PRINT "изменено: "; e.value; " "; IIF(e.source = cat, cat.text, "")
    CASE TIMEOUT
      PRINT "время"
    CASE CLOSED
      a = ASK("Расходы", "Сохранить изменения?", "Сохранить", "Не сохранять", "Отмена")
      PRINT "ответ "; a
      IF a = 2 THEN EXIT DO
  END SELECT
LOOP
PRINT tab.count; " строк: "; REPLACE$(tab.rows(1), CHR$(9), ";")

' старая ручка (её место уже занято новыми элементами), не тот вид, нет свойства
CLOSE WINDOW w2
FOR i = 1 TO 12: x = LABEL(win, 0, 0, 10, 10, "н" & i): NEXT
TRY
  PRINT cat.text
CATCH m
  PRINT "ошибка "; ERR; ": "; m
END TRY
TRY
  PRINT lbl.count
CATCH m
  PRINT "ошибка "; ERR; ": "; m
END TRY
TRY
  lbl.colour = 3
CATCH m
  PRINT "ошибка "; ERR; ": "; m
END TRY
TRY
  CLOSE WINDOW w2
CATCH m
  PRINT "ошибка "; ERR; ": "; m
END TRY
TRY
  x = LABEL(lbl, 1, 2, 3, 4)
CATCH m
  PRINT "ошибка "; ERR; ": "; m
END TRY
' ошибка без TRY: окно ошибки поверх окон, программа кончается
DIM a(2)
PRINT a(5)
PRINT "не сюда"
