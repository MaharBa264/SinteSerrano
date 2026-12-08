// SPDX-License-Identifier: GPL-3.0-only
import test from 'node:test';
import assert from 'node:assert/strict';
import { parseWave, encodeWave, WaveError, WAVE_LIMITS } from '../../web/editor/wave.mjs';

function tag(value) {
  return Uint8Array.from([...value].map((char) => char.charCodeAt(0)));
}

function concat(parts) {
  const result = new Uint8Array(parts.reduce((sum, part) => sum + part.length, 0));
  let offset = 0;
  for (const part of parts) {
    result.set(part, offset);
    offset += part.length;
  }
  return result;
}

function u32(value) {
  const bytes = new Uint8Array(4);
  new DataView(bytes.buffer).setUint32(0, value, true);
  return bytes;
}

function chunk(id, payload) {
  return concat([tag(id), u32(payload.length), payload,
    payload.length % 2 ? Uint8Array.of(0xa5) : new Uint8Array()]);
}

function riff(chunks) {
  const payload = concat([tag('WAVE'), ...chunks]);
  return concat([tag('RIFF'), u32(payload.length), payload]);
}

function fmt({ channels = 1, sampleRate = 44100, format = 1, bits = 16,
  blockAlign = channels * 2, byteRate = sampleRate * blockAlign, extension } = {}) {
  const bytes = new Uint8Array(extension === undefined ? 16 : 18);
  const view = new DataView(bytes.buffer);
  view.setUint16(0, format, true);
  view.setUint16(2, channels, true);
  view.setUint32(4, sampleRate, true);
  view.setUint32(8, byteRate, true);
  view.setUint16(12, blockAlign, true);
  view.setUint16(14, bits, true);
  if (extension !== undefined) view.setUint16(16, extension, true);
  return chunk('fmt ', bytes);
}

function samples(values) {
  const bytes = new Uint8Array(values.length * 2);
  const view = new DataView(bytes.buffer);
  values.forEach((value, index) => view.setInt16(index * 2, value, true));
  return bytes;
}

function wave(values = [-32768, 0, 32767], options = {}) {
  return riff([fmt(options), chunk('data', samples(values))]);
}

function change32(bytes, offset, value) {
  const changed = bytes.slice();
  new DataView(changed.buffer).setUint32(offset, value, true);
  return changed;
}

function errorCode(action, code) {
  assert.throws(action, (error) => error instanceof WaveError && error.code === code);
}

test('parsea un WAV mono little-endian y conserva extremos PCM16', () => {
  const result = parseWave(wave());
  assert.equal(result.sampleRate, 44100);
  assert.equal(result.frameCount, 3);
  assert.ok(result.pcm instanceof Int16Array);
  assert.deepEqual([...result.pcm], [-32768, 0, 32767]);
});

test('mezcla estéreo con promedio truncado hacia cero, sin clipping', () => {
  const result = parseWave(wave([32767,32767, -32768,-32768, 32767,-32768,
    1,0, -1,0, 3,4, -3,-4], { channels: 2 }));
  assert.equal(result.frameCount, 7);
  assert.deepEqual([...result.pcm], [32767,-32768,0,0,0,3,-3]);
});

test('respeta offsets de Uint8Array, DataView y Buffer sin tomar bytes externos', () => {
  const valid = wave([123, -456]);
  const wrapped = concat([Uint8Array.of(9,8,7), valid, Uint8Array.of(6,5)]);
  for (const input of [
    wrapped.subarray(3, 3 + valid.length),
    new DataView(wrapped.buffer, 3, valid.length),
    Buffer.from(wrapped.buffer, 3, valid.length),
    valid.buffer,
  ]) {
    assert.deepEqual([...parseWave(input).pcm], [123,-456]);
  }
});

test('devuelve PCM independiente del archivo original', () => {
  const input = wave([1000,2000]);
  const result = parseWave(input);
  input.fill(0);
  assert.deepEqual([...result.pcm], [1000,2000]);
});

test('omite chunks desconocidos con padding impar, incluso después de data', () => {
  const input = riff([chunk('JUNK', Uint8Array.of(1,2,3)), fmt(),
    chunk('data', samples([123])), chunk('LIST', Uint8Array.of(4))]);
  assert.deepEqual([...parseWave(input).pcm], [123]);
});

test('acepta data antes de fmt y fmt18 con extensión vacía', () => {
  const input = riff([chunk('data', samples([-123])), fmt({ extension: 0 })]);
  assert.deepEqual([...parseWave(input).pcm], [-123]);
});

