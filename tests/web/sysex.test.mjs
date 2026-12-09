// SPDX-License-Identifier: GPL-3.0-only
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import {
  SYSEX, SYSEX_CODE, SysexError, decode, decodeXfer, encode, encodeXfer, encodedSize,
} from '../../web/editor/sysex.mjs';
import { TYPE, encodeFrame } from '../../web/editor/transfer.mjs';

const hex = (bytes) => Buffer.from(bytes).toString('hex');
const unhex = (text) => new Uint8Array(Buffer.from(text, 'hex'));

function loadVectors() {
  const url = new URL('../transfer/sysex_vectors.txt', import.meta.url);
  const entries = new Map();
  for (const line of readFileSync(url, 'utf8').split(/\r?\n/)) {
    if (!line || line.startsWith('#')) continue;
    const [name, value] = line.split(' ');
    entries.set(name, unhex(value));
  }
  return entries;
}

const isSysexFailure = (code) => (error) => error instanceof SysexError && error.code === code;

function fillRaw(count) {
  return Uint8Array.from({ length: count }, (_, i) => (((i * 131 + 7) & 0xff) | 1));
}

test('el empaquetado reproduce exactamente los vectores dorados del C', () => {
  const vectors = loadVectors();
  const sizes = [1, 6, 7, 8, 9, 14, 15, 16, 60, 547, 548, 1060];
  for (const size of sizes) {
    const raw = vectors.get(`raw.${size}`);
    const wire = vectors.get(`wire.${size}`);
    assert.ok(raw && wire, `faltan vectores de ${size}`);
    assert.deepEqual(raw, fillRaw(size));
    assert.equal(hex(encode(raw)), hex(wire));
    assert.equal(encodedSize(size), wire.length);
    assert.deepEqual(decode(wire, size), raw);
    for (const byte of wire) assert.ok(byte < 0x80);
  }
});

test('tamaño, ida y vuelta y relleno cero para todo 0..maxRaw', () => {
  for (let n = 0; n <= SYSEX.maxRaw; n += 1) {
    const raw = fillRaw(n);
    const wire = encode(raw);
    assert.equal(wire.length, Math.ceil(n / 7) * 8);
    assert.equal(encodedSize(n), wire.length);
    assert.deepEqual(decode(wire, n), raw);
    if (n > 0) {
      assert.throws(() => decode(wire.subarray(0, wire.length - 1), n), isSysexFailure(SYSEX_CODE.INVALID));
    }
  }
});

test('un byte extra en el relleno no se distingue del cable, pero sale cero', () => {
  // Con n=6 el dato ocupa el mismo grupo que con n=7 y encodedSize(7) ==
  // encodedSize(6): el cable no amplía al pedir un dato más y el extra cae en
  // relleno. decode exige la longitud de cable coherente con el dato pedido.
  const raw = new Uint8Array([2, 127, 1, 2, 3, 4]);
  const wire = encode(raw);
  assert.equal(encodedSize(7), wire.length);
  const decoded = decode(wire, 7);
  assert.equal(decoded.length, 7);
  assert.equal(decoded[6], 0);
  assert.deepEqual([...decoded], [...raw, 0]);
});

test('rechaza longitudes y bytes de cable no válidos', () => {
  const raw = fillRaw(8);
  const wire = encode(raw);
  assert.throws(() => encodedSize(-1), isSysexFailure(SYSEX_CODE.INVALID));
  assert.throws(() => encodedSize(1.5), isSysexFailure(SYSEX_CODE.INVALID));
  assert.throws(() => encode('00'), isSysexFailure(SYSEX_CODE.INVALID));
  assert.throws(() => decode(wire, 5), isSysexFailure(SYSEX_CODE.INVALID));
  assert.throws(() => decode(wire, 16), isSysexFailure(SYSEX_CODE.INVALID));
  assert.deepEqual(decode(wire, 8), raw);

  const highMsb = wire.slice();
  highMsb[0] |= 0x80;
  assert.throws(() => decode(highMsb, 8), isSysexFailure(SYSEX_CODE.INVALID));

  const highLow = wire.slice();
  highLow[1] |= 0x80;
  assert.throws(() => decode(highLow, 8), isSysexFailure(SYSEX_CODE.INVALID));

  // Un dato con un único byte ocupa el grupo completo; el relleno debe ser 0.
  const single = encode(new Uint8Array([7]));
  single[7] = 1;
  assert.throws(() => decode(single, 1), isSysexFailure(SYSEX_CODE.INVALID));
  single[7] = 0;
  assert.equal(decode(single, 1)[0], 7);
});

test('encodeXfer valida la longitud interna y decodeXfer la canónica', () => {
  const session = 0x53530001;
  const frame = encodeFrame(TYPE.HELLO, session, 0);
  assert.equal(frame.length, 20);
  const wire = encodeXfer(frame);
  assert.equal(wire.length, 24);
  assert.deepEqual(decodeXfer(wire), frame);

  const padding = wire.slice();
  padding[23] = 1;
  assert.throws(() => decodeXfer(padding), isSysexFailure(SYSEX_CODE.INVALID));

  const incoherent = frame.slice();
  incoherent[12] = 1;
  assert.throws(() => encodeXfer(incoherent), isSysexFailure(SYSEX_CODE.INVALID));

  assert.throws(() => encodeXfer(frame.subarray(0, 19)), isSysexFailure(SYSEX_CODE.RANGE));
  assert.throws(() => encodeXfer(new Uint8Array(SYSEX.maxRaw + 1)), isSysexFailure(SYSEX_CODE.RANGE));
  assert.throws(() => decodeXfer(wire.subarray(0, wire.length - 1)), isSysexFailure(SYSEX_CODE.INVALID));
  assert.throws(() => decodeXfer(new Uint8Array(0)), isSysexFailure(SYSEX_CODE.INVALID));

  // Un grupo vacío de más produce la misma lectura pero no es canónico.
  const extra = new Uint8Array(wire.length + 8);
  extra.set(wire);
  assert.throws(() => decodeXfer(extra), isSysexFailure(SYSEX_CODE.INVALID));
});

test('un marco SSXF máximo ocupa exactamente maxWire', () => {
  const payload = new Uint8Array(SYSEX.maxRaw - SYSEX.headerBytes - SYSEX.trailerBytes);
  const frame = new Uint8Array(SYSEX.maxRaw);
  frame[0] = 1;
  new DataView(frame.buffer).setUint16(12, payload.length, true);
  frame.set(payload, SYSEX.headerBytes);
  const wire = encodeXfer(frame);
  assert.equal(wire.length, SYSEX.maxWire);
  assert.deepEqual(decodeXfer(wire), frame);
});
