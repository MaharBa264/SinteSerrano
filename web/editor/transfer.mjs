// SPDX-License-Identifier: GPL-3.0-only
// Emisor SSXF v1.0 (propuesta F3, no ABI física adoptada). Mismos bytes que
// src/transfer/ss_sample_transfer.c; ver docs/research/f3-transfer.md.
// Transporte inyectable: async (Uint8Array) => Uint8Array. Sin Web MIDI/USB.

export const XFER = Object.freeze({
  versionMajor: 1,
  versionMinor: 0,
  headerBytes: 16,
  trailerBytes: 4,
  beginFixedBytes: 64,
  chunkFixedBytes: 16,
  maxNameBytes: 32,
  maxChunkFrames: 512,
  formatPcm16Mono: 1,
  unpitchedRoot: 0xff,
});

export const TYPE = Object.freeze({
  HELLO: 0x01, BEGIN: 0x02, CHUNK: 0x03, FINISH: 0x04, CANCEL: 0x05, STATUS: 0x06,
  ACK: 0x80, NAK: 0x81, CAPS: 0x82, STATUS_REPLY: 0x83,
});

export const CODE = Object.freeze({
  OK: 0, DUPLICATE: 1, FRAME: 2, VERSION: 3, TYPE: 4, LENGTH: 5, STATE: 6, SESSION: 7,
  LIMIT: 8, NAME: 9, LOOP: 10, FORMAT: 11, CHUNK_CRC: 12, ORDER: 13, CONFLICT: 14,
  TOTAL_CRC: 15, NO_SPACE: 16, BUSY: 17, GENERATION: 18, STORE: 19, ABORTED: 20,
  TIMEOUT: 21, CANCELLED: 22, ALREADY_COMMITTED: 23, INCOMPLETE: 24, DISCONNECTED: 25,
});

const CODE_NAMES = Object.fromEntries(Object.entries(CODE).map(([name, value]) => [value, name]));

export const CODE_MESSAGES = Object.freeze({
  FRAME: 'Marco dañado o incompleto.',
  VERSION: 'Versión de protocolo no admitida por el equipo.',
  TYPE: 'Mensaje desconocido para el equipo.',
  LENGTH: 'Longitud de mensaje incorrecta.',
  STATE: 'El equipo no está en el estado esperado.',
  SESSION: 'La sesión de transferencia no coincide.',
  LIMIT: 'Un valor supera los límites del equipo.',
  NAME: 'El nombre es demasiado largo o contiene caracteres no válidos.',
  LOOP: 'El loop no es válido para esta muestra.',
  FORMAT: 'Formato no admitido: se requiere PCM16 mono.',
  CHUNK_CRC: 'Un bloque llegó dañado.',
  ORDER: 'Bloque fuera de orden.',
  CONFLICT: 'Datos en conflicto con la transferencia en curso.',
  TOTAL_CRC: 'La verificación final falló; se conserva la muestra anterior.',
  NO_SPACE: 'No hay espacio para conservar la muestra anterior y la nueva.',
  BUSY: 'La muestra anterior todavía está sonando; reintentá al terminar.',
  GENERATION: 'La muestra del equipo cambió; volvé a consultar el estado.',
  STORE: 'Error del almacenamiento del equipo.',
  ABORTED: 'Demasiados reintentos; se conserva la muestra anterior.',
  TIMEOUT: 'Tiempo de espera agotado.',
  CANCELLED: 'Transferencia cancelada; se conserva la muestra anterior.',
  ALREADY_COMMITTED: 'La muestra ya estaba guardada; no se puede cancelar.',
  INCOMPLETE: 'Faltan bloques por enviar.',
  DISCONNECTED: 'Equipo desconectado; se conserva la muestra anterior.',
  RETRIES: 'Sin respuesta válida tras los reintentos permitidos.',
  INVALID_INPUT: 'Datos de entrada no válidos.',
});

export class TransferError extends Error {
  constructor(code, message, detail = {}) {
    super(message ?? CODE_MESSAGES[code] ?? code);
    this.name = 'TransferError';
    this.code = code;
    Object.assign(this, detail);
  }
}

function fail(code, message, detail) {
  throw new TransferError(code, message, detail);
}

// ------------------------------------------------------------ CRC
const CRC_TABLE = (() => {
  const table = new Uint32Array(256);
  for (let n = 0; n < 256; n += 1) {
    let c = n;
    for (let k = 0; k < 8; k += 1) c = (c & 1) ? (0xedb88320 ^ (c >>> 1)) : (c >>> 1);
    table[n] = c >>> 0;
  }
  return table;
})();

