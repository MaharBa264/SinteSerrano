// SPDX-License-Identifier: GPL-3.0-only
// Verifica el recorrido WASM/UI/DSP real; nunca sintetiza el audio del oráculo.
import assert from 'node:assert/strict';

const RATE = 44100;
const BLOCK = 1024;
const WARM = 16; // Drenar audio que el emulador haya encolado antes del cambio.
const SEED = 0x51a7;
const OTHER_SEED = 0x4ab39217;
const C_KEY = 1 << 0;
const ADD_TOLERANCE = 1e-5;

async function boot(bootDev, seed, mask) {
  const dev = await bootDev();
  assert.equal(typeof dev.web_chaca, 'function', 'WASM expone web_chaca(seed,mask)');
  dev.web_chaca(seed >>> 0, mask >>> 0); // antes del primer web_render de esta prueba
  return dev;
}

function read(dev) {
  dev.web_render(BLOCK);
  const left = new Float32Array(dev.memory.buffer, dev.web_out_l(), BLOCK);
  const right = new Float32Array(dev.memory.buffer, dev.web_out_r(), BLOCK);
  const stereo = new Float32Array(BLOCK * 2);
  for (let i = 0; i < BLOCK; i += 1) {
    assert.ok(Number.isFinite(left[i]) && Math.abs(left[i]) <= 1.000001,
      `mezcla izquierda finita/acotada en ${i}: ${left[i]}`);
    assert.ok(Number.isFinite(right[i]) && Math.abs(right[i]) <= 1.000001,
      `mezcla derecha finita/acotada en ${i}: ${right[i]}`);
    stereo[2 * i] = left[i]; stereo[2 * i + 1] = right[i];
  }
  return stereo;
}

function warm(devices, blocks = WARM) {
  for (let b = 0; b < blocks; b += 1) for (const dev of devices) read(dev);
}

function identical(a, b, label) {
  for (let i = 0; i < a.length; i += 1)
    assert.equal(a[i], b[i], `${label}, muestra estéreo ${i}`);
}

function peak(samples) {
  let value = 0;
  for (const sample of samples) value = Math.max(value, Math.abs(sample));
  return value;
}

function additive(mix, a, b, label) {
  let error = 0;
  for (let i = 0; i < mix.length; i += 1) {
    const expected = Math.max(-1, Math.min(1, a[i] + b[i]));
    error = Math.max(error, Math.abs(mix[i] - expected));
  }
  assert.ok(error <= ADD_TOLERANCE, `${label}: error aditivo ${error}`);
}

async function reproducibleSeeds(bootDev) {
  const a = await boot(bootDev, SEED, 3);
  const same = await boot(bootDev, SEED, 3);
  const other = await boot(bootDev, OTHER_SEED, 3);
  warm([a, same, other]);
  let changed = 0, energy = 0, differenceEnergy = 0;
  const blocks = Math.ceil(32 * RATE / BLOCK);
  for (let block = 0; block < blocks; block += 1) {
    const first = read(a), repeat = read(same), different = read(other);
    identical(first, repeat, 'misma semilla reproduce PCM exacto');
    for (let i = 0; i < first.length; i += 1) {
      changed += first[i] !== different[i];
      energy += first[i] * first[i];
      differenceEnergy += (first[i] - different[i]) ** 2;
    }
  }
  assert.ok(energy > 0.001, 'acompañamiento audible, no igualdad de silencios');
  assert.ok(changed > BLOCK && differenceEnergy > 1e-6,
    `otra semilla produce otro audio: ${changed} muestras, energía delta ${differenceEnergy}`);
  console.log(`CHACA semillas: ${blocks * BLOCK} frames, misma seed idéntica, ` +
    `${changed} muestras distintas con otra seed`);
}

async function isolatedParts(bootDev) {
  const bombo = await boot(bootDev, SEED, 1);
  const guitar = await boot(bootDev, SEED, 2);
  const mix = await boot(bootDev, SEED, 3);
  const muted = await boot(bootDev, SEED, 0);
  warm([bombo, guitar, mix, muted]);
  let bomboEnergy = 0, guitarEnergy = 0, differences = 0, mixPeak = 0;
  for (let block = 0; block < 384; block += 1) {
    const b = read(bombo), g = read(guitar), m = read(mix), silence = read(muted);
    additive(m, b, g, 'mezcla real = bombo + guitarra');
    assert.equal(peak(silence), 0, 'máscara0 sin teclas sólo entrega silencio');
    mixPeak = Math.max(mixPeak, peak(m));
    for (let i = 0; i < b.length; i += 1) {
      bomboEnergy += b[i] * b[i]; guitarEnergy += g[i] * g[i];
      differences += b[i] !== g[i];
    }
  }
  assert.ok(bomboEnergy > 0.001, 'bombo aislado audible');
  assert.ok(guitarEnergy > 0.001, 'guitarra aislada audible');
  assert.ok(differences > BLOCK, 'las partes no son el mismo PCM');
  assert.ok(mixPeak > 0.005, 'mezcla de acompañamiento audible');
  console.log(`CHACA partes: energía bombo=${bomboEnergy.toFixed(4)}, ` +
    `guitarra=${guitarEnergy.toFixed(4)}, pico mezcla=${mixPeak.toFixed(4)}`);
}

async function continuousLead(bootDev) {
  const lead = await boot(bootDev, SEED, 0);
  const accompaniment = await boot(bootDev, SEED, 0);
  const mix = await boot(bootDev, SEED, 0);
  const devices = [lead, accompaniment, mix];
  warm(devices);
  lead.web_keys(C_KEY); mix.web_keys(C_KEY);
  warm(devices);
  let leadPeak = 0;
  for (let block = 0; block < 19; block += 1) {
    const l = read(lead), a = read(accompaniment), m = read(mix);
    identical(l, m, 'lead inicial idéntico');
    assert.equal(peak(a), 0);
    leadPeak = Math.max(leadPeak, peak(l));
  }
  assert.ok(leadPeak > 0.005, 'tecla manual sostiene un lead audible');
  mix.web_chaca(SEED, 3); accompaniment.web_chaca(SEED, 3);
  let accompanimentEnergy = 0;
  for (let block = 0; block < 192; block += 1) {
    const l = read(lead), a = read(accompaniment), m = read(mix);
    additive(m, l, a, 'activar acompañamiento conserva fase/envolvente del lead');
    for (const sample of a) accompanimentEnergy += sample * sample;
  }
  assert.ok(accompanimentEnergy > 0.001, 'el cambio de máscara sí activó acompañamiento');
  mix.web_chaca(SEED, 0); accompaniment.web_chaca(SEED, 0);
  warm(devices, 128); // colas/frames encolados, sin reiniciar ninguna instancia
  for (let block = 0; block < 32; block += 1) {
    const l = read(lead), a = read(accompaniment), m = read(mix);
    assert.equal(peak(a), 0, 'acompañamiento silenciado con máscara0');
    identical(l, m, 'mutear acompañamiento no reinicia ni roba el lead');
  }
  lead.web_keys(0); mix.web_keys(0);
  warm(devices, 32);
  for (const dev of devices) assert.equal(peak(read(dev)), 0, 'apagado final completo');
  console.log('CHACA lead: continuidad PCM al activar/silenciar acompañamiento y release a cero');
}

export async function verifyChaca(bootDev) {
  assert.equal(typeof bootDev, 'function');
  await reproducibleSeeds(bootDev);
  await isolatedParts(bootDev);
  await continuousLead(bootDev);
}
