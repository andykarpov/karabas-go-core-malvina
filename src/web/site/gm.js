// Malvina in the browser (О73.4): the board's MIDI synth. synth.js and an instrument are read when a note needs them; the machine waits
// for them, no note is lost
export class Gm {
  // files: number -> name in files/ (disk.json's gm); get(name): its unpacked bytes; wait(on): told when notes wait
  constructor(files, get, wait = () => { }) { this.files = files; this.get = get; this.wait = wait; this.S = null; this.early = []; this.coming = new Map(); this.dead = false; this.gen = 0; }
  load(f) {
    let c = this.coming.get(f);
    if (!c) {
      const n = this.files[f];
      c = (n ? this.get(n) : Promise.resolve(new Uint8Array(0))).catch(e => { console.warn('instrument', f, e); return new Uint8Array(0); });
      this.coming.set(f, c);
    }
    return c;
  }
  // pcm: Int16Array of this frame, changed in place; midi: Uint32Array. Done: null, else a promise
  frame(pcm, midi) {
    if (this.dead) return null;
    if (!this.S) {
      for (const e of midi) this.early.push(e & 255);
      if (!midi.some(e => (e & 0xF0) === 0x90)) return null;          // no note yet: nothing to read
      return this.open(pcm);
    }
    this.S.HEAPU32.set(midi, this.S._synth_events() >> 2);
    this.S.HEAP16.set(pcm, this.S._synth_pcm() >> 1);
    return this.go(pcm, midi.length);
  }
  go(pcm, n) {
    const S = this.S, f = S._synth_frame(pcm.length >> 1, n);
    if (f >= 0) return this.late(f, pcm, n);
    for (let w; (w = S._synth_wish()) >= 0;) this.load(w);
    const a = S._synth_pcm() >> 1;
    pcm.set(S.HEAP16.subarray(a, a + pcm.length));
    return null;
  }
  async late(f, pcm, n) {
    const S = this.S, gen = this.gen;
    this.wait(true);
    try {
      do {
        const b = await this.load(f), at = S._synth_room(b.length + 1);
        S.HEAPU8.set(b, at); S._synth_font(f, at, b.length); this.coming.delete(f);
        if (gen !== this.gen) return;                                 // the machine was reset meanwhile: its notes are gone
        f = S._synth_frame(pcm.length >> 1, n);
      } while (f >= 0);
      const a = S._synth_pcm() >> 1;
      pcm.set(S.HEAP16.subarray(a, a + pcm.length));
    } finally { this.wait(false); }
  }
  async open(pcm) {
    const gen = this.gen;
    this.wait(true);
    try { this.S = await (await import('./synth.js')).default(); this.S._synth_reset(); }
    catch (e) { console.warn(e); this.dead = true; return; }
    finally { this.wait(false); }
    if (gen !== this.gen) return;
    const m = Uint32Array.from(this.early); this.early = [];         // what came before, at once: 1024 at a time
    for (let i = 0; i < m.length; i += 1024) {
      const last = i + 1024 >= m.length, p = this.frame(last ? pcm : new Int16Array(0), m.subarray(i, i + 1024));
      if (p) await p;
    }
  }
  reset() { this.gen++; this.early = []; this.dead = false; if (this.S) this.S._synth_reset(); }
}
