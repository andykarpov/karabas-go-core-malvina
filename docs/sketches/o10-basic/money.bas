#!/disk/System/Bin/basic
' O10.3 sketch 5: a table, tabs, the window's menu, a question and the file dialogs. Expenses.

win  = WINDOW("Expenses", 560, 380, RESIZE)
MENU win, "File", "Open…|Ctrl+O", "Save as…|Ctrl+S", "-", "Quit|Ctrl+Q"
MENU win, "Help", "About"
pages = TABS(win, 12, 10, 536, 360, "List|Totals", WIDE + TALL)

PAGE pages, 1                                          ' the next elements: on tab 1
what = FIELD(win, 24, 48, 200, 24, "", "what you bought")
cat  = DROP(win, 232, 48, 120, 24, "Food|Travel|Home|Other")
sum  = NUMBER(win, 360, 48, 90, 24, 0, 0, 999999)
add  = BUTTON(win, 458, 46, 78, 28, "Add", DEFAULT + RIGHT)
tab  = TABLE(win, 24, 84, 512, 236, WIDE + TALL)
COLUMN tab, "Date", 90
COLUMN tab, "What", 0                                 ' 0: what is left
COLUMN tab, "Category", 110
COLUMN tab, "Amount", 90, RIGHT
total = LABEL(win, 24, 332, 512, 20, "Total: 0", BOTTOM + WIDE)

PAGE pages, 2
chart = CANVAS(win, 24, 48, 512, 300, WIDE + TALL)
PAGE pages, 0

by = MAP(): all = 0                                  ' by category and in all
dirty = FALSE
IF ARGC > 0 THEN Load ARGV$(1)                        ' the file it was started with

DO
  WAIT EVENT e
  SELECT CASE e.kind
    CASE PRESSED, ENTERED
      IF e.source = add OR e.source = what THEN AddItem
    CASE CHANGED
      IF e.source = pages AND pages.value = 1 THEN Pie
    CASE MENU
      SELECT CASE e.value
        CASE "Open…": f$ = OPENFILE$("/disk/Documents", "Table|csv"): IF f$ <> "" THEN Load f$
        CASE "Save as…": f$ = SAVEFILE$("expenses.csv"): IF f$ <> "" THEN Save f$
        CASE "Quit": IF Leave THEN EXIT DO
        CASE "About": MSGBOX "Expenses", "An example for Malvina's BASIC."
      END SELECT
    CASE CLOSED
      IF Leave THEN EXIT DO
  END SELECT
LOOP

SUB AddItem
  IF what.text = "" OR sum.value = 0 THEN FOCUS what: EXIT SUB
  ADDROW tab, DATE$, what.text, cat.text, sum.value
  by(cat.text) = by(cat.text) + sum.value: all = all + sum.value
  total.text = "Total: " & all
  what.text = "": sum.value = 0: FOCUS what
  dirty = TRUE
END SUB

FUNCTION Leave
  IF NOT dirty THEN RETURN TRUE
  SELECT CASE ASK("Expenses", "Save the changes?", "Save", "Don't save", "Cancel")
    CASE 1: f$ = SAVEFILE$("expenses.csv"): IF f$ = "" THEN RETURN FALSE
            Save f$: RETURN TRUE
    CASE 2: RETURN TRUE
    CASE ELSE: RETURN FALSE                           ' Cancel, Esc, the close button
  END SELECT
END FUNCTION

SUB Pie                                               ' the categories' shares: bars with labels
  CLS chart, RGB(247, 247, 247)
  i = 0
  FOR EACH k IN KEYS(by)
    h = 240 * by(k) / MAX(all, 1)
    BOX chart, 40 + i * 110, 270 - h, 70, h, HSV(i * 80, 55, 85), FILL
    TEXT chart, 40 + i * 110, 278, k & ": " & by(k)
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
  total.text = "Total: " & all
  dirty = FALSE
END SUB
