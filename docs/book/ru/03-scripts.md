# Скрипты: Бейсик и Lua

Программу для Malvina можно написать прямо на машине, без компилятора: на Бейсике или на Lua. Оба языка видят
одни и те же окна и элементы, что и программы на C: кнопки, поля, списки, таблицы, вкладки, меню окна, диалоги
открытия файла. Бейсик проще для первых шагов. Lua — полноценный язык с таблицами и функциями. Бейсик и сам
работает на Lua: программа `basic` переводит текст в Lua и исполняет его той же библиотекой `lua`.

Примеры этой главы лежат на диске в `/Documents/BASIC` и `/Documents/Lua`. Их можно открыть, запустить и менять.
Тексты и надписи в них — английские.

## Запуск

| как | Бейсик | Lua |
|---|---|---|
| из Терминала | `basic файл.bas [аргументы]` | `lua файл.lua [аргументы]` |
| по имени файла | `файл.bas`, если первая строка `#!/disk/System/Bin/basic` | `файл.lua`, если первая строка `#!/disk/System/Bin/lua` |
| из Файлов и Commander | двойной щелчок, Enter | двойной щелчок, Enter |
| диалог (строка за строкой) | `basic` | `lua` |
| только проверить | `basic -c файл.bas` | — |

Из Файлов Терминал открывается скрытым. Он показывается, только если программа что-то напечатала или кончилась
с ошибкой. Поэтому программа с окнами идёт без лишнего окна Терминала.

Ctrl+C останавливает программу, даже когда она ждёт ввода или события. `basic -l файл.bas` показывает, в какой
Lua переводится программа, `basic -h` — краткую подсказку.

![Бейсик и программа words.bas в Терминале](../img/ru/basic.png)

## Бейсик: язык

Диалект Malvina похож на QBasic и Visual Basic, но без номеров строк, `GOTO` и `GOSUB`. Ключевые слова и имена
пишутся в любом регистре, и это касается и кириллицы: `Print`, `PRINT` и `print` — одно и то же.

### Текст программы

- Файл `.bas` в UTF-8. Первая строка `#!…` пропускается.
- Оператор длится до конца строки. Несколько операторов на одной строке разделяются `:`. Строка, которая
  кончается на ` _`, продолжается на следующей.
- Комментарий начинается с `'` или `REM`.
- Имя начинается с буквы (латиница или кириллица) или `_`, может кончаться на `$`. `name$` и `name` — разные имена.
- Числа: `42`, `3.5`, `1e-3`, `&H1F` (шестнадцатеричное), `&B1010` (двоичное). Строки — в кавычках, кавычка
  внутри строки удваивается: `"он сказал ""да"""`.

### Значения и переменные

| тип | что | пример |
|---|---|---|
| число | целое 32 бита или дробное: целое, пока его не сделали дробным | `7 / 2` = `3.5`, `7 \ 2` = `3` |
| строка | UTF-8, длина и позиции — в символах | `LEN("Мир")` = 3 |
| логическое | `TRUE` / `FALSE`: сравнения, `AND`, `OR`, `NOT` | `ok = n > 3` |
| массив | `DIM`, индексы с 0 или `a TO b`, несколько измерений | `DIM m(1 TO 3, 3)` |
| словарь | `MAP()`, ключ — строка или число | `DIM count = MAP()` |
| ручка | окно, элемент, файл | `win = WINDOW(…)` |

- Переменную не объявляют: её создаёт первое присваивание. До него она равна `0`, а с `$` в имени — `""`.
  `OPTION STRICT` в начале файла превращает имя без значения в ошибку разбора, и опечатка не станет нулём.
- `DIM a(n)` — массив с индексами `0..n`, заполненный нулями. `REDIM PRESERVE a(n)` меняет размер и сохраняет
  элементы. `LBOUND` и `UBOUND` дают границы. Массивы и словари передаются по ссылке, копию делает `COPY(a)`.
- `CONST N = 10` — значение, которое нельзя изменить.
- Имена главной программы общие: подпрограммы их читают и меняют. Новое имя внутри `SUB` или `FUNCTION` —
  местное. `LOCAL x, y$` делает имя местным, даже если такое есть в главной программе.

### Выражения

