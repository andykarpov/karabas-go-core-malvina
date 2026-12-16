' О11.5: оконная программа Бейсика молчит — Терминала нет
win = WINDOW("Окно Бейсика", 200, 100)
lbl = LABEL(win, 10, 10, 180, 20, "без Терминала")
DO
  WAIT EVENT e
LOOP UNTIL e.kind = CLOSED
