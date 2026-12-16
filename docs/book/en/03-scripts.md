# Scripts: BASIC and Lua

You can write a program for Malvina on the machine itself, with no compiler: in BASIC or in Lua. Both languages
see the same windows and elements as the C programs: buttons, fields, lists, tables, tabs, window menus, file
dialogs. BASIC is the easier start. Lua is a full language with tables and functions. BASIC itself runs on Lua:
the `basic` program turns the text into Lua and runs it with the same `lua` library.

The examples of this chapter are on the disk in `/Documents/BASIC` and `/Documents/Lua`. You can open, run and
change them. Their texts and labels are in Russian.

## Running

| how | BASIC | Lua |
|---|---|---|
| from the Terminal | `basic file.bas [arguments]` | `lua file.lua [arguments]` |
| by the file's name | `file.bas` when its first line is `#!/disk/System/Bin/basic` | `file.lua` when its first line is `#!/disk/System/Bin/lua` |
| from Files and the Commander | double click, Enter | double click, Enter |
| interactive (line by line) | `basic` | `lua` |
| check only | `basic -c file.bas` | — |

From Files the Terminal opens hidden. It shows only when the program prints something or ends with an error, so
a program with windows runs without an extra Terminal window.

Ctrl+C stops the program, also while it waits for input or an event. `basic -l file.bas` shows the Lua the program
turns into, `basic -h` gives a short help.

![BASIC and the program words.bas in the Terminal](../img/en/basic.png)

## BASIC: the language

Malvina's dialect is like QBasic and Visual Basic, but with no line numbers, `GOTO` or `GOSUB`. Keywords and names
are case-insensitive, Cyrillic too: `Print`, `PRINT` and `print` are the same.

### Program text

- A `.bas` file in UTF-8. A first line `#!…` is skipped.
- A statement runs to the end of the line. Several statements on one line are separated by `:`. A line ending in
  ` _` continues on the next one.
- A comment starts with `'` or `REM`.
- A name starts with a letter (Latin or Cyrillic) or `_` and may end in `$`. `name$` and `name` are different names.
- Numbers: `42`, `3.5`, `1e-3`, `&H1F` (hexadecimal), `&B1010` (binary). Strings are in quotes, a quote inside is
  doubled: `"he said ""yes"""`.

### Values and variables

| type | what | example |
|---|---|---|
| number | a 32-bit integer or a fraction: integer until made a fraction | `7 / 2` = `3.5`, `7 \ 2` = `3` |
| string | UTF-8, length and positions in characters | `LEN("Мир")` = 3 |
| boolean | `TRUE` / `FALSE`: comparisons, `AND`, `OR`, `NOT` | `ok = n > 3` |
| array | `DIM`, indexes from 0 or `a TO b`, several dimensions | `DIM m(1 TO 3, 3)` |
| map | `MAP()`, the key is a string or a number | `DIM count = MAP()` |
| handle | a window, an element, a file | `win = WINDOW(…)` |

- Variables are not declared: the first assignment makes one. Before it, it is `0`, or `""` with `$` in the name.
  `OPTION STRICT` at the top of the file makes a name with no value a parse error, so a typo does not become zero.
- `DIM a(n)` is an array with indexes `0..n`, filled with zeros. `REDIM PRESERVE a(n)` resizes it and keeps the
  elements. `LBOUND` and `UBOUND` give the bounds. Arrays and maps are passed by reference; `COPY(a)` makes a copy.
- `CONST N = 10` is a value that cannot change.
- The main program's names are shared: subroutines read and change them. A new name inside a `SUB` or `FUNCTION`
  is local. `LOCAL x, y$` makes a name local even when the main program has one.

### Expressions