Порядок действий, от сильного к слабому: `^`; унарный `-`; `*`, `/`, `\`, `MOD`; `+`, `-`; `&`; сравнения
`=`, `<>`, `<`, `>`, `<=`, `>=`; `NOT`; `AND`; `OR`, `XOR`.

- `/` всегда даёт дробное, `\` — целое деление вниз, `MOD` — остаток со знаком делителя, `^` — степень.
- Целые — 32 бита, переполнение заворачивается: `2147483647 + 1` = `-2147483648`. Для больших чисел пишите
  дробное: `s = 0.0`.
- `&` склеивает строки, числа превращает в текст: `"N=" & 5`.
- `AND` и `OR` не вычисляют правую часть, когда ответ уже ясен. В условии ложь — это `FALSE`, `0` и `""`.
- Побитовые действия — функции `BAND`, `BOR`, `BXOR`, `BNOT`, `SHL`, `SHR`. `IIF(условие, а, б)` вычисляет только
  нужную ветку.

### Операторы

```
IF усл THEN … [ELSEIF усл THEN …] [ELSE …] END IF
SELECT CASE x
  CASE 1, 3, 5 TO 9, IS > 100: …
  CASE ELSE: …
END SELECT
FOR i = 1 TO 10 [STEP 2] … NEXT
FOR EACH x IN массив_или_словарь … NEXT
WHILE усл … WEND
DO [WHILE | UNTIL усл] … LOOP [WHILE | UNTIL усл]
EXIT FOR | DO | WHILE | SUB | FUNCTION     CONTINUE FOR | DO | WHILE
SUB Имя(a, b) … END SUB                     ' вызов: Имя 1, 2  или  CALL Имя(1, 2)
FUNCTION Имя(a) … RETURN значение … END FUNCTION
TRY … CATCH e … FINALLY … END TRY           ' e — текст ошибки, ERR — номер, ERL — строка
ERROR номер [, "текст"]
END [код]
```

`IF` можно писать и в одну строку: `IF n > 0 THEN PRINT n ELSE PRINT "нет"`. Подпрограммы объявляются где угодно
в файле, их можно вызывать до объявления, рекурсия разрешена.

### Терминал

- `PRINT a; b, c`: `;` печатает вплотную, `,` переходит к следующей колонке (через 14 знаков), `;` или `,` в конце
  строки отменяют перевод строки.
- `PRINT USING "##.##"; x` и функция `USING$` — печать по образцу.
- `INPUT "Подсказка", x, y$` читает поля через запятую. Если для числа введено не число, вопрос повторяется.
  `LINE INPUT s$` читает строку целиком.
- `INKEY$` — нажатая клавиша или `""`, программа не ждёт. Enter — `CHR$(13)`, Esc — `CHR$(27)`.
- `CLS`, `LOCATE строка, колонка`, `COLOR перо [, фон]` (16 цветов терминала), `WIDTH()` и `HEIGHT()` — размер
  терминала.

### Файлы и система

- `OPEN путь FOR INPUT | OUTPUT | APPEND | BINARY AS #n`, затем `PRINT #n`, `INPUT #n`, `LINE INPUT #n`, `EOF(n)`,
  `CLOSE`. `FREEFILE` даёт свободный номер.
- Файл целиком: `READFILE$(путь)`, `WRITEFILE путь, s$`, `APPENDFILE путь, s$`.
- Каталоги: `EXISTS`, `ISDIR`, `FILELEN`, `DIR(образец)` (массив имён), `KILL`, `NAME старое AS новое`, `MKDIR`,
  `RMDIR`, `CHDIR`, `CURDIR$`.
- Система: `ARGC` и `ARGV$(i)` — аргументы, `ENV$(имя)`, `SHELL "команда"` — код выхода команды,
  `SLEEP секунды`, `TIMER`, `TICKS`, `DATE$`, `TIME$`, `RND`, `RND(n)`, `RANDOMIZE`.

### Встроенные функции

- Числа: `ABS`, `SGN`, `INT`, `FIX`, `ROUND`, `SQR`, `SIN`, `COS`, `TAN`, `ATN`, `ATN2`, `EXP`, `LOG`, `LOG10`,
  `MIN`, `MAX`, `PI`, `VAL`, `STR$`, `HEX$`, `BIN$`, `OCT$`.
- Строки: `LEN`, `LEFT$`, `RIGHT$`, `MID$`, `INSTR`, `UCASE$`, `LCASE$` (с кириллицей), `TRIM$`, `LTRIM$`,
  `RTRIM$`, `SPACE$`, `STRING$`, `REPLACE$`, `PAD$`, `CHR$`, `ASC`, `SPLIT`, `JOIN$`. У каждой функции с `$` есть
  и имя без `$`.
