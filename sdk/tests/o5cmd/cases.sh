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
