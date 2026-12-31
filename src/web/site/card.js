// Malvina in the browser (О73): SD2, the card kept in this browser (IndexedDB), and a file put on it (FAT32)
const DB = 'malvina', ST = 'sd2';
const req = r => new Promise((f, g) => { r.onsuccess = () => f(r.result); r.onerror = () => g(r.error); });
const done = t => new Promise((f, g) => { t.oncomplete = () => f(); t.onerror = t.onabort = () => g(t.error || new Error('abort')); });

export class Card {
  // disk: a Disk of emu.js with the blank card; say(what): 'other' another tab has the card, 'nosave' it cannot be kept
  constructor(disk, say) { this.d = disk; this.say = say; this.dirty = new Set(); this.db = null; this.timer = 0; this.last = 0; this.busy = null; this.kept = false; }
  async open() {
    try {
      const mine = !navigator.locks || await new Promise(f => navigator.locks.request('malvina-sd2', { ifAvailable: true }, l => { f(!!l); return l ? new Promise(() => { }) : null; }));
      if (!mine) this.say('other');
      else {
        const o = indexedDB.open(DB, 1);
        o.onupgradeneeded = () => o.result.createObjectStore(ST);
        this.db = await req(o);
        const s = this.db.transaction(ST).objectStore(ST), [k, v] = await Promise.all([req(s.getAllKeys()), req(s.getAll())]);
        const m = v[k.indexOf('meta')];
        if (m && m.sectors === this.d.sectors && m.piece === this.d.size) {     // the card as it was; what it has not is zeros
          this.d.p = this.d.p.map(() => 0); this.d.have.clear();
          k.forEach((x, i) => { if (typeof x === 'number') this.d.have.set(x, v[i]); });
          this.kept = true;
        }
      }
    } catch (e) { console.warn(e); this.db = null; this.say('nosave'); }
    if (!this.kept) await this.all();                   // the first save writes the blank card too
    this.d.wrote = k => { this.dirty.add(k); this.last = performance.now(); if (this.db && !this.timer) this.timer = setTimeout(() => this.save(), 500); };
  }
  // what changed since the last time, in one transaction: the card is never half of two moments
  save() {
    clearTimeout(this.timer); this.timer = 0;
    if (!this.db || !this.dirty.size) return this.busy || Promise.resolve();
    const was = this.dirty, k = this.kept ? was : this.d.have.keys(), first = !this.kept;
    this.dirty = new Set(); this.kept = true;
    const back = e => { console.warn(e); for (const x of was) this.dirty.add(x); if (first) this.kept = false; this.say('nosave'); };
    try {
      const t = this.db.transaction(ST, 'readwrite'), s = t.objectStore(ST);
      for (const x of k) s.put(this.d.have.get(x), x);
      s.put({ sectors: this.d.sectors, piece: this.d.size }, 'meta');
      this.busy = done(t).catch(back);
    } catch (e) { back(e); this.busy = Promise.resolve(); }
    return this.busy;
  }
  blob() {
    const z = new Uint8Array(this.d.size), a = [];
    for (let k = 0; k < this.d.p.length; k++) a.push(this.d.have.get(k) || z);
    return new Blob(a, { type: 'application/octet-stream' });
  }
  async all() { await Promise.all(this.d.p.map((_, k) => this.d.p[k] ? this.d.load(k) : null)); }
  // forgotten here; the page starts anew after it
  async clear() {
    clearTimeout(this.timer); this.timer = 0; this.d.wrote = null;
    if (!this.db) return;
    await this.busy;
    const t = this.db.transaction(ST, 'readwrite'); t.objectStore(ST).clear(); await done(t);
  }
}