- Массивы и словари: `MAP([по умолчанию])`, `KEYS`, `SORTKEYS`, `HASKEY`, `REMOVE`, `LEN`, `SORT`, `COPY`.

## Бейсик: окна, рисование, звук

### Окна и элементы

`WINDOW(заголовок$, ширина, высота [, RESIZE])` открывает окно. Заголовок первого окна становится именем
программы в верхней строке, в Dock и в Alt+Tab. У программы может быть до 8 окон.

Элемент создаёт функция его вида: `ВИД(окно, x, y, ширина, высота, …, [флаги])`. Координаты считаются внутри окна.

| вид | что | после размеров |
|---|---|---|
| `LABEL` | надпись | текст |
| `BUTTON` | кнопка | текст |
| `FIELD` | поле ввода | текст, серая подсказка |
| `CHECK` | флажок | текст |
| `RADIO` | переключатель: соседние подряд — одна группа | текст |
| `LIST`, `DROP` | список, выпадающий список | строки через «\|» |
| `TABS` | вкладки | названия через «\|» |
| `TABLE` | таблица; колонки — `COLUMN`, строки — `ADDROW` | — |
| `NUMBER`, `SLIDER` | число со стрелками, ползунок | значение, мин, макс |
| `PROGRESS` | полоса хода | макс |
| `CANVAS` | холст: рисунок, мышь и клавиши | — |

Флаги складываются: `WIDE` и `TALL` растягивают элемент вместе с окном, `RIGHT` и `BOTTOM` держат его у края,
`DEFAULT` — кнопка для Enter, `CANCEL` — для Esc, `OFF` — выключен, `HIDDEN` — скрыт, `MULTI` — список с выбором
нескольких строк. `PAGE вкладки, n` кладёт следующие элементы на вкладку `n`.

Свойства читаются и пишутся через точку: `.text` (у окна — заголовок), `.value`, `.min`, `.max`, `.count`,
`.enabled`, `.visible`, `.rows`. `ADDROW список, s$` добавляет строку, `CLEAR` очищает, `FOCUS` даёт фокус.

### События

Программа ждёт событие оператором `WAIT EVENT e [, мс]` и разбирает его поля:

| `e.kind` | когда |
|---|---|
| `PRESSED` | нажата кнопка; на холсте — кнопка мыши |
| `CHANGED` | пользователь поменял значение (флажок, список, ползунок…) |
| `EDITED`, `ENTERED` | поменялся текст поля; Enter в поле или двойной щелчок по строке |
| `SORTED`, `CONTEXT` | щелчок по заголовку колонки таблицы; правая кнопка на списке |
| `MENU` | выбран пункт меню окна, его текст — в `e.value` |
| `DRAGGED`, `RELEASED`, `KEY` | мышь ведут или отпустили на холсте; клавиша, пока холст в фокусе |
| `RESIZED`, `CLOSED` | окно поменяло размер; нажата кнопка закрытия |
| `TIMEOUT` | за `мс` событий не было |

`e.source` — элемент или окно, `e.value`, `e.x`, `e.y` — значения события. У `KEY` в `e.key$` буква или имя
клавиши (`"LEFT"`, `"ENTER"`, `"F1"`…), а в `e.value` — Shift 1 + Ctrl 2 + Alt 4. Кнопка закрытия окно не
закрывает: это решает программа, обычно выходом из цикла.

### Меню и диалоги

- `MENU окно, "Файл", "Открыть…|Ctrl+O", "-", "Выход|Ctrl+Q"` — меню окна в верхней строке. После `|` идёт
  сочетание клавиш, `"-"` — черта.
- `MSGBOX заголовок$, текст$` — сообщение.
- `ASK(заголовок$, текст$, "Да", "Нет")` — вопрос, ответ — номер кнопки.
- `OPENFILE$([папка$ [, типы$]])`, `SAVEFILE$([имя$ [, типы$]])` — диалог файла, ответ — путь или `""`.
  Типы пишутся так: `"Таблица|csv;Текст|txt"`.

Ошибка без `TRY` в программе с окнами показывает окно «Ошибка в программе» с файлом, строкой и текстом.

### Рисование

Рисовать можно только на своём `CANVAS`. Холст хранит рисунок сам: окно перекрыли, свернули или растянули, а
рисунок на месте.