/** CRC-32/ISO-HDLC sobre bytes. */
export function crc32(bytes, start = 0, end = bytes.length) {
  let crc = 0xffffffff;
  for (let i = start; i < end; i += 1) crc = CRC_TABLE[(crc ^ bytes[i]) & 0xff] ^ (crc >>> 8);
  return (crc ^ 0xffffffff) >>> 0;
}

/** CRC de PCM16 sobre bytes canónicos little-endian (igual que el almacén C). */
export function crcPcm16(pcm) {
  return crc32(pcm16Bytes(pcm));
}

function pcm16Bytes(pcm) {
  const bytes = new Uint8Array(pcm.length * 2);
  const view = new DataView(bytes.buffer);
  for (let i = 0; i < pcm.length; i += 1) view.setInt16(i * 2, pcm[i], true);
  return bytes;
}

// ------------------------------------------------------------ enteros
const U64_MAX = (1n << 64n) - 1n;

function u64(value, field) {
  if (typeof value !== 'bigint' || value < 0n || value > U64_MAX) {
    fail('INVALID_INPUT', `${field} debe ser BigInt uint64.`);
  }
  return value;
}

function uint(value, max, field) {
  if (!Number.isInteger(value) || value < 0 || value > max) fail('INVALID_INPUT', `${field} fuera de rango.`);
  return value;
}

// ------------------------------------------------------------ marcos
export function encodeFrame(type, session, seq, payload = new Uint8Array()) {
  uint(type, 0xff, 'type');
  uint(session, 0xffffffff, 'session');
  uint(seq, 0xffffffff, 'seq');
  if (!(payload instanceof Uint8Array) || payload.length > 0xffff) fail('INVALID_INPUT', 'payload inválido.');
  const frame = new Uint8Array(XFER.headerBytes + payload.length + XFER.trailerBytes);
  const view = new DataView(frame.buffer);
  frame[0] = XFER.versionMajor;
  frame[1] = XFER.versionMinor;
  frame[2] = type;
  frame[3] = 0;
  view.setUint32(4, session, true);
  view.setUint32(8, seq, true);
  view.setUint16(12, payload.length, true);
  view.setUint16(14, 0, true);
  frame.set(payload, XFER.headerBytes);
  view.setUint32(XFER.headerBytes + payload.length, crc32(frame, 0, XFER.headerBytes + payload.length), true);
  return frame;
}

/** Decodifica y verifica longitud y CRC antes de confiar en ningún campo. */
export function decodeFrame(bytes) {
  if (!(bytes instanceof Uint8Array)) fail('FRAME', 'Respuesta no binaria.');
  if (bytes.length < XFER.headerBytes + XFER.trailerBytes) fail('FRAME');
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const length = view.getUint16(12, true);
  if (XFER.headerBytes + length + XFER.trailerBytes !== bytes.length) fail('FRAME');
  if (crc32(bytes, 0, bytes.length - 4) !== view.getUint32(bytes.length - 4, true)) fail('FRAME');
  if (bytes[0] !== XFER.versionMajor) fail('VERSION');
  if (bytes[3] !== 0 || view.getUint16(14, true) !== 0) fail('FRAME');
  return {
    versionMajor: bytes[0],
    versionMinor: bytes[1],
    type: bytes[2],
    session: view.getUint32(4, true),
    seq: view.getUint32(8, true),
    payload: bytes.subarray(XFER.headerBytes, XFER.headerBytes + length),
  };
}

function payloadView(payload) {
  return new DataView(payload.buffer, payload.byteOffset, payload.byteLength);
}

export function decodeReply(frame) {
  if ((frame.type !== TYPE.ACK && frame.type !== TYPE.NAK) || frame.payload.length !== 16) fail('FRAME');
  const view = payloadView(frame.payload);
  const code = frame.payload[1];
  return {
    ok: frame.type === TYPE.ACK,
    request: frame.payload[0],
    code,
    codeName: CODE_NAMES[code] ?? `CODE_${code}`,
    state: frame.payload[2],
    nextSeq: view.getUint32(4, true),
    value: view.getBigUint64(8, true),
  };
}

