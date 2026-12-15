#!/disk/System/Bin/basic
' О10 эскиз 2: файлы, строки, массивы. Частые слова текста: basic words.bas файл.txt
' Строки — UTF-8, LEN / MID$ / UCASE$ считают символы, не байты.

IF ARGC < 1 THEN PRINT "как: words <файл>": END 1
DIM count = MAP()               ' словарь: слово -> сколько раз
total = 0

OPEN ARGV$(1) FOR INPUT AS #1   ' нет файла — ошибка с понятным текстом и номером строки
WHILE NOT EOF(1)
  LINE INPUT #1, s$
  FOR EACH w$ IN SPLIT(LCASE$(s$), " ,.;:!?()«»—")
    IF LEN(w$) > 2 THEN count(w$) = count(w$) + 1: total = total + 1
  NEXT
WEND
CLOSE #1

DIM top$(9)                     ' индексы 0..9, как в QBasic
FOR EACH w$ IN SORTKEYS(count, "desc")
  IF n > 9 THEN EXIT FOR
  top$(n) = w$: n = n + 1
NEXT

PRINT "слов: "; total
FOR i = 0 TO n - 1
  PRINT USING$("##. ", i + 1); PAD$(top$(i), 16); count(top$(i))
NEXT i