- `CLS c [, цвет]`, `PSET c, x, y [, цвет]`, `LINE c, x1, y1, x2, y2 [, цвет]`;
- `BOX c, x, y, ш, в [, цвет] [, FILL]`, `CIRCLE c, x, y, r [, цвет] [, FILL]`;
- `TEXT c, x, y, s$ [, цвет [, размер]]` — системный шрифт размером 10–24 (13 по умолчанию);
- `IMAGE c, x, y, путь$` — картинка BMP, PNG или JPEG; `SAVEIMAGE c, путь$` — холст в PNG;
- цвет — `RGB(r, g, b)` или `HSV(h, s, v)`; без цвета — чёрный.

На экран рисунок попадает, когда программа ждёт: `WAIT EVENT`, `SLEEP`, `INPUT` или диалог.

![Пример spiral.bas: холст, ползунок, число, выпадающий список и таймер](../img/ru/spiral-bas.png)

### Звук

- `BEEP частота, мс` — тон; программа ждёт его конца.
- `PLAY путь$` — WAV, MOD или MIDI в фоне; новый `PLAY` прерывает прежний, `PLAY STOP` останавливает.
- Программа кончилась — звук тоже.

## Бейсик: диалог, ошибки и пределы

`basic` без файла открывает диалог. Строка исполняется сразу, а блок (`IF`, `FOR`, `SUB`…) — когда он закончен:
пока блок не закрыт, приглашение `... `. Переменные и подпрограммы живут до выхода. `RUN "файл.bas"` запускает
программу и возвращает в диалог. `EXIT` или Ctrl+D — выход.

Ошибки пишутся на языке системы, с файлом и строкой: `words.bas:7: нет файла «/disk/x.txt»`. В `TRY` текст ошибки
попадает в переменную после `CATCH`, номер — в `ERR`, строка — в `ERL`. Нехватку памяти тоже ловит `TRY`.
Ctrl+C `TRY` не ловит.

| что | сколько (эмулятор) |
|---|---|
| цикл на 100 000 сложений | ~2,4 с (Lua ~1,7 с) |
| `fib(20)` рекурсией | ~1,7 с (Lua ~1,6 с) |
| запуск программы | ~0,5 с (Lua ~0,2 с) |
| память маленькой программы | ~430 КБ, из них стек 144 КБ |
| глубина рекурсии | ~10 000 вызовов, `TRY` внутри рекурсии — ~100 уровней |

Выход за пределы — ошибка «вызовы вложены слишком глубоко», не падение. Порядок обхода словаря в `FOR EACH` не
определён; по порядку ключи даёт `KEYS()`.

## Lua и модуль mv

Lua в Malvina — версия 5.4.9 со стандартными библиотеками `string`, `table`, `math`, `io`, `os`, `utf8`,
`coroutine`. Всё, чего в стандартном Lua нет, даёт модуль `mv`:

```lua
local mv = require "mv"
```

Консольный скрипт без `require "mv"` этот модуль не грузит и не тратит на него память. Ошибки `mv` — обычные
ошибки Lua: текст начинается с `mv: `, их ловит `pcall`.

![Lua в Терминале](../img/ru/lua.png)

### Окна и элементы

Окно и элементы описываются таблицами с именованными полями:

```lua
local win = mv.window{ title = "Counter", w = 320, h = 236, resize = true }
local ok  = win:button{ x = 144, y = 188, w = 76, text = "Press", default = true }
```

- `mv.window{ title, w, h [, resize] }`; `win.title`, `win.w`, `win.h`; `win:close()`;
- `win:menu("Файл", { "Открыть…|Ctrl+O", "-", "Выход|Ctrl+Q" })` — меню окна;
- элементы — методы окна с теми же видами, что у Бейсика: `label`, `button`, `field`, `check`, `radio`, `list`,
  `table`, `drop`, `tabs`, `number`, `slider`, `progress`, `canvas`;
- поля описания: `x`, `y`, `w`, `h`, `text`, `hint`, `value`, `min`, `max`, `page`, флаги `right`, `bottom`,
  `wide`, `tall`, `off`, `hidden`, `default`, `cancel`, `multi`;
- свойства: `e.text`, `e.value`, `e.enabled`, `e.visible`, `e.rows`; методы `e:add(строка)`, `e:clear()`,
  `e:focus()`.

Поле с опечаткой (`tittle =`) — ошибка «mv: no field …», а не молчание.

### События

Обработчик — функция в элементе или окне. `mv.run()` разбирает события, пока открыто хоть одно окно, и зовёт
обработчики:

```lua
function ok:on_press() n = n + 1; lbl.text = "Pressed: " .. n end
mv.run()
```

