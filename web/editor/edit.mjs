// SPDX-License-Identifier: GPL-3.0-only
// Edición pura de muestras para el editor: recorte, remapeo de loop y cents.
// No conoce DOM ni transporte; un error nunca modifica la muestra cargada.
// Ver docs/contracts/audio-storage-editor.md §Editor y afinación.

export const EDIT_LIMITS = Object.freeze({
  minFrames: 2,
  maxRootCents: 99,
});

export class EditError extends Error {
  constructor(code, message) {
    super(message);
    this.name = 'EditError';
    this.code = code;
  }
}

function fail(code, message) {
  throw new EditError(code, message);
}

function assertWave(wave) {
  if (wave === null || typeof wave !== 'object') fail('INVALID_INPUT', 'Falta la muestra.');
  if (!(wave.pcm instanceof Int16Array) || !(wave.pcm.buffer instanceof ArrayBuffer)) {
    fail('INVALID_INPUT', 'Se requiere PCM16 mono en memoria.');
  }
  if (wave.pcm.length === 0) fail('DATA', 'La muestra está vacía.');
  if (!Number.isInteger(wave.sampleRate) || wave.sampleRate <= 0) {
    fail('RATE', 'La tasa debe ser un entero positivo.');
  }
  return wave;
}

function assertFrame(value, name) {
  if (!Number.isSafeInteger(value) || value < 0) {
    fail('RANGE', `${name} debe ser un frame entero no negativo.`);
  }
  return value;
}

/** Convierte segundos de la interfaz a un frame, redondeando al más cercano. */
export function framesForSeconds(seconds, sampleRate) {
  if (typeof seconds !== 'number' || !Number.isFinite(seconds) || seconds < 0) {
    fail('RANGE', 'Los segundos deben ser un número finito no negativo.');
  }
  if (!Number.isInteger(sampleRate) || sampleRate <= 0) {
    fail('RATE', 'La tasa debe ser un entero positivo.');
  }
  const frames = Math.round(seconds * sampleRate);
  if (!Number.isSafeInteger(frames)) fail('RANGE', 'El tiempo supera el rango de frames.');
  return frames;
}

/**
 * Devuelve una copia del rango [startFrame, endFrame) sin tocar la fuente.
 * El resultado conserva la tasa; los índices de loop deben recalcularse aparte.
 */
export function trimWave(wave, startFrame, endFrame) {
  assertWave(wave);
  assertFrame(startFrame, 'El inicio');
  assertFrame(endFrame, 'El fin');
  if (startFrame >= endFrame) fail('RANGE', 'El recorte debe conservar al menos un frame.');
  if (endFrame > wave.pcm.length) fail('RANGE', 'El fin del recorte supera la muestra.');
  if (endFrame - startFrame < EDIT_LIMITS.minFrames) {
    fail('RANGE', `El recorte debe durar al menos ${EDIT_LIMITS.minFrames} frames.`);
  }
  return {
    sampleRate: wave.sampleRate,
    frameCount: endFrame - startFrame,
    pcm: wave.pcm.slice(startFrame, endFrame),
  };
}

/**
 * Recalcula un loop sobre la muestra final: lo desplaza al nuevo origen y lo
 * recorta al rango conservado. Falla si quedan menos de dos frames.
 * loop usa frames de la muestra anterior; devuelve frames de la recortada.
 */
export function remapLoop(loop, trimStart, trimEnd) {
  if (loop === null || typeof loop !== 'object') fail('INVALID_INPUT', 'Falta el loop.');
  assertFrame(trimStart, 'El inicio del recorte');
  assertFrame(trimEnd, 'El fin del recorte');
  const start = assertFrame(loop.startFrame, 'El inicio del loop');
  const end = assertFrame(loop.endFrame, 'El fin del loop');
  if (start >= end) fail('LOOP', 'El loop debe tener inicio menor que fin.');
  if (trimStart >= trimEnd) fail('RANGE', 'El recorte debe conservar al menos un frame.');
  const clippedStart = Math.max(start, trimStart);
  const clippedEnd = Math.min(end, trimEnd);
  if (clippedEnd - clippedStart < EDIT_LIMITS.minFrames) {
    fail('LOOP', 'El loop no sobrevive al recorte: quedan menos de dos frames.');
  }
  return { startFrame: clippedStart - trimStart, endFrame: clippedEnd - trimStart };
}

/** Redondea y limita root_cents al rango admitido por el manifest (-99..99). */
export function clampRootCents(value) {
  if (typeof value !== 'number' || !Number.isFinite(value)) {
    fail('CENTS', 'La desviación debe ser un número finito.');
  }
  return Math.max(-EDIT_LIMITS.maxRootCents,
    Math.min(EDIT_LIMITS.maxRootCents, Math.round(value)));
}

/**
 * Un control de corrección positivo sube la altura de reproducción; root_cents
 * guarda el signo inverso (positivo = la muestra original ya era más aguda).
 */
export function rootCentsFromCorrection(correctionCents) {
  return -clampRootCents(correctionCents);
}