Precedence, strongest first: `^`; unary `-`; `*`, `/`, `\`, `MOD`; `+`, `-`; `&`; comparisons `=`, `<>`, `<`,
`>`, `<=`, `>=`; `NOT`; `AND`; `OR`, `XOR`.

- `/` always gives a fraction, `\` is integer division down, `MOD` is the remainder with the divisor's sign, `^` is
  a power.
- Integers are 32 bits and overflow wraps: `2147483647 + 1` = `-2147483648`. For large numbers write a fraction:
  `s = 0.0`.
- `&` joins strings and turns numbers into text: `"N=" & 5`.
- `AND` and `OR` skip the right side when the answer is already known. In a condition, false is `FALSE`, `0` and
  `""`.
- Bitwise operations are the functions `BAND`, `BOR`, `BXOR`, `BNOT`, `SHL`, `SHR`. `IIF(condition, a, b)`
  evaluates only the branch it needs.

### Statements

```
IF cond THEN … [ELSEIF cond THEN …] [ELSE …] END IF
SELECT CASE x
  CASE 1, 3, 5 TO 9, IS > 100: …
  CASE ELSE: …
END SELECT
FOR i = 1 TO 10 [STEP 2] … NEXT
FOR EACH x IN array_or_map … NEXT
WHILE cond … WEND
DO [WHILE | UNTIL cond] … LOOP [WHILE | UNTIL cond]
EXIT FOR | DO | WHILE | SUB | FUNCTION     CONTINUE FOR | DO | WHILE
SUB Name(a, b) … END SUB                    ' call: Name 1, 2  or  CALL Name(1, 2)
FUNCTION Name(a) … RETURN value … END FUNCTION
TRY … CATCH e … FINALLY … END TRY           ' e: the error's text, ERR: its number, ERL: its line
ERROR number [, "text"]
END [code]
```

`IF` can also be one line: `IF n > 0 THEN PRINT n ELSE PRINT "none"`. Subroutines may be declared anywhere in the
file and called before their declaration; recursion works.

### The terminal

- `PRINT a; b, c`: `;` prints right after, `,` moves to the next column (every 14 characters), a `;` or `,` at the
  end of the line suppresses the newline.
- `PRINT USING "##.##"; x` and the function `USING$` print by a pattern.
- `INPUT "Prompt", x, y$` reads fields separated by commas. When a number is expected and something else is typed,
  the question is asked again. `LINE INPUT s$` reads a whole line.
- `INKEY$` is the key pressed or `""`; the program does not wait. Enter is `CHR$(13)`, Esc is `CHR$(27)`.
- `CLS`, `LOCATE row, column`, `COLOR ink [, paper]` (the terminal's 16 colours), `WIDTH()` and `HEIGHT()` — the
  terminal's size.

### Files and the system

- `OPEN path FOR INPUT | OUTPUT | APPEND | BINARY AS #n`, then `PRINT #n`, `INPUT #n`, `LINE INPUT #n`, `EOF(n)`,
  `CLOSE`. `FREEFILE` gives a free number.
- A whole file: `READFILE$(path)`, `WRITEFILE path, s$`, `APPENDFILE path, s$`.
- Folders: `EXISTS`, `ISDIR`, `FILELEN`, `DIR(pattern)` (an array of names), `KILL`, `NAME old AS new`, `MKDIR`,
  `RMDIR`, `CHDIR`, `CURDIR$`.
- The system: `ARGC` and `ARGV$(i)` — the arguments, `ENV$(name)`, `SHELL "command"` — the command's exit code,
  `SLEEP seconds`, `TIMER`, `TICKS`, `DATE$`, `TIME$`, `RND`, `RND(n)`, `RANDOMIZE`.

### Built-in functions

- Numbers: `ABS`, `SGN`, `INT`, `FIX`, `ROUND`, `SQR`, `SIN`, `COS`, `TAN`, `ATN`, `ATN2`, `EXP`, `LOG`, `LOG10`,
  `MIN`, `MAX`, `PI`, `VAL`, `STR$`, `HEX$`, `BIN$`, `OCT$`.
- Strings: `LEN`, `LEFT$`, `RIGHT$`, `MID$`, `INSTR`, `UCASE$`, `LCASE$` (Cyrillic too), `TRIM$`, `LTRIM$`,
  `RTRIM$`, `SPACE$`, `STRING$`, `REPLACE$`, `PAD$`, `CHR$`, `ASC`, `SPLIT`, `JOIN$`. Every function with `$` also
  has a name without it.
