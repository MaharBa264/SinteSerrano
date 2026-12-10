import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import test from 'node:test';
import { serranaFrame, mountSerrana } from '../../web/editor/serrana.mjs';

test('cada compás tiene su ciclo y sus acentos', () => {
  for (const [meter, eighths, cycle, expected] of [
    ['3/4', 6, 288, [0, 2, 4]],
    ['6/8', 6, 288, [0, 3]],
    ['2/4', 4, 192, [0, 2]],
  ]) {
    const observed = Array.from({ length: eighths }, (_, i) => serranaFrame(48 * i, meter))
      .filter(frame => frame.pulse === 18)
      .map(frame => frame.eighth);
    assert.deepEqual(observed, expected);
    assert.deepEqual(serranaFrame(cycle, meter), serranaFrame(0, meter));
    assert.equal(serranaFrame(18, meter).pulse, 0);
  }
  assert.notDeepEqual(serranaFrame(192, '2/4'), serranaFrame(192, '3/4'));
});

test('vectores de fase y pausa visual', () => {
  assert.deepEqual(serranaFrame(72, '3/4'), { eighth: 1, pulse: 0, sway: 12 });
  assert.deepEqual(serranaFrame(145, '6/8'), { eighth: 3, pulse: 17, sway: 0 });
  assert.deepEqual(serranaFrame(216, '6/8'), { eighth: 4, pulse: 0, sway: -12 });
  assert.deepEqual(serranaFrame(72, '2/4'), { eighth: 1, pulse: 0, sway: 6 });
  assert.deepEqual(serranaFrame(96, '2/4'), { eighth: 2, pulse: 18, sway: 0 });
  assert.deepEqual(serranaFrame(144, '2/4'), { eighth: 3, pulse: 0, sway: -12 });
  assert.deepEqual(serranaFrame(145, '6/8', true), { eighth: 0, pulse: 0, sway: 0 });
  assert.throws(() => serranaFrame(-1, '3/4'), RangeError);
  assert.throws(() => serranaFrame(0, '4/4'), RangeError);
});

test('la escena web inicia y se detiene, cambia métrica y respeta movimiento reducido', async () => {
  const html = await readFile(new URL('../../web/editor/index.html', import.meta.url), 'utf8');
  const artwork = await readFile(new URL('../../web/editor/serrana.svg', import.meta.url), 'utf8');
  const ids = new Set([...html.matchAll(/ id="([^"]+)"/g)].map(([, id]) => id));
  assert.match(html, /<option>2\/4<\/option>/);
  const shapes = new Set([...artwork.matchAll(/ id="([^"]+)"/g)].map(([, id]) => id));
  const references = [...html.matchAll(/href="serrana\.svg#([^"]+)"/g)].map(([, id]) => id);
  assert.equal(references.length, 3);
  assert.ok(references.every(id => shapes.has(id)));

  const media = { matches: false, addEventListener(_, callback) { this.change = callback; } };
  const controls = new Map();
  const dots = Array.from({ length: 6 }, () => ({ dataset: {} }));
  let pending;
  let now = 0;
  for (const id of ids) {
    controls.set(id, {
      attrs: {},
      setAttribute(name, value) { this.attrs[name] = value; },
      addEventListener(type, callback) { this[type] = callback; },
    });
  }
  controls.get('serrana-meter').value = '3/4';
  const doc = {
    getElementById(id) { return controls.get(id); },
    querySelectorAll() { return dots; },
    addEventListener(type, callback) { this[type] = callback; },
    hidden: false,
  };
  const clock = {
    now: () => now,
    requestFrame(callback) { pending = callback; return 1; },
    cancelFrame() { pending = undefined; },
  };
  mountSerrana(doc, media, clock);
  const play = controls.get('serrana-play');
  play.click();
  assert.equal(play.textContent, 'Pausar');
  now = 500;
  pending(now);
  assert.equal(dots[2].dataset.current, 'true');
  assert.equal(controls.get('serrana-pulse').attrs.opacity, '0.7');
  controls.get('serrana-meter').value = '6/8';
  controls.get('serrana-meter').change();
  now = 1250;
  pending(now);
  assert.equal(dots[3].dataset.current, 'true');
  controls.get('serrana-meter').value = '2/4';
  controls.get('serrana-meter').change();
  assert.equal(dots[0].dataset.current, 'true');
  assert.equal(dots[0].dataset.accent, 'true');
  assert.equal(dots[3].dataset.inactive, 'false');
  assert.equal(dots[4].dataset.inactive, 'true');
  assert.equal(dots[5].dataset.inactive, 'true');
  media.matches = true;
  media.change();
  assert.equal(play.disabled, true);
  assert.equal(pending, undefined);
  assert.equal(controls.get('serrana-pulse').attrs.opacity, '0');
});
