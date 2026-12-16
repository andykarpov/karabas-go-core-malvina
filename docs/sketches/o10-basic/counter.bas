#!/disk/System/Bin/basic
' O10 sketch 3: a window and ui elements. A counter with a field, a check box, a list and a canvas.
' An element is a value-handle (not a pointer); its properties go after a dot (.text, .value, .rows, .enabled).
' Events: the WAIT EVENT loop (variant "A" of the plan); Lua gets the same window layer in O11.

win = WINDOW("Counter", 320, 236, RESIZE)
lbl  = LABEL(win, 16, 16, 288, 20, "Pressed: 0")
who  = FIELD(win, 16, 44, 200, 24, "", "your name")
loud = CHECK(win, 224, 46, 80, 20, "loud")
hist = LIST(win, 16, 76, 288, 92, WIDE + TALL)
pic  = CANVAS(win, 16, 176, 120, 44, BOTTOM)          ' its own place (MV_UI_OWN): the program draws it
ok   = BUTTON(win, 144, 188, 76, 28, "Press", DEFAULT + BOTTOM + RIGHT)
quit = BUTTON(win, 228, 188, 76, 28, "Quit", CANCEL + BOTTOM + RIGHT)

n = 0
Bars

DO
  WAIT EVENT e                    ' e.kind, e.source, e.value; the window closed: e.kind = CLOSED
  SELECT CASE e.source
    CASE ok
      n = n + 1
      lbl.text = "Pressed: " & n
      ADDROW hist, IIF(who.text = "", "someone", who.text) & " pressed " & n
      IF loud.value THEN BEEP 880, 50
      Bars
    CASE hist
      IF e.kind = ENTERED THEN MSGBOX "Row", hist.rows(e.value)
  END SELECT
LOOP UNTIL e.kind = CLOSED OR e.source = quit

SUB Bars                          ' the picture in its own place: n bars
  CLS pic, RGB(240, 242, 246)
  FOR i = 0 TO MIN(n, 10) - 1
    BOX pic, 4 + i * 11, 40 - i * 3, 8, i * 3 + 2, RGB(70, 110, 200)
  NEXT
END SUB
