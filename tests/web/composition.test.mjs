// SPDX-License-Identifier: GPL-3.0-only
import test from 'node:test';
import assert from 'node:assert/strict';
import {
  validateComposition, parseCompositionJSON, compositionToJSON,
  compositionToMIDI, createDemoComposition, COMPOSITION_LIMITS,
  MAX_COMPOSITION_JSON_BYTES, MAX_COMPOSITION_JSON_CHARACTERS, MIDI_CHANNEL_BY_LAYER,
} from '../../web/editor/composition.mjs';

const fixture = (overrides = {}) => ({
  format: 'sinteserrano-composition', version: 1, ppqn: 96, title: 'C',
  lengthTicks: 96, loop: null,
  tempo: [{ tick: 0, bpmMilli: 120000, pulse: 'quarter' }],
  meter: [{ tick: 0, numerator: 3, denominator: 4 }],
  notes: [{ id: 'n1', tick: 0, gate: 96, pitch: 60, velocity: 100, layer: 4 }],
  ...overrides,
});

// Lector de test independiente: no comparte encoder ni helpers del módulo.
function readSMF(bytes) {
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const tag = (offset) => String.fromCharCode(...bytes.slice(offset, offset + 4));
  assert.equal(tag(0), 'MThd'); assert.equal(view.getUint32(4), 6);
  assert.equal(view.getUint16(8), 0); assert.equal(view.getUint16(10), 1);
  assert.equal(view.getUint16(12), 96); assert.equal(tag(14), 'MTrk');
  assert.equal(view.getUint32(18), bytes.length - 22);
  let offset = 22, tick = 0;
  const events = [];
  function vlq() {
    let value = 0;
    for (let i = 0; i < 4; i++) {
      assert.ok(offset < bytes.length);
      const byte = bytes[offset++]; value = value * 128 + (byte & 127);
      if (!(byte & 128)) return value;
    }
    assert.fail('VLQ excede cuatro bytes');
  }
  while (offset < bytes.length) {
    tick += vlq();
    const status = bytes[offset++];
    if (status === 0xff) {
      const type = bytes[offset++], length = vlq();
      assert.ok(offset + length <= bytes.length);
      events.push({ tick, status, type, data: [...bytes.slice(offset, offset + length)] });
      offset += length;
    } else {
      assert.ok((status & 0xf0) === 0x80 || (status & 0xf0) === 0x90);
      assert.ok(offset + 2 <= bytes.length);
      const data = [...bytes.slice(offset, offset + 2)];
      assert.ok(data.every((value) => value < 128));
      events.push({ tick, status, data }); offset += 2;
    }
  }
  assert.equal(offset, bytes.length);
  assert.deepEqual(events.at(-1), { tick, status: 255, type: 47, data: [] });
  return events;
}

test('JSON validado conserva datos originales y entrega copia editable profunda', () => {
  const input = fixture({ title: 'Río y quena 🎶' });
  const before = structuredClone(input);
  const copy = validateComposition(input);
  assert.deepEqual(copy, before); assert.notEqual(copy, input);
  copy.notes[0].pitch = 62; copy.tempo[0].bpmMilli = 90000;
  assert.deepEqual(input, before);
  const json = compositionToJSON(input);
  assert.equal(typeof json, 'string'); assert.ok(json.endsWith('\n'));
  assert.deepEqual(JSON.parse(json), before);
  assert.deepEqual(parseCompositionJSON(json), before);
  assert.deepEqual(input, before);
});

test('demo es un fixture nuevo de seis notas; procedencia fuera del schema', () => {
  const a = createDemoComposition(), b = createDemoComposition();
  assert.equal(a.lengthTicks, 576); assert.equal(a.notes.length, 6);
  assert.equal(a.notes[0].pitch, 57); assert.equal(a.notes[3].tick, 288);
  assert.equal(a.notes[5].pitch, 65);
  assert.deepEqual(validateComposition(a), a);
  a.notes[0].pitch = 127; assert.equal(b.notes[0].pitch, 57);
  assert.throws(() => validateComposition({ ...b, origin: 'FM1' }));
  const noteOrigin = structuredClone(b); noteOrigin.notes[0].origin = 'MANUAL';
  assert.throws(() => validateComposition(noteOrigin));
});

test('SMF mínimo coincide con bytes literales, longitudes y EOT', () => {
  const bytes = compositionToMIDI(fixture());
  assert.ok(bytes instanceof Uint8Array);
  const expected = '4d546864000000060000000100604d54726b00000020' +
    '00ff03014300ff510307a12000ff58040302180800933c6460833c0000ff2f00';
  assert.equal(Buffer.from(bytes).toString('hex'), expected);
  const events = readSMF(bytes);
  assert.deepEqual(events.filter((e) => e.status !== 255), [
    { tick: 0, status: 0x93, data: [60, 100] },
    { tick: 96, status: 0x83, data: [60, 0] },
  ]);
});