| обработчик | у кого |
|---|---|
| `on_press()` | кнопка |
| `on_change(value)` | флажок, переключатель, списки, вкладки, число, ползунок, таблица |
| `on_edit(text)`, `on_enter(value)` | поле; Enter или двойной щелчок по строке |
| `on_sort(column, down)`, `on_context(row, x, y)` | таблица; правая кнопка на списке |
| `on_menu(text, n)`, `on_resize(w, h)`, `on_close()` | окно; `on_close` может вернуть `false` |
| `on_press`, `on_drag`, `on_release` `(x, y, button)` | холст: мышь |
| `on_key(key, mods)` | холст в фокусе: клавиша |

Таймеры: `mv.every(мс, f)` зовёт `f` каждые `мс`, `mv.after(мс, f)` — один раз, `t:stop()` останавливает. Можно
обойтись и без обработчиков: `mv.wait([мс])` возвращает событие с полями `kind`, `source`, `value`, как
`WAIT EVENT` у Бейсика.

### Холст

Цвет — `0xRRGGBB`, `mv.rgb(r, g, b)` или `mv.hsv(h, s, v)`. Методы холста: `c:cls`, `c:pset`, `c:line`, `c:box`,
`c:circle`, `c:text`, `c:image`, `c:save`; `c.w` и `c.h` — его размер.

### Диалоги, звук, файлы, сеть

- Диалоги: `mv.msgbox(заголовок, текст)`, `mv.ask(заголовок, текст, { "Да", "Нет" })`,
  `mv.openfile([каталог] [, типы])`, `mv.savefile([имя])`.
- Звук: `mv.beep(гц, мс)`, `mv.play(путь)`, `mv.stop()`, `mv.sound("info" | "warning" | "error")`.
- Каталоги: `mv.dir`, `mv.stat`, `mv.mkdir`, `mv.rmdir`, `mv.chdir`, `mv.cwd`. Файлы — стандартные `io.open`,
  `os.remove`, `os.rename`.
- Время и терминал: `mv.ticks()`, `mv.sleep(мс)`, `mv.inkey()`, `mv.termsize()`.
- Буфер обмена: `mv.clipboard()` и `mv.clipboard(текст)`.
- Сеть: `mv.fetch(url)` возвращает тело ответа по `http://`, `https://` (только с ZiFi32) или `gopher://`.

## Примеры

| файл | что показывает |
|---|---|
| `/Documents/hello.lua` | самый короткий скрипт Lua |
| `/Documents/BASIC/guess.bas` | «Угадай число»: терминал, `SELECT CASE`, своя функция |
| `/Documents/BASIC/words.bas` | частые слова текста: файлы, строки, словарь |
| `/Documents/BASIC/counter.bas` | окно с полем, флажком, списком и холстом |
| `/Documents/BASIC/spiral.bas` | рисование и анимация по таймеру |
| `/Documents/BASIC/money.bas` | учёт расходов: таблица, вкладки, меню, диалоги файла, `expenses.csv` |
| `/Documents/BASIC/draw.bas` | рисование мышью, клавиши холста, сохранение в PNG |
| `/Documents/Lua/counter.lua` | тот же счётчик (Counter) на Lua |
| `/Documents/Lua/snake.lua` | змейка (Snake): холст, клавиши, таймер, звук |

### Угадай число

Программа для терминала: загадывает число, отвечает «Higher» (больше) или «Lower» (меньше) и своей функцией
ставит слово «try» в единственное или множественное число.

<!-- file: docs/sketches/o10-basic/guess.bas -->
```basic
#!/disk/System/Bin/basic
' O10 sketch 1: the console. Guess the number (the terminal, no windows).
' No line numbers; keywords in any case; ' and REM start a comment.

RANDOMIZE TIMER
secret = INT(RND * 100) + 1
tries = 0

PRINT "I'm thinking of a number from 1 to 100."
DO
  INPUT "Your guess: ", guess
  tries = tries + 1
  SELECT CASE guess
    CASE IS < secret: PRINT "Higher."
    CASE IS > secret: PRINT "Lower."
    CASE ELSE
      PRINT "You got it in "; tries; " "; Plural(tries, "try", "tries"); "!"
      EXIT DO
  END SELECT
LOOP

' functions and subroutines: their own names inside are local
FUNCTION Plural(n, one$, many$)
  IF n = 1 THEN RETURN one$
  RETURN many$
END FUNCTION
```

### Счётчик на Бейсике

Окно с полем, флажком, списком и холстом. Цикл `WAIT EVENT` разбирает события, пока окно не закрыто.

