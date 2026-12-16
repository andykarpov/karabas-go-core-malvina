#!/disk/System/Bin/basic
' O10 sketch 2: files, strings, arrays. A text's frequent words: basic words.bas file.txt
' Strings are UTF-8: LEN / MID$ / UCASE$ count characters, not bytes.

IF ARGC < 1 THEN PRINT "usage: words <file>": END 1
DIM count = MAP()               ' a map: word -> how many times
total = 0

OPEN ARGV$(1) FOR INPUT AS #1   ' no file: an error with a clear text and the line number
WHILE NOT EOF(1)
  LINE INPUT #1, s$
  FOR EACH w$ IN SPLIT(LCASE$(s$), " ,.;:!?()«»—")
    IF LEN(w$) > 2 THEN count(w$) = count(w$) + 1: total = total + 1
  NEXT
WEND
CLOSE #1

DIM top$(9)                     ' indexes 0..9, as in QBasic
FOR EACH w$ IN SORTKEYS(count, "desc")
  IF n > 9 THEN EXIT FOR
  top$(n) = w$: n = n + 1
NEXT

PRINT "words: "; total
FOR i = 0 TO n - 1
  PRINT USING$("##. ", i + 1); PAD$(top$(i), 16); count(top$(i))
NEXT i
