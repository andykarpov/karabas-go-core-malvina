' О10.1 o10lang: строки (docs/BASIC.md 7): символы, не байты
s$ = "Привет, мир"
PRINT LEN(s$); " "; LEFT$(s$, 6); "|"; RIGHT$(s$, 3); "|"; MID$(s$, 9); "|"; MID$(s$, 2, 3); "|"; MID(s$, 50); "|"
PRINT INSTR(s$, "мир"); INSTR(s$, ","); INSTR(s$, "нет"); INSTR(9, s$, "и"); INSTR(1, s$, "")
PRINT UCASE$(s$); " "; LCASE$("ЁЛКА Ёж ABC"); " "; UCASE("ёлка")
PRINT "["; TRIM$("  a b  "); "]["; LTRIM$("  a "); "]["; RTRIM$("  a "); "]"
PRINT "["; SPACE$(3); "]"; STRING$(3, "ж"); STRING$(2, 65); REPLACE$("мама мыла раму", "ма", "па")
PRINT "["; PAD$("ab", 5); "]["; PAD$("ab", -5); "]["; PAD$("длинное", 3); "]["; PAD$(42, 4); "]"
PRINT CHR$(1046); CHR$(65); CHR$(128512); " "; ASC("Ж"); ASC("A"); ASC("😀")
PRINT VAL("42"); VAL(" 3.5кг"); VAL("x"); VAL("-1e2"); VAL("&HFF"); VAL("12abc") + 1; VAL("")
PRINT STR$(42); STR$(-0.5); STR$(1 / 4); " "; LEN(STR$(123))
PRINT HEX$(255); " "; HEX$(-1); " "; BIN$(5, 8); " "; OCT$(8); " "; HEX$(10, 4)
PRINT USING$("##.##", 3.14159); "|"; USING$("###", 5); "|"; USING$("+##", 7); "|"; USING$("#,###", 1234567)
PRINT USING$("&: ##", "итог", 12); "|"; USING$("!", "Ёж"); "|"; USING$("##", 12345); "|"; USING$("[#]", 1, 2, 3)
PRINT USING "Цена: ###.## руб."; 99.5
t$ = ""
FOR i = 1 TO 5: t$ = t$ + CHR$(1039 + i): NEXT
PRINT t$; LEN(t$)
PRINT "кавычка "" внутри"; " обратная \ черта"