test('OFF precede ON en retrigger y la entrada no se reordena', () => {
  const input = fixture({ lengthTicks: 192, notes: [
    { id: 'c', tick: 96, gate: 24, pitch: 64, velocity: 90, layer: 4 },
    { id: 'a', tick: 0, gate: 96, pitch: 60, velocity: 100, layer: 4 },
    { id: 'b', tick: 96, gate: 48, pitch: 60, velocity: 80, layer: 4 },
    { id: 'd', tick: 96, gate: 48, pitch: 67, velocity: 70, layer: 1 },
  ] });
  const before = structuredClone(input);
  const events = readSMF(compositionToMIDI(input)).filter((e) => e.tick === 96);
  assert.deepEqual(events.map((e) => e.status), [0x83, 0x93, 0x93, 0x91]);
  assert.deepEqual(events.map((e) => e.data), [[60, 0], [64, 90], [60, 80], [67, 70]]);
  assert.deepEqual(input, before);
});

test('negra y puntillo convierten tempo; cambios conservan sus ticks', () => {
  const input = fixture({ lengthTicks: 288, tempo: [
    { tick: 0, bpmMilli: 120000, pulse: 'quarter' },
    { tick: 96, bpmMilli: 80000, pulse: 'dotted-quarter' },
    { tick: 192, bpmMilli: 300000, pulse: 'quarter' },
  ], meter: [
    { tick: 0, numerator: 3, denominator: 4 },
    { tick: 96, numerator: 6, denominator: 8 },
    { tick: 192, numerator: 4, denominator: 4 },
  ] });
  const events = readSMF(compositionToMIDI(input));
  assert.deepEqual(events.filter((e) => e.type === 0x51).map((e) => [e.tick, e.data]), [
    [0, [7, 161, 32]], [96, [7, 161, 32]], [192, [3, 13, 64]],
  ]);
  assert.deepEqual(events.filter((e) => e.type === 0x58).map((e) => [e.tick, e.data]), [
    [0, [3, 2, 24, 8]], [96, [6, 3, 36, 8]], [192, [4, 2, 24, 8]],
  ]);
  assert.deepEqual(events.filter((e) => e.tick === 96).map((e) => e.type ?? e.status), [0x51, 0x58, 0x83]);
  const dotted120 = readSMF(compositionToMIDI(fixture({
    tempo: [{ tick: 0, bpmMilli: 120000, pulse: 'dotted-quarter' }],
  }))).find((e) => e.type === 0x51);
  assert.deepEqual(dotted120.data, [5, 22, 21]); // 333333 microsegundos/negra.
});

test('loops son marcadores exactos; libre no impone una métrica', () => {
  const input = fixture({ lengthTicks: 384, loop: { startTick: 48, endTick: 288 }, meter: [] });
  const events = readSMF(compositionToMIDI(input));
  assert.equal(events.some((e) => e.type === 0x58), false);
  assert.deepEqual(events.filter((e) => e.type === 6).map((e) => [e.tick, String.fromCharCode(...e.data)]),
    [[48, 'LOOP_START'], [288, 'LOOP_END']]);
  assert.equal(events.at(-1).tick, 384);
  assert.deepEqual(parseCompositionJSON(compositionToJSON(input)).loop, input.loop);
});

test('cada capa conserva canal propio; igual pitch entre capas es exportable', () => {
  const notes = Array.from({ length: 6 }, (_, layer) => ({
    id: `n${layer}`, tick: 0, gate: 96, pitch: 60, velocity: 100, layer,
  }));
  const events = readSMF(compositionToMIDI(fixture({ notes })));
  assert.deepEqual(events.filter((e) => (e.status & 0xf0) === 0x90).map((e) => e.status & 15),
    [0, 1, 2, 9, 3, 4]);
  assert.deepEqual(MIDI_CHANNEL_BY_LAYER, [0, 1, 2, 9, 3, 4]);
});

test('JSON conserva superposición de igual pitch, MIDI la rechaza sin mutar', () => {
  const input = fixture({ notes: [
    { id: 'a', tick: 0, gate: 96, pitch: 60, velocity: 100, layer: 4 },
    { id: 'b', tick: 48, gate: 48, pitch: 60, velocity: 80, layer: 4 },
  ] });
  const before = structuredClone(input);
  assert.deepEqual(parseCompositionJSON(compositionToJSON(input)), input);
  assert.throws(() => compositionToMIDI(input), /superpuest/i);
  assert.deepEqual(input, before);
});