- Arrays and maps: `MAP([default])`, `KEYS`, `SORTKEYS`, `HASKEY`, `REMOVE`, `LEN`, `SORT`, `COPY`.

## BASIC: windows, drawing, sound

### Windows and elements

`WINDOW(title$, width, height [, RESIZE])` opens a window. The first window's title becomes the program's name in
the top bar, in the Dock and in Alt+Tab. A program can have up to 8 windows.

An element is made by the function of its kind: `KIND(window, x, y, width, height, …, [flags])`. The coordinates
are inside the window.

| kind | what | after the size |
|---|---|---|
| `LABEL` | a label | text |
| `BUTTON` | a button | text |
| `FIELD` | a text field | text, a grey hint |
| `CHECK` | a check box | text |
| `RADIO` | a radio button: neighbours in a row are one group | text |
| `LIST`, `DROP` | a list, a drop-down list | rows separated by "\|" |
| `TABS` | tabs | names separated by "\|" |
| `TABLE` | a table; columns by `COLUMN`, rows by `ADDROW` | — |
| `NUMBER`, `SLIDER` | a number with arrows, a slider | value, min, max |
| `PROGRESS` | a progress bar | max |
| `CANVAS` | a canvas: drawing, the mouse and keys | — |

Flags add up: `WIDE` and `TALL` stretch the element with the window, `RIGHT` and `BOTTOM` keep it at the edge,
`DEFAULT` is the button for Enter, `CANCEL` for Esc, `OFF` is disabled, `HIDDEN` is hidden, `MULTI` is a list
with several rows chosen. `PAGE tabs, n` puts the next elements on tab `n`.

