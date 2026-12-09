import assert from 'node:assert/strict';
import test from 'node:test';
import {
  EDIT_LIMITS, EditError, clampRootCents, framesForSeconds, remapLoop,
  rootCentsFromCorrection, trimWave,
} from '../../web/editor/edit.mjs';

const wave = (pcm, sampleRate = 48000) => ({ sampleRate, frameCount: pcm.length, pcm: Int16Array.from(pcm) });
const isEditError = (code) => (error) => error instanceof EditError && error.code === code;

test('recorta una copia exacta y deja intacta la muestra original', () => {
  const source = wave([1, 2, 3, 4, 5]);
  const out = trimWave(source, 1, 4);
  assert.deepEqual([...out.pcm], [2, 3, 4]);
  assert.equal(out.frameCount, 3);
  assert.equal(out.sampleRate, 48000);
  assert.deepEqual([...source.pcm], [1, 2, 3, 4, 5]);
  out.pcm[0] = 99;
  assert.deepEqual([...source.pcm], [1, 2, 3, 4, 5]);
});

test('rechaza recortes fuera de rango, invertidos o demasiado cortos', () => {
  const source = wave([1, 2, 3]);
  assert.throws(() => trimWave(source, -1, 2), isEditError('RANGE'));
  assert.throws(() => trimWave(source, 0.5, 2), isEditError('RANGE'));
  assert.throws(() => trimWave(source, 2, 2), isEditError('RANGE'));
  assert.throws(() => trimWave(source, 2, 1), isEditError('RANGE'));
  assert.throws(() => trimWave(source, 0, 4), isEditError('RANGE'));
  assert.throws(() => trimWave(wave([1]), 0, 1), isEditError('RANGE'));
  assert.equal(EDIT_LIMITS.minFrames, 2);
});

test('rechaza una muestra que no es PCM16 en memoria', () => {
  assert.throws(() => trimWave(null, 0, 1), isEditError('INVALID_INPUT'));
  assert.throws(() => trimWave({ sampleRate: 48000, pcm: [1, 2] }, 0, 1), isEditError('INVALID_INPUT'));
  assert.throws(() => trimWave({ sampleRate: 0, pcm: new Int16Array(2) }, 0, 1), isEditError('RATE'));
  assert.throws(() => trimWave({ sampleRate: 48000, pcm: new Int16Array(0) }, 0, 1), isEditError('DATA'));
});

test('convierte segundos a frames redondeando sin aceptar valores inválidos', () => {
  assert.equal(framesForSeconds(0, 44100), 0);
  assert.equal(framesForSeconds(0.5, 44100), 22050);
  assert.equal(framesForSeconds(1 / 24000, 24000), 1);
  assert.equal(framesForSeconds(0.0000416667, 24000), 1);
  assert.throws(() => framesForSeconds(-1, 48000), isEditError('RANGE'));
  assert.throws(() => framesForSeconds(Number.NaN, 48000), isEditError('RANGE'));
  assert.throws(() => framesForSeconds(Number.POSITIVE_INFINITY, 48000), isEditError('RANGE'));
  assert.throws(() => framesForSeconds(1, 0), isEditError('RATE'));
});

test('remapea un loop al recorte y falla si quedan menos de dos frames', () => {
  assert.deepEqual(remapLoop({ startFrame: 2, endFrame: 8 }, 2, 10), { startFrame: 0, endFrame: 6 });
  assert.deepEqual(remapLoop({ startFrame: 0, endFrame: 10 }, 3, 7), { startFrame: 0, endFrame: 4 });
  assert.deepEqual(remapLoop({ startFrame: 5, endFrame: 9 }, 0, 10), { startFrame: 5, endFrame: 9 });
  assert.throws(() => remapLoop({ startFrame: 0, endFrame: 3 }, 2, 4), isEditError('LOOP'));
  assert.throws(() => remapLoop({ startFrame: 4, endFrame: 4 }, 0, 8), isEditError('LOOP'));
  assert.throws(() => remapLoop(null, 0, 8), isEditError('INVALID_INPUT'));
  assert.throws(() => remapLoop({ startFrame: -1, endFrame: 4 }, 0, 8), isEditError('RANGE'));
});

test('limita y redondea root_cents, e invierte el signo de una corrección', () => {
  assert.equal(clampRootCents(0), 0);
  assert.equal(clampRootCents(12.6), 13);
  assert.equal(clampRootCents(-12.6), -13);
  assert.equal(clampRootCents(500), 99);
  assert.equal(clampRootCents(-500), -99);
  assert.throws(() => clampRootCents(Number.NaN), isEditError('CENTS'));
  assert.throws(() => clampRootCents('7'), isEditError('CENTS'));
  // Corrección positiva sube la reproducción: root_cents la compensa al revés.
  assert.equal(rootCentsFromCorrection(20), -20);
  assert.equal(rootCentsFromCorrection(-20), 20);
  assert.equal(rootCentsFromCorrection(250), -99);
});