export function decodeCaps(frame) {
  if (frame.type !== TYPE.CAPS || frame.payload.length !== 32) fail('FRAME');
  const p = frame.payload;
  const view = payloadView(p);
  return {
    versionMajor: p[0],
    versionMinor: p[1],
    formats: p[2],
    maxNameBytes: p[3],
    maxChunkFrames: view.getUint16(4, true),
    retryLimit: view.getUint16(6, true),
    minRateHz: view.getUint32(8, true),
    maxRateHz: view.getUint32(12, true),
    maxFrames: view.getBigUint64(16, true),
    timeoutTicks: view.getUint32(24, true),
  };
}

export function decodeStatus(frame) {
  if (frame.type !== TYPE.STATUS_REPLY || frame.payload.length !== 40) fail('FRAME');
  const p = frame.payload;
  const view = payloadView(p);
  return {
    state: p[0],
    lastCode: p[1],
    lastCodeName: CODE_NAMES[p[1]] ?? `CODE_${p[1]}`,
    consecutiveFailures: view.getUint16(2, true),
    session: view.getUint32(4, true),
    nextSeq: view.getUint32(8, true),
    writtenFrames: view.getBigUint64(16, true),
    totalFrames: view.getBigUint64(24, true),
    activeGeneration: view.getBigUint64(32, true),
  };
}

// ------------------------------------------------------------ payloads
function nameBytes(name, maxBytes) {
  if (typeof name !== 'string' || name.length === 0) fail('NAME');
  for (let i = 0; i < name.length; i += 1) {
    const unit = name.charCodeAt(i);
    if (unit >= 0xd800 && unit <= 0xdbff) {
      const next = name.charCodeAt(i + 1);
      if (!(next >= 0xdc00 && next <= 0xdfff)) fail('NAME');
      i += 1;
    } else if (unit >= 0xdc00 && unit <= 0xdfff) {
      fail('NAME');
    } else if (unit < 0x20 || (unit >= 0x7f && unit <= 0x9f)) {
      fail('NAME');
    }
  }
  const bytes = new TextEncoder().encode(name);
  if (bytes.length > maxBytes) fail('NAME');
  return bytes;
}

/**
 * Valida y serializa BEGIN. uint64 como BigInt. Límites opcionales de CAPS.
 * manifest: { assetId: Uint8Array(16), expectedGeneration, frameCount, sampleRate,
 *   totalCrc32, tonalMode: 'pitched'|'unpitched', rootMidi, rootCents,
 *   loopMode: 'off'|'forward', loopStart, loopEnd, name }
 */
export function encodeBegin(manifest, caps = {}) {
  const m = manifest ?? fail('INVALID_INPUT');
  if (!(m.assetId instanceof Uint8Array) || m.assetId.length !== 16) fail('INVALID_INPUT', 'assetId requiere 16 bytes.');
  const expected = u64(m.expectedGeneration, 'expectedGeneration');
  const frames = u64(m.frameCount, 'frameCount');
  const maxFrames = caps.maxFrames ?? U64_MAX;
  if (frames === 0n || frames > maxFrames) fail('LIMIT', 'La muestra está vacía o supera el máximo del equipo.');
  const minRate = caps.minRateHz ?? 8000;
  const maxRate = caps.maxRateHz ?? 192000;
  if (!Number.isInteger(m.sampleRate) || m.sampleRate < minRate || m.sampleRate > maxRate) fail('LIMIT');
  const crc = uint(m.totalCrc32, 0xffffffff, 'totalCrc32');
  let tonal; let root; let cents;
  if (m.tonalMode === 'pitched') {
    tonal = 0;
    root = m.rootMidi;
    cents = m.rootCents ?? 0;
    if (!Number.isInteger(root) || root < 0 || root > 127) fail('LIMIT', 'Raíz MIDI fuera de 0..127.');
    if (!Number.isInteger(cents) || cents < -99 || cents > 99) fail('LIMIT', 'Cents fuera de -99..99.');
  } else if (m.tonalMode === 'unpitched') {
    tonal = 1;
    root = XFER.unpitchedRoot;
    cents = 0;
    if (m.rootMidi !== null && m.rootMidi !== undefined) fail('LIMIT', 'Sin tono no lleva raíz.');
    if ((m.rootCents ?? 0) !== 0) fail('LIMIT', 'Sin tono no lleva cents.');
  } else fail('LIMIT', 'Modo tonal desconocido.');
  let loop; let start = 0n; let end = 0n;
  if (m.loopMode === 'off') {
    loop = 0;
    if ((m.loopStart ?? 0n) !== 0n || (m.loopEnd ?? 0n) !== 0n) fail('LOOP');
  } else if (m.loopMode === 'forward') {
    loop = 1;
    start = u64(m.loopStart, 'loopStart');
    end = u64(m.loopEnd, 'loopEnd');
    if (end > frames || start >= end || end - start < 2n) fail('LOOP');
  } else fail('LOOP');
  const name = nameBytes(m.name, Math.min(caps.maxNameBytes ?? XFER.maxNameBytes, XFER.maxNameBytes));
  const payload = new Uint8Array(XFER.beginFixedBytes + name.length);
  const view = payloadView(payload);
  payload.set(m.assetId, 0);
  view.setBigUint64(16, expected, true);
  view.setBigUint64(24, frames, true);
  view.setBigUint64(32, start, true);
  view.setBigUint64(40, end, true);
  view.setUint32(48, m.sampleRate, true);
  view.setUint32(52, crc, true);
  view.setInt16(56, cents, true);
  payload[58] = XFER.formatPcm16Mono;
  payload[59] = tonal;
  payload[60] = loop;
  payload[61] = root;
  payload[62] = name.length;
  payload[63] = 0;
  payload.set(name, XFER.beginFixedBytes);
  return payload;
}

