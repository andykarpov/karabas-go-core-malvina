// Malvina in the browser (О73): the sound. Frames come by messages (Int16Array, 48 kHz stereo); the pace of the page and of
// the sound card differ a little: the reading speed follows how much waits (at most 0.5 % off)
const N = 24000, LEAST = 2880, MOST = 7200;     // half a second; 60 ms wait in the buffer, after a break more: up to 150 ms
registerProcessor('malvina', class extends AudioWorkletProcessor {
  constructor() {
    super();
    this.b = new Float32Array(2 * N); this.w = 0; this.r = 0; this.n = 0; this.on = false; this.gaps = 0; this.peak = 0; this.want = LEAST; this.when = [];
    this.port.onmessage = e => {
      if (e.data === 'stat') { this.port.postMessage({ gaps: this.gaps, peak: this.peak, wait: this.n, when: this.when }); this.peak = 0; return; }
      const s = e.data, k = s.length >> 1;
      if (this.n + k > N - 4) { this.r = this.w; this.n = 0; this.on = false; }     // far behind: anew
      const x = Math.floor(this.n - this.want - 4800);                              // over 100 ms too much (after a stall): dropped, else the sound stays late
      if (x > 0) { this.r = (this.r + x) % N; this.n -= x; }
      for (let i = 0; i < k; i++) { this.b[2 * this.w] = s[2 * i] / 32768; this.b[2 * this.w + 1] = s[2 * i + 1] / 32768; this.w = (this.w + 1) % N; }
      this.n += k;
    };
  }
  process(_, [out]) {
    const L = out[0], R = out[1] || out[0];
    if (!this.on && this.n >= this.want) this.on = true;
    if (!this.on) return true;
    const step = 1 + Math.max(-.005, Math.min(.005, (this.n - this.want) / this.want * .005));
    for (let i = 0; i < L.length; i++) {
      if (this.n < 3) { this.on = false; this.gaps++; if (this.when.length < 99) this.when.push(+currentTime.toFixed(2)); this.want = Math.min(MOST, this.want * 1.25); break; }
      const a = Math.floor(this.r), f = this.r - a, c = (a + 1) % N;
      const l = this.b[2 * a] + (this.b[2 * c] - this.b[2 * a]) * f, r = this.b[2 * a + 1] + (this.b[2 * c + 1] - this.b[2 * a + 1]) * f;
      L[i] = l; R[i] = r;
      const m = Math.max(Math.abs(l), Math.abs(r));
      if (m > this.peak) this.peak = m;
      this.r += step; this.n -= step;
      if (this.r >= N) this.r -= N;
    }
    return true;
  }
});
