// SPDX-License-Identifier: GPL-3.0-only
// Perfil de preparación en memoria; no capacidad ni protocolo del FM-1.
export const WAVE_LIMITS = Object.freeze({
  maxFileBytes: 16 * 1024 * 1024,
  maxFrames: 4_194_304,
  minSampleRate: 8000,
  maxSampleRate: 192000,
  maxChunks: 1024,
});

export class WaveError extends Error {
  constructor(code, message) {
    super(message);
    this.name = 'WaveError';
    this.code = code;
  }
}

function fail(code, message) {
  throw new WaveError(code, message);
}

function inputView(input) {
  let view;
  try {
    if (input instanceof ArrayBuffer) {
      view = new DataView(input);
    } else if (ArrayBuffer.isView(input) && input.buffer instanceof ArrayBuffer) {
      view = new DataView(input.buffer, input.byteOffset, input.byteLength);
    } else {
      fail('INVALID_INPUT', 'Se requiere un ArrayBuffer o una vista no compartida.');
    }
  } catch (error) {
    if (error instanceof WaveError) throw error;
    fail('INVALID_INPUT', 'El buffer de entrada no está disponible.');
  }
  if (view.byteLength > WAVE_LIMITS.maxFileBytes) {
    fail('LIMIT', 'El archivo supera el límite de 16 MiB del preparador.');
  }
  return view;
}

function readTag(view, offset) {
  return String.fromCharCode(view.getUint8(offset), view.getUint8(offset + 1),
    view.getUint8(offset + 2), view.getUint8(offset + 3));
}

function validRate(sampleRate) {
  if (!Number.isInteger(sampleRate) || sampleRate < WAVE_LIMITS.minSampleRate ||
      sampleRate > WAVE_LIMITS.maxSampleRate) {
    fail('FORMAT', 'La tasa debe ser un entero entre 8000 y 192000 Hz.');
  }
}

function readFormat(view, offset, size) {
  if (size !== 16 && size !== 18) {
    fail('FORMAT', 'Sólo se admite fmt PCM16 de 16 o 18 bytes.');
  }
  const format = view.getUint16(offset, true);
  const channels = view.getUint16(offset + 2, true);
  const sampleRate = view.getUint32(offset + 4, true);
  const byteRate = view.getUint32(offset + 8, true);
  const blockAlign = view.getUint16(offset + 12, true);
  const bits = view.getUint16(offset + 14, true);
  if (format !== 1 || bits !== 16 || (channels !== 1 && channels !== 2) ||
      (size === 18 && view.getUint16(offset + 16, true) !== 0)) {
    fail('FORMAT', 'Se admite WAV PCM16 mono o estéreo, sin extensión de codec.');
  }
  validRate(sampleRate);
  if (blockAlign !== channels * 2 || byteRate !== sampleRate * blockAlign) {
    fail('FORMAT', 'blockAlign o byteRate no coincide con la tasa y los canales.');
  }
  return { channels, sampleRate, blockAlign };
}