<!-- file: docs/sketches/o10-basic/counter.bas -->
```basic
#!/disk/System/Bin/basic
' O10 sketch 3: a window and ui elements. A counter with a field, a check box, a list and a canvas.
' An element is a value-handle (not a pointer); its properties go after a dot (.text, .value, .rows, .enabled).
' Events: the WAIT EVENT loop (variant "A" of the plan); Lua gets the same window layer in O11.

win = WINDOW("Counter", 320, 236, RESIZE)
lbl  = LABEL(win, 16, 16, 288, 20, "Pressed: 0")
who  = FIELD(win, 16, 44, 200, 24, "", "your name")
loud = CHECK(win, 224, 46, 80, 20, "loud")
hist = LIST(win, 16, 76, 288, 92, WIDE + TALL)
pic  = CANVAS(win, 16, 176, 120, 44, BOTTOM)          ' its own place (MV_UI_OWN): the program draws it
ok   = BUTTON(win, 144, 188, 76, 28, "Press", DEFAULT + BOTTOM + RIGHT)
quit = BUTTON(win, 228, 188, 76, 28, "Quit", CANCEL + BOTTOM + RIGHT)

n = 0
Bars

DO
  WAIT EVENT e                    ' e.kind, e.source, e.value; the window closed: e.kind = CLOSED
  SELECT CASE e.source
    CASE ok
      n = n + 1
      lbl.text = "Pressed: " & n
      ADDROW hist, IIF(who.text = "", "someone", who.text) & " pressed " & n
      IF loud.value THEN BEEP 880, 50
      Bars
    CASE hist
      IF e.kind = ENTERED THEN MSGBOX "Row", hist.rows(e.value)
  END SELECT
LOOP UNTIL e.kind = CLOSED OR e.source = quit

SUB Bars                          ' the picture in its own place: n bars
  CLS pic, RGB(240, 242, 246)
  FOR i = 0 TO MIN(n, 10) - 1
    BOX pic, 4 + i * 11, 40 - i * 3, 8, i * 3 + 2, RGB(70, 110, 200)
  NEXT
END SUB
```

![counter.bas после трёх нажатий](../img/ru/counter-bas.png)

### Счётчик на Lua

То же окно на Lua: описания — таблицы, события — обработчики и `mv.run()`.

<!-- file: docs/sketches/o11-lua/counter.lua -->
```lua
-- O11 sketch 1: the Counter of O10 (counter.bas) in Lua. Lua's way: tables with named fields, methods with ":",
-- event handlers (on_press …) and mv.run(); below, the same loop as BASIC's (mv.wait), to compare.
local mv = require "mv"

local win  = mv.window{ title = "Counter", w = 320, h = 236, resize = true }
local lbl  = win:label { x = 16, y = 16, w = 288, text = "Pressed: 0" }
local who  = win:field { x = 16, y = 44, w = 200, hint = "your name" }
local loud = win:check { x = 224, y = 46, w = 80, text = "loud" }
local hist = win:list  { x = 16, y = 76, w = 288, h = 92, wide = true, tall = true }
local pic  = win:canvas{ x = 16, y = 176, w = 120, h = 44, bottom = true }
local ok   = win:button{ x = 144, y = 188, w = 76, text = "Press", default = true, bottom = true, right = true }
local quit = win:button{ x = 228, y = 188, w = 76, text = "Quit", cancel = true, bottom = true, right = true }

local n = 0
local function bars()                       -- the picture in its own place: n bars
  pic:cls(mv.rgb(240, 242, 246))
  for i = 0, math.min(n, 10) - 1 do
    pic:box(4 + i * 11, 40 - i * 3, 8, i * 3 + 2, mv.rgb(70, 110, 200))
  end
end
bars()

function ok:on_press()
  n = n + 1
  lbl.text = "Pressed: " .. n
  hist:add((who.text ~= "" and who.text or "someone") .. " pressed " .. n)
  if loud.value then mv.beep(880, 50) end
  bars()
end
function hist:on_enter(row) mv.msgbox("Row", hist.rows[row]) end
function quit:on_press() win:close() end

mv.run()                                    -- events while at least one window is open

--[[ The same without handlers: a loop, like WAIT EVENT in BASIC (the "loop" variant):
repeat
  local e = mv.wait()                       -- e.kind, e.source, e.value
  if e.source == ok and e.kind == "pressed" then ... end
until e.kind == "closed" or e.source == quit
]]
```
