' О10.1 o10lang: нехватка памяти (cases/mem.mem: у Lua 2 МБ) — ошибка 7, ловится TRY; без TRY — конец с кодом 1
s$ = "x"
TRY
  DO: s$ = s$ & s$: LOOP
CATCH e
  PRINT e; " "; ERR; " "; LEN(s$) > 100000
END TRY
s$ = ""
TRY
  DIM big(2000000)
CATCH e
  PRINT e; " "; ERR
END TRY
DIM m = MAP()
i = 0
DO
  m(i) = STR$(i) & "-строка"
  i = i + 1
LOOP
