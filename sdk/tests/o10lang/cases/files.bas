' О10.1 o10lang: файлы (docs/BASIC.md 6)
f = FREEFILE
OPEN "a.txt" FOR OUTPUT AS #f
PRINT #f, "первая"; 1
PRINT #f, "вторая", 2
PRINT #f, 3, 4.5
CLOSE #f
OPEN "a.txt" FOR APPEND AS 1
PRINT #1, "четвёртая"
CLOSE
OPEN "a.txt" FOR INPUT AS #2
LINE INPUT #2, s$: PRINT "["; s$; "]"
LINE INPUT #2, s$: PRINT "["; s$; "]"
INPUT #2, a, b: PRINT a + b
WHILE NOT EOF(2): LINE INPUT #2, s$: PRINT "{"; s$; "}": WEND
CLOSE #2
PRINT LEN(READFILE$("a.txt")); FILELEN("a.txt"); EXISTS("a.txt"); EXISTS("нет.txt"); ISDIR("a.txt")
WRITEFILE "b.txt", "раз" & CHR$(10)
APPENDFILE "b.txt", "два"
PRINT READFILE$("b.txt")
MKDIR "папка"
PRINT ISDIR("папка")
NAME "b.txt" AS "папка/c.txt"
PRINT EXISTS("b.txt"); EXISTS("папка/c.txt")
CHDIR "папка"
PRINT RIGHT$(CURDIR$, 5); " "; JOIN$(DIR(), ",")
CHDIR ".."
PRINT JOIN$(DIR("*.txt"), ","); " "; JOIN$(DIR("папка/*"), ",")
KILL "папка/c.txt"
RMDIR "папка"
PRINT ISDIR("папка"); EXISTS("папка")
PRINT ARGC; " "; ARGV$(1); " "; ARGV$(2); " ["; ARGV$(5); "] "; ARGV$(0)
PRINT SHELL("exit 3"); ENV$("O10_NONE") = ""
TRY
  OPEN "нет.txt" FOR INPUT AS #3
CATCH e
  PRINT e; " "; ERR
END TRY
TRY
  PRINT #9, "x"
CATCH e
  PRINT e; " "; ERR
END TRY
TRY
  OPEN "a.txt" FOR INPUT AS #1
  OPEN "a.txt" FOR INPUT AS #1
CATCH e
  PRINT e
END TRY
TRY
  PRINT #1, "в файл для чтения"
CATCH e
  PRINT e
END TRY
CLOSE
TRY
  OPEN "a.txt" FOR INPUT AS 17
CATCH e
  PRINT e
END TRY
KILL "a.txt"
TRY
  KILL "a.txt"
CATCH e
  PRINT e; ERR
END TRY