/** Parsea RIFF/WAVE PCM16 y devuelve una copia mono. No resamplea ni conecta. */
export function parseWave(input) {
  const view = inputView(input);
  const end = view.byteLength;
  if (end < 12) fail('TRUNCATED', 'La cabecera WAV está incompleta.');
  if (readTag(view, 0) !== 'RIFF' || readTag(view, 8) !== 'WAVE') {
    fail('RIFF', 'Se requiere RIFF/WAVE little-endian; RF64 y RIFX no se admiten.');
  }
  const riffSize = view.getUint32(4, true);
  if (riffSize < 4 || riffSize + 8 !== end) {
    fail('RIFF', 'El tamaño RIFF debe coincidir exactamente con el archivo.');
  }
  let format = null;
  let data = null;
  let offset = 12;
  let chunks = 0;
  while (offset < end) {
    if (end - offset < 8) fail('TRUNCATED', 'La cabecera de un chunk está incompleta.');
    chunks += 1;
    if (chunks > WAVE_LIMITS.maxChunks) fail('LIMIT', 'El archivo contiene demasiados chunks.');
    const id = readTag(view, offset);
    const size = view.getUint32(offset + 4, true);
    const body = offset + 8;
    const paddedSize = size + (size % 2);
    if (paddedSize > end - body) {
      fail('TRUNCATED', 'Un chunk o su padding excede el archivo.');
    }
    if (id === 'fmt ') {
      if (format !== null) fail('DUPLICATE', 'El archivo contiene más de un chunk fmt.');
      format = readFormat(view, body, size);
    } else if (id === 'data') {
      if (data !== null) fail('DUPLICATE', 'El archivo contiene más de un chunk data.');
      data = { offset: body, size };
    }
    offset = body + paddedSize;
  }
  if (format === null || data === null) fail('MISSING', 'Falta el chunk fmt o data.');
  if (data.size === 0 || data.size % format.blockAlign !== 0) {
    fail('DATA', 'Los datos PCM deben contener frames completos y no estar vacíos.');
  }
  const frameCount = data.size / format.blockAlign;
  if (frameCount > WAVE_LIMITS.maxFrames) fail('LIMIT', 'La muestra supera el límite de frames.');
  // Reservar PCM sólo después de validar todos los chunks, formatos y límites.
  const pcm = new Int16Array(frameCount);
  for (let frame = 0; frame < frameCount; frame += 1) {
    const at = data.offset + frame * format.blockAlign;
    const left = view.getInt16(at, true);
    pcm[frame] = format.channels === 1 ? left :
      Math.trunc((left + view.getInt16(at + 2, true)) / 2);
  }
  return { sampleRate: format.sampleRate, frameCount, pcm };
}

function writeTag(view, offset, value) {
  for (let index = 0; index < 4; index += 1) {
    view.setUint8(offset + index, value.charCodeAt(index));
  }
}

/** Descarga preparada: WAV PCM16 mono canónico, datos nuevos y little-endian. */
export function encodeWave(input) {
  if (input === null || typeof input !== 'object' ||
      !(input.pcm instanceof Int16Array) || !(input.pcm.buffer instanceof ArrayBuffer)) {
    fail('INVALID_INPUT', 'Se requiere un objeto con pcm Int16Array no compartido.');
  }
  const { sampleRate, pcm } = input;
  validRate(sampleRate);
  // Un ArrayBuffer separado/detached no es una fuente PCM disponible.
  try {
    new DataView(pcm.buffer, pcm.byteOffset, pcm.byteLength);
  } catch {
    fail('INVALID_INPUT', 'El buffer PCM no está disponible.');
  }
  const frameCount = pcm.length;
  if (frameCount === 0) fail('DATA', 'No se puede exportar una muestra vacía.');
  if (frameCount > WAVE_LIMITS.maxFrames) fail('LIMIT', 'La muestra supera el límite de frames.');
  const payloadBytes = frameCount * 2;
  const fileBytes = 44 + payloadBytes;
  if (fileBytes > WAVE_LIMITS.maxFileBytes) fail('LIMIT', 'El WAV supera el límite de archivo.');
  const buffer = new ArrayBuffer(fileBytes);
  const view = new DataView(buffer);
  writeTag(view, 0, 'RIFF');
  view.setUint32(4, 36 + payloadBytes, true);
  writeTag(view, 8, 'WAVE');
  writeTag(view, 12, 'fmt ');
  view.setUint32(16, 16, true);
  view.setUint16(20, 1, true);
  view.setUint16(22, 1, true);
  view.setUint32(24, sampleRate, true);
  view.setUint32(28, sampleRate * 2, true);
  view.setUint16(32, 2, true);
  view.setUint16(34, 16, true);
  writeTag(view, 36, 'data');
  view.setUint32(40, payloadBytes, true);
  for (let frame = 0; frame < frameCount; frame += 1) {
    view.setInt16(44 + frame * 2, pcm[frame], true);
  }
  return buffer;
}
