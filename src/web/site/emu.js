// Malvina in the browser (О73): the disks, the pace, the picture, the keyboard and the mouse around malvina.wasm
import Malvina from './malvina.js';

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

export async function gunzip(buf) {
  return new Uint8Array(await new Response(new Blob([buf]).stream().pipeThrough(new DecompressionStream('gzip'))).arrayBuffer());
}

// a disk of pieces: read when asked, kept (and written) in memory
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
      if (write) b.set(heap.subarray(at, at + l), i); else heap.set(b.subarray(i, i + l), at);
      at += l; o += l;
    }
  }
}

// the machine without a page: test/node.mjs uses it too. get(name): the unpacked bytes of files/<name>
export async function machine(m, get, opt = {}) {
  const disks = [new Disk(m.disk, m.piece, get), new Disk(m.sd2, m.piece, get)];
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

// el: canvas, start (the veil with its button), state (a line of text); base: where files/ and disk.json are
export async function page(el, base, say) {
  const man = await (await fetch(base + 'disk.json')).json();
  const get = async n => {
    for (let t = 0; ; t++) {
      try { const r = await fetch(base + 'files/' + n); if (!r.ok) throw new Error(r.status); return await gunzip(await r.arrayBuffer()); }
      catch (e) { if (t === 3) throw e; await new Promise(f => setTimeout(f, 500 << t)); }
    }
  };
  const { M, disks, on } = await machine(man, get);
  on.error = () => say('lost');
  { // the pieces of the start, eight at a time
    const q = man.boot.slice(); let done = 0;
    const next = async () => { while (q.length) { await disks[0].load(q.shift()); say('load', ++done / man.boot.length); } };
    await Promise.all(Array.from({ length: 8 }, next)).catch(() => say('lost'));
  }
  const cv = el.canvas, cx = cv.getContext('2d', { alpha: false });
  let img = null, last = 0, owed = 0, off = false;
  const st = { frames: 0, shown: 0, cpu: 0, draw: 0 };
  function draw() {
    const at = M._web_picture(), w = M._web_width(), h = M._web_height();
    if (!img || img.width !== w || img.height !== h || img.data.buffer !== M.HEAPU8.buffer) {
      cv.width = w; cv.height = h;
      img = new ImageData(new Uint8ClampedArray(M.HEAPU8.buffer, at, w * h * 4), w, h);
    }
    cx.putImageData(img, 0, 0);
  }

  // ---- input: a queue, a change of the buttons a frame
  const keys = [], held = new Set();
  let mq = [], btn = 0, sent = 0, want = null, wheel = 0, rel = [0, 0];
  const locked = () => document.pointerLockElement === cv;
  const place = e => { const r = cv.getBoundingClientRect(); return [Math.max(0, Math.min(cv.width - 1, Math.floor((e.clientX - r.left) * cv.width / r.width))), Math.max(0, Math.min(cv.height - 1, Math.floor((e.clientY - r.top) * cv.height / r.height)))]; };
  const bits = b => (b & 1) | (b & 2) | (b & 4);      // left, right, middle: the same bits as the machine's
  const key = (c, up) => { if (up ? held.delete(c) : !held.has(c) && held.add(c)) keys.push([c, up ? 1 : 0]); };
  const letgo = () => { for (const c of [...held]) key(c, true); btn = 0; mq.push({ b: 0 }); };
  function input() {
    while (keys.length && M._web_keys_free() > 4) M._web_key(...keys.shift());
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
  cv.addEventListener('keydown', e => { const c = HID[e.code]; if (!c) return; e.preventDefault(); if (!e.repeat) key(c, false); });
  cv.addEventListener('keyup', e => { const c = HID[e.code]; if (c) { e.preventDefault(); key(c, true); } });
  cv.addEventListener('blur', letgo);
  cv.addEventListener('contextmenu', e => e.preventDefault());
  cv.addEventListener('pointerdown', e => {
    e.preventDefault(); cv.focus();
    if (M._web_pointer() === -1 && !locked() && e.pointerType === 'mouse') { cv.requestPointerLock(); return; }
    cv.setPointerCapture(e.pointerId);
    btn = bits(e.buttons); mq.push({ at: locked() ? null : place(e), b: btn });
  });
  const moved = e => {
    if (locked()) { rel[0] += e.movementX; rel[1] += e.movementY; }
    const b = bits(e.buttons);
    // a press that began outside is not the machine's; a second button comes as a move
    if (b !== btn && btn) { btn = b; }
    mq.push({ at: locked() ? null : place(e), b: btn });
  };
  cv.addEventListener('pointermove', moved);
  cv.addEventListener('pointerup', e => { btn = bits(e.buttons); mq.push({ at: locked() ? null : place(e), b: btn }); });
  cv.addEventListener('pointercancel', letgo);
  cv.addEventListener('wheel', e => { e.preventDefault(); wheel -= Math.sign(e.deltaY); }, { passive: false });

  function tick(now) {
    if (off) return;
    requestAnimationFrame(tick);
    owed = Math.min(owed + (last ? now - last : 0), 100);   // a hidden tab or a slow PC: not caught up
    last = now;
    let ran = 0;
    const t = performance.now();
    while (owed > 0 && !off) {
      input();
      const us = M._web_frame();
      if (!us) { off = true; break; }
      owed -= us / 1000; ran++;
      if (performance.now() - t > 40) { owed = 0; break; }
    }
    const t1 = performance.now();
    if (ran) { draw(); st.shown++; }
    st.frames += ran; st.cpu += t1 - t; st.draw += performance.now() - t1;
    if (off) { say('off'); }
  }
  const run = () => { off = false; last = 0; owed = 0; cv.focus(); say('on'); requestAnimationFrame(tick); };
  return { M, man, disks, st, on, run, key, reset() { M._web_reset(); if (off) run(); cv.focus(); } };
}