// a file into a folder of the card's root (made when it is not there); the name it got. Throws 'format', 'full'
export function putFile(disk, folder, name, data) {
  const SS = 512, sec = n => { const b = new Uint8Array(SS); disk.load(Math.floor(n * SS / disk.size)); disk.copy(false, n, 1, b, 0); return b; }, put = (n, b) => disk.copy(true, n, 1, b, 0);
  const dv = b => new DataView(b.buffer, b.byteOffset, b.length), str = b => String.fromCharCode(...b);
  let base = 0, b = sec(0);
  if (str(b.subarray(82, 87)) !== 'FAT32') { base = dv(b).getUint32(454, true); if (base && base < disk.sectors) b = sec(base); }
  const v = dv(b);
  if (str(b.subarray(82, 87)) !== 'FAT32' || v.getUint16(11, true) !== SS) throw new Error('format');
  const spc = b[13], nf = b[16], fsz = v.getUint32(36, true), root = v.getUint32(44, true), info = v.getUint16(48, true), f0 = base + v.getUint16(14, true), d0 = f0 + nf * fsz;
  const count = Math.floor((v.getUint32(32, true) - (d0 - base)) / spc), CL = spc * SS;
  const rd = (n, k, o, at) => { disk.need(n, k); disk.copy(false, n, k, o, at); }, wr = (n, k, o) => { disk.need(n, k); disk.copy(true, n, k, o, 0); };
  const fat = new Uint8Array(fsz * SS); rd(f0, fsz, fat, 0);
  const F = dv(fat), touched = new Set();
  const get = c => F.getUint32(4 * c, true) & 0x0FFFFFFF, set = (c, x) => { F.setUint32(4 * c, (F.getUint32(4 * c, true) & 0xF0000000 | x) >>> 0, true); touched.add(c >> 7); };
  let free = 0; for (let c = 2; c < count + 2; c++) if (!get(c)) free++;
  const chain = c => { const a = []; while (c >= 2 && c < count + 2 && a.length <= count) { a.push(c); c = get(c); } return a; };
  let from = 2;
  const alloc = n => { const a = []; if (n > free) throw new Error('full'); for (; a.length < n; from++) if (!get(from)) a.push(from); free -= n; a.forEach((c, i) => set(c, i + 1 < n ? a[i + 1] : 0x0FFFFFFF)); return a; };
  const cat = a => { const o = new Uint8Array(a.length * CL); a.forEach((c, i) => rd(d0 + (c - 2) * spc, spc, o, i * CL)); return o; };
  const putc = (a, o) => a.forEach((c, i) => { const x = new Uint8Array(CL); x.set(o.subarray(i * CL, (i + 1) * CL)); wr(d0 + (c - 2) * spc, spc, x); });
  const LFN = [1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30];
  const names = o => {                                  // [{name, short, first, dir}]
    const l = []; let lf = [];
    for (let i = 0; i + 32 <= o.length && o[i]; i += 32) {
      if (o[i] === 0xE5) { lf = []; continue; }
      if ((o[i + 11] & 0x3F) === 15) { const p = LFN.map(k => o[i + k] | o[i + k + 1] << 8), e = p.indexOf(0); lf.unshift(String.fromCharCode(...(e < 0 ? p : p.slice(0, e)))); continue; }
      const s = str(o.subarray(i, i + 8)).trimEnd(), x = str(o.subarray(i + 8, i + 11)).trimEnd(), sh = s + (x ? '.' + x : '');
      l.push({ short: sh, name: lf.join('') || sh, dir: !!(o[i + 11] & 16), first: (o[i + 20] | o[i + 21] << 8) * 65536 + (o[i + 26] | o[i + 27] << 8) });
      lf = [];
    }
    return l;
  };
  const has = (l, n) => l.find(e => e.name.toLowerCase() === n.toLowerCase() || e.short.toLowerCase() === n.toLowerCase());
  const now = new Date(), D = Math.max(0, now.getFullYear() - 1980) << 9 | now.getMonth() + 1 << 5 | now.getDate(), T = now.getHours() << 11 | now.getMinutes() << 5 | now.getSeconds() >> 1;
  const entry = (s, attr, first, size) => {             // s: 11 characters
    const e = new Uint8Array(32), w = dv(e);
    for (let i = 0; i < 11; i++) e[i] = s.charCodeAt(i);
    e[11] = attr; for (const [o, x] of [[14, T], [16, D], [18, D], [22, T], [24, D], [20, first >>> 16], [26, first & 0xFFFF]]) w.setUint16(o, x, true);
    w.setUint32(28, size, true); return e;
  };
  const add = (dir, n, attr, first, size) => {          // the long name's entries, then the short one, in a folder's clusters
    let a = chain(dir), o = cat(a), s, k = 1;
    const l = names(o), dot = n.lastIndexOf('.'), only = t => t.toUpperCase().replace(/[^A-Z0-9]/g, '');
    const ext = dot > 0 ? only(n.slice(dot + 1)).slice(0, 3) : '', st = only(dot > 0 ? n.slice(0, dot) : n) || 'FILE';
    do { const t = '~' + k++, h = st.slice(0, 8 - t.length) + t; s = [h.padEnd(8) + ext.padEnd(3), h + (ext ? '.' + ext : '')]; } while (l.some(e => e.short === s[1]));
    let sum = 0; for (let i = 0; i < 11; i++) sum = ((sum & 1) << 7) + (sum >> 1) + s[0].charCodeAt(i) & 255;
    const m = Math.ceil(n.length / 13), ents = [];
    for (let q = m; q; q--) {
      const e = new Uint8Array(32); e[0] = q | (q === m ? 64 : 0); e[11] = 15; e[13] = sum;
      LFN.forEach((p, i) => { const x = (q - 1) * 13 + i, c = x < n.length ? n.charCodeAt(x) : x === n.length ? 0 : 0xFFFF; e[p] = c & 255; e[p + 1] = c >> 8; });
      ents.push(e);
    }
    ents.push(entry(s[0], attr, first, size));
    let at = -1, end = 0;
    while (end < o.length && o[end]) end += 32;         // after the first empty entry nothing counts
    o.fill(0, end);
    for (let i = 0, run = 0; i < o.length; i += 32) { run = !o[i] || o[i] === 0xE5 ? run + 1 : 0; if (run === ents.length) { at = i - 32 * (run - 1); break; } }
    if (at < 0) {                                       // no room: the folder grows
      const g = alloc(Math.ceil((end + 32 * ents.length - o.length) / CL)), q = new Uint8Array(o.length + g.length * CL);
      set(a[a.length - 1], g[0]); q.set(o); o = q; a = a.concat(g); at = end;
    }
    ents.forEach((e, i) => o.set(e, at + 32 * i));
    return () => putc(a, o);
  };
  name = [...name.normalize('NFC')].map(c => c < ' ' || '\\/:*?"<>|'.includes(c) ? '_' : c).join('').replace(/[. ]+$/, '') || 'file';
  let dot = name.lastIndexOf('.'); if (dot < 1 || name.length - dot > 10) dot = name.length;
  let stem = name.slice(0, dot); const x = name.slice(dot);
  stem = stem.slice(0, 110 - x.length);
  const was = has(names(cat(chain(root))), folder), n = Math.ceil(data.length / CL), w = [];
  if (was && !was.dir) throw new Error('format');
  if (n + 4 + Math.ceil(800 / CL) > free) throw new Error('full');
  let dir = was?.first;
  if (!dir) {
    dir = alloc(1)[0];
    const o = new Uint8Array(CL); o.set(entry('.'.padEnd(11), 16, dir, 0), 0); o.set(entry('..'.padEnd(11), 16, 0, 0), 32); putc([dir], o);
    w.push(add(root, folder, 16, dir, 0));
  }
  const l = names(cat(chain(dir)));
  name = stem + x;
  for (let k = 2; has(l, name); k++) name = stem + ' (' + k + ')' + x;
  const a = alloc(n);
  putc(a, data);
  w.push(add(dir, name, 32, a[0] || 0, data.length));
  for (const s of touched) for (let c = 0; c < nf; c++) wr(f0 + c * fsz + s, 1, fat.subarray(s * SS, (s + 1) * SS));
  for (const f of w) f();
  if (info && info !== 0xFFFF) { const i = sec(base + info), q = dv(i); if (q.getUint32(0, true) === 0x41615252) { q.setUint32(488, free, true); q.setUint32(492, from, true); put(base + info, i); } }
  return name;
}