export function encodeChunk(offset, pcmSlice) {
  u64(offset, 'offset');
  if (!(pcmSlice instanceof Int16Array) || pcmSlice.length === 0 || pcmSlice.length > XFER.maxChunkFrames) {
    fail('INVALID_INPUT', 'Bloque PCM inválido.');
  }
  const data = pcm16Bytes(pcmSlice);
  const payload = new Uint8Array(XFER.chunkFixedBytes + data.length);
  const view = payloadView(payload);
  view.setBigUint64(0, offset, true);
  view.setUint16(8, pcmSlice.length, true);
  view.setUint16(10, 0, true);
  view.setUint32(12, crc32(data), true);
  payload.set(data, XFER.chunkFixedBytes);
  return payload;
}

export function encodeFinish(frameCount, totalCrc32) {
  const payload = new Uint8Array(16);
  const view = payloadView(payload);
  view.setBigUint64(0, u64(frameCount, 'frameCount'), true);
  view.setUint32(8, uint(totalCrc32, 0xffffffff, 'totalCrc32'), true);
  return payload;
}

/** Manifest desde la salida de parseWave (wave.mjs) más metadatos del editor. */
export function manifestFromWave(wave, meta) {
  if (!wave || !(wave.pcm instanceof Int16Array)) fail('INVALID_INPUT', 'Se requiere una muestra preparada.');
  return {
    assetId: meta.assetId,
    expectedGeneration: meta.expectedGeneration,
    frameCount: BigInt(wave.pcm.length),
    sampleRate: wave.sampleRate,
    totalCrc32: crcPcm16(wave.pcm),
    tonalMode: meta.tonalMode ?? 'pitched',
    rootMidi: meta.tonalMode === 'unpitched' ? null : meta.rootMidi,
    rootCents: meta.tonalMode === 'unpitched' ? 0 : (meta.rootCents ?? 0),
    loopMode: meta.loopMode ?? 'off',
    loopStart: meta.loopStart ?? 0n,
    loopEnd: meta.loopEnd ?? 0n,
    name: meta.name,
  };
}

// ------------------------------------------------------------ emisor
const RETRYABLE = new Set([CODE.FRAME, CODE.CHUNK_CRC, CODE.LENGTH]);

function randomSession() {
  const value = new Uint32Array(1);
  do globalThis.crypto.getRandomValues(value); while (value[0] === 0);
  return value[0];
}

/**
 * Envía una muestra stop-and-wait. Resuelve sólo tras ACK de FINISH (o STATUS
 * que confirme la publicación); un ACK de bloque nunca significa "guardado".
 * options: { transport, wave: {sampleRate, pcm}, meta, session, maxChunkFrames,
 *   retryLimit, signal, onProgress }
 */
