#!/usr/bin/env python3
"""О6.2 o6files: the FAT16 image for Files.mvx and its list (the check's): the system fonts, /Programs/Files.mvx and
the terminal, files with fixed times at the top (as the sketch's), a hidden one of each kind (a dot, the FAT
attribute), /Documents with three, /big with 300 (the cost of a big folder).

  mkimg.py <image> <list out> <fonts dir> <files.mvx> <term.mvx> [<command.mvx> ...]

The list: "path<TAB>d|f<TAB>bytes<TAB>mtime<TAB>attr" a line, the paths under /disk."""
import os
import subprocess
import sys
import tempfile

T0 = 1796000000                         # 2026-11-30 ...; FAT keeps even seconds
TOP = [('dir', 'System'), ('dir', 'Programs'), ('dir', 'Documents'), ('dir', 'Пустая'), ('dir', 'big'),
       ('f', 'отчёт за декабрь 2026 года, окончательный вариант.txt', 12000), ('f', 'заметки.lua', 2100),
       ('f', 'hello.lua', 312), ('f', 'demo.sh', 128), ('f', 'картинка.png', 98000), ('f', 'readme.txt', 4000),
       ('f', 'список дел.txt', 900), ('f', 'обои.png', 480000), ('f', 'последний.txt', 0), ('f', 'Ёлка.txt', 10),
       ('f', 'ель.txt', 11), ('f', 'z.txt', 1), ('f', 'AUTORUN.MVX', 2000000), ('f', 'data.bin', 600)]
CONTENT = {                             # opened by the test (OS-API 61 ж): what they leave on the disk
    'hello.lua': "io.open('/disk/ran.txt', 'w'):write('lua ok'):close()\nprint('привет из Lua')\n".encode(),
    'demo.sh': 'echo sh ok > ran_sh.txt\necho готово\n'.encode(),
    'readme.txt': ('Malvina OS: файл readme.\n' * 40).encode(),
    'data.bin': bytes(k & 255 for k in range(600)),   # NUL at its start: not a text
}
DOCS = [('f', 'письмо.txt', 1500), ('f', 'план.txt', 3000), ('f', 'смета.lua', 700)]


def main():
    img, lst, fonts, files, term = sys.argv[1:6]
    bins = sys.argv[6:]                     # /System/Bin: lua.mvx, sh.mvx, cat.mvx
    env = dict(os.environ, TZ='UTC', MTOOLS_SKIP_CHECK='1')
    run = lambda *a: subprocess.run(a, check=True, env=env, stdout=subprocess.DEVNULL)
    if os.path.exists(img):
        os.remove(img)
    run('mkfs.fat', '-C', '-F', '16', '-n', 'O6FILES', img, '16384')
    out, dirs = [], []
    with tempfile.TemporaryDirectory() as t:
        root = os.path.join(t, 'root')
        os.mkdir(root)

        def put(path, size, when, attr=0, data=None):
            h = os.path.join(root, path)
            with open(h, 'wb') as f:
                f.write(data if data is not None else bytes((k * 7 + 3) & 255 for k in range(size)))
            os.utime(h, (when, when))
            out.append('%s\tf\t%d\t%d\t%d' % (path, os.path.getsize(h), when, 32 | (2 if attr else 0)))

        def mkdir(path, when):
            os.makedirs(os.path.join(root, path))
            dirs.append((path, when))
        for k, d in enumerate(('System', 'System/Fonts', 'System/Bin', 'Programs', 'Documents', 'Пустая', 'big')):
            mkdir(d, T0 - 86400 * (k + 1))
        for f in sorted(os.listdir(fonts)):
            if f.endswith('.mvf'):
                put('System/Fonts/' + f, 0, T0, data=open(os.path.join(fonts, f), 'rb').read())
        for b in bins:
            put('System/Bin/' + os.path.basename(b), 0, T0, data=open(b, 'rb').read())
        for src, name in ((files, 'Files.mvx'), (term, 'Terminal.mvx')):
            put('Programs/' + name, 0, T0, data=open(src, 'rb').read())
        for k, e in enumerate(TOP):
            if e[0] == 'f':
                put(e[1], e[2], T0 + 86400 * (k % 7) + 3600 * (k % 5) + 120 * k, data=CONTENT.get(e[1]))
        put('.config', 40, T0)
        put('secret.txt', 50, T0, attr=1)
        for k, e in enumerate(DOCS):
            put('Documents/' + e[1], e[2], T0 + 7200 * k)
        for k in range(300):
            put('big/f%03d.txt' % k, k, T0 + 60 * k)
        for path, when in sorted(dirs, key=lambda d: -d[0].count('/')):   # after their files
            os.utime(os.path.join(root, path), (when, when))
            out.append('%s\td\t0\t%d\t16' % (path, when))
        names = sorted(os.listdir(root))
        run('mcopy', '-s', '-m', '-i', img, *[os.path.join(root, n) for n in names], '::')
        run('mattrib', '-i', img, '+h', '::secret.txt')
    open(lst, 'w').write('\n'.join(out) + '\n')
    subprocess.run(['fsck.fat', '-n', img], check=True, stdout=subprocess.DEVNULL)


if __name__ == '__main__':
    main()
