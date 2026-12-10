// SPDX-License-Identifier: GPL-3.0-only
// Empaquetado 7-en-8 para transportar un marco SSXF dentro de un mensaje
// SysEx. Mismos bytes que src/transfer/ss_sysex.c; ver docs/research/f3-wire.md.
// NO define el framing MIDI: F0, Manufacturer ID, etiqueta de protocolo y F7
// los pone el transporte. El ID de fabricante no está asignado en este proyecto.

export const SYSEX = Object.freeze({
  dataPerGroup: 7,
  wirePerGroup: 8,
  maxRaw: 1060,   // marco SSXF máximo: 16 + 1044 + 4
  maxWire: 1216,  // ceil(1060 / 7) * 8
  headerBytes: 16,
  trailerBytes: 4,
});

export const SYSEX_CODE = Object.freeze({ INVALID: 'INVALID', RANGE: 'RANGE' });

export class SysexError extends Error {
  constructor(code, message) {
    super(message ?? (code === SYSEX_CODE.RANGE
      ? 'El mensaje no cabe en el búfer o su longitud no es representable.'
      : 'Bytes de cable no válidos: se requiere 7 bits y relleno cero.'));
    this.name = 'SysexError';
    this.code = code;
  }
}

function fail(code, message) {
  throw new SysexError(code, message);
}

function rawLength(value, field = 'rawBytes') {
  if (!Number.isSafeInteger(value) || value < 0) fail(SYSEX_CODE.INVALID, `${field} inválido.`);
  return value;
}

/** Bytes de cable de rawBytes. Lanza RANGE si no es representable. */
export function encodedSize(rawBytes) {
  rawLength(rawBytes);
  const groups = Math.ceil(rawBytes / SYSEX.dataPerGroup);
  const wire = groups * SYSEX.wirePerGroup;
  if (!Number.isSafeInteger(wire)) fail(SYSEX_CODE.RANGE);
  return wire;
}

function asBytes(value, field) {
  if (!(value instanceof Uint8Array)) fail(SYSEX_CODE.INVALID, `${field} debe ser Uint8Array.`);
  return value;
}

/** Empaqueta bytes arbitrarios; el grupo final incompleto se rellena con cero. */
export function encode(raw) {
  asBytes(raw, 'raw');
  const out = new Uint8Array(encodedSize(raw.length));
  const groups = Math.ceil(raw.length / SYSEX.dataPerGroup);
  for (let group = 0; group < groups; group += 1) {
    const base = group * SYSEX.dataPerGroup;
    const dst = group * SYSEX.wirePerGroup;
    let msb = 0;
    for (let i = 0; i < SYSEX.dataPerGroup; i += 1) {
      const index = base + i;
      const value = index < raw.length ? raw[index] : 0;
      if (value & 0x80) msb |= 1 << i;
      out[dst + 1 + i] = value & 0x7f;
    }
    out[dst] = msb;
  }
  return out;
}

function decodeGroups(wire, groups, rawBytes, requirePaddingZero) {
  const out = new Uint8Array(rawBytes);
  for (let group = 0; group < groups; group += 1) {
    const src = group * SYSEX.wirePerGroup;
    const msb = wire[src];
    if (msb & 0x80) fail(SYSEX_CODE.INVALID);
    for (let i = 0; i < SYSEX.dataPerGroup; i += 1) {
      const low = wire[src + 1 + i];
      const index = group * SYSEX.dataPerGroup + i;
      const bit = (msb >> i) & 1;
      if (low & 0x80) fail(SYSEX_CODE.INVALID);
      if (index < rawBytes) out[index] = low | (bit << 7);
      else if (requirePaddingZero && (low !== 0 || bit !== 0)) fail(SYSEX_CODE.INVALID);
    }
  }
  return out;
}

/** Decodifica exactamente rawBytes; exige representación mínima y relleno cero. */
export function decode(wire, rawBytes) {
  asBytes(wire, 'wire');
  rawLength(rawBytes);
  const expected = encodedSize(rawBytes);
  if (wire.length !== expected) fail(SYSEX_CODE.INVALID, 'La longitud de cable no corresponde a rawBytes.');
  return decodeGroups(wire, expected / SYSEX.wirePerGroup, rawBytes, true);
}

function frameLength(frame) {
  if (!(frame instanceof Uint8Array)) fail(SYSEX_CODE.INVALID, 'frame debe ser Uint8Array.');
  if (frame.length < SYSEX.headerBytes + SYSEX.trailerBytes) fail(SYSEX_CODE.RANGE);
  const view = new DataView(frame.buffer, frame.byteOffset, frame.byteLength);
  return SYSEX.headerBytes + view.getUint16(12, true) + SYSEX.trailerBytes;
}

/** Valida la longitud interna del marco SSXF y lo empaqueta. No valida el CRC. */
export function encodeXfer(frame) {
  if (!(frame instanceof Uint8Array) ||
      frame.length < SYSEX.headerBytes + SYSEX.trailerBytes ||
      frame.length > SYSEX.maxRaw) {
    fail(SYSEX_CODE.RANGE);
  }
  const total = frameLength(frame);
  if (total !== frame.length) fail(SYSEX_CODE.INVALID);
  return encode(frame);
}

/**
 * Decodifica un mensaje y devuelve sólo el marco SSXF, leyendo payload_len de
 * la cabecera. Rechaza relleno no cero y representaciones no canónicas. No
 * valida el CRC interno: eso compete al receptor SSXF.
 */
export function decodeXfer(wire) {
  asBytes(wire, 'wire');
  if (wire.length % SYSEX.wirePerGroup !== 0) fail(SYSEX_CODE.INVALID);
  const groups = wire.length / SYSEX.wirePerGroup;
  const decoded = groups * SYSEX.dataPerGroup;
  if (decoded < SYSEX.headerBytes + SYSEX.trailerBytes) fail(SYSEX_CODE.INVALID);
  const padded = decodeGroups(wire, groups, decoded, false);
  const expected = SYSEX.headerBytes +
    (padded[12] | (padded[13] << 8)) + SYSEX.trailerBytes;
  if (expected > decoded || expected > SYSEX.maxRaw) fail(SYSEX_CODE.INVALID);
  if (encodedSize(expected) !== wire.length) fail(SYSEX_CODE.INVALID);
  for (let i = expected; i < decoded; i += 1) {
    if (padded[i] !== 0) fail(SYSEX_CODE.INVALID);
  }
  return padded.slice(0, expected);
}
