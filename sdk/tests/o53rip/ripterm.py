"""О53, by hand, not in make check: what RIPterm 1.54 itself draws: ripterm.py <file.rip> <out.png>. It runs in DOSBox on an Xvfb of
   its own, the file comes over COM2 (a socket, 127.0.0.1). RIPterm is not ours and not here: unpack riptm154.zip into
   $RIPTERM_DIR/c/RT, its *.CHR into RT/FONTS, *.ICN *.HIC *.MSK into RT/ICONS. Needs dosbox, Xvfb, xdotool, import."""
import os, socket, subprocess, sys, tempfile, time
H = os.path.abspath(os.environ['RIPTERM_DIR'])
data = open(sys.argv[1], 'rb').read()
s = socket.socket(); s.bind(('127.0.0.1', 0)); s.listen(1); s.settimeout(20)
port = s.getsockname()[1]
conf = tempfile.NamedTemporaryFile('w', suffix='.conf', delete=False)
conf.write(f'''[sdl]
fullscreen=false
autolock=false
output=surface
[dosbox]
machine=vgaonly
memsize=16
[render]
aspect=false
scaler=none
[cpu]
core=auto
cycles=fixed 40000
[mixer]
nosound=true
[serial]
serial2=nullmodem server:127.0.0.1 port:{port} transparent:1 rxdelay:0
[ipx]
ipx=false
[autoexec]
mount c "{H}/c"
c:
cd RT
RIPTERM.EXE -nmzo
''')
conf.close()
d = f':{90 + os.getpid() % 400}'
x = subprocess.Popen(['Xvfb', d, '-screen', '0', '1024x768x24', '-nolisten', 'tcp'], stderr=subprocess.DEVNULL)
env = dict(os.environ, DISPLAY=d, HOME=H, SDL_VIDEODRIVER='x11')
time.sleep(0.7)
p = subprocess.Popen(['dosbox', '-conf', conf.name], env=env, stdout=open(H + '/db.log', 'w'), stderr=subprocess.STDOUT)
try:
    c, _ = s.accept()
    c.settimeout(0.2)
    def key(k):
        w = subprocess.run(['xdotool', 'search', '--name', 'DOSBox'], env=env, capture_output=True, text=True).stdout.split()[-1]
        subprocess.run(['xdotool', 'windowfocus', w], env=env); subprocess.run(['xdotool', 'keydown', k], env=env); time.sleep(0.15); subprocess.run(['xdotool', 'keyup', k], env=env)
        return w
    time.sleep(5)
    w = key('Return')
    time.sleep(1)
    got = b''
    def rd():
        global got
        try:
            while True:
                b = c.recv(1000)
                if not b: break
                got += b
        except (TimeoutError, socket.timeout): pass
    rd()
    for i in range(0, len(data), 64):
        c.sendall(data[i:i + 64]); time.sleep(64 / float(os.environ.get('CPS', '240')))
    c.sendall(b'\x1b[!')
    t = time.time()
    n0 = len(got)
    while time.time() - t < 15 and b'RIPSCRIP' not in got[n0:]: rd()      # it answers when all before is drawn
    time.sleep(0.5); rd()
    n1 = len(got)
    for st in os.environ.get('MOUSE', '').split():         # "x,y" press and hold, "u" let go, "p<file>" a picture, "k<key>"
        W = subprocess.run(['xdotool', 'search', '--name', 'DOSBox'], env=env, capture_output=True, text=True).stdout.split()[-1]
        X = lambda *a: subprocess.run(['xdotool', *a], env=env)
        if st == 'u': X('mouseup', '1')
        elif st[0] == 'p': subprocess.run(['import', '-window', W, st[1:]], env=env)
        elif st[0] == 'k': key(st[1:])
        elif st[0] == 'm':
            mx, my = st[1:].split(','); X('mousemove', '--window', W, '5', '5'); time.sleep(0.2); X('mousemove', '--window', W, mx, my)
        elif st == 'd': X('mousedown', '1')
        time.sleep(0.6); rd()
        print('step', st, got[n1:]); n1 = len(got)
    print('answers', got)
    subprocess.run(['import', '-window', w, sys.argv[2]], env=env)
finally:
    p.terminate(); p.wait(); x.terminate(); x.wait(); os.unlink(conf.name)
