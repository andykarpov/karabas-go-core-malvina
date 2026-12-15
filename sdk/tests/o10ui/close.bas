' О10.3 o10ui: окно закрыто посреди цикла — его щелчок в очереди пропадает, старая ручка — ошибка
OPEN "/ram/close.txt" FOR OUTPUT AS #1
a = WINDOW("Первое", 400, 200)
cl = BUTTON(a, 16, 16, 160, 28, "Закрыть второе")
b = WINDOW("Второе", 200, 100)
bb = BUTTON(b, 16, 16, 168, 28, "Кнопка второго")
n = 0
DO
  WAIT EVENT e
  IF e.source = bb THEN n = n + 1: PRINT #1, "второе: нажато "; n
  IF e.source = cl THEN
    SLEEP 1                       ' тем временем тест жмёт кнопку второго: её событие ждёт в очереди
    CLOSE WINDOW b
    PRINT #1, "второе закрыто"
    TRY
      bb.text = "снова"
    CATCH m
      PRINT #1, "старая ручка: "; m
    END TRY
  END IF
LOOP UNTIL e.kind = CLOSED
PRINT #1, "конец "; n
CLOSE #1
