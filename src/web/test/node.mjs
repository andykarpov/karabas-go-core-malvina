// О73: the page's machine in Node. node.mjs <site> boot <frames> <boot.txt>   the disk's pieces the start reads, in order
//   node.mjs <site> frame <frames> <out.ppm> <rtc>   the picture after so many frames, the board's disk speed, no waits for pieces
//   node.mjs <site> late <frames> <out.ppm> <rtc>    the same machine, every piece coming later: it must get there too
import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
const [, , site, what, frames, out, rtc] = process.argv;
const { machine, gunzip } = await import(pathToFileURL(path.resolve(site, 'emu.js')));
const man = JSON.parse(fs.readFileSync(site + '/disk.json'));
const file = async n => { if (what === 'late') await new Promise(f => setTimeout(f, 2)); return gunzip(fs.readFileSync(site + '/files/' + n)); };
let log = '';
const { M, disks, on } = await machine(man, file, { speed: what === 'frame' ? 1 : 8, rtc, module: { print: s => { log += s + '\n'; }, printErr: s => { log += s + '\n'; } } });
const seen = new Set();
on.read = (d, lba, n) => { if (!d) for (let k = Math.floor(lba / 128); k <= Math.floor((lba + n - 1) / 128); k++) seen.add(k); };
if (what !== 'late') for (const d of disks) await Promise.all(d.p.map((_, k) => d.load(k)));
const t = performance.now();
for (let i = 0; i < +frames; i++) { if (!M._web_frame()) { console.log('stopped at', i, 'WRONG'); process.exit(1); } if (what === 'late') await new Promise(f => setTimeout(f, 1)); }
const ms = (performance.now() - t) / frames;
if (what === 'boot') fs.writeFileSync(out, [...seen].filter(k => man.disk.p[k]).join('\n') + '\n');
else {
  const at = M._web_picture(), w = M._web_width(), h = M._web_height(), rgb = Buffer.alloc(w * h * 3);
  for (let i = 0; i < w * h; i++) for (let k = 0; k < 3; k++) rgb[3 * i + k] = M.HEAPU8[at + 4 * i + k];
  fs.writeFileSync(out, Buffer.concat([Buffer.from('P6 ' + w + ' ' + h + ' 255\n'), rgb]));
}
if (/PANIC|CRASH/.test(log)) { console.log(log.slice(-600), 'WRONG'); process.exit(1); }
console.log(what + ': ' + frames + ' frames, ' + ms.toFixed(2) + ' ms each without a picture; pieces read ' + seen.size);
