' О10.1 o10lang: выражения (docs/BASIC.md 2-3)
PRINT 7 / 2; " "; 7 \ 2; " "; -7 \ 2; " "; 7 MOD 3; " "; -7 MOD 2; " "; 2 ^ 10; " "; 2 ^ -1
PRINT 1 + 2 * 3; " "; (1 + 2) * 3; " "; -2 ^ 2; " "; 2 ^ 3 ^ 2; " "; 10 - 4 - 3
PRINT 2147483647 + 1; " "; 3000000000; " "; 0.1 + 0.2; " "; 1e3; " "; 1.5e-3; " "; &HFF; " "; &B1010; " "; &HFFFFFFFF
PRINT 6 / 3; " "; 1 / 3; " "; 100000000000000000000; " "; -0.0
s = 0
FOR i = 1 TO 100000: s = s + i: NEXT
PRINT "wrap: "; s; " float: "; 100000.0 * 100001 / 2
a$ = "Маль": b$ = "вина"
PRINT a$ + b$; " "; a$ & b$ & 1 & 2.5 & TRUE; " "; "N=" & 5 / 2
PRINT 1 < 2; " "; 2 <= 1; " "; "Б" < "В"; " "; "a" = "a"; " "; 1 = 1.0; " "; 3 <> 4; " "; 1 = "1"
PRINT 1 < 2 AND 2 < 3; " "; TRUE AND FALSE; " "; 4 <> 4; " "; NOT 1 < 2; " "; TRUE XOR TRUE; " "; FALSE OR 0; " "; 5 AND "x"; " "; NOT 0; " "; NOT ""
IF 0 THEN PRINT "0 истина" ELSE PRINT "0 ложь"
IF "" THEN PRINT "пусто истина" ELSE PRINT "пусто ложь"
IF "0" THEN PRINT """0"" истина"
IF 0.5 THEN PRINT "0.5 истина"
x = 10
PRINT IIF(x > 5, "больше", "меньше"); " "; IIF(x > 50, 1, 2); " "; IIF(x, TRUE, FALSE)
CONST N = 3
PRINT N * N; " "; PI > 3.14 AND PI < 3.15
' регистр и кириллица в именах
Счёт = 5: СЧЁТ = СЧЁТ + 1: счет = 100
PRINT Счёт; " "; счёт; " "; счет
k$ = "x": K$ = K$ & "y": PRINT k$; " "; k; " "; LEN(k$)
' перенос строки и комментарии
total = 1 + _
        2 + _   ' хвост
        3
PRINT total: REM всё
PRINT "a"; : PRINT "b"
PRINT 1, 2, "три"
PRINT "конец"
