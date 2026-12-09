// SPDX-License-Identifier: GPL-3.0-only
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';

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
const { instance } = await WebAssembly.instantiate(await readFile(process.argv[2]),
  { wasi_snapshot_preview1: wasi, env: new Proxy({}, { get: () => () => 0 }) });
const dev = instance.exports;
memory = dev.memory;
dev._initialize?.();
dev.web_master(4096);
dev.web_boot();

function measure(blocks) {
  let peakValue = 0;
  let previous;
  let crossings = 0;
  for (let b = 0; b < blocks; b += 1) {
    dev.web_render(128);
    const left = new Float32Array(memory.buffer, dev.web_out_l(), 128);
    const right = new Float32Array(memory.buffer, dev.web_out_r(), 128);
    for (let i = 0; i < 128; i += 1) {
      assert.equal(left[i], right[i]);
      assert.ok(Number.isFinite(left[i]) && Math.abs(left[i]) <= 0.26);
      peakValue = Math.max(peakValue, Math.abs(left[i]));
      if (previous < 0 && left[i] >= 0) crossings += 1;
      previous = left[i];
    }
  }
  return { peak: peakValue, hz: crossings * 44100 / (blocks * 128) };
}

assert.equal(measure(90).peak, 0, 'arranque silencioso');
dev.web_keys(1);                    // Do grave físico.
measure(30);                       // Dejar que entre el gesto y termine el ataque.
const c = measure(120);
assert.ok(c.peak > 0.01 && Math.abs(c.hz - 261.63) < 5, `Do4 audible: ${JSON.stringify(c)}`);
dev.web_keys(0);
measure(70);
assert.equal(measure(8).peak, 0, 'silencio después de la liberación');
dev.web_keys(1 << 2);              // Re grave físico.
measure(30);
const d = measure(120);
assert.ok(d.peak > 0.01 && Math.abs(d.hz - 293.66) < 5, `Re4 audible: ${JSON.stringify(d)}`);
dev.web_keys(0);
measure(70);
assert.equal(measure(8).peak, 0, 'segundo apagado completo');
assert.ok(dev.web_blits() > 0, 'la UI del simulador siguió dibujando');
console.log(`DEV WASM: Do ${c.hz.toFixed(2)} Hz y Re ${d.hz.toFixed(2)} Hz, apagados a cero, blits ${dev.web_blits()}`);
