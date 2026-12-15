#!/disk/System/Bin/basic
' О10 эскиз 1: консоль. Угадай число (терминал, без окон).
' Без номеров строк; ключевые слова в любом регистре; ' и REM — комментарий.

RANDOMIZE 7                    ' в тесте: те же числа каждый раз (эскиз: RANDOMIZE TIMER)
secret = INT(RND * 100) + 1
tries = 0

PRINT "Я загадала число от 1 до 100."
DO
  INPUT "Твоя догадка: ", guess
  tries = tries + 1
  SELECT CASE guess
    CASE IS < secret: PRINT "Больше."
    CASE IS > secret: PRINT "Меньше."
    CASE ELSE
      PRINT "Угадал за "; tries; " "; Plural(tries, "попытку", "попытки", "попыток"); "!"
      EXIT DO
  END SELECT
LOOP

' функции и подпрограммы: свои имена внутри — местные
FUNCTION Plural(n, one$, few$, many$)
  m = n MOD 100
  IF m >= 11 AND m <= 14 THEN RETURN many$
  SELECT CASE n MOD 10
    CASE 1: RETURN one$
    CASE 2 TO 4: RETURN few$
    CASE ELSE: RETURN many$
  END SELECT
END FUNCTION
