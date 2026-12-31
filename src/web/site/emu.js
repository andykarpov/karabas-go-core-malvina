// Malvina in the browser (О73): the disks, the pace, the picture, the keyboard and the mouse around malvina.wasm
import Malvina from './malvina.js';
import { Card, putFile } from './card.js';
import { Gm } from './gm.js';

// KeyboardEvent.code -> USB HID usage (as the board's keyboard sends it)
const HID = { Enter: 40, Escape: 41, Backspace: 42, Tab: 43, Space: 44, Minus: 45, Equal: 46, BracketLeft: 47, BracketRight: 48,
  Backslash: 49, IntlHash: 50, Semicolon: 51, Quote: 52, Backquote: 53, Comma: 54, Period: 55, Slash: 56, CapsLock: 57,
  PrintScreen: 70, ScrollLock: 71, Pause: 72, Insert: 73, Home: 74, PageUp: 75, Delete: 76, End: 77, PageDown: 78,
  ArrowRight: 79, ArrowLeft: 80, ArrowDown: 81, ArrowUp: 82, NumLock: 83, NumpadDivide: 84, NumpadMultiply: 85, NumpadSubtract: 86,
  NumpadAdd: 87, NumpadEnter: 88, NumpadDecimal: 99, IntlBackslash: 100, ContextMenu: 101,
  ControlLeft: 224, ShiftLeft: 225, AltLeft: 226, MetaLeft: 227, ControlRight: 228, ShiftRight: 229, AltRight: 230, MetaRight: 231 };
for (let i = 0; i < 26; i++) HID['Key' + String.fromCharCode(65 + i)] = 4 + i;
for (let i = 1; i <= 9; i++) { HID['Digit' + i] = 29 + i; HID['Numpad' + i] = 88 + i; }
HID.Digit0 = 39; HID.Numpad0 = 98;
for (let i = 1; i <= 12; i++) HID['F' + i] = 57 + i;

// a letter -> its keys: the US layout and, for Cyrillic, the places of the Russian one (Malvina's own layout must be the same)
const CHARS = new Map(), SHIFT = 225;
{
  const row = (from, s) => [...s].forEach((c, i) => { if (!CHARS.has(c)) CHARS.set(c, [from[i]]); }), up = (from, s) => [...s].forEach((c, i) => { if (!CHARS.has(c)) CHARS.set(c, [SHIFT, from[i]]); });
  const dig = [30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 45, 46], abc = Array.from({ length: 26 }, (_, i) => 4 + i), sym = [47, 48, 49, 51, 52, 53, 54, 55, 56];
  row(dig, '1234567890-='); up(dig, '!@#$%^&*()_+'); row(abc, 'abcdefghijklmnopqrstuvwxyz'); up(abc, 'ABCDEFGHIJKLMNOPQRSTUVWXYZ');
  row(sym, '[]\\;\'`,./'); up(sym, '{}|:"~<>?'); CHARS.set(' ', [44]); CHARS.set('\n', [40]);
  const ru = [..."qwertyuiop[]asdfghjkl;'zxcvbnm,.`"].map(c => CHARS.get(c)[0]);
  row(ru, 'йцукенгшщзхъфывапролджэячсмитьбюё'); up(ru, 'ЙЦУКЕНГШЩЗХЪФЫВАПРОЛДЖЭЯЧСМИТЬБЮЁ');
}

export async function gunzip(buf) {
  return new Uint8Array(await new Response(new Blob([buf]).stream().pipeThrough(new DecompressionStream('gzip'))).arrayBuffer());
}

// a disk of pieces: read when asked, kept (and written) in memory; wrote(k): told of a piece written
export class Disk {
  constructor(d, piece, get) { this.p = d.p; this.sectors = d.sectors; this.size = piece; this.get = get; this.have = new Map(); this.coming = new Map(); }
  load(k) {
    if (this.have.has(k)) return null;
    if (!this.p[k]) { this.have.set(k, new Uint8Array(this.size)); return null; }
    let c = this.coming.get(k);
    if (!c) {
      c = this.get(this.p[k]).then(b => { this.have.set(k, b); this.coming.delete(k); }, e => { this.coming.delete(k); throw e; });
      this.coming.set(k, c);
    }
    return c;
  }
  // null: all there; else a promise
  need(lba, n) {
    const w = [];
    for (let k = Math.floor(lba * 512 / this.size); k <= Math.floor((lba + n) * 512 - 1) / this.size; k++) { const c = this.load(k); if (c) w.push(c); }
    return w.length ? Promise.all(w) : null;
  }
  copy(write, lba, n, heap, at) {
    for (let o = lba * 512, e = o + n * 512; o < e;) {
      const k = Math.floor(o / this.size), i = o % this.size, l = Math.min(this.size - i, e - o), b = this.have.get(k);
      if (write) { b.set(heap.subarray(at, at + l), i); if (this.wrote) this.wrote(k); } else heap.set(b.subarray(i, i + l), at);
      at += l; o += l;
    }
  }
}