export async function sendSample(options) {
  const { transport, wave, meta, signal, onProgress } = options ?? {};
  if (typeof transport !== 'function') fail('INVALID_INPUT', 'Falta el transporte.');
  const session = options.session ?? randomSession();
  uint(session, 0xffffffff, 'session');
  if (session === 0) fail('INVALID_INPUT', 'La sesión no puede ser 0.');
  const stats = { retries: 0, frames: 0 };
  let seq = 0;
  let begun = false;
  let localRetry = options.retryLimit ?? 5;

  const exchange = async (type, payload, frameSeq, accept) => {
    const request = encodeFrame(type, session, frameSeq, payload);
    let last;
    for (let attempt = 0; attempt <= localRetry; attempt += 1) {
      if (attempt > 0) stats.retries += 1;
      let frame;
      try {
        frame = decodeFrame(await transport(request));
      } catch (error) {
        last = error;
        continue;   // timeout del transporte, respuesta dañada: reintentar
      }
      if (frame.type === TYPE.NAK && frame.payload.length === 16 && frame.session === 0 && frame.seq === 0) {
        last = new TransferError('FRAME');
        continue;   // el equipo recibió un marco dañado
      }
      if (frame.session !== session || frame.seq !== frameSeq) {
        last = new TransferError('FRAME', 'Respuesta de otra petición.');
        continue;
      }
      const result = accept(frame);
      if (result.retry) { last = result.error; continue; }
      return result.value;
    }
    throw last instanceof TransferError && last.code !== 'FRAME' ? last :
      new TransferError('RETRIES', undefined, { cause: last });
  };

  const replyOf = (frame) => {
    if (frame.type === TYPE.CAPS || frame.type === TYPE.STATUS_REPLY) return { value: frame };
    const reply = decodeReply(frame);
    if (reply.ok) return { value: reply };
    if (RETRYABLE.has(reply.code)) return { retry: true, error: new TransferError(reply.codeName, undefined, { reply }) };
    throw new TransferError(reply.codeName, undefined, { reply });
  };

  const cancelQuietly = async () => {
    try { await exchange(TYPE.CANCEL, undefined, seq, replyOf); } catch { /* el equipo aborta por timeout */ }
  };

  try {
    if (signal?.aborted) fail('CANCELLED');
    const caps = decodeCaps(await exchange(TYPE.HELLO, undefined, 0, (f) => {
      if (f.type === TYPE.CAPS) return { value: f };
      return replyOf(f);
    }));
    if (caps.versionMajor !== XFER.versionMajor || !(caps.formats & 1)) fail('VERSION');
    localRetry = Math.min(localRetry, caps.retryLimit);
    const chunkFrames = Math.min(options.maxChunkFrames ?? XFER.maxChunkFrames, caps.maxChunkFrames,
      XFER.maxChunkFrames);
    if (!(chunkFrames > 0)) fail('LIMIT');
    const manifest = manifestFromWave(wave, meta);
    const beginPayload = encodeBegin(manifest, caps);
    const total = wave.pcm.length;
    if (signal?.aborted) fail('CANCELLED');
    await exchange(TYPE.BEGIN, beginPayload, 0, replyOf);
    begun = true;
    onProgress?.({ phase: 'begin', sent: 0, total });
    let offset = 0;
    seq = 1;
    while (offset < total) {
      if (signal?.aborted) fail('CANCELLED');
      const frames = Math.min(chunkFrames, total - offset);
      const payload = encodeChunk(BigInt(offset), wave.pcm.subarray(offset, offset + frames));
      const reply = await exchange(TYPE.CHUNK, payload, seq, replyOf);
      if (reply.value !== BigInt(offset + frames)) fail('ORDER', undefined, { reply });
      offset += frames;
      seq += 1;
      stats.frames = offset;
      onProgress?.({ phase: 'chunk', sent: offset, total });
    }
    if (signal?.aborted) fail('CANCELLED');
    let finish;
    try {
      finish = await exchange(TYPE.FINISH, encodeFinish(manifest.frameCount, manifest.totalCrc32), seq, replyOf);
    } catch (error) {
      if (error.code !== 'RETRIES') throw error;
      // ACK de FINISH perdido: reconciliar por STATUS antes de afirmar nada.
      const status = decodeStatus(await exchange(TYPE.STATUS, undefined, seq + 1, replyOf));
      if (status.activeGeneration !== manifest.expectedGeneration && status.activeGeneration !== U64_MAX &&
          status.state === 0) {
        begun = false;
        onProgress?.({ phase: 'committed', sent: total, total });
        return { generation: status.activeGeneration, session, reconciled: true, ...stats };
      }
      throw error;
    }
    begun = false;
    onProgress?.({ phase: 'committed', sent: total, total });
    return { generation: finish.value, session, reconciled: false, ...stats };
  } catch (error) {
    if (begun) await cancelQuietly();
    throw error;
  }
}