Properties are read and written with a dot: `.text` (a window's title), `.value`, `.min`, `.max`, `.count`,
`.enabled`, `.visible`, `.rows`. `ADDROW list, s$` adds a row, `CLEAR` empties, `FOCUS` gives the focus.

### Events

The program waits for an event with `WAIT EVENT e [, ms]` and looks at its fields:

| `e.kind` | when |
|---|---|
| `PRESSED` | a button pressed; on a canvas, a mouse button |
| `CHANGED` | the user changed a value (a check box, a list, a slider…) |
| `EDITED`, `ENTERED` | a field's text changed; Enter in a field or a double click on a row |
| `SORTED`, `CONTEXT` | a click on a table column's header; the right button on a list |
| `MENU` | a window menu item chosen, its text in `e.value` |
| `DRAGGED`, `RELEASED`, `KEY` | the mouse dragged or released on a canvas; a key while the canvas has the focus |
| `RESIZED`, `CLOSED` | the window changed size; the close button pressed |
| `TIMEOUT` | no event within `ms` |

`e.source` is the element or window, `e.value`, `e.x`, `e.y` the event's values. For `KEY`, `e.key$` is a letter
or a key name (`"LEFT"`, `"ENTER"`, `"F1"`…) and `e.value` is Shift 1 + Ctrl 2 + Alt 4. The close button does not
close the window: the program decides, usually by leaving its loop.

### Menus and dialogs

- `MENU window, "File", "Open…|Ctrl+O", "-", "Quit|Ctrl+Q"` — the window's menu in the top bar. A shortcut follows
  `|`, `"-"` is a separator.
- `MSGBOX title$, text$` — a message.
- `ASK(title$, text$, "Yes", "No")` — a question; the answer is the button's number.
- `OPENFILE$([folder$ [, types$]])`, `SAVEFILE$([name$ [, types$]])` — a file dialog; the answer is a path or `""`.
  Types are written as `"Table|csv;Text|txt"`.

An error with no `TRY` in a program with windows shows an "An error in the program" window with the file, the line and the
text.

### Drawing

A program draws only on its own `CANVAS`. The canvas keeps the picture itself: the window covered, minimised or
stretched, the picture is still there.

- `CLS c [, colour]`, `PSET c, x, y [, colour]`, `LINE c, x1, y1, x2, y2 [, colour]`;
- `BOX c, x, y, w, h [, colour] [, FILL]`, `CIRCLE c, x, y, r [, colour] [, FILL]`;
- `TEXT c, x, y, s$ [, colour [, size]]` — the system font, size 10–24 (13 by default);
- `IMAGE c, x, y, path$` — a BMP, PNG or JPEG picture; `SAVEIMAGE c, path$` — the canvas to PNG;
- the colour is `RGB(r, g, b)` or `HSV(h, s, v)`; with none, black.

The picture reaches the screen while the program waits: `WAIT EVENT`, `SLEEP`, `INPUT` or a dialog.

![The example spiral.bas: a canvas, a slider, a number, a drop-down list and a timer](../img/en/spiral-bas.png)

### Sound

- `BEEP frequency, ms` — a tone; the program waits for its end.
- `PLAY path$` — WAV, MOD or MIDI in the background; a new `PLAY` interrupts the old one, `PLAY STOP` stops it.
- When the program ends, so does its sound.

## BASIC: interactive mode, errors and limits

`basic` with no file is interactive. A line runs at once; a block (`IF`, `FOR`, `SUB`…) runs when it is complete,
and until then the prompt is `... `. Variables and subroutines live until you leave. `RUN "file.bas"` runs a
program and comes back. `EXIT` or Ctrl+D leaves.

Error messages are in the system's language, with the file and the line: `words.bas:7: no file "/disk/x.txt"`.
In `TRY`, the error's text goes into the variable after `CATCH`, its number into `ERR` and its line into `ERL`.
`TRY` also catches running out of memory. It does not catch Ctrl+C.

| what | how much (emulator) |
|---|---|
| a loop of 100,000 additions | ~2.4 s (Lua ~1.7 s) |
| recursive `fib(20)` | ~1.7 s (Lua ~1.6 s) |
| starting a program | ~0.5 s (Lua ~0.2 s) |
| a small program's memory | ~430 KB, of which 144 KB stack |
| recursion depth | ~10,000 calls, `TRY` inside recursion ~100 levels |

Going past a limit is the error "the calls are nested too deep", not a crash. The order of `FOR EACH` over a map is not
defined; `KEYS()` gives the keys in order.

## Lua and the mv module

Malvina's Lua is version 5.4.9 with the standard libraries `string`, `table`, `math`, `io`, `os`, `utf8`,
`coroutine`. Everything standard Lua lacks comes from the `mv` module:

```lua
local mv = require "mv"
```

A console script without `require "mv"` does not load the module and spends no memory on it. `mv`'s errors are
ordinary Lua errors: the text starts with `mv: ` and `pcall` catches them.

![Lua in the Terminal](../img/en/lua.png)

### Windows and elements

A window and its elements are described by tables with named fields:

```lua
local win = mv.window{ title = "Counter", w = 320, h = 236, resize = true }
local ok  = win:button{ x = 144, y = 188, w = 76, text = "Press", default = true }
```

- `mv.window{ title, w, h [, resize] }`; `win.title`, `win.w`, `win.h`; `win:close()`;
- `win:menu("File", { "Open…|Ctrl+O", "-", "Quit|Ctrl+Q" })` — the window's menu;
- elements are the window's methods, of the same kinds as in BASIC: `label`, `button`, `field`, `check`, `radio`,
  `list`, `table`, `drop`, `tabs`, `number`, `slider`, `progress`, `canvas`;
- description fields: `x`, `y`, `w`, `h`, `text`, `hint`, `value`, `min`, `max`, `page`, the flags `right`,
  `bottom`, `wide`, `tall`, `off`, `hidden`, `default`, `cancel`, `multi`;
- properties: `e.text`, `e.value`, `e.enabled`, `e.visible`, `e.rows`; methods `e:add(row)`, `e:clear()`,
  `e:focus()`.

A misspelt field (`tittle =`) is the error «mv: no field …», not silence.

### Events

A handler is a function in an element or a window. `mv.run()` takes events while at least one window is open and
calls the handlers:

```lua
function ok:on_press() n = n + 1; lbl.text = "Pressed: " .. n end
mv.run()
```

| handler | of what |
|---|---|
| `on_press()` | a button |
| `on_change(value)` | a check box, a radio button, the lists, tabs, a number, a slider, a table |
| `on_edit(text)`, `on_enter(value)` | a field; Enter or a double click on a row |
| `on_sort(column, down)`, `on_context(row, x, y)` | a table; the right button on a list |
| `on_menu(text, n)`, `on_resize(w, h)`, `on_close()` | a window; `on_close` may return `false` |
| `on_press`, `on_drag`, `on_release` `(x, y, button)` | a canvas: the mouse |
| `on_key(key, mods)` | a canvas with the focus: a key |

Timers: `mv.every(ms, f)` calls `f` every `ms`, `mv.after(ms, f)` once, `t:stop()` stops it. You can also do
without handlers: `mv.wait([ms])` returns an event with the fields `kind`, `source`, `value`, like BASIC's
`WAIT EVENT`.

### The canvas

A colour is `0xRRGGBB`, `mv.rgb(r, g, b)` or `mv.hsv(h, s, v)`. The canvas methods: `c:cls`, `c:pset`, `c:line`,
`c:box`, `c:circle`, `c:text`, `c:image`, `c:save`; `c.w` and `c.h` are its size.

### Dialogs, sound, files, network

- Dialogs: `mv.msgbox(title, text)`, `mv.ask(title, text, { "Yes", "No" })`, `mv.openfile([folder] [, types])`,
  `mv.savefile([name])`.
- Sound: `mv.beep(hz, ms)`, `mv.play(path)`, `mv.stop()`, `mv.sound("info" | "warning" | "error")`.
- Folders: `mv.dir`, `mv.stat`, `mv.mkdir`, `mv.rmdir`, `mv.chdir`, `mv.cwd`. Files are the standard `io.open`,
  `os.remove`, `os.rename`.
- Time and the terminal: `mv.ticks()`, `mv.sleep(ms)`, `mv.inkey()`, `mv.termsize()`.
- The clipboard: `mv.clipboard()` and `mv.clipboard(text)`.
- The network: `mv.fetch(url)` returns the body of an `http://`, `https://` (ZiFi32 only) or `gopher://` answer.

## Examples

| file | what it shows |
|---|---|
| `/Documents/hello.lua` | the shortest Lua script |
| `/Documents/BASIC/guess.bas` | "Guess the number": the terminal, `SELECT CASE`, an own function |
| `/Documents/BASIC/words.bas` | a text's frequent words: files, strings, a map |
| `/Documents/BASIC/counter.bas` | a window with a field, a check box, a list and a canvas |
| `/Documents/BASIC/spiral.bas` | drawing and animation by a timer |
| `/Documents/BASIC/money.bas` | expenses: a table, tabs, a menu, file dialogs, `расходы.csv` |
| `/Documents/BASIC/draw.bas` | drawing with the mouse, canvas keys, saving to PNG |
| `/Documents/Lua/counter.lua` | the same Counter in Lua |
| `/Documents/Lua/snake.lua` | "Snake": a canvas, keys, a timer, sound |

### Guess the number

A terminal program: it thinks of a number, answers "more" or "less" and puts the word "attempt" in the right
Russian form.

<!-- file: docs/sketches/o10-basic/guess.bas -->
```basic
#!/disk/System/Bin/basic
' О10 эскиз 1: консоль. Угадай число (терминал, без окон).
' Без номеров строк; ключевые слова в любом регистре; ' и REM — комментарий.

RANDOMIZE TIMER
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
```

### The Counter in BASIC

A window with a field, a check box, a list and a canvas. The `WAIT EVENT` loop takes the events until the window
is closed.

<!-- file: docs/sketches/o10-basic/counter.bas -->
```basic
#!/disk/System/Bin/basic
' О10 эскиз 3: окно и элементы ui. Счётчик с полем, флажком, списком и рисунком.
' Элемент — значение-ручка (не указатель); его свойства — через точку (.text, .value, .rows, .enabled).
' События — цикл WAIT EVENT (вариант «А» плана); тот же слой окон получит Lua в О11.

win = WINDOW("Счётчик", 320, 236, RESIZE)
lbl  = LABEL(win, 16, 16, 288, 20, "Нажато: 0")
who  = FIELD(win, 16, 44, 200, 24, "", "твоё имя")
loud = CHECK(win, 224, 46, 80, 20, "громко")
hist = LIST(win, 16, 76, 288, 92, WIDE + TALL)
pic  = CANVAS(win, 16, 176, 120, 44, BOTTOM)          ' своё место (MV_UI_OWN): рисует программа
ok   = BUTTON(win, 144, 188, 76, 28, "Нажми", DEFAULT + BOTTOM + RIGHT)
quit = BUTTON(win, 228, 188, 76, 28, "Выход", CANCEL + BOTTOM + RIGHT)

n = 0
Bars

DO
  WAIT EVENT e                    ' e.kind, e.source, e.value; окно закрыли — e.kind = CLOSED
  SELECT CASE e.source
    CASE ok
      n = n + 1
      lbl.text = "Нажато: " & n
      ADDROW hist, IIF(who.text = "", "кто-то", who.text) & " нажал(а) " & n
      IF loud.value THEN BEEP 880, 50
      Bars
    CASE hist
      IF e.kind = ENTERED THEN MSGBOX "Строка", hist.rows(e.value)
  END SELECT
LOOP UNTIL e.kind = CLOSED OR e.source = quit

SUB Bars                          ' рисунок в своём месте: n столбиков
  CLS pic, RGB(240, 242, 246)
  FOR i = 0 TO MIN(n, 10) - 1
    BOX pic, 4 + i * 11, 40 - i * 3, 8, i * 3 + 2, RGB(70, 110, 200)
  NEXT
END SUB
```

![counter.bas after three presses](../img/en/counter-bas.png)

### The Counter in Lua

The same window in Lua: the descriptions are tables, the events go to handlers and `mv.run()`.

<!-- file: docs/sketches/o11-lua/counter.lua -->
```lua
-- О11 эскиз 1: «Счётчик» из О10 (counter.bas) на Lua — вид Lua: таблицы с именованными полями, методы через «:»,
-- обработчики событий (on_press …) и mv.run(); рядом — тот же цикл, что у Бейсика (mv.wait), для сравнения.
local mv = require "mv"

local win  = mv.window{ title = "Счётчик", w = 320, h = 236, resize = true }
local lbl  = win:label { x = 16, y = 16, w = 288, text = "Нажато: 0" }
local who  = win:field { x = 16, y = 44, w = 200, hint = "твоё имя" }
local loud = win:check { x = 224, y = 46, w = 80, text = "громко" }
local hist = win:list  { x = 16, y = 76, w = 288, h = 92, wide = true, tall = true }
local pic  = win:canvas{ x = 16, y = 176, w = 120, h = 44, bottom = true }
local ok   = win:button{ x = 144, y = 188, w = 76, text = "Нажми", default = true, bottom = true, right = true }
local quit = win:button{ x = 228, y = 188, w = 76, text = "Выход", cancel = true, bottom = true, right = true }

local n = 0
local function bars()                       -- рисунок в своём месте: n столбиков
  pic:cls(mv.rgb(240, 242, 246))
  for i = 0, math.min(n, 10) - 1 do
    pic:box(4 + i * 11, 40 - i * 3, 8, i * 3 + 2, mv.rgb(70, 110, 200))
  end
end
bars()

function ok:on_press()
  n = n + 1
  lbl.text = "Нажато: " .. n
  hist:add((who.text ~= "" and who.text or "кто-то") .. " нажал(а) " .. n)
  if loud.value then mv.beep(880, 50) end
  bars()
end
function hist:on_enter(row) mv.msgbox("Строка", hist.rows[row]) end
function quit:on_press() win:close() end

mv.run()                                    -- события, пока открыто хоть одно окно

--[[ То же без обработчиков — цикл, как WAIT EVENT в Бейсике (вариант «цикл»):
repeat
  local e = mv.wait()                       -- e.kind, e.source, e.value
  if e.source == ok and e.kind == "pressed" then ... end
until e.kind == "closed" or e.source == quit
]]
```
