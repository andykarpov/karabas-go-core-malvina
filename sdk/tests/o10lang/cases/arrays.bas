' О10.1 o10lang: массивы и словари (docs/BASIC.md 2, 7)
DIM a(4)
FOR i = 0 TO 4: a(i) = i * i: NEXT
PRINT LEN(a); LBOUND(a); UBOUND(a); a(4)
DIM s$(1 TO 3)
PRINT "["; s$(1); "]"; LEN(s$)
DIM m(2, 3)
m(2, 3) = 9: m(0, 0) = 1
PRINT m(2, 3); m(0, 0); m(1, 1); UBOUND(m); UBOUND(m, 2); LBOUND(m, 2)
DIM n = 5
DIM b(n - 1)
PRINT LEN(b)
REDIM PRESERVE a(6)
PRINT a(4); a(6); LEN(a)
REDIM a(2)
PRINT a(0); a(2)
c = a
c(1) = 42
PRINT a(1)
d = COPY(a)
d(1) = 1
PRINT a(1); d(1)
FOR EACH x IN a: PRINT x; " "; : NEXT: PRINT
DIM cnt = MAP()
FOR EACH w$ IN SPLIT("и а и б и а", " ")
  cnt(w$) = cnt(w$) + 1
NEXT
FOR EACH k$ IN KEYS(cnt): PRINT k$; "="; cnt(k$); " "; : NEXT: PRINT
FOR EACH k$ IN SORTKEYS(cnt, "desc"): PRINT k$; " "; : NEXT: PRINT
FOR EACH k$ IN SORTKEYS(cnt): PRINT k$; " "; : NEXT: PRINT
PRINT LEN(cnt); HASKEY(cnt, "и"); HASKEY(cnt, "я"); cnt("я")
REMOVE cnt, "и"
PRINT LEN(cnt); HASKEY(cnt, "и")
DIM names = MAP("?")
names(1) = "один": names("x") = 2
PRINT names(1); names(2); names("x")
FOR EACH k IN KEYS(names): PRINT k; " "; : NEXT: PRINT
DIM nums(5)
nums(0) = 5: nums(1) = 3: nums(2) = 9: nums(3) = 1: nums(4) = 3: nums(5) = -2
SORT nums
PRINT JOIN$(nums, ",")
SORT nums, "desc"
PRINT JOIN$(nums, ",")
DIM w$(2)
w$(0) = "груша": w$(1) = "Яблоко": w$(2) = "абрикос"
SORT w$
PRINT JOIN$(w$, " ")
p = SPLIT("a,b,,c", ",")
PRINT LEN(p); "["; p(2); "]"; JOIN$(p, "|")
q = SPLIT("один два  три")
PRINT LEN(q); JOIN$(q, "/")
PRINT MIN(nums); MAX(nums); MIN(3, 1, 2); MAX("б", "а")
e = SPLIT("", ",")
PRINT LEN(e)
