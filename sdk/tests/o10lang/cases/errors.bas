' О10.1 o10lang: ошибки (docs/BASIC.md 4, 9): TRY / CATCH / FINALLY, ERR, ERL, ERROR
SUB Try1(what)
  TRY
    SELECT CASE what
      CASE 1: x = 1 + "a"
      CASE 2: x = 5 \ 0
      CASE 3: DIM a(2): x = a(3)
      CASE 4: y = 5: x = y(1)
      CASE 5: ERROR 77, "своя ошибка"
      CASE 6: ERROR 12
      CASE 7: x = SQR(-1)
      CASE 8: x = "a" < 1
      CASE 9: x = Deep(1)
      CASE 10: x = MID$("abc", 0)
      CASE 11: x = "a" * 2
      CASE 12: DIM m = MAP(): x = m.поле + 1
      CASE 13: x = LEN(TRUE)
      CASE 14: x = TRUE + 1
      CASE 15: FOR i = 1 TO 3 STEP 0: NEXT
      CASE 16: x = 5 MOD 0
      CASE 17: DIM b(2): b(3) = 1
      CASE 18: x = _
             1 + _
             "a"
    END SELECT
    PRINT what; ": без ошибки"
  CATCH e
    PRINT what; ": "; e; " (код "; ERR; ", строка "; ERL; ")"
  END TRY
END SUB
FOR w = 1 TO 18: Try1 w: NEXT

FUNCTION Deep(n)
  RETURN Deep(n + 1) + 1
END FUNCTION

' FINALLY, вложенные TRY, выходы из TRY
FUNCTION Safe(a, b)
  TRY
    RETURN a \ b
  CATCH
    RETURN -1
  FINALLY
    PRINT "finally("; a; ","; b; ") ";
  END TRY
END FUNCTION
PRINT Safe(7, 2); Safe(1, 0)
FOR i = 1 TO 5
  TRY
    IF i = 2 THEN CONTINUE FOR
    IF i = 4 THEN EXIT FOR
    PRINT "i"; i; " ";
  CATCH
    PRINT "нет";
  END TRY
NEXT
PRINT "после: "; i
TRY
  TRY
    ERROR 5, "внутри"
  CATCH e
    PRINT "внутренний: "; e
    ERROR 6, "снова"
  END TRY
CATCH e
  PRINT "внешний: "; e; " "; ERR
END TRY
TRY
  PRINT "без catch"
FINALLY
  PRINT "finally без ошибки"
END TRY
TRY
  TRY
    ERROR 9, "сквозь finally"
  FINALLY
    PRINT "finally при ошибке"
  END TRY
CATCH e
  PRINT "поймано: "; e
END TRY
DO
  TRY
    EXIT DO
  CATCH
  END TRY
  PRINT "не здесь"
LOOP
PRINT "ERR="; ERR; " ERL="; ERL
' выходы и ошибки из тела CATCH (оно тоже в замыкании)
TRY
  TRY
    ERROR 5, "первая"
  CATCH e
    PRINT "catch: "; e
    ERROR 6, "из catch"
  FINALLY
    PRINT "finally после ошибки в catch"
  END TRY
CATCH e
  PRINT "наружу: "; e; " "; ERR
END TRY
FOR i = 1 TO 4
  TRY
    ERROR i
  CATCH
    IF i = 1 THEN CONTINUE FOR
    IF i = 3 THEN EXIT FOR
    PRINT "catch"; i
  FINALLY
    PRINT "fin"; i
  END TRY
  PRINT "тело"; i
NEXT
PRINT "i="; i
FUNCTION R(x)
  TRY
    ERROR 1
  CATCH
    RETURN x * 2
  END TRY
  RETURN 0
END FUNCTION
PRINT R(21)
' ошибка без TRY: текст, строка, код выхода 1
PRINT "до"
z = UndefinedArr(3)
PRINT "после"
