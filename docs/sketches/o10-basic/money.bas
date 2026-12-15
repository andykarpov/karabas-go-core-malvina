#!/disk/System/Bin/basic
' О10.3 эскиз 5: таблица, вкладки, меню окна, вопрос и диалог файла. Учёт расходов.

win  = WINDOW("Расходы", 560, 380, RESIZE)
MENU win, "Файл", "Открыть…|Ctrl+O", "Сохранить как…|Ctrl+S", "-", "Выход|Ctrl+Q"
MENU win, "Справка", "О программе"
pages = TABS(win, 12, 10, 536, 360, "Список|Итоги", WIDE + TALL)

PAGE pages, 1                                          ' следующие элементы — на вкладке 1
what = FIELD(win, 24, 48, 200, 24, "", "что купили")
cat  = DROP(win, 232, 48, 120, 24, "Еда|Дорога|Дом|Другое")
sum  = NUMBER(win, 360, 48, 90, 24, 0, 0, 999999)
add  = BUTTON(win, 458, 46, 78, 28, "Добавить", DEFAULT + RIGHT)
tab  = TABLE(win, 24, 84, 512, 236, WIDE + TALL)
COLUMN tab, "Дата", 90
COLUMN tab, "Что", 0                                  ' 0 — сколько останется
COLUMN tab, "Категория", 110
COLUMN tab, "Сумма", 90, RIGHT
total = LABEL(win, 24, 332, 512, 20, "Итого: 0", BOTTOM + WIDE)

PAGE pages, 2
chart = CANVAS(win, 24, 48, 512, 300, WIDE + TALL)
PAGE pages, 0

by = MAP(): all = 0                                  ' по категориям и всего
dirty = FALSE
IF ARGC > 0 THEN Load ARGV$(1)                        ' файл, с которым запустили

DO
  WAIT EVENT e
  SELECT CASE e.kind
    CASE PRESSED, ENTERED
      IF e.source = add OR e.source = what THEN AddItem
    CASE CHANGED
      IF e.source = pages AND pages.value = 1 THEN Pie
    CASE MENU
      SELECT CASE e.value
        CASE "Открыть…": f$ = OPENFILE$("/disk/Documents", "Таблица|csv"): IF f$ <> "" THEN Load f$
        CASE "Сохранить как…": f$ = SAVEFILE$("расходы.csv"): IF f$ <> "" THEN Save f$
        CASE "Выход": IF Leave THEN EXIT DO
        CASE "О программе": MSGBOX "Расходы", "Пример к Бейсику Malvina."
      END SELECT
    CASE CLOSED
      IF Leave THEN EXIT DO
  END SELECT
LOOP

SUB AddItem
  IF what.text = "" OR sum.value = 0 THEN FOCUS what: EXIT SUB
  ADDROW tab, DATE$, what.text, cat.text, sum.value
  by(cat.text) = by(cat.text) + sum.value: all = all + sum.value
  total.text = "Итого: " & all
  what.text = "": sum.value = 0: FOCUS what
  dirty = TRUE
END SUB

FUNCTION Leave
  IF NOT dirty THEN RETURN TRUE
  SELECT CASE ASK("Расходы", "Сохранить изменения?", "Сохранить", "Не сохранять", "Отмена")
    CASE 1: f$ = SAVEFILE$("расходы.csv"): IF f$ = "" THEN RETURN FALSE
            Save f$: RETURN TRUE
    CASE 2: RETURN TRUE
    CASE ELSE: RETURN FALSE                           ' Отмена, Esc, крестик
  END SELECT
END FUNCTION

SUB Pie                                               ' доли категорий: столбики с подписями
  CLS chart, RGB(247, 247, 247)
  i = 0
  FOR EACH k IN KEYS(by)
    h = 240 * by(k) / MAX(all, 1)
    BOX chart, 40 + i * 110, 270 - h, 70, h, HSV(i * 80, 55, 85), FILL
    TEXT chart, 40 + i * 110, 292, k & ": " & by(k)
    i = i + 1
  NEXT
END SUB

SUB Save(f$)
  OPEN f$ FOR OUTPUT AS #1
  FOR r = 0 TO tab.count - 1
    PRINT #1, REPLACE$(tab.rows(r), CHR$(9), ";")
  NEXT
  CLOSE #1
  dirty = FALSE
END SUB

SUB Load(f$)
  CLEAR tab: by = MAP(): all = 0
  OPEN f$ FOR INPUT AS #1
  WHILE NOT EOF(1)
    LINE INPUT #1, s$
    c = SPLIT(s$, ";")
    ADDROW tab, c(0), c(1), c(2), VAL(c(3))
    by(c(2)) = by(c(2)) + VAL(c(3)): all = all + VAL(c(3))
  WEND
  CLOSE #1
  total.text = "Итого: " & all
  dirty = FALSE
END SUB