test('rechaza buffers demasiado cortos y todos los prefijos truncados', () => {
  const valid = wave();
  for (let count = 0; count < valid.length; count += 1) {
    let prefix = valid.slice(0, count);
    if (count >= 8) prefix = change32(prefix, 4, count - 8);
    assert.throws(() => parseWave(prefix), WaveError);
  }
});

test('rechaza firma/endian/formato RIFF no admitidos', () => {
  for (const id of ['RIFX', 'RF64', 'BW64', 'NOPE']) {
    const input = wave();
    input.set(tag(id), 0);
    errorCode(() => parseWave(input), 'RIFF');
  }
  const input = wave();
  input.set(tag('AVI '), 8);
  errorCode(() => parseWave(input), 'RIFF');
});

test('tamaño RIFF debe coincidir exactamente: sin bytes sobrantes ni overflow lógico', () => {
  errorCode(() => parseWave(change32(wave(), 4, 0xffffffff)), 'RIFF');
  errorCode(() => parseWave(change32(wave(), 4, 3)), 'RIFF');
  errorCode(() => parseWave(concat([wave(), Uint8Array.of(0)])), 'RIFF');
  errorCode(() => parseWave(change32(wave(), 4, 12)), 'RIFF');
});

test('rechaza payload/header/padding de chunk truncado antes de leer PCM', () => {
  const valid = wave([1]);
  errorCode(() => parseWave(change32(valid, 40, 0xffffffff)), 'TRUNCATED');
  errorCode(() => parseWave(riff([fmt(), chunk('data', samples([1])), Uint8Array.of(1,2,3)])),
    'TRUNCATED');
  const oddNoPad = concat([tag('JUNK'), u32(1), Uint8Array.of(7)]);
  errorCode(() => parseWave(riff([fmt(), chunk('data', samples([1])), oddNoPad])), 'TRUNCATED');
});

test('rechaza fmt/data ausentes y duplicados', () => {
  errorCode(() => parseWave(riff([fmt()])), 'MISSING');
  errorCode(() => parseWave(riff([chunk('data', samples([1]))])), 'MISSING');
  errorCode(() => parseWave(riff([fmt(), fmt(), chunk('data', samples([1]))])), 'DUPLICATE');
  errorCode(() => parseWave(riff([fmt(), chunk('data', samples([1])), chunk('data', samples([2]))])),
    'DUPLICATE');
});

test('rechaza codecs, bits, canales y extensiones fmt no soportados', () => {
  for (const options of [
    { format: 3 }, { format: 0xfffe }, { bits: 8 }, { bits: 24 },
    { channels: 0 }, { channels: 3 }, { extension: 2 },
  ]) errorCode(() => parseWave(wave([1,2], options)), 'FORMAT');
  errorCode(() => parseWave(riff([chunk('fmt ', new Uint8Array(15)), chunk('data', samples([1]))])),
    'FORMAT');
  errorCode(() => parseWave(riff([chunk('fmt ', new Uint8Array(40)), chunk('data', samples([1]))])),
    'FORMAT');
});

test('valida sampleRate, blockAlign y byteRate coherentes', () => {
  for (const sampleRate of [0,7999,192001,0xffffffff]) {
    errorCode(() => parseWave(wave([1], { sampleRate })), 'FORMAT');
  }
  for (const options of [{ blockAlign: 1 }, { byteRate: 0 }, { channels: 2, blockAlign: 2 }]) {
    errorCode(() => parseWave(wave([1,2], options)), 'FORMAT');
  }
  assert.equal(parseWave(wave([1], { sampleRate: 8000 })).sampleRate, 8000);
  assert.equal(parseWave(wave([1], { sampleRate: 192000 })).sampleRate, 192000);
});

test('data no puede estar vacío ni contener frames incompletos', () => {
  errorCode(() => parseWave(wave([])), 'DATA');
  errorCode(() => parseWave(riff([fmt(), chunk('data', Uint8Array.of(1))])), 'DATA');
  errorCode(() => parseWave(wave([1], { channels: 2 })), 'DATA');
});

test('rechaza tipos inválidos y memoria compartida', () => {
  for (const input of [null, undefined, '', [], {}, 42]) {
    errorCode(() => parseWave(input), 'INVALID_INPUT');
  }
  if (typeof SharedArrayBuffer !== 'undefined') {
    errorCode(() => parseWave(new SharedArrayBuffer(64)), 'INVALID_INPUT');
    errorCode(() => parseWave(new Uint8Array(new SharedArrayBuffer(64))), 'INVALID_INPUT');
  }
});