// the machine without a page: test/node.mjs uses it too. get(name): the unpacked bytes of files/<name>
export async function machine(m, get, opt = {}) {
  const disks = opt.disks || [new Disk(m.disk, m.piece, get), new Disk(m.sd2, m.piece, get)];
  const mod = { ...opt.module };
  const on = { read: null, wait: 0, error: null };
  mod.blk = (d, cmd, lba, n, at) => {
    const k = disks[d], w = cmd === 2;
    if (on.read && !w) on.read(d, lba, n);
    const c = n ? k.need(lba, n) : null;
    if (!c) { k.copy(w, lba, n, M.HEAPU8, at); return 0; }
    on.wait++;
    c.then(() => { k.copy(w, lba, n, M.HEAPU8, at); on.wait--; M._web_blk_done(0); },
      e => { on.wait--; if (on.error) on.error(e); M._web_blk_done(1); });
    return 1;
  };
  const [M, rom] = await Promise.all([Malvina(mod), get(m.rom)]);
  M.HEAPU8.set(rom, M._web_rom());
  M._web_init(m.disk.sectors, m.sd2.sectors, opt.speed ?? 8, opt.rtc ? M.stringToNewUTF8(opt.rtc) : 0);
  return { M, disks, on };
}

// el: canvas, typing (a field for a phone's keyboard); base: where disk.json is; files: the folder of the pieces. Called in a click: the sound may start
export async function page(el, base, say, files = base + 'files/') {
  let ctx = null, snd = null, gain = null;
  try { ctx = new AudioContext({ sampleRate: 48000, latencyHint: 'interactive' }); ctx.resume().catch(() => { }); } catch (e) { console.warn(e); }
  const sound = ctx?.audioWorklet?.addModule(new URL('./worklet.js', import.meta.url)).then(() => {
    snd = new AudioWorkletNode(ctx, 'malvina', { numberOfInputs: 0, outputChannelCount: [2] });
    gain = ctx.createGain(); snd.connect(gain).connect(ctx.destination);
  }).catch(e => console.warn(e));
  const man = await (await fetch(base + 'disk.json')).json();
  const get = async n => {
    for (let t = 0; ; t++) {
      try { const r = await fetch(files + n); if (!r.ok) throw new Error(r.status); return await gunzip(await r.arrayBuffer()); }
      catch (e) { if (t === 3) throw e; await new Promise(f => setTimeout(f, 500 << t)); }
    }
  };
  const sd2 = new Disk(man.sd2, man.piece, get), card = new Card(sd2, say);
  await card.open();
  const { M, disks, on } = await machine(man, get, { disks: [new Disk(man.disk, man.piece, get), sd2] });
  await sound;
  on.error = () => say('lost');
  { // the pieces of the start, eight at a time
    const q = man.boot.slice(); let done = 0;
    const next = async () => { while (q.length) { await disks[0].load(q.shift()); say('load', ++done / man.boot.length); } };
    await Promise.all(Array.from({ length: 8 }, next)).catch(() => say('lost'));
  }
  const cv = el.canvas, cx = cv.getContext('2d', { alpha: false });
  let img = [], last = 0, owed = 0, off = false, hold = false;   // hold: the machine waits for an instrument of the synth
  let slow = 0, undrawn = 0;
  const cost = [0, 0];                                  // ms: a frame of the machine, a picture
  const gm = new Gm(man.gm || {}, get, on => { hold = on; clearTimeout(slow); if (on) slow = setTimeout(() => say('music', true), 400); else say('music', false); });
  const post = b => snd.port.postMessage(b, [b.buffer]);
  const st = { frames: 0, shown: 0, cpu: 0, draw: 0 };
  function draw() {
    const at = M._web_picture(), w = M._web_width(), h = M._web_height();
    let y = M._web_first(), n = M._web_last() - y + 1;    // the rows that changed
    if (cv.width !== w || cv.height !== h) { cv.width = w; cv.height = h; img = []; }
    if (!img.length) { y = 0; n = h; }
    let i = img.find(i => i.at === at);                   // the program has two pictures, one after another
    if (!i) img.push(i = { at, d: new ImageData(new Uint8ClampedArray(M.HEAPU8.buffer, at, w * h * 4), w, h) });
    if (n > 0) cx.putImageData(i.d, 0, 0, 0, y, w, n);
  }

  // ---- input: a queue, a change of the buttons a frame
  const keys = [], held = new Set();
  let right = false, leaving = false, mq = [], btn = 0, sent = 0, want = null, wheel = 0, rel = [0, 0];
  const locked = () => document.pointerLockElement === cv;
  const place = e => { const r = cv.getBoundingClientRect(); return [Math.max(0, Math.min(cv.width - 1, Math.floor((e.clientX - r.left) * cv.width / r.width))), Math.max(0, Math.min(cv.height - 1, Math.floor((e.clientY - r.top) * cv.height / r.height)))]; };
  const bits = b => (b & 1) | (b & 2) | (b & 4);      // left, right, middle: the same bits as the machine's
  const key = (c, up) => { if (up ? held.delete(c) : !held.has(c) && held.add(c)) keys.push([c, up ? 1 : 0]); };
  const letgo = () => { for (const c of [...held]) key(c, true); btn = 0; mq.push({ b: 0 }); };
  function input() {
    while (keys.length && M._web_keys_free() > 4) { const [c, up, slow] = keys.shift(); M._web_key(c, up); if (slow) break; }
    const p = M._web_pointer();
    cv.style.cursor = p === -1 && !locked() ? '' : 'none';
    if (p === -2) return;                               // the last motion is still on its way
    let b = sent, dx = 0, dy = 0, any = false;
    while (mq.length) {                                 // up to the next change of the buttons
      const e = mq[0];
      if (e.b !== b && any) break;
      mq.shift();
      if (e.at) want = e.at;
      if (e.b !== b) { b = e.b; break; }
    }
    if (locked()) { [dx, dy] = rel; rel = [0, 0]; want = null; }
    else if (p !== -1 && want) { dx = want[0] - (p >> 16); dy = want[1] - (p & 0xFFFF); }
    if (dx || dy || b !== sent || wheel) { M._web_mouse(dx, dy, b, wheel); sent = b; wheel = 0; }
  }
  // chord: the keys one after another, let go the other way; one a frame (a program's queue in Malvina holds 16 events)
  const chord = (...c) => { for (const x of c) keys.push([x, 0, true]); for (const x of c.toReversed()) keys.push([x, 1, true]); };
  for (const t of [cv, el.typing]) {
    t.addEventListener('keydown', e => { const c = HID[e.code]; if (!c || e.isComposing) return; e.preventDefault(); if (!e.repeat) key(c, false); });
    t.addEventListener('keyup', e => { const c = HID[e.code]; if (c) { e.preventDefault(); key(c, true); } });
    t.addEventListener('blur', letgo);
  }
  // a phone's keyboard gives text, not keys: what changed in the field since the last time. The field always holds a
  // letter, so that Backspace has something to take
  let had = '.';
  const blank = () => { el.typing.value = had = '.'; el.typing.setSelectionRange(1, 1); };
  el.typing.addEventListener('focus', blank);
  el.typing.addEventListener('compositionend', () => setTimeout(blank));
  el.typing.addEventListener('input', e => {
    const v = el.typing.value; let p = 0;
    while (p < v.length && v[p] === had[p]) p++;
    for (let i = p; i < had.length; i++) chord(42);
    for (const c of v.slice(p)) { const k = CHARS.get(c); if (k) chord(...k); }
    had = v;
    if (!e.isComposing) blank();
  });
  cv.addEventListener('contextmenu', e => e.preventDefault());
  cv.addEventListener('pointerdown', e => {
    e.preventDefault(); if (document.activeElement !== el.typing) cv.focus();
    if (M._web_pointer() === -1 && !locked() && e.pointerType === 'mouse') { cv.requestPointerLock(); return; }
    cv.setPointerCapture(e.pointerId);
    btn = right && e.buttons === 1 ? 2 : bits(e.buttons); mq.push({ at: locked() ? null : place(e), b: btn });
  });
  const moved = e => {
    if (locked()) { rel[0] += e.movementX; rel[1] += e.movementY; }
    const b = right && e.buttons === 1 ? 2 : bits(e.buttons);
    // a press that began outside is not the machine's; a second button comes as a move
    if (b !== btn && btn) { btn = b; }
    mq.push({ at: locked() ? null : place(e), b: btn });
  };
  cv.addEventListener('pointermove', moved);
  cv.addEventListener('pointerup', e => { btn = bits(e.buttons); mq.push({ at: locked() ? null : place(e), b: btn }); if (right) say('right', right = false); });
  cv.addEventListener('pointercancel', letgo);
  cv.addEventListener('wheel', e => { e.preventDefault(); wheel -= Math.sign(e.deltaY); }, { passive: false });

  function tick(now) {
    if (off) return;
    requestAnimationFrame(tick);
    if (hold) { last = now; return; }
    owed = Math.min(owed + (last ? now - last : 0), 100);   // a hidden tab or a slow PC: not caught up
    last = now;
    let ran = 0;
    const t = performance.now();
    while (owed > 0 && !off && !hold) {
      input();
      const us = M._web_frame();
      const n = M._web_sound_take(), k = M._web_midi_take();
      if (snd && (n || k)) {
        const a = M._web_sound() >> 1, b = new Int16Array(M.HEAPU8.buffer).slice(a, a + 2 * n), q = M._web_midi() >> 2;
        const p = gm.frame(b, M.HEAPU32.slice(q, q + k));
        if (p) { hold = true; p.then(() => { hold = false; if (ctx.state === 'running') post(b); }); }
        else if (ctx.state === 'running') post(b);
      }
      if (!us) { off = true; break; }
      owed -= us / 1000; ran++;
      if (performance.now() - t > 40) { owed = 0; break; }
    }
    const t1 = performance.now();
    // a program that takes all the time there is: fewer pictures, the sound goes on
    const share = Math.min(6, Math.ceil(cost[1] / Math.max(1, 15.5 - cost[0])));
    if (ran) cost[0] += ((t1 - t) / ran - cost[0]) * .05;
    if ((undrawn += ran) >= share && undrawn) {
      draw(); st.shown++; undrawn = 0;
      const d = performance.now() - t1; cost[1] += (d - cost[1]) * .05; st.draw += d;
    }
    st.frames += ran; st.cpu += t1 - t;
    if (off) { say('off'); }
  }
  const run = () => { off = false; last = 0; owed = 0; cv.focus(); say('on'); requestAnimationFrame(tick); };
  document.addEventListener('visibilitychange', () => { if (document.hidden) { letgo(); card.save(); } else ctx?.resume().catch(() => { }); });
  addEventListener('pagehide', () => card.save());
  // Ctrl+W closes a window of Malvina, in the browser the page: asked, while Ctrl is held
  addEventListener('beforeunload', e => { if (!off && !leaving && (held.has(224) || held.has(228))) { e.preventDefault(); letgo(); } });
  return { M, man, disks, st, on, run, key, chord, card, gm,
    get sound() { return gain ? gain.gain.value > 0 : null; },
    set sound(v) { if (gain) gain.gain.value = v ? 1 : 0; ctx?.resume().catch(() => { }); },
    soundStat: () => new Promise(f => { if (!snd) return f(null); snd.port.onmessage = e => f({ ...e.data, state: ctx.state }); snd.port.postMessage('stat'); }),
    clock: () => ctx ? ctx.currentTime : 0,
    right(v) { right = v; },
    // a file of the PC into SD2:/Downloads: between the system's writes; the system then sees the card anew
    async put(file) {
      const data = new Uint8Array(await file.arrayBuffer());
      await card.all();
      for (let i = 0; on.wait || performance.now() - card.last < 700; i++) { if (i > 100) throw new Error('busy'); await new Promise(f => setTimeout(f, 100)); }
      const n = putFile(sd2, 'Downloads', file.name, data);
      M._web_sd2_changed();
      await card.save();
      return n;
    },
    async image() { await card.all(); return card.blob(); },
    async clear() { leaving = true; off = true; await card.clear(); location.reload(); },
    reset() { M._web_reset(); gm.reset(); if (off) run(); cv.focus(); } };
}
