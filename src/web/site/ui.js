// Malvina in the browser (О73): the page's buttons. The words are the page's own: <script type=application/json id=mv-text>
import { page } from './emu.js';
const $ = i => document.getElementById('mv-' + i), T = JSON.parse($('text').textContent), { base = './', files } = $('text').dataset;
const root = $('emu'), cv = $('cv'), typing = $('typing');
let m = null;
const show = (i, v) => { for (const e of [].concat(i)) $(e).hidden = !v; };
const note = s => { $('note').textContent = s || ''; };
const say = (what, x) => {
  if (what === 'load') $('msg').textContent = T.load.replace('%', Math.round(x * 100) + ' %');
  if (what === 'on') { show('veil', false); $('veil').style.background = ''; show(['dot', 'sound', 'keysb', 'cardb', 'reset', 'kb', 'right'], true); }
  if (what === 'off') { show(['veil', 'go'], true); show('dot', false); $('msg').textContent = T.off; }
  if (what === 'music') $('state').textContent = x ? T.music : 'Malvina ' + m.man.show;
  if (what === 'right') $('right').setAttribute('aria-pressed', x);
  if (['lost', 'other', 'nosave'].includes(what)) note(T[what]);
};
const menu = i => { for (const k of ['keys', 'card']) show(k, k === i && $(k).hidden); };
$('go').onclick = async () => {
  show('go', false);
  if (m) { m.reset(); return; }
  $('msg').textContent = T.load.replace('%', '');
  try { m = window.malvina = await page({ canvas: cv, typing }, base, say, files); $('state').textContent = 'Malvina ' + m.man.show; m.run(); if (m.sound === null) show('sound', false); }
  catch (e) { console.error(e); show('go', true); $('msg').textContent = T.fail + ' ' + e.message; }
};
$('sound').onclick = () => { m.sound = !m.sound; $('sound').textContent = m.sound ? T.sound_on : T.sound_off; cv.focus(); };
$('keysb').onclick = () => menu('keys');
$('cardb').onclick = () => menu('card');
$('keys').onclick = e => { const k = e.target.dataset.k; if (k) { m.chord(...k.split(',').map(Number)); menu(''); cv.focus(); } };
$('reset').onclick = () => { menu(''); m.reset(); };
$('right').onclick = () => { const v = $('right').getAttribute('aria-pressed') !== 'true'; m.right(v); say('right', v); };
// a phone's keyboard: an unseen field over the screen has the focus
$('kb').onpointerdown = e => e.preventDefault();                // the field keeps its focus till the click
$('kb').onclick = () => { if (document.activeElement === typing) typing.blur(); else typing.focus({ preventScroll: true }); };
$('full').onclick = async () => {
  const touch = matchMedia('(pointer: coarse)').matches, el = touch ? root : $('scr');
  if (document.fullscreenElement) { await document.exitFullscreen(); return; }
  if (el.requestFullscreen) { try { await el.requestFullscreen(); navigator.keyboard?.lock?.().catch(() => { }); } catch { root.classList.toggle('mv-big'); } }
  else root.classList.toggle('mv-big');                         // an iPhone has no full screen for a page
  if (!touch) cv.focus();
};
$('put').onclick = () => { menu(''); $('file').click(); };
$('file').onchange = async () => {
  const f = $('file').files[0]; $('file').value = '';
  if (!f) return;
  try { note(T.putting); const n = await m.put(f); note(T.put.replace('%', () => n)); } catch (e) { console.warn(e); note(T['put_' + e.message] || T.put_format); }
  cv.focus();
};
$('image').onclick = async () => {
  menu(''); const a = document.createElement('a');
  a.href = URL.createObjectURL(await m.image()); a.download = 'malvina-sd2.img'; a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 60000); cv.focus();
};
$('clear').onclick = () => { menu(''); if (confirm(T.clear)) m.clear(); };
document.addEventListener('pointerdown', e => { if (!e.target.closest('.mv-menu, #mv-keysb, #mv-cardb')) menu(''); });
