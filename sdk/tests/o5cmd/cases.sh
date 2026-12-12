# О5.6 o5cmdhost: the cases, sourced by cmd.sh in an empty directory; $C: the commands built on the PC.
# t NAME COMMAND WANT [CODE]: COMMAND (bash, stdout and stderr together) must print WANT and end with CODE (0)
mk() { mkdir -p d/sub/deep && printf 'one\ntwo\nthree\n' > d/f.txt && printf 'x\n' > d/sub/g.txt && printf 'Hello\nworld\nhello again\n' > h.txt \
	&& printf 'no newline' > nn.txt && seq 50000 > big && printf '.\n' > d/.hid && touch -d '2026-12-06 10:20 UTC' d/f.txt; }
mk
# echo, cat, head, wc
t "echo"                    '$C/echo a  "b c"'                 'a b c'
t "echo: the new line"     '$C/echo a | od -c | head -1'       '0000000   a  \n'
t "echo -n"                 '$C/echo -n x; $C/echo -n'          'x'
t "cat files and -"         'echo mid | $C/cat d/sub/g.txt - nn.txt' $'x\nmid\nno newline'
t "cat -n"                  '$C/cat -n d/f.txt nn.txt'          $'     1\tone\n     2\ttwo\n     3\tthree\n     4\tno newline'
t "cat a missing file"      '$C/cat nope d/sub/g.txt'           $'cat: nope: no such file or directory\nx' 1
t "cat a directory"         '$C/cat d'                          'cat: d: is a directory' 1
t "cat bad option"          '$C/cat -z'                         $'cat: -z: bad option\nusage: cat [-n] [FILE...]' 2
t "head -n"                 '$C/head -n 2 d/f.txt'              $'one\ntwo'
t "head -N, two files"      '$C/head -1 d/f.txt h.txt'          $'==> d/f.txt <==\none\n\n==> h.txt <==\nHello'
t "head default 10"         'seq 30 | $C/head | $C/wc -l'       '     10'
t "-- ends the options"     'printf -- "-x\n" | $C/grep -- -x' '-x'
t "head -n0"                '$C/head -n0 d/f.txt'               ''
t "head bad number"         '$C/head -n x d/f.txt'              $'head: x: not a number of lines\nusage: head [-n N] [FILE...]' 2
t "head long line"          'head -c 100000 /dev/zero | tr "\0" a | $C/head -n 1 | $C/wc -c' ' 100000'
t "head stops the writer"   'seq 1000000 | $C/head -n 2'        $'1\n2'
t "wc"                      'printf "a b\nc\n" | $C/wc'         '      2       3       6'
t "wc -l files, total"      '$C/wc -l d/f.txt h.txt'            $'      3 d/f.txt\n      3 h.txt\n      6 total'
t "wc -wc"                  '$C/wc -wc nn.txt'                  '      2      10 nn.txt'
t "a reader gone: code 0"   '(trap "" PIPE; $C/cat big | $C/head -n 1; echo ${PIPESTATUS[0]})' $'1\n0'
t "a reader gone: quiet"    '$C/cat /dev/zero | $C/head -c 1 >/dev/null 2>&1; seq 100000 | $C/cat | $C/head -n 1' '1'
# ls
t "ls"                      '$C/ls d'                           $'f.txt\nsub'
t "ls -a"                   '$C/ls -a d'                        $'.hid\nf.txt\nsub'
t "ls files first, then dirs" '$C/ls h.txt d/sub d'             $'h.txt\n\nd:\nf.txt\nsub\n\nd/sub:\ndeep\ng.txt'
t "ls -l"                   '$C/ls -l d/f.txt'                  '-rw-r--r--        14 2026-12-06 10:20 d/f.txt'
t "ls -d"                   '$C/ls -d d'                        'd'
t "ls a missing one"        '$C/ls nope d/sub'                  $'ls: nope: no such file or directory\nd/sub:\ndeep\ng.txt' 1
# mkdir, rm
t "mkdir -p"                '$C/mkdir -p m/a/b && $C/ls m/a'    'b'
t "mkdir there already"     '$C/mkdir m'                        'mkdir: m: already exists' 1
t "mkdir -p there already"  '$C/mkdir -p m//a/'                 ''
t "mkdir -p through a file" '$C/mkdir -p h.txt/x'               'mkdir: h.txt: not a directory' 1
t "rm a directory"          '$C/rm m'                           'rm: m: is a directory (rm -r removes it)' 1
t "rm -r"                   '$C/rm -r m && $C/ls -d m'          'ls: m: no such file or directory' 1
t "rm -f missing"           '$C/rm -f nope'                     ''
t "rm missing"              '$C/rm nope'                        'rm: nope: no such file or directory' 1
# never "/" on the PC (a mutant would take it): a one-part absolute name that is not there stands for a volume's root
t "rm . .. and a root"      '$C/rm -r . d/.. /nonexistent-o5cmd' $'rm: .: not removed (. or ..)\nrm: d/..: not removed (. or ..)\nrm: /nonexistent-o5cmd: a volume\x27s root is not removed' 1
# cp, mv
t "cp a file"               '$C/cp d/f.txt c.txt && $C/cat c.txt' $'one\ntwo\nthree'
t "cp into a dir"           '$C/cp c.txt h.txt d/sub && $C/ls d/sub' $'c.txt\ndeep\ng.txt\nh.txt'
t "cp many, not a dir"      '$C/cp c.txt h.txt nn.txt'          'cp: nn.txt: not a directory' 1
t "cp a dir without -r"     '$C/cp d e'                         'cp: d: is a directory (cp -r copies it)' 1
t "cp -r"                   '$C/cp -r d e && $C/find e'         $'e\ne/.hid\ne/f.txt\ne/sub\ne/sub/c.txt\ne/sub/deep\ne/sub/g.txt\ne/sub/h.txt'
t "cp -r into itself"       '$C/cp -r d d/sub'                  'cp: d: a directory into itself' 1
t "cp the same file"        '$C/cp c.txt ./c.txt; $C/cat c.txt | $C/wc -l' $'cp: c.txt: the same file\n      3'
t "cp a dir named with /"   '$C/mkdir e2 && $C/cp -r d/sub/ e2 && $C/ls e2' 'sub'
t "cp the same file by .."  '$C/cp c.txt d/../c.txt; $C/wc -l c.txt' $'cp: c.txt: the same file\n      3 c.txt'
t "cp a big file"           '$C/cp big big2 && cmp big big2 && echo same' 'same'
t "mv a file"               '$C/mv big2 big3 && $C/ls big2 big3' $'ls: big2: no such file or directory\nbig3' 1
t "mv into a dir"           '$C/mv big3 c.txt e && $C/ls e'      $'big3\nc.txt\nf.txt\nsub'
t "mv a dir into itself"    '$C/mv e e/sub'                     'mv: e: a directory into itself' 1
t "mv a missing one"        '$C/mv nope e'                      'mv: nope: no such file or directory' 1
# grep
t "grep"                    '$C/grep ell h.txt'                 $'Hello\nhello again'
t "grep -i -n"              '$C/grep -in HELLO h.txt'           $'1:Hello\n3:hello again'
t "grep -v -c"              '$C/grep -vc ell h.txt'             '1'
t "grep files: names"       '$C/grep o h.txt d/f.txt'           $'h.txt:Hello\nh.txt:world\nh.txt:hello again\nd/f.txt:one\nd/f.txt:two'
t "grep -l"                 '$C/grep -l ne h.txt d/f.txt nn.txt' $'d/f.txt\nnn.txt'
t "grep -E"                 '$C/grep -E "^w|n$" h.txt'          $'world\nhello again'
t "grep a basic expression" '$C/grep "l\{2\}" h.txt'            $'Hello\nhello again'
t "grep -F"                 '$C/grep -F "l.o" h.txt; echo $?'   '1'
t "grep -Fi"                '$C/grep -Fi hello h.txt'           $'Hello\nhello again'
t "grep no newline at end"  '$C/grep line nn.txt'               'no newline'
t "grep -q"                 '$C/grep -q again h.txt'            ''
t "grep none"               '$C/grep zzz h.txt'                 '' 1
t "grep a missing file"     '$C/grep o nope h.txt'              $'grep: nope: no such file or directory\nh.txt:Hello\nh.txt:world\nh.txt:hello again' 2
t "grep stdin"              'printf "a\nb\n" | $C/grep b'       'b'
t "grep a bad expression"   '$C/grep "a\{" h.txt >/dev/null 2>&1; echo $?' '2'
# find
t "find"                    '$C/find d'                         $'d\nd/.hid\nd/f.txt\nd/sub\nd/sub/c.txt\nd/sub/deep\nd/sub/g.txt\nd/sub/h.txt'
t "find -name"              '$C/find d -name "*.txt"'           $'d/f.txt\nd/sub/c.txt\nd/sub/g.txt\nd/sub/h.txt'
t "find -iname -type"       '$C/find . -iname "H*" -type f'     $'./d/sub/h.txt\n./e/sub/h.txt\n./e2/sub/h.txt\n./h.txt'
t "find -type d -maxdepth"  '$C/find d -type d -maxdepth 1'     $'d\nd/sub'
t "find !"                  '$C/find d/sub ! -name "*.txt"'     $'d/sub\nd/sub/deep'
t "find a missing one"      '$C/find nope d/sub/deep'           $'find: nope: no such file or directory\nd/sub/deep' 1
t "find bad test"           '$C/find -size 1'                   $'find: -size: unknown test\nusage: find [PATH...] [-name P] [-iname P] [-type f|d] [-maxdepth N] [! TEST]' 2
t "find -type f"            '$C/find d -type f -maxdepth 1'     $'d/.hid\nd/f.txt'
# after the finds: a name that starts as another one is not inside it
t "cp -r to a longer name"  '$C/cp -r e2 e22 && $C/ls e22'      'sub'
# Cyrillic case (OS-API 59): grep -i, -Fi, find -iname
t "grep -i Cyrillic"        'printf "Привет\nПРИВЕТ\nпока\nёжик\n" > ru.txt && $C/grep -ci привет ru.txt && $C/grep -i ЁЖ ru.txt && $C/grep -Fic ПОКА ru.txt' $'2\nёжик\n1'
t "find -iname Cyrillic"    'mkdir -p rd && : > rd/Мир.txt && : > rd/ЯР.TXT && $C/find rd -iname "мир*" && $C/find rd -iname "яр.*"' $'rd/Мир.txt\nrd/ЯР.TXT'
# О9.6а: tail, more (not a terminal: as cat), touch, rmdir, pwd, basename, dirname, sleep, true, false
t "tail"                    'seq 30 > s30 && $C/tail s30 | $C/head -n 1 && $C/tail s30 | $C/wc -l' $'21\n     10'
t "tail -n, -N"             '$C/tail -n 2 d/f.txt && $C/tail -1 h.txt' $'two\nthree\nhello again'
t "tail no last newline"    '$C/tail -n 1 nn.txt; echo; $C/tail -n 2 nn.txt' $'no newline\nno newline'
t "tail -n +N"              '$C/tail -n +2 d/f.txt'             $'two\nthree'
t "tail -c, -c +N"          '$C/tail -c 4 d/f.txt; $C/tail -c +12 d/f.txt' $'ree\nee'
t "tail a pipe"             'seq 1000 | $C/tail -n 3'           $'998\n999\n1000'
t "tail a pipe, -c"         'printf "abcdef" | $C/tail -c 2; printf "ab" | $C/tail -c 5' 'efab'
t "tail a pipe, +N"         'seq 5 | $C/tail -n +4'             $'4\n5'
t "tail -n 0"               '$C/tail -n 0 d/f.txt; seq 3 | $C/tail -n 0' ''
t "tail a big file"         '$C/tail -n 2 big'                  $'49999\n50000'
t "tail across chunks"      '$C/tail -n 1200 big | $C/head -n 1' '48801'
t "tail two files"          '$C/tail -n 1 d/f.txt h.txt'        $'==> d/f.txt <==\nthree\n\n==> h.txt <==\nhello again'
t "tail an empty line last" 'printf "a\n\n" > el && $C/tail -n 1 el | od -c | head -1' '0000000  \n'
t "tail bad number"         '$C/tail -n x d/f.txt'              $'tail: x: not a number of lines\nusage: tail [-n N] [-c N] [-f] [FILE...]' 2
t "tail a missing file"     '$C/tail nope'                      'tail: nope: no such file or directory' 1
t "tail -f"                 'seq 3 > tf; ($C/tail -n 1 -f tf & p=$!; sleep 0.5; echo 4 >> tf; sleep 0.6; kill $p) 2>&1' $'3\n4'
t "tail -f cut shorter"     'seq 3 > tg; ($C/tail -n 1 -f tg & p=$!; sleep 0.5; echo x > tg; sleep 0.6; kill $p) 2>&1' $'3\ntail: tg: file truncated\nx'
t "more not a terminal"     '$C/more d/f.txt nn.txt | cat; echo; echo z | $C/more | cat' $'one\ntwo\nthree\nno newline\nz'
t "more a missing file"     '$C/more nope d/sub/g.txt | cat'   $'more: nope: no such file or directory\nx'
# Б3: less, not a terminal: as cat
t "less not a terminal"     '$C/less -N d/f.txt nn.txt | cat; echo; echo z | $C/less -S | cat' $'one\ntwo\nthree\nno newline\nz'
t "less a missing file, dir" '$C/less nope d d/sub/g.txt | cat'  $'less: nope: no such file or directory\nless: d: is a directory\nx'
t "less bad option"         '$C/less -x f'                     $'less: -x: bad option\nusage: less [-N] [-S] [FILE...]' 2
t "touch makes, keeps"      '$C/touch new.txt && $C/ls new.txt && $C/cat new.txt; $C/touch -c none.txt; $C/ls none.txt' $'new.txt\nls: none.txt: no such file or directory' 1
t "touch: the time now"     '$C/touch d/f.txt && [ $(( $(date +%s) - $(stat -c %Y d/f.txt) )) -lt 5 ] && echo yes' 'yes'
t "touch: the text kept"    '$C/touch d/f.txt && $C/cat d/f.txt' $'one\ntwo\nthree'
t "touch in a missing dir"  '$C/touch nodir/x'                  'touch: nodir/x: no such file or directory' 1
t "rmdir"                   'mkdir -p rr/a/b && $C/rmdir rr/a/b && $C/ls rr' 'a'
t "rmdir not empty"         'mkdir -p rr/a && : > rr/a/f && $C/rmdir rr/a' 'rmdir: rr/a: directory not empty' 1
t "rmdir a file"            '$C/rmdir h.txt'                    'rmdir: h.txt: not a directory' 1
t "rmdir -p"                'rm -f rr/a/f && mkdir -p rp/x/y && $C/rmdir -p rp/x/y/ && ls -d rp 2>&1 | head -c 2' 'ls'
t "rmdir -p stops"          'mkdir -p rq/x && : > rq/k && $C/rmdir -p rq/x; echo $?; ls rq' $'rmdir: rq: directory not empty\n1\nk'
t "pwd"                     'mkdir -p pw/q && cd pw/q && $C/pwd | sed "s|.*/||"' 'q'
t "basename"                '$C/basename /a/b/c.txt; $C/basename /a/b/c.txt .txt; $C/basename a/b/; $C/basename /; $C/basename .txt .txt' $'c.txt\nc\nb\n/\n.txt'
t "dirname"                 '$C/dirname /a/b/c; $C/dirname a/b/; $C/dirname b; $C/dirname /b; $C/dirname /; $C/dirname a//b' $'/a/b\na\n.\n/\n/\na'
t "basename usage"          '$C/basename'                       'usage: basename NAME [SUFFIX]' 2
t "true false"              '$C/true; echo $?; $C/false; echo $?' $'0\n1'
t "sleep"                   's=$(date +%s%N); $C/sleep 0.3; e=$(( ($(date +%s%N) - s) / 1000000 )); [ $e -ge 290 ] && [ $e -lt 900 ] && echo yes' 'yes'
t "sleep bad"               '$C/sleep x'                        $'sleep: x: not a number of seconds\nusage: sleep SECONDS' 2
# О9.6а part 2: sort, uniq, cut, tr, tee, seq, env, which, xargs
t "sort"                    'printf "b\nA\nc\na\nБ\nа\n" | $C/sort | tr "\n" " "' 'A a b c Б а '
t "sort -f"                 'printf "b\nA\nc\na\nБ\nа\n" | $C/sort -f | tr "\n" " "' 'A a b c а Б '
t "sort -r"                 'printf "b\na\nc\n" | $C/sort -r | tr "\n" " "' 'c b a '
t "sort -n"                 'printf "10\n9\n-2\n1.5\nx\n0.25\n-3.5\n" | $C/sort -n | tr "\n" " "' '-3.5 -2 x 0.25 1.5 9 10 '
t "sort -n -0, -nu"          'printf -- "-0\n 0\n" | $C/sort -n | tr "\n" "|"; printf "1.50\n1.5\n2\n" | $C/sort -nu | tr "\n" " "' ' 0|-0|1.50 2 '
t "sort -rn"                'printf "10\n9\n-2\n100\n" | $C/sort -rn | tr "\n" " "' '100 10 9 -2 '
t "sort -n fractions"       'printf "1.10\n1.9\n1.05\n" | $C/sort -n | tr "\n" " "' '1.05 1.10 1.9 '
t "sort -k -n"              'printf "z 3\na 10\nm 2\n" | $C/sort -k 2 -n | tr "\n" " "' 'm 2 z 3 a 10 '
t "sort -t -k N,N stable"   'printf "z:3:x\nq:2:b\nm:2:a\n" | $C/sort -t : -k 2,2 | tr "\n" " "' 'm:2:a q:2:b z:3:x '
t "sort -k blanks"          'printf "x    b\ny a\n" | $C/sort -k 2 | tr "\n" " "' 'y a x    b '
t "sort -u"                 'printf "b\na\nb\nB\n" | $C/sort -u | tr "\n" " "' 'B a b '
t "sort -fu first kept"     'printf "b\na\nB\n" | $C/sort -fu | tr "\n" " "' 'a b '
t "sort files, -o in place" 'printf "q\np\n" > so && printf "r\n" > sp && $C/sort -o so so sp && cat so | tr "\n" " "' 'p q r '
t "sort no newline, empty"  'printf "b\na" | $C/sort; printf "" | $C/sort' $'a\nb'
t "sort bad key"            '$C/sort -k 0'                      $'sort: 0: bad key\nusage: sort [-rnfu] [-t C] [-k N[,M]] [-o FILE] [FILE...]' 2
t "uniq"                    'printf "a\na\nb\na\n" | $C/uniq | tr "\n" " "' 'a b a '
t "uniq -c"                 'printf "a\na\nb\n" | $C/uniq -c'   $'      2 a\n      1 b'
t "uniq -d -u"              'printf "a\na\nb\nc\nc\n" | $C/uniq -d | tr "\n" " "; printf "a\na\nb\n" | $C/uniq -u' 'a c b'
t "uniq -i"                 'printf "Я\nя\nb\nB\n" | $C/uniq -i | tr "\n" " "' 'Я b '
t "uniq IN OUT"             'printf "a\na\n" > ui && $C/uniq ui uo && cat uo' 'a'
t "cut -f -d"               'printf "a:b:c:d\nnone\n" | $C/cut -d : -f 2,4' $'b:d\nnone'
t "cut -f N- -s"            'printf "a:b:c:d\nnone\n" | $C/cut -s -d : -f 3-' 'c:d'
t "cut -f tab, -M"          'printf "a\tb\tc\n" | $C/cut -f -2' $'a\tb'
t "cut -c UTF-8"            'printf "Привет\n" | $C/cut -c 2-4,6' 'ривт'
t "cut -b"                  'printf "abcdef\n" | $C/cut -b 1,3-4' 'acd'
t "cut bad list"            '$C/cut -f 0'                       $'cut: 0: bad list\nusage: cut -f LIST [-d C] [-s] | -c LIST | -b LIST [FILE...]' 2
t "cut no list"             '$C/cut -d :'                       'usage: cut -f LIST [-d C] [-s] | -c LIST | -b LIST [FILE...]' 2
t "tr ranges, Cyrillic"     'echo "Привет мир hello" | $C/tr "а-яa-z" "А-ЯA-Z"' 'ПРИВЕТ МИР HELLO'
t "tr classes pair"         'echo "ЁЛКА Ёж AB" | $C/tr "[:upper:]" "[:lower:]"' 'ёлка ёж ab'
t "tr SET2 shorter"         'echo abcd | $C/tr abcd xy'         'xyyy'
t "tr -d"                   'echo a1b2c3 | $C/tr -d "[:digit:]"' 'abc'
t "tr -cd"                  'echo "a1b2" | $C/tr -cd "0-9\n"'   '12'
t "tr -s"                   'echo "aabbccdd" | $C/tr -s a-c'    'abcdd'
t "tr -s SET2"              'echo "one  two   three" | $C/tr -s " " "\n"' $'one\ntwo\nthree'
t "tr -c translate"         'echo "ab-cd" | $C/tr -c "a-z\n" "_"' 'ab_cd'
t "tr escapes"              'printf "a\tb\\\\c\n" | $C/tr "\t\\\\" "x/"' 'axb/c'
t "tr octal"                'echo abc | $C/tr b "\101"'         'aAc'
t "tr usage"                '$C/tr a'                           'usage: tr [-cds] SET1 [SET2]' 2
t "tr backwards"            'echo a | $C/tr z-a x'              'tr: z-a: a range backwards' 1
t "tee"                     'echo hi | $C/tee t1 t2 && cat t1 t2' $'hi\nhi\nhi'
t "tee -a"                  'echo a > ta && echo b | $C/tee -a ta > /dev/null && cat ta' $'a\nb'
t "tee a bad file"          'echo x | $C/tee nodir/f t3; echo $?; cat t3' $'tee: nodir/f: no such file or directory\nx\n1\nx'
t "seq"                     '$C/seq 3 | tr "\n" " "; $C/seq 2 3 9 | tr "\n" " "; $C/seq 3 -1 1 | tr "\n" " "' '1 2 3 2 5 8 3 2 1 '
t "seq fractions"           '$C/seq 1 0.25 2 | tr "\n" " "; $C/seq -1.5 0.5 0 | tr "\n" " "' '1.00 1.25 1.50 1.75 2.00 -1.5 -1.0 -0.5 0.0 '
t "seq LAST's digits"       '$C/seq 1 1 2.5 | tr "\n" " "; $C/seq 0.5 1.75 | tr "\n" " "' '1 2 0.5 1.5 '
t "seq negative, empty"     '$C/seq -2 0 | tr "\n" " "; $C/seq 5 1' '-2 -1 0 '
t "seq zero step"           '$C/seq 1 0 3'                      'seq: 0: a step of zero' 1
t "seq bad"                 '$C/seq a'                          $'seq: a: not a number\nusage: seq [FIRST [STEP]] LAST' 2
t "env list"                '$C/env -i A=1 B=2 A=3'             $'B=2\nA=3'
t "env runs, -u"            'A=1 Z=2 $C/env -u A Q=3 $C/env | grep -E "^(A|Z|Q)=" | sort' $'Q=3\nZ=2'
t "env -i runs"             '$C/env -i X=1 /bin/sh -c "echo \$X; echo \${HOME:-none}"' $'1\nnone'
t "env not found"           '$C/env -i nosuch'                  'env: nosuch: not found' 127
t "env the code"            '$C/env $C/false; echo $?'          '1'
t "which"                   'PATH=/nope:$C $C/which ls cat | sed "s|$C|X|"; echo ${PIPESTATUS[0]}' $'X/ls\nX/cat\n0'
t "which none"              'PATH=$C $C/which nope ls | sed "s|$C|X|"; echo ${PIPESTATUS[0]}' $'X/ls\n1'
t "which a path"            '$C/which $C/ls ./nope | sed "s|$C|X|"; echo ${PIPESTATUS[0]}'   $'X/ls\n1'
t "xargs"                   'printf "a b\nc \"d e\" f\\\\ g\n" | $C/xargs' 'a b c d e f g'
t "xargs -n"                'printf "1 2 3 4 5\n" | $C/xargs -n 2 $C/echo n:' $'n: 1 2\nn: 3 4\nn: 5'
t "xargs -I"                'printf "x\n\n  y z \n" | $C/xargs -I @ $C/echo [@] @@' $'[x] xx\n[y z] y zy z'
t "xargs -t"                'echo a | $C/xargs -t $C/echo q 2>&1 | sed "s|^.*/echo|echo|"' $'echo q a\nq a'
t "xargs codes"             'echo a | $C/xargs $C/false; echo $?; echo a | $C/xargs nosuch; echo $?' $'123\nxargs: nosuch: not found\n127'
t "xargs empty input"       '$C/xargs $C/echo empty < /dev/null' ''
t "xargs many"              'seq 1000 | $C/xargs $C/echo | wc -l | tr -d " "; seq 1000 | $C/xargs $C/echo | tr " " "\n" | tail -1' $'8\n1000'
t "xargs quote open"        'echo "a \"b" | $C/xargs $C/echo' 'xargs: stdin: a quote not closed' 1
# О9.6а part 3: du, cmp, diff, hexdump
mkdir -p dt/x/y && head -c 3000 /dev/zero > dt/a && head -c 100 /dev/zero > dt/x/b && head -c 2048 /dev/zero > dt/x/y/c
t "du"                      '$C/du dt'                          $'2\tdt/x/y\n3\tdt/x\n6\tdt'
t "du -b -a"                '$C/du -b -a dt'                    $'3000\tdt/a\n100\tdt/x/b\n2048\tdt/x/y/c\n2048\tdt/x/y\n2148\tdt/x\n5148\tdt'
t "du -s -h, a file"        '$C/du -s -h dt; $C/du -b dt/a'     $'5.1K\tdt\n3000\tdt/a'
t "du -d 1"                 '$C/du -d 1 dt'                     $'3\tdt/x\n6\tdt'
t "du -h big"               'head -c 12000000 /dev/zero > dh && $C/du -h dh; head -c 1048576 /dev/zero > dh && $C/du -h dh' $'12M\tdh\n1.0M\tdh'
t "du a missing one"        '$C/du nope dt/x/b'                 $'du: nope: no such file or directory\n1\tdt/x/b' 1
t "du -s -a"                '$C/du -s -a dt'                    'usage: du [-sahb] [-d N] [PATH...]' 2
printf 'abc\nde' > c1 && printf 'abc\ndf' > c2 && printf 'abc' > c3
t "cmp same"                '$C/cmp c1 c1'                      ''
t "cmp differ"              '$C/cmp c1 c2'                      'c1 c2 differ: byte 6, line 2' 1
t "cmp EOF"                 '$C/cmp c1 c3; $C/cmp c3 c1'        $'cmp: EOF on c3 after byte 3\ncmp: EOF on c3 after byte 3' 1
t "cmp -l"                  'printf "axcy" > c4 && printf "abcd" > c5 && $C/cmp -l c4 c5' $'2 170 142\n4 171 144' 1
t "cmp -s"                  '$C/cmp -s c1 c2; echo $?; $C/cmp -s c1 c1; echo $?' $'1\n0'
t "cmp stdin, missing"      '$C/cmp - c1 < c1; echo $?; $C/cmp c1 nope' $'0\ncmp: nope: no such file or directory' 2
t "cmp usage"               '$C/cmp c1'                         'usage: cmp [-l | -s] FILE1 FILE2' 2
printf 'a\nb\nc\nd\ne\nf\ng\nh\n' > d1 && printf 'a\nB\nc\nd\ne\nf\ng\nh\ni\n' > d2
t "diff same"               '$C/diff d1 d1'                     ''
t "diff normal"             '$C/diff d1 d2'                     $'2c2\n< b\n---\n> B\n8a9\n> i' 1
t "diff a d"                'printf "x\ny\nz\n" > d3 && printf "y\n" > d4 && $C/diff d3 d4; $C/diff d4 d3' $'1d0\n< x\n3d1\n< z\n0a1\n> x\n1a3\n> z' 1
t "diff ranges"             'printf "1\n2\n3\n4\n" > d5 && printf "1\nx\ny\nz\n4\n" > d6 && $C/diff d5 d6' $'2,3c2,4\n< 2\n< 3\n---\n> x\n> y\n> z' 1
t "diff -u"                 '$C/diff -u d1 d2'                  $'--- d1\n+++ d2\n@@ -1,8 +1,9 @@\n a\n-b\n+B\n c\n d\n e\n f\n g\n h\n+i' 1
t "diff -U 1, two hunks"    '$C/diff -U 1 d1 d2'                $'--- d1\n+++ d2\n@@ -1,3 +1,3 @@\n a\n-b\n+B\n c\n@@ -8 +8,2 @@\n h\n+i' 1
t "diff -u empty"           ': > e0 && $C/diff -u e0 d4; $C/diff -u d4 e0' $'--- e0\n+++ d4\n@@ -0,0 +1 @@\n+y\n--- d4\n+++ e0\n@@ -1 +0,0 @@\n-y' 1
t "diff no newline"         '$C/diff c1 c2'                     $'2c2\n< de\n\\ No newline at end of file\n---\n> df\n\\ No newline at end of file' 1
t "diff newline only"       'printf "a" > n1 && printf "a\n" > n2 && $C/diff n1 n2' $'1c1\n< a\n\\ No newline at end of file\n---\n> a' 1
t "diff -i -q"              '$C/diff -i d1 d2; $C/diff -q d1 d2; printf "Я\n" > i1; printf "я\n" > i2; $C/diff -i i1 i2' $'8a9\n> i\nFiles d1 and d2 differ'
t "diff patches"            'seq 300 > p1 && seq 300 | sed "50d;120s/.*/x/;200a\\
new" > p2 && $C/diff -u p1 p2 > pp; cp p1 p3 && patch -s p3 pp && cmp p2 p3 && $C/diff p1 p2 | grep -c "^[<>]"' '4'
t "diff stdin, missing"     'printf "a\n" | $C/diff - n2; echo $?; $C/diff n2 nope' $'0\ndiff: nope: no such file or directory' 2
t "hexdump"                 'printf "Hello, world!\n\0\1\2" > hx && (cat hx; head -c 64 /dev/zero; printf end) > hy && $C/hexdump hy' '00000000  48 65 6c 6c 6f 2c 20 77  6f 72 6c 64 21 0a 00 01  |Hello, world!...|
00000010  02 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00  |................|
00000020  00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00  |................|
*
00000050  00 65 6e 64                                       |.end|
00000054'
t "hexdump -v"              '$C/hexdump -v hy | wc -l | tr -d " "' '7'
t "hexdump -s -n"           '$C/hexdump -C -s 7 -n 5 hx; cat hx | $C/hexdump -s 0x10 -n 1K' $'00000007  77 6f 72 6c 64                                    |world|\n0000000c\n00000010  02                                                |.|\n00000011'
t "hexdump empty, files"    ': | $C/hexdump; printf ab > h1; printf cd > h2; $C/hexdump h1 h2' $'00000000  61 62 63 64                                       |abcd|\n00000004'
t "hexdump bad"             '$C/hexdump -n x hx'                $'hexdump: x: not a number\nusage: hexdump [-Cv] [-s OFFSET] [-n LENGTH] [FILE...]' 2
t "hexdump high bytes"      'printf "\176\177\200\377" | $C/hexdump' $'00000000  7e 7f 80 ff                                       |~...|\n00000004'
t "diff minimal"            'echo adcaabedccacdbdeeabeeceadcacdcdabcaa | fold -w 1 > m1 && echo adcaabedccacdbydeabeyecezdcacddaabcaa | fold -w 1 > m2 && $C/diff m1 m2 | grep -c "^[<>]"; diff m1 m2 | grep -c "^[<>]"' $'7\n7'
