// О73: putFile (site/card.js) on a real card image, judged by fsck.fat and mtools: fat.mjs <sd2.img> <work dir>
import fs from 'node:fs';
import { execFileSync } from 'node:child_process';
import { putFile } from '../site/card.js';
const [, , img, dir] = process.argv, P = 65536;
let bad = 0;
const ok = (c, s) => { console.log((c ? 'ok ' : '') + 'fat: ' + s + (c ? '' : ' WRONG')); if (!c) bad++; };
const run = (c, ...a) => { try { return execFileSync(c, a, { env: { ...process.env, MTOOLS_SKIP_CHECK: '1' }, encoding: 'buffer', maxBuffer: 1 << 28, stdio: ['ignore', 'pipe', 'pipe'] }); } catch (e) { return Buffer.from('FAILED ' + e.stdout + e.stderr); } };
const card = b => ({ size: P, sectors: b.length / 512, need() { }, load() { }, copy(w, lba, n, h, at) { if (w) b.set(h.subarray(at, at + n * 512), lba * 512); else h.set(b.subarray(lba * 512, (lba + n) * 512), at); } });
const rnd = n => { const b = new Uint8Array(n); let x = 7 + n; for (let i = 0; i < n; i++) { x = x * 1103515245 + 12345 >>> 0; b[i] = x >>> 16; } return b; };
function check(name, b, files) {
  const f = dir + '/fat.img'; fs.writeFileSync(f, b);
  const r = run('fsck.fat', '-n', '-v', f).toString();
  ok(!r.startsWith('FAILED') && !/wrong/i.test(r), name + ': fsck.fat' + (r.startsWith('FAILED') ? '\n' + r : ''));   // -n: its exit code says
  let same = 0; for (const [n, d] of files) if (Buffer.compare(run('mtype', '-i', f, '::/Downloads/' + n), Buffer.from(d)) === 0) same++; else console.log('  not the same: ' + n);
  ok(same === files.length, name + ': ' + same + ' of ' + files.length + ' files read back');
}
{
  const b = new Uint8Array(fs.readFileSync(img)), d = card(b), l = [];
  for (const [n, s] of [['a.txt', 5], ['Letter to a friend.text', 70000], ['Letter to a friend.text', 1], ['LETTER~1.TEX', 3], ['empty', 0], ['exactly thirteen.', 512], ['Письмо другу.txt', 1000], ['.hidden', 9], ['x'.repeat(200) + '.bin', 10], ['a/b:c?.txt', 11], ['big.dat', 3000000]]) l.push([putFile(d, 'Downloads', n, rnd(s)), rnd(s)]);
  ok(l[2][0] === 'Letter to a friend (2).text' && l[9][0] === 'a_b_c_.txt' && l[8][0].length === 110, 'names: ' + l[2][0] + ', ' + l[9][0]);
  for (let i = 0; i < 90; i++) { const s = i * 37; l.push([putFile(d, 'Downloads', 'file number ' + i + '.txt', rnd(s)), rnd(s)]); }
  check('a new folder, 101 files', b, l);
}
{ // a folder that mtools made, with files deleted from it: the holes are used, the rest stays
  const f = dir + '/fat0.img'; fs.copyFileSync(img, f); fs.writeFileSync(dir + '/one', rnd(40000)); run('mmd', '-i', f, '::/Downloads');
  for (let i = 0; i < 30; i++) run('mcopy', '-i', f, dir + '/one', '::/Downloads/made by mtools ' + i + '.bin');
  for (let i = 3; i < 30; i += 2) run('mdel', '-i', f, '::/Downloads/made by mtools ' + i + '.bin');
  const b = new Uint8Array(fs.readFileSync(f)), d = card(b), l = [];
  for (let i = 0; i < 30; i += 2) l.push(['made by mtools ' + i + '.bin', rnd(40000)]);
  for (let i = 0; i < 40; i++) l.push([putFile(d, 'Downloads', 'n' + i + ' a rather long name of a file.bin', rnd(3000 + i)), rnd(3000 + i)]);
  check('a folder with holes', b, l);
  const before = Buffer.from(b); let e = '';
  try { putFile(d, 'Downloads', 'huge', new Uint8Array(70e6)); } catch (x) { e = x.message; }
  ok(e === 'full' && Buffer.compare(before, Buffer.from(b)) === 0, 'no room: said, the card untouched');
  try { putFile(card(new Uint8Array(1 << 20)), 'Downloads', 'x', rnd(5)); e = ''; } catch (x) { e = x.message; }
  ok(e === 'format', 'not a FAT32 card: said');
}
process.exit(bad ? 1 : 0);
