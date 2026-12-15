#!/disk/System/Bin/basic
' О10 эскиз 3: окно и элементы ui. Счётчик с полем, флажком, списком и рисунком.
' Элемент — значение-ручка (не указатель); его свойства — через точку (.text, .value, .rows, .enabled).
' События — цикл WAIT EVENT (вариант «А» плана); тот же слой окон получит Lua в О11.

win = WINDOW("Счётчик", 320, 236, RESIZE)
lbl  = LABEL(win, 16, 16, 288, 20, "Нажато: 0")
who  = FIELD(win, 16, 44, 200, 24, "", "твоё имя")
loud = CHECK(win, 224, 46, 80, 20, "громко")
hist = LIST(win, 16, 76, 288, 92, WIDE + TALL)
pic  = CANVAS(win, 16, 176, 120, 44, BOTTOM)          ' своё место (MV_UI_OWN): рисует программа
ok   = BUTTON(win, 144, 188, 76, 28, "Нажми", DEFAULT + BOTTOM + RIGHT)
quit = BUTTON(win, 228, 188, 76, 28, "Выход", CANCEL + BOTTOM + RIGHT)

n = 0
Bars

DO
  WAIT EVENT e                    ' e.kind, e.source, e.value; окно закрыли — e.kind = CLOSED
  SELECT CASE e.source
    CASE ok
      n = n + 1
      lbl.text = "Нажато: " & n
      ADDROW hist, IIF(who.text = "", "кто-то", who.text) & " нажал(а) " & n
      IF loud.value THEN BEEP 880, 50
      Bars
    CASE hist
      IF e.kind = ENTERED THEN MSGBOX "Строка", hist.rows(e.value)
  END SELECT
LOOP UNTIL e.kind = CLOSED OR e.source = quit

SUB Bars                          ' рисунок в своём месте: n столбиков
  CLS pic, RGB(240, 242, 246)
  FOR i = 0 TO MIN(n, 10) - 1
    BOX pic, 4 + i * 11, 40 - i * 3, 8, i * 3 + 2, RGB(70, 110, 200)
  NEXT
END SUB
