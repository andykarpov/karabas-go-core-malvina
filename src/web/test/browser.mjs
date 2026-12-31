// О73: the page in browsers without a window: browser.mjs <site> <out>. PWCORE: the folder of playwright-core; BROWSERS=chromium,firefox
import fs from 'node:fs';
import http from 'node:http';
import path from 'node:path';
import { execFileSync } from 'node:child_process';
import { createRequire } from 'node:module';
const [, , site, out] = process.argv, home = process.env.HOME;
const core = process.env.PWCORE || home + '/Documents/Projects/Retrocomp/ZX-Spectrum/karabas-anykey/app/src/node_modules/playwright-core';
if (!fs.existsSync(core)) { console.log('browser: no playwright-core (PWCORE=...): not run'); process.exit(1); }
const pw = createRequire(import.meta.url)(core);
const cache = home + '/.cache/ms-playwright/';
const exe = { chromium: ['chromium-', ['chrome-linux64/chrome', 'chrome-linux/chrome']], firefox: ['firefox-', ['firefox/firefox']] };
const find = k => { for (const d of fs.readdirSync(cache).filter(x => x.startsWith(exe[k][0])).sort().reverse()) for (const f of exe[k][1]) if (fs.existsSync(cache + d + '/' + f)) return cache + d + '/' + f; };
let bytes = 0, bad = 0;
const type = { '.html': 'text/html', '.css': 'text/css', '.js': 'text/javascript', '.wasm': 'application/wasm', '.json': 'application/json' };
const srv = http.createServer((q, r) => {
  const f = path.join(site, path.normalize(decodeURIComponent(q.url.split('?')[0])).replace(/\/$/, '/index.html'));
  fs.readFile(f, (e, b) => { if (e) { r.writeHead(404); r.end(); return; } bytes += b.length; r.writeHead(200, { 'content-type': type[path.extname(f)] || 'application/octet-stream' }); r.end(b); });
}).listen(0, '127.0.0.1');
await new Promise(f => srv.on('listening', f));
const url = 'http://127.0.0.1:' + srv.address().port + '/';
const ok = (c, s) => { console.log((c ? 'ok ' : '') + s + (c ? '' : ' WRONG')); if (!c) bad++; };
const malvinaFonts = (asked, gm) => new Set(asked.filter(n => gm.includes(n))).size;
for (const kind of (process.env.BROWSERS || 'chromium,firefox').split(',')) {
  const b = await pw[kind].launch({ executablePath: find(kind) }), p = await (await b.newContext({ viewport: { width: 1000, height: 900 } })).newPage(), errs = [];
  p.on('pageerror', e => errs.push(e.message)); p.on('requestfailed', r => errs.push(r.url())); p.on('console', m => { if (m.type() === 'error') errs.push(m.text()); });
  bytes = 0;
  await p.goto(url);
  ok(bytes < 60000, kind + ': nothing big before the button: ' + bytes + ' bytes');
  const t = Date.now();
  await p.click('#mv-go');
  await p.waitForFunction(() => window.malvina && malvina.M._web_pointer() !== -1, null, { timeout: 90000 });
  await p.waitForTimeout(3000);
  console.log(kind + ': the desktop in ' + ((Date.now() - t - 3000) / 1000).toFixed(1) + ' s, ' + (bytes / 1e6).toFixed(1) + ' MB');
  const box = await p.locator('#mv-cv').boundingBox(), at = (x, y) => [box.x + x * box.width / 800, box.y + y * box.height / 600];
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
  const typed = async s => { for (const c of s) { const up = c >= 'A' && c <= 'Z' || c === '>' || c === '"' || c === '!'; if (up) await p.keyboard.down('Shift'); await p.keyboard.type(c, { delay: 25 }); if (up) await p.keyboard.up('Shift'); await p.waitForTimeout(25); } };
  await typed('echo Malvina 68000'); await p.keyboard.press('Enter'); await p.waitForTimeout(800);
  await p.screenshot({ path: out + '/' + kind + '-term.png' });
  const s = await p.evaluate(async () => { const a = { ...malvina.st }, t = performance.now(); await new Promise(f => setTimeout(f, 5000)); const b = malvina.st, n = b.frames - a.frames; return { hz: n * 1000 / (performance.now() - t), cpu: (b.cpu - a.cpu) / n, draw: (b.draw - a.draw) / (b.shown - a.shown) }; });
  ok(s.hz > 57 && s.hz < 63, kind + ': ' + s.hz.toFixed(1) + ' frames a second; the machine ' + s.cpu.toFixed(2) + ' ms, the picture ' + s.draw.toFixed(2) + ' ms');
  // a program for the bare machine takes the whole computer: no pointer of the system; the page's reset brings it back
  await typed('/disk/Programs/Demos/TechDemo.mvx'); await p.keyboard.press('Enter');
  await p.waitForTimeout(3000); await p.keyboard.press('Enter');        // its window: Start
  ok(await p.waitForFunction(() => malvina.M._web_pointer() === -1, null, { timeout: 20000 }).then(() => true, () => false), kind + ': the tech demo has the machine');
  const clock = () => p.evaluate(async () => (malvina.clock ? malvina.clock() : 0).toFixed(2));
  let demoAt = await clock();
  await p.waitForTimeout(6000); demoAt += ' .. ' + await clock();
  await p.screenshot({ path: out + '/' + kind + '-demo.png' });
  await p.click('#mv-reset');
  ok(await p.waitForFunction(() => malvina.M._web_pointer() >= 0, null, { timeout: 30000 }).then(() => true, () => false), kind + ': the reset brings the desktop');
  await p.waitForTimeout(6000);
  await p.mouse.click(...at(16, 12)); await p.waitForTimeout(1000);
  await p.mouse.click(...at(60, 160)); await p.waitForTimeout(3000);    // Switch off...
  await p.screenshot({ path: out + '/' + kind + '-off.png' });
  await p.keyboard.press('Escape'); await p.waitForTimeout(500);
  // the sound: a wav of the system through Play
  const term = async () => { await p.mouse.click(...at(316, 580)); await p.waitForTimeout(5000); }, line = async (s, w = 1500) => { await typed(s); await p.keyboard.press('Enter'); await p.waitForTimeout(w); };
  await term();
  await p.evaluate(() => malvina.soundStat());
  await line('/disk/Programs/Play.mvx /disk/System/Sounds/timer-gong.wav', 5000);
  const a = await p.evaluate(() => malvina.soundStat());
  ok(a && a.state === 'running' && a.peak > .01 && a.peak <= 1 && a.wait > 0, kind + ': the sound: ' + JSON.stringify(a));
  await p.screenshot({ path: out + '/' + kind + '-sound.png' });
  console.log(kind + ': breaks in the sound since the start: ' + a.gaps + ', at (s of the sound clock) ' + a.when + '; the demo ' + demoAt);   // a busy PC and the screenshots make some
  // only changed rows go to the canvas: it must be the whole picture all the same
  const diff = () => p.evaluate(() => { const M = malvina.M, at = M._web_picture(), w = M._web_width(), h = M._web_height(), c = document.getElementById('mv-cv').getContext('2d').getImageData(0, 0, w, h).data, m = M.HEAPU8; let n = 0; for (let i = 0; i < c.length; i++) if (c[i] !== m[at + i]) n++; return n; });
  let dn = 0; for (let i = 0; i < 12; i++) { await p.mouse.move(...at(60 + i * 50, 60 + i * 40)); await p.waitForTimeout(60); dn += await diff(); }
  ok(!dn, kind + ': the canvas is the whole picture, ' + dn + ' bytes differ');
  await p.click('#mv-full'); await p.waitForTimeout(1200);
  const fr = await p.evaluate(() => { const r = document.getElementById('mv-cv').getBoundingClientRect(); return { on: !!document.fullscreenElement, w: r.width, h: r.height, x: r.left, y: r.top, W: innerWidth, H: innerHeight }; });
  ok(fr.on && Math.abs(fr.w / fr.h - 4 / 3) < .01 && fr.w <= fr.W + 1 && fr.h <= fr.H + 1 && (fr.w > fr.W - 2 || fr.h > fr.H - 2), kind + ': the full screen keeps 4:3: ' + Math.round(fr.w) + 'x' + Math.round(fr.h) + ' of ' + fr.W + 'x' + fr.H);
  await p.mouse.move(fr.x + fr.w / 4 + 1, fr.y + fr.h / 2 + 1); await p.waitForTimeout(300);
  const fw = await where(); ok(Math.abs(fw[0] - 200) <= 2 && Math.abs(fw[1] - 300) <= 2, kind + ': the pointer in the full screen: ' + fw);
  await p.evaluate(() => document.exitFullscreen()); await p.waitForTimeout(800);
  // the keys the browser takes: Ctrl+W closes Play's window, then Terminal is in front again
  await p.click('#mv-keysb'); await p.waitForTimeout(200); await p.screenshot({ path: out + '/' + kind + '-keys.png' });
  await p.click('[data-k="224,26"]'); await p.waitForTimeout(1500);
  await p.screenshot({ path: out + '/' + kind + '-ctrlw.png' });
  // SD2: a file by the system, a file by the page, both there after the page is loaded anew
  await p.click('#mv-reset'); await p.waitForTimeout(6000); await term();
  await line('echo kept in this browser > /sd2/kept.txt');
  await p.click('#mv-cardb'); await p.waitForTimeout(200); await p.screenshot({ path: out + '/' + kind + '-card.png' });
  const [fc] = await Promise.all([p.waitForEvent('filechooser'), p.click('#mv-put')]);
  await fc.setFiles({ name: 'from the PC.txt', mimeType: 'text/plain', buffer: Buffer.from('hello from the PC\n') });
  await p.waitForFunction(() => document.getElementById('mv-note').textContent.includes('from the PC.txt'), null, { timeout: 15000 });
  await p.waitForTimeout(800); await p.evaluate(() => document.getElementById('mv-cv').focus());
  await line('cat "/sd2/Downloads/from the PC.txt"');
  await p.screenshot({ path: out + '/' + kind + '-put.png' });
  // a .mid of the PC: its first note reads the synth and one instrument, not before
  await line('');
  const asked = []; const see = r => asked.push(r.url().split('/').pop()); p.on('request', see);
  ok(await p.evaluate(() => !malvina.gm.S), kind + ': no note yet, no synth');
  const ev = [0, 0xC0, 73]; for (let i = 0; i < 36; i++) ev.push(0, 0x90, 60 + i % 12, 100, 0x83, 0x60, 0x80, 60 + i % 12, 0);
  ev.push(0, 0xFF, 0x2F, 0);
  const mid = Buffer.concat([Buffer.from('MThd'), Buffer.from([0, 0, 0, 6, 0, 0, 0, 1, 1, 0xE0]), Buffer.from('MTrk'), Buffer.from([0, 0, ev.length >> 8, ev.length & 255]), Buffer.from(ev)]);
  await p.click('#mv-cardb');
  const [fm] = await Promise.all([p.waitForEvent('filechooser'), p.click('#mv-put')]);
  await fm.setFiles({ name: 'flute.mid', mimeType: 'audio/midi', buffer: mid });
  await p.waitForFunction(() => document.getElementById('mv-note').textContent.includes('flute.mid'), null, { timeout: 15000 });
  await p.waitForTimeout(800); await p.evaluate(() => { document.getElementById('mv-cv').focus(); malvina.soundStat(); });
  await line('/disk/Programs/Play.mvx /sd2/Downloads/flute.mid', 6000);
  const mu = await p.evaluate(async () => ({ s: await malvina.soundStat(), gone: malvina.gm.coming.size, state: document.getElementById('mv-state').textContent }));
  await p.waitForTimeout(8000);
  const g8 = (await p.evaluate(() => malvina.soundStat())).gaps - mu.s.gaps;
  if (kind === 'chromium') ok(g8 < 2, kind + ': breaks in 8 s of music: ' + g8);   // Playwright's Firefox runs wasm slowly (its debugger)
  const one = await p.evaluate(() => malvina.man.gm[73]);
  ok(mu.s.peak > .01 && asked.includes('synth.wasm') && asked.includes(one) && malvinaFonts(asked, await p.evaluate(() => malvina.man.gm)) === 1 && /0\.\d/.test(mu.state), kind + ': a .mid sounds, one instrument read: ' + JSON.stringify(mu));
  await p.screenshot({ path: out + '/' + kind + '-mid.png' }); p.off('request', see);
  const q = await p.context().newPage(); await q.goto(url); await q.click('#mv-go');
  ok(await q.waitForFunction(() => document.getElementById('mv-note').textContent.length > 20, null, { timeout: 20000 }).then(() => true, () => false), kind + ': a second tab says that the card is taken');
  await q.close();
  const image = async () => { const [d] = await Promise.all([p.waitForEvent('download'), (async () => { await p.click('#mv-cardb'); await p.click('#mv-image'); })()]); const f = out + '/' + kind + '-sd2.img'; await d.saveAs(f); return f; };
  const inside = f => { try { return ['::/kept.txt', '::/Downloads/from the PC.txt'].map(n => execFileSync('mtype', ['-i', f, n], { env: { ...process.env, MTOOLS_SKIP_CHECK: '1' } }).toString().trim()).join('|'); } catch (e) { return 'mtools: ' + e.message; } };
  const start = async () => { await p.click('#mv-go'); await p.waitForFunction(() => window.malvina && malvina.M._web_pointer() !== -1, null, { timeout: 60000 }); await p.waitForTimeout(3000); };
  await p.reload(); await start();
  const f1 = await image(), got = inside(f1);
  ok(got === 'kept in this browser|hello from the PC', kind + ': SD2 after the page is loaded anew: ' + got);
  let fsck = 'ok'; try { execFileSync('fsck.fat', ['-n', f1]); } catch (e) { fsck = String(e.stdout); }
  ok(fsck === 'ok', kind + ': fsck.fat of that card: ' + fsck);
  p.on('dialog', d => d.accept());
  await p.click('#mv-cardb'); await Promise.all([p.waitForNavigation(), p.click('#mv-clear')]);
  await start();
  ok(inside(await image()).startsWith('mtools'), kind + ': the card cleared: the files are gone');
  ok(!errs.length, kind + ': errors: ' + errs.length + ' ' + errs.slice(0, 3).join(' | '));
  await b.close();
}
{ // a phone: touch, its keyboard (text without keys), no menus for a mouse
  const b = await pw.chromium.launch({ executablePath: find('chromium') }), p = await (await b.newContext({ viewport: { width: 390, height: 780 }, hasTouch: true, isMobile: true, deviceScaleFactor: 2 })).newPage(), errs = [];
  p.on('pageerror', e => errs.push(e.message));
  await p.goto(url); await p.tap('#mv-go');
  await p.waitForFunction(() => window.malvina && malvina.M._web_pointer() !== -1, null, { timeout: 60000 }); await p.waitForTimeout(3000);
  const box = await p.locator('#mv-cv').boundingBox(), tap = (x, y) => p.touchscreen.tap(box.x + x * box.width / 800, box.y + y * box.height / 600);
  await tap(316, 580); await p.waitForTimeout(5000);                  // Terminal
  await p.tap('#mv-kb'); await p.waitForTimeout(300);
  for (const s of ['echo Hi, ', 'phonn']) await p.evaluate(s => { const t = document.activeElement; for (const c of s) { t.value += c; t.dispatchEvent(new InputEvent('input', { data: c, inputType: 'insertText' })); } }, s);
  await p.waitForTimeout(600);
  await p.evaluate(() => { const t = document.activeElement; t.value = ''; t.dispatchEvent(new InputEvent('input', { inputType: 'deleteContentBackward' })); t.value += 'e!'; t.dispatchEvent(new InputEvent('input', { inputType: 'insertText' })); });
  await p.waitForTimeout(600); await p.keyboard.press('Enter'); await p.waitForTimeout(1000);
  await p.screenshot({ path: out + '/phone.png' });
  await p.evaluate(() => { const f = malvina.M._web_mouse; window.pressed = []; malvina.M._web_mouse = (x, y, b, w) => { pressed.push(b); f(x, y, b, w); }; });
  await p.tap('#mv-kb'); await p.tap('#mv-right'); await tap(600, 500); await p.waitForTimeout(800);
  await tap(600, 480); await p.waitForTimeout(500);
  const pr = await p.evaluate(() => pressed.filter((b, i) => b !== pressed[i - 1]).join(''));
  ok(/^0?2010$/.test(pr), 'phone: the right button, then the left one: ' + pr);
  ok(await p.getAttribute('#mv-right', 'aria-pressed') === 'false', 'phone: the right button is for one tap');
  await p.screenshot({ path: out + '/phone-right.png' });
  ok(await p.evaluate(() => document.documentElement.scrollWidth <= innerWidth), 'phone: the page is not wider than the screen');
  ok(!errs.length, 'phone: errors: ' + errs.length + ' ' + errs.slice(0, 3).join(' | '));
  await b.close();
}
srv.close();
process.exit(bad ? 1 : 0);