test('limita archivo y frames antes de reservar salida', () => {
  errorCode(() => parseWave(new Uint8Array(WAVE_LIMITS.maxFileBytes + 1)), 'LIMIT');
  const input = riff([fmt(), chunk('data', new Uint8Array((WAVE_LIMITS.maxFrames + 1) * 2))]);
  errorCode(() => parseWave(input), 'LIMIT');
});

test('acepta un archivo exactamente en el límite y limita cantidad de chunks', () => {
  const filler = new Uint8Array(WAVE_LIMITS.maxFileBytes - 46 - 8);
  const large = riff([fmt(), chunk('JUNK', filler), chunk('data', samples([7]))]);
  assert.equal(large.length, WAVE_LIMITS.maxFileBytes);
  assert.deepEqual([...parseWave(large).pcm], [7]);
  const unknown = chunk('JUNK', new Uint8Array());
  const accepted = riff([...Array(WAVE_LIMITS.maxChunks - 2).fill(unknown),
    fmt(), chunk('data', samples([1]))]);
  assert.equal(parseWave(accepted).frameCount, 1);
  const rejected = riff([...Array(WAVE_LIMITS.maxChunks - 1).fill(unknown),
    fmt(), chunk('data', samples([1]))]);
  errorCode(() => parseWave(rejected), 'LIMIT');
});

test('encodeWave produce cabecera y payload canónicos contra vector literal', () => {
  const encoded = encodeWave({ sampleRate: 8000, pcm: Int16Array.of(-32768,0,32767) });
  assert.ok(encoded instanceof ArrayBuffer);
  const expected = Buffer.from('524946462a00000057415645666d74201000000001000100401f0000803e000002001000646174610600000000800000ff7f', 'hex');
  assert.deepEqual(new Uint8Array(encoded), new Uint8Array(expected));
});

test('encodeWave preserva una vista Int16Array y hace ida/vuelta mono', () => {
  const backing = Int16Array.of(999, -32768,-13,0,17,32767,999);
  const pcm = backing.subarray(1, 6);
  const before = [...backing];
  const encoded = encodeWave({ sampleRate: 22050, pcm });
  const result = parseWave(encoded);
  assert.equal(result.sampleRate, 22050);
  assert.equal(result.frameCount, 5);
  assert.deepEqual([...result.pcm], [-32768,-13,0,17,32767]);
  assert.deepEqual([...backing], before);
  pcm.fill(0);
  assert.deepEqual([...parseWave(encoded).pcm], [-32768,-13,0,17,32767]);
});

test('encodeWave valida entrada, tasa, longitud y memoria compartida', () => {
  for (const input of [undefined, null, {}, { sampleRate: 44100, pcm: [] },
    { sampleRate: 44100, pcm: new Float32Array(2) }]) {
    errorCode(() => encodeWave(input), 'INVALID_INPUT');
  }
  for (const sampleRate of [NaN,Infinity,7999,192001,8000.5,'44100']) {
    errorCode(() => encodeWave({ sampleRate, pcm: Int16Array.of(1) }), 'FORMAT');
  }
  errorCode(() => encodeWave({ sampleRate: 44100, pcm: new Int16Array() }), 'DATA');
  errorCode(() => encodeWave({ sampleRate: 44100, pcm: new Int16Array(WAVE_LIMITS.maxFrames + 1) }),
    'LIMIT');
  if (typeof SharedArrayBuffer !== 'undefined') {
    errorCode(() => encodeWave({ sampleRate: 44100, pcm: new Int16Array(new SharedArrayBuffer(2)) }),
      'INVALID_INPUT');
  }
});

test('ida/vuelta estéreo exporta la preparación mono explícita sin cambiar tasa', () => {
  const prepared = parseWave(wave([32767,-32768, 2000,1000, -2000,-1000], { channels: 2, sampleRate: 48000 }));
  const downloaded = parseWave(encodeWave(prepared));
  assert.equal(downloaded.sampleRate, 48000);
  assert.deepEqual([...downloaded.pcm], [0,1500,-1500]);
});

test('encodeWave acepta el límite de frames y tasas extremas del perfil', () => {
  const pcm = new Int16Array(WAVE_LIMITS.maxFrames);
  pcm[0] = -32768; pcm[pcm.length - 1] = 32767;
  const encoded = encodeWave({ sampleRate: 192000, pcm });
  const prepared = parseWave(encoded);
  assert.equal(prepared.frameCount, pcm.length);
  assert.equal(prepared.pcm[0], -32768);
  assert.equal(prepared.pcm[pcm.length - 1], 32767);
});

test('limites son una configuración congelada compartible con la UI', () => {
  assert.ok(Object.isFrozen(WAVE_LIMITS));
  assert.equal(WAVE_LIMITS.maxFileBytes, 16 * 1024 * 1024);
});
