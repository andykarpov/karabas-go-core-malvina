#!/usr/bin/env python3
"""О1.2 gdbtest, part 2: a raw RSP client. Ctrl+C while the kernel sleeps in the idle stop (ktest
sleeps a lot): the stop reply must name a thread that qfThreadInfo lists; then detach, and the
run goes on to its end.   ctrlc.py <emulator> <ktest.mvx> <port> <out dir>"""
import socket, subprocess, sys, time

emu, mvx, port, out = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
log = open(out + "/gdb_ctrlc_emu.txt", "w")
p = subprocess.Popen(["timeout", "120", emu, "--load", mvx, "--frames", "600", "--quiet", "--gdb", str(port)],
                     stdout=log, stderr=subprocess.DEVNULL)

def fail(msg):
    print("gdbtest ctrl+c: " + msg)
    p.kill()
    sys.exit(1)

s = None
for _ in range(50):
    try:
        s = socket.create_connection(("127.0.0.1", port)); break
    except OSError:
        time.sleep(0.1)
if not s: fail("no connection")
s.settimeout(20)
buf = b""

def packet():
    global buf
    while True:
        i = buf.find(b"$")
        j = buf.find(b"#", i)
        if i >= 0 and j >= 0 and len(buf) >= j + 3:
            body = buf[i + 1:j].decode(); buf = buf[j + 3:]
            return body
        d = s.recv(4096)
        if not d: fail("connection closed")
        buf += d

def cmd(c):
    s.sendall(b"$%s#%02x" % (c.encode(), sum(c.encode()) & 0xFF))
    return packet()

def threads():
    ids, r = [], cmd("qfThreadInfo")
    while r.startswith("m"):
        ids += [int(x, 16) for x in r[1:].split(",")]
        r = cmd("qsThreadInfo")
    return ids

cmd("qSupported")
idle = busy = 0
for k in range(200):                    # ktest runs ~0.3 s of host time: short stops, until it ends
    s.sendall(b"$c#63")
    time.sleep(0.0005)
    s.sendall(b"\x03")
    r = packet()
    if r.startswith("W"): break
    if not r.startswith("T05thread:"): fail("stop reply " + r)
    tid = int(r[10:].rstrip(";"), 16)
    if tid not in threads(): fail("thread %x of the stop is not in the thread list %s" % (tid, threads()))
    info = bytes.fromhex(cmd("qThreadExtraInfo,%x" % tid)).decode()
    if tid == 1: idle += 1
    else: busy += 1
    regs = cmd("g")
    if len(regs) != 144: fail("g: " + regs)
if r.startswith("W"): fail("ktest ended before 200 stops (%d idle, %d in tasks): too few stops to tell" % (idle, busy)) if idle + busy < 20 else None
if not idle: fail("never stopped in the idle (%d stops in tasks)" % busy)
if not r.startswith("W"): cmd("D")
s.close()
p.wait()
log.close()
if "KTEST END 0 WRONG" not in open(out + "/gdb_ctrlc_emu.txt").read(): fail("ktest did not finish after the detach")
print("gdbtest ctrl+c: %d stops in the idle, %d in tasks, all threads listed; detach: ktest ran on" % (idle, busy))
