// О73: the page in browsers without a window: browser.mjs <site> <out>. PWCORE: the folder of playwright-core; BROWSERS=chromium,firefox
import fs from 'node:fs';
import http from 'node:http';
import path from 'node:path';
import { createRequire } from 'node:module';
const [, , site, out] = process.argv, home = process.env.HOME;
const core = process.env.PWCORE || home + '/Documents/Projects/Retrocomp/ZX-Spectrum/karabas-anykey/app/src/node_modules/playwright-core';
if (!fs.existsSync(core)) { console.log('browser: no playwright-core (PWCORE=...): not run'); process.exit(1); }
const pw = createRequire(import.meta.url)(core);
const cache = home + '/.cache/ms-playwright/';
const exe = { chromium: ['chromium-', ['chrome-linux64/chrome', 'chrome-linux/chrome']], firefox: ['firefox-', ['firefox/firefox']] };
const find = k => { for (const d of fs.readdirSync(cache).filter(x => x.startsWith(exe[k][0])).sort().reverse()) for (const f of exe[k][1]) if (fs.existsSync(cache + d + '/' + f)) return cache + d + '/' + f; };
let bytes = 0, bad = 0;
const type = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm', '.json': 'application/json' };
const srv = http.createServer((q, r) => {
  const f = path.join(site, path.normalize(decodeURIComponent(q.url.split('?')[0])).replace(/\/$/, '/index.html'));
  fs.readFile(f, (e, b) => { if (e) { r.writeHead(404); r.end(); return; } bytes += b.length; r.writeHead(200, { 'content-type': type[path.extname(f)] || 'application/octet-stream' }); r.end(b); });
}).listen(0, '127.0.0.1');
await new Promise(f => srv.on('listening', f));
const url = 'http://127.0.0.1:' + srv.address().port + '/';
const ok = (c, s) => { console.log((c ? 'ok ' : '') + s + (c ? '' : ' WRONG')); if (!c) bad++; };
for (const kind of (process.env.BROWSERS || 'chromium,firefox').split(',')) {
  const b = await pw[kind].launch({ executablePath: find(kind) }), p = await (await b.newContext({ viewport: { width: 1000, height: 900 } })).newPage(), errs = [];
  p.on('pageerror', e => errs.push(e.message)); p.on('requestfailed', r => errs.push(r.url())); p.on('console', m => { if (m.type() === 'error') errs.push(m.text()); });
  bytes = 0;
  await p.goto(url);
  ok(bytes < 60000, kind + ': nothing big before the button: ' + bytes + ' bytes');
  const t = Date.now();
  await p.click('#go');
  await p.waitForFunction(() => window.malvina && malvina.M._web_pointer() !== -1, null, { timeout: 90000 });
  await p.waitForTimeout(3000);
  console.log(kind + ': the desktop in ' + ((Date.now() - t - 3000) / 1000).toFixed(1) + ' s, ' + (bytes / 1e6).toFixed(1) + ' MB');
  const box = await p.locator('#cv').boundingBox(), at = (x, y) => [box.x + x * box.width / 800, box.y + y * box.height / 600];
  const where = () => p.evaluate(() => { const v = malvina.M._web_pointer(); return [v >> 16, v & 0xFFFF]; });
  for (const [x, y] of [[100, 100], [700, 500], [5, 595], [400, 300]]) {
    await p.mouse.move(...at(x + .5, y + .5)); await p.waitForTimeout(200);
    const w = await where(); ok(Math.abs(w[0] - x) <= 1 && Math.abs(w[1] - y) <= 1, kind + ': the pointer goes to ' + x + ',' + y + ': ' + w);
  }
  await p.mouse.click(...at(16, 12)); await p.waitForTimeout(700);
  await p.screenshot({ path: out + '/' + kind + '-menu.png' });
  await p.keyboard.press('Escape'); await p.waitForTimeout(400);
  await p.mouse.click(...at(348, 580)); await p.waitForTimeout(500);    // the Dock
  await p.mouse.click(...at(316, 580)); await p.waitForTimeout(5000);   // Terminal
  const typed = async s => { for (const c of s) { const up = c >= 'A' && c <= 'Z'; if (up) await p.keyboard.down('Shift'); await p.keyboard.type(c, { delay: 25 }); if (up) await p.keyboard.up('Shift'); await p.waitForTimeout(25); } };
  await typed('echo Malvina 68000'); await p.keyboard.press('Enter'); await p.waitForTimeout(800);
  await p.screenshot({ path: out + '/' + kind + '-term.png' });
  const s = await p.evaluate(async () => { const a = { ...malvina.st }, t = performance.now(); await new Promise(f => setTimeout(f, 5000)); const b = malvina.st, n = b.frames - a.frames; return { hz: n * 1000 / (performance.now() - t), cpu: (b.cpu - a.cpu) / n, draw: (b.draw - a.draw) / (b.shown - a.shown) }; });
  ok(s.hz > 57 && s.hz < 63, kind + ': ' + s.hz.toFixed(1) + ' frames a second; the machine ' + s.cpu.toFixed(2) + ' ms, the picture ' + s.draw.toFixed(2) + ' ms');
  // a program for the bare machine takes the whole computer: no pointer of the system; the page's reset brings it back
  await typed('/disk/Programs/Demos/TechDemo.mvx'); await p.keyboard.press('Enter');
  await p.waitForTimeout(3000); await p.keyboard.press('Enter');        // its window: Start
  ok(await p.waitForFunction(() => malvina.M._web_pointer() === -1, null, { timeout: 20000 }).then(() => true, () => false), kind + ': the tech demo has the machine');
  await p.waitForTimeout(6000);
  await p.screenshot({ path: out + '/' + kind + '-demo.png' });
  await p.click('#reset');
  ok(await p.waitForFunction(() => malvina.M._web_pointer() >= 0, null, { timeout: 30000 }).then(() => true, () => false), kind + ': the reset brings the desktop');
  await p.waitForTimeout(6000);
  await p.mouse.click(...at(16, 12)); await p.waitForTimeout(1000);
  await p.mouse.click(...at(60, 160)); await p.waitForTimeout(3000);    // Switch off...
  await p.screenshot({ path: out + '/' + kind + '-off.png' });
  ok(!errs.length, kind + ': errors: ' + errs.length + ' ' + errs.slice(0, 3).join(' | '));
  await b.close();
}
srv.close();
process.exit(bad ? 1 : 0);
