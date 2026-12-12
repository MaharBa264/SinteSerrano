// SPDX-License-Identifier: GPL-3.0-only
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { verifyImportedPlaybackThroughSerial, verifySamplesThroughSerial } from './usb_wasm_port.mjs';

import { verifyBalance } from './chaca_balance.mjs';
import { verifyChaca } from './chaca_wasm.mjs';

const wasmBytes = await readFile(process.argv[2]);

async function bootDev(bytes = wasmBytes) {
  let memory;
  const wasi = new Proxy({
    clock_time_get(_clock, _precision, out) {
      new DataView(memory.buffer).setBigUint64(out, 0n, true);
      return 0;
    },
    fd_write(_fd, _iov, _n, out) {
      new DataView(memory.buffer).setUint32(out, 0, true);
      return 0;
    },
  }, { get: (value, key) => value[key] ?? (() => 0) });
  const { instance } = await WebAssembly.instantiate(bytes,
    { wasi_snapshot_preview1: wasi, env: new Proxy({}, { get: () => () => 0 }) });
  const dev = instance.exports;
  memory = dev.memory;
  dev._initialize?.();
  dev.web_master(4096);
  dev.web_boot();

  return dev;
}

const dev = await bootDev();
const memory = dev.memory;

const sampleRate = 44100;
const cKey = 1 << 0;
const dKey = 1 << 2;

function measure(blocks, blockSize = 128) {
  let peakValue = 0;
  let previous;
  let crossings = 0;
  for (let b = 0; b < blocks; b += 1) {
    dev.web_render(blockSize);
    const left = new Float32Array(memory.buffer, dev.web_out_l(), blockSize);
    const right = new Float32Array(memory.buffer, dev.web_out_r(), blockSize);
    for (let i = 0; i < blockSize; i += 1) {
      const sample = left[i];
      const magnitude = Math.abs(sample);
      if (sample !== right[i] || !(magnitude <= 0.26)) {
        assert.fail(`salida estéreo fuera de rango en ${dev.web_now()} ms: ${sample}, ${right[i]}`);
      }
      peakValue = Math.max(peakValue, magnitude);
      if (previous < 0 && sample >= 0) crossings += 1;
      previous = sample;
    }
  }
  return { peak: peakValue, hz: crossings * sampleRate / (blocks * blockSize) };
}

assert.equal(measure(90).peak, 0, 'arranque silencioso');
dev.web_keys(cKey);
measure(30);                       // Dejar que entre el gesto y termine el ataque.
const c = measure(120);
assert.ok(c.peak > 0.01 && Math.abs(c.hz - 261.63) < 5, `Do4 audible: ${JSON.stringify(c)}`);
dev.web_keys(0);
measure(70);
assert.equal(measure(8).peak, 0, 'silencio después de la liberación');
dev.web_keys(dKey);
measure(30);
const d = measure(120);
assert.ok(d.peak > 0.01 && Math.abs(d.hz - 293.66) < 5, `Re4 audible: ${JSON.stringify(d)}`);
dev.web_keys(0);
measure(70);
assert.equal(measure(8).peak, 0, 'segundo apagado completo');
assert.ok(dev.web_blits() > 0, 'la UI del simulador siguió dibujando');
console.log(`DEV WASM: Do ${c.hz.toFixed(2)} Hz y Re ${d.hz.toFixed(2)} Hz, apagados a cero, blits ${dev.web_blits()}`);

// Verificar las siete posiciones que usa el teclado de la página tocable.
for (const [bit, hz] of [[0,261.63],[2,293.66],[4,329.63],[6,349.23],
                         [7,392.00],[9,440.00],[11,493.88]]) {
  dev.web_keys(1 << bit);
  measure(40);
  const note = measure(120);
  assert.ok(note.peak > 0.01 && Math.abs(note.hz - hz) < 5,
    `tecla ${bit}, esperada ${hz} Hz, obtenida ${note.hz}`);
  dev.web_keys(0);
  measure(70);
}

const stressStart = dev.web_now();
const stressBlits = dev.web_blits();
const simulatedDurationMs = 60 * 60 * 1000;
const stressBlockSize = 1024;
let gestures = 0;
let panicChecks = 0;

function expectPitch(blocks, expected, gesture) {
  const result = measure(blocks, stressBlockSize);
  assert.ok(result.peak > 0.01 && Math.abs(result.hz - expected) < 12,
    `${gesture} en ráfaga ${gestures}: ${JSON.stringify(result)}`);
}

while (dev.web_now() - stressStart < simulatedDurationMs) {
  gestures += 1;
  dev.web_keys(cKey);
  measure(4, stressBlockSize);
  expectPitch(5, 261.63, 'ataque Do');
  dev.web_keys(cKey | dKey);
  measure(4, stressBlockSize);
  expectPitch(5, 293.66, 'Re toma la voz');
  dev.web_keys(dKey);
  measure(4, stressBlockSize);
  // La cola de release dura 30 ms. La segunda nota debe seguir después.
  expectPitch(5, 293.66, 'soltar Do conserva Re después de la cola de release');
  if (gestures % 32 === 1) {
    // Mantener Re más de un segundo, el tiempo de cierre de una sesión sin teclas.
    measure(48, stressBlockSize);
    expectPitch(5, 293.66, 'Re sostenido');
    // El main físico invoca este mismo punto de entrada. El test WASM lo exporta.
    dev.en_panic();
    measure(4, stressBlockSize);
    assert.equal(measure(5, stressBlockSize).peak, 0, 'pánico silencia Re aunque siga presionado');
    dev.web_keys(0);
    measure(4, stressBlockSize);
    dev.web_keys(dKey);
    measure(4, stressBlockSize);
    expectPitch(5, 293.66, 'Re vuelve a atacar tras soltar y volver a pulsar');
    panicChecks += 1;
  }
  dev.web_keys(0);
  measure(4, stressBlockSize);
  assert.equal(measure(5, stressBlockSize).peak, 0, `apagado completo en ráfaga ${gestures}`);
}
assert.ok(gestures > 1000 && panicChecks > 0, 'cobertura sostenida de pulsaciones y pánico');
assert.ok(dev.web_blits() > stressBlits, 'el tablero siguió dibujando durante la prueba');
console.log(`DEV WASM sostenido: ${dev.web_now() - stressStart} ms simulados, ${gestures} ráfagas, ${panicChecks} reataques tras pánico`);
await verifySamplesThroughSerial(dev);

// Instancias nuevas: no alteran el fixture ni la hora de regresión previa.
// La referencia recibe A y los mismos gestos/renders; nunca recibe B ni C.
await verifyImportedPlaybackThroughSerial(await bootDev(), await bootDev());

await verifyChaca(bootDev);

const adjusted = await verifyBalance(bootDev);
if (process.argv[3]) {
  const previous = await readFile(process.argv[3]);
  const original = await verifyBalance(() => bootDev(previous));
  adjusted.forEach((row, index) => {
    const old = original[index];
    assert.equal(row.seed, old.seed);
    for (const group of ['twoDb', 'threeDb'])
      assert.ok(row[group] - old[group] > 3, `mejora insuficiente: ${row.seed} ${group}`);
  });
}
