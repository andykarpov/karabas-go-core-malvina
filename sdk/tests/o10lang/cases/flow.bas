' О10.1 o10lang: блоки, циклы, подпрограммы (docs/BASIC.md 4)
FOR i = 1 TO 3: PRINT i; : NEXT i: PRINT
FOR i = 10 TO 1 STEP -3: PRINT i; " "; : NEXT: PRINT "i="; i
FOR x = 0 TO 1 STEP 0.25: PRINT x; " "; : NEXT: PRINT
FOR i = 5 TO 1: PRINT "never": NEXT
n = 0
DO
  n = n + 1
  IF n MOD 2 = 0 THEN CONTINUE DO
  IF n > 7 THEN EXIT DO
  PRINT n; " ";
LOOP
PRINT "n="; n
DO WHILE n > 5: n = n - 1: LOOP: PRINT n
DO UNTIL n = 0: n = n - 1: LOOP: PRINT n
DO: n = n + 1: LOOP WHILE n < 3: PRINT n
DO: n = n + 1: LOOP UNTIL n >= 10: PRINT n
WHILE n > 7: n = n - 1: WEND: PRINT n
' вложенные выходы
FOR a = 1 TO 3
  FOR b = 1 TO 3
    IF b = 2 THEN CONTINUE FOR
    DO
      IF a = 2 THEN EXIT FOR
      EXIT DO
    LOOP
    PRINT a; b; " ";
  NEXT b
NEXT a
PRINT
' IF во всех видах
FOR v = 1 TO 4
  IF v = 1 THEN
    PRINT "один";
  ELSEIF v = 2 THEN
    PRINT "два";
  ELSEIF v = 3 THEN PRINT "три";
  ELSE
    PRINT "много";
  END IF
  IF v > 2 THEN PRINT "!"; : PRINT "?"; ELSE PRINT "."; : PRINT ",";
  PRINT
NEXT
FOR v = -1 TO 12
  SELECT CASE v
    CASE 0: PRINT "ноль";
    CASE 1, 3, 5: PRINT "нечёт";
    CASE 6 TO 8: PRINT "6-8";
    CASE IS > 10: PRINT ">10";
    CASE IS < 0
      PRINT "минус";
    CASE ELSE: PRINT v;
  END SELECT
  PRINT " ";
NEXT
PRINT
SELECT CASE "да"
  CASE "нет": PRINT "нет"
  CASE "да", "yes": PRINT "да!"
END SELECT
SELECT CASE 5
  CASE ELSE: PRINT "только else"
END SELECT
' подпрограммы: общие и местные имена, рекурсия, ссылки на массивы
g = 1
i = 100
Show
PRINT "после Show: g="; g; " i="; i; " m="; m
PRINT Fact(10); " "; Fib(15); " "; Twice$("ab")
DIM arr(3)
Fill arr, 7
PRINT arr(0); arr(3)
v = 5: Bump v: PRINT "v="; v
CALL Show
CALL Hello("мир")
Hello "Мальвина"
PRINT Sign(-3); Sign(0); Sign(9)
PRINT Early(5); " "; Early(-5)

SUB Show
  LOCAL g
  g = 50
  m = 7
  FOR i = 1 TO 2: NEXT
  PRINT "Show: g="; g; " i="; i
END SUB

FUNCTION Fact(n)
  IF n <= 1 THEN RETURN 1
  RETURN n * Fact(n - 1)
END FUNCTION

FUNCTION Fib(n)
  IF n < 2 THEN RETURN n
  RETURN Fib(n - 1) + Fib(n - 2)
END FUNCTION

FUNCTION Twice$(s$)
  RETURN s$ & s$
END FUNCTION

SUB Fill(a, x)
  FOR k = LBOUND(a) TO UBOUND(a): a(k) = x: NEXT
END SUB

SUB Bump(x)
  x = x + 1
END SUB

SUB Hello(who$)
  PRINT "Привет, "; who$
END SUB

FUNCTION Sign(x)
  SELECT CASE x
    CASE IS < 0: RETURN -1
    CASE 0: EXIT FUNCTION
  END SELECT
  RETURN 1
END FUNCTION

FUNCTION Early(x)
  FOR q = 1 TO 10
    IF x < 0 THEN RETURN q
  NEXT
END FUNCTION