test('VLQ soporta fronteras y máximo28 bits sin overflow ni truncamiento', () => {
  for (const lengthTicks of [1, 127, 128, 16383, 16384, 0x0fffffff]) {
    const bytes = compositionToMIDI(fixture({ lengthTicks, notes: [], meter: [] }));
    assert.equal(readSMF(bytes).at(-1).tick, lengthTicks);
    if (lengthTicks === 0x0fffffff)
      assert.deepEqual([...bytes.slice(-7)], [255, 255, 255, 127, 255, 47, 0]);
  }
  const boundary = fixture({ lengthTicks: 0x0fffffff, notes: [
    { id: 'last', tick: 0x0ffffffe, gate: 1, pitch: 127, velocity: 127, layer: 5 },
  ] });
  assert.equal(readSMF(compositionToMIDI(boundary)).at(-1).tick, 0x0fffffff);
});

test('valida tipos, gates, final, IDs, tempo, métrica y loop sin clamp', () => {
  const bad = [
    { version: 2 }, { ppqn: 192 }, { lengthTicks: 0 }, { lengthTicks: 0x10000000 },
    { lengthTicks: Number.MAX_SAFE_INTEGER + 1 }, { title: '' }, { title: '\u0000' },
    { title: '\ud800' }, { title: 'é'.repeat(65) }, { loop: { startTick: 5, endTick: 5 } },
    { loop: { startTick: -1, endTick: 96 } }, { loop: { startTick: 0, endTick: 97 } },
    { tempo: [] }, { tempo: [{ tick: 1, bpmMilli: 120000, pulse: 'quarter' }] },
    { tempo: [{ tick: 0, bpmMilli: 19999, pulse: 'quarter' }] },
    { tempo: [{ tick: 0, bpmMilli: 300001, pulse: 'quarter' }] },
    { tempo: [{ tick: 0, bpmMilli: 120000, pulse: 'eighth' }] },
    { meter: [{ tick: 0, numerator: 5, denominator: 4 }] },
    { meter: [{ tick: 1, numerator: 3, denominator: 4 }] },
    { notes: Array(COMPOSITION_LIMITS.maxNotes + 1).fill(fixture().notes[0]) },
  ];
  for (const change of bad) assert.throws(() => validateComposition(fixture(change)));
  for (const change of [
    { tick: -1 }, { tick: 1 }, { tick: 0.5 }, { tick: '0' }, { gate: 0 }, { gate: 97 },
    { pitch: 128 }, { pitch: NaN }, { velocity: 0 }, { velocity: Infinity },
    { layer: 6 }, { layer: -1 }, { id: '' }, { id: 'x'.repeat(65) }, { id: '__ proto' },
  ]) {
    const value = fixture(); Object.assign(value.notes[0], change);
    assert.throws(() => validateComposition(value));
  }
  const duplicate = fixture(); duplicate.notes.push({ ...duplicate.notes[0] });
  assert.throws(() => validateComposition(duplicate));
  const duplicateTempo = fixture(); duplicateTempo.tempo.push({ ...duplicateTempo.tempo[0] });
  assert.throws(() => validateComposition(duplicateTempo));
  const outOfOrder = fixture({ lengthTicks: 288, tempo: [
    { tick: 0, bpmMilli: 120000, pulse: 'quarter' }, { tick: 192, bpmMilli: 120000, pulse: 'quarter' },
    { tick: 96, bpmMilli: 120000, pulse: 'quarter' },
  ] });
  assert.throws(() => validateComposition(outOfOrder));
});

test('preflight JSON exporta límites en bytes/UTF16 y los aplica antes de parsear', () => {
  assert.equal(MAX_COMPOSITION_JSON_BYTES, 16777216);
  assert.equal(MAX_COMPOSITION_JSON_CHARACTERS, 16777216);
  assert.throws(() => parseCompositionJSON(' '.repeat(MAX_COMPOSITION_JSON_CHARACTERS + 1)), /límite/i);
  assert.throws(() => parseCompositionJSON('á'.repeat(MAX_COMPOSITION_JSON_BYTES / 2 + 1)), /límite/i);
  assert.throws(() => parseCompositionJSON(123));
  assert.throws(() => parseCompositionJSON('{'));
  assert.throws(() => parseCompositionJSON('null'));
});

test('rechaza arrays dispersos, prototipos y getters sin ejecutarlos', () => {
  assert.throws(() => validateComposition(fixture({ notes: Array(1) })));
  assert.throws(() => validateComposition(Object.create(fixture())));
  let called = false;
  const value = fixture();
  Object.defineProperty(value.notes[0], 'pitch', { enumerable: true, get() { called = true; return 60; } });
  assert.throws(() => validateComposition(value));
  assert.equal(called, false);
});
