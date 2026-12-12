// SPDX-License-Identifier: GPL-3.0-only
import assert from 'node:assert/strict';

const RATE = 44100;
const EIGHTH = RATE / 4; // A 120 negras/min una corchea dura 250 ms.
const WINDOW = Math.round(RATE * 0.075);
const SEEDS = [20903, 314159, 271828];
const KEYS = [0, 4, 7, 2, 9, 6, 4, 0]; // Posiciones blancas de la UI.
const ATTACKS = [[0, 3], [6, 8, 10]];
const LOW_PASS = 1 - Math.exp(-2 * Math.PI * 180 / RATE);

function dbRatio(energy, reference) {
  assert.ok(energy > 0 && reference > 0, 'energías de medición positivas');
  return 10 * Math.log10(energy / reference);
}

function energyWindow(signal, start) {
  let energy = 0;
  for (let i = start; i < start + WINDOW; i++) energy += signal[i] ** 2;
  return energy;
}

async function measureSeed(bootDev, seed) {
  // Tres instancias independientes con el mismo transporte y los mismos eventos.
  // Sólo el bombo aislado queda libre de teclas.
  const drum = await bootDev(), rest = await bootDev(), mix = await bootDev();
  drum.web_chaca(seed, 1);
  rest.web_chaca(seed, 2);
  mix.web_chaca(seed, 3);
  const frames = EIGHTH * 110;
  const drumPcm = new Float32Array(frames), restPcm = new Float32Array(frames);
  const bass = new Float32Array(frames);
  let first = -1, low = 0, peak = 0, maxError = 0;
  for (let start = 0; start < frames;) {
    const step = Math.floor(start / EIGHTH);
    if (start % EIGHTH === 0) {
      const key = 1 << KEYS[Math.floor(step / 2) % KEYS.length];
      rest.web_keys(key);
      mix.web_keys(key);
    }
    const n = Math.min(1024, EIGHTH - start % EIGHTH, frames - start);
    for (const dev of [drum, rest, mix]) dev.web_render(n);
    const left = dev => new Float32Array(dev.memory.buffer, dev.web_out_l(), n);
    const b = left(drum), r = left(rest), m = left(mix);
    drumPcm.set(b, start);
    restPcm.set(r, start);
    for (let i = 0; i < n; i++) {
      if (first < 0 && Math.abs(b[i]) > 1e-5) first = start + i;
      low += LOW_PASS * (b[i] - low);
      bass[start + i] = low;
      peak = Math.max(peak, Math.abs(m[i]));
      maxError = Math.max(maxError, Math.abs(m[i] - r[i] - b[i]));
    }
    start += n;
  }
  assert.ok(first >= 0 && first < EIGHTH, 'primer ataque de bombo encontrado');
  assert.ok(peak > 0.01 && peak < 1 && maxError < 1e-5,
    `mezcla acotada y descomposición por partes: pico=${peak}, error=${maxError}`);
  // Omitir el par inicial para dar tiempo al teclado y a la UI.
  const body = [0, 0], others = [0, 0];
  let strong = 0, weak = 0;
  for (let pair = 1; pair <= 8; pair++) {
    for (let cell = 0; cell < 12; cell++) {
      const bar = cell < 6 ? 0 : 1;
      const offset = first + (12 * pair + cell) * EIGHTH;
      const bassEnergy = energyWindow(bass, offset);
      if (ATTACKS[bar].includes(cell)) {
        body[bar] += energyWindow(drumPcm, offset);
        others[bar] += energyWindow(restPcm, offset);
        strong += bassEnergy;
      } else {
        weak += bassEnergy;
      }
    }
  }
  const contrastDb = dbRatio(strong / 5, weak / 7);
  assert.ok(contrastDb > 3, `contraste de graves en los apoyos del 2/3: ${contrastDb} dB`);
  const result = {
    seed, twoDb: dbRatio(body[0], others[0]), threeDb: dbRatio(body[1], others[1]),
    contrastDb, peak, first
  };
  console.log('CHACA balance ' + JSON.stringify(result));
  return result;
}

export async function verifyBalance(bootDev) {
  const rows = [];
  for (const seed of SEEDS) rows.push(await measureSeed(bootDev, seed));
  return rows;
}
