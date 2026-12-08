// SPDX-License-Identifier: GPL-3.0-only
export const MAX_COMPOSITION_JSON_BYTES = 16 * 1024 * 1024;
export const MAX_COMPOSITION_JSON_CHARACTERS = 16 * 1024 * 1024;
export const COMPOSITION_LIMITS = Object.freeze({
  maxNotes: 65536, maxTempoChanges: 1024, maxMeterChanges: 1024,
  maxTick: 0x0fffffff, maxTitleBytes: 128, maxIdCharacters: 64,
});
export const MIDI_CHANNEL_BY_LAYER = Object.freeze([0, 1, 2, 9, 3, 4]);

const ROOT_KEYS = ['format', 'version', 'ppqn', 'title', 'lengthTicks', 'loop', 'tempo', 'meter', 'notes'];
const NOTE_KEYS = ['id', 'tick', 'gate', 'pitch', 'velocity', 'layer'];
const encoder = new TextEncoder();
const invalid = (message) => { throw new TypeError(message); };

function record(value, keys, label) {
  if (value === null || typeof value !== 'object' || Array.isArray(value) ||
      ![Object.prototype, null].includes(Object.getPrototypeOf(value))) {
    invalid(`${label}: se requiere un objeto JSON.`);
  }
  const actual = Reflect.ownKeys(value);
  if (actual.length !== keys.length || actual.some((key) => !keys.includes(key))) {
    invalid(`${label}: faltan campos obligatorios o hay campos no permitidos.`);
  }
  for (const key of keys) {
    const descriptor = Object.getOwnPropertyDescriptor(value, key);
    if (!descriptor || !Object.hasOwn(descriptor, 'value') || !descriptor.enumerable) {
      invalid(`${label}: sólo se admiten datos JSON, sin getters.`);
    }
  }
  return value;
}

function array(value, maximum, minimum, label) {
  if (!Array.isArray(value) || value.length < minimum || value.length > maximum) {
    invalid(`${label}: cantidad fuera de límite.`);
  }
  if (Reflect.ownKeys(value).length !== value.length + 1) invalid(`${label}: array disperso o con campos extra.`);
  return Array.from({ length: value.length }, (_, index) => {
    const descriptor = Object.getOwnPropertyDescriptor(value, String(index));
    if (!descriptor || !Object.hasOwn(descriptor, 'value') || !descriptor.enumerable) {
      invalid(`${label}: array disperso o con getters.`);
    }
    return descriptor.value;
  });
}

function integer(value, minimum, maximum, label) {
  if (!Number.isInteger(value) || value < minimum || value > maximum) {
    invalid(`${label}: se requiere un entero entre ${minimum} y ${maximum}.`);
  }
  return value;
}

function titleText(value) {
  if (typeof value !== 'string' || value.length === 0 || value.length > COMPOSITION_LIMITS.maxTitleBytes ||
      value.trim().length === 0 || /\p{Cc}/u.test(value)) invalid('El título está vacío o fuera de límite.');
  for (const character of value) {
    const point = character.codePointAt(0);
    if (point >= 0xd800 && point <= 0xdfff) invalid('El título contiene Unicode inválido.');
  }
  if (encoder.encode(value).length > COMPOSITION_LIMITS.maxTitleBytes) invalid('El título excede el límite UTF-8.');
  return value;
}

function scheduleTick(value, index, previous, lengthTicks, label) {
  integer(value, 0, lengthTicks - 1, `${label}.tick`);
  if ((index === 0 && value !== 0) || value <= previous) invalid(`${label}: debe comenzar en cero y avanzar sin duplicados.`);
  return value;
}

/** Snapshot lógico v1. Devuelve copia profunda editable; no consulta un FM-1. */
export function validateComposition(value) {
  record(value, ROOT_KEYS, 'Composición');
  if (value.format !== 'sinteserrano-composition' || value.version !== 1 || value.ppqn !== 96) {
    invalid('Formato, versión o PPQN de composición no admitidos.');
  }
  const title = titleText(value.title);
  const lengthTicks = integer(value.lengthTicks, 1, COMPOSITION_LIMITS.maxTick, 'lengthTicks');
  let loop = null;
  if (value.loop !== null) {
    record(value.loop, ['startTick', 'endTick'], 'Loop');
    const startTick = integer(value.loop.startTick, 0, lengthTicks - 1, 'loop.startTick');
    const endTick = integer(value.loop.endTick, startTick + 1, lengthTicks, 'loop.endTick');
    loop = { startTick, endTick };
  }
  let previous = -1;
  const tempo = array(value.tempo, COMPOSITION_LIMITS.maxTempoChanges, 1, 'Tempo').map((item, index) => {
    record(item, ['tick', 'bpmMilli', 'pulse'], 'Tempo');
    const tick = scheduleTick(item.tick, index, previous, lengthTicks, 'tempo'); previous = tick;
    const bpmMilli = integer(item.bpmMilli, 20000, 300000, 'tempo.bpmMilli');
    if (item.pulse !== 'quarter' && item.pulse !== 'dotted-quarter') invalid('Unidad de pulso no admitida.');
    return { tick, bpmMilli, pulse: item.pulse };
  });
  previous = -1;
  const meter = array(value.meter, COMPOSITION_LIMITS.maxMeterChanges, 0, 'Métrica').map((item, index) => {
    record(item, ['tick', 'numerator', 'denominator'], 'Métrica');
    const tick = scheduleTick(item.tick, index, previous, lengthTicks, 'meter'); previous = tick;
    if (!((item.numerator === 3 && item.denominator === 4) ||
          (item.numerator === 6 && item.denominator === 8) ||
          (item.numerator === 4 && item.denominator === 4))) invalid('Métrica no admitida.');
    return { tick, numerator: item.numerator, denominator: item.denominator };
  });
  const ids = new Set();
  const notes = array(value.notes, COMPOSITION_LIMITS.maxNotes, 0, 'Notas').map((item) => {
    record(item, NOTE_KEYS, 'Nota');
    if (typeof item.id !== 'string' || item.id.length > COMPOSITION_LIMITS.maxIdCharacters ||
        !/^[A-Za-z0-9_-]+$/.test(item.id) || ids.has(item.id)) invalid('Identidad de nota inválida o duplicada.');
    ids.add(item.id);
    const tick = integer(item.tick, 0, COMPOSITION_LIMITS.maxTick, 'nota.tick');
    const gate = integer(item.gate, 1, COMPOSITION_LIMITS.maxTick, 'nota.gate');
    if (tick + gate > lengthTicks) invalid(`La nota ${item.id} termina fuera de la composición.`);
    return {
      id: item.id, tick, gate,
      pitch: integer(item.pitch, 0, 127, 'nota.pitch'),
      velocity: integer(item.velocity, 1, 127, 'nota.velocity'),
      layer: integer(item.layer, 0, 5, 'nota.layer'),
    };
  });
  return { format: 'sinteserrano-composition', version: 1, ppqn: 96, title, lengthTicks, loop, tempo, meter, notes };
}

function checkJSONSize(text) {
  if (typeof text !== 'string') invalid('El archivo JSON debe ser texto.');
  if (text.length > MAX_COMPOSITION_JSON_CHARACTERS) invalid('El JSON excede el límite de caracteres.');
  let bytes = 0;
  for (const character of text) {
    const point = character.codePointAt(0);
    bytes += point < 128 ? 1 : point < 2048 ? 2 : point < 65536 ? 3 : 4;
    if (bytes > MAX_COMPOSITION_JSON_BYTES) invalid('El JSON excede el límite de bytes UTF-8.');
  }
}

export function parseCompositionJSON(text) {
  checkJSONSize(text);
  let value;
  try { value = JSON.parse(text); } catch { invalid('El archivo no contiene JSON válido.'); }
  return validateComposition(value);
}

export function compositionToJSON(value) {
  const text = JSON.stringify(validateComposition(value), null, 2) + '\n';
  checkJSONSize(text);
  return text;
}

function vlq(value) {
  const result = [value % 128];
  while (value >= 128) {
    value = Math.floor(value / 128);
    result.unshift((value % 128) | 128);
  }
  return result;
}

function meta(type, data) { return [0xff, type, ...vlq(data.length), ...data]; }

function assertMIDIVoices(notes) {
  const endByVoice = new Map();
  const ordered = notes.map((note, index) => ({ note, index }))
    .sort((a, b) => a.note.tick - b.note.tick || a.index - b.index);
  for (const { note } of ordered) {
    const key = note.layer * 128 + note.pitch;
    if ((endByVoice.get(key) ?? -1) > note.tick) {
      throw new RangeError('MIDI1 no distingue notas superpuestas de igual pitch y capa; conserve el JSON editable.');
    }
    endByVoice.set(key, note.tick + note.gate);
  }
}

/** SMF0 PPQN96. Marcadores de loop no fuerzan reproducción cíclica en DAW. */
export function compositionToMIDI(value) {
  const composition = validateComposition(value);
  assertMIDIVoices(composition.notes);
  const events = [];
  function push(tick, priority, bytes) { events.push({ tick, priority, order: events.length, bytes }); }
  push(0, 0, meta(3, [...encoder.encode(composition.title)]));
  for (const tempo of composition.tempo) {
    const numerator = tempo.pulse === 'quarter' ? 60000000000 : 40000000000;
    const micros = Math.round(numerator / tempo.bpmMilli);
    push(tempo.tick, 0, meta(0x51, [(micros >>> 16) & 255, (micros >>> 8) & 255, micros & 255]));
  }
  for (const meter of composition.meter) {
    push(meter.tick, 0, meta(0x58, [meter.numerator, meter.denominator === 8 ? 3 : 2,
      meter.numerator === 6 ? 36 : 24, 8]));
  }
  if (composition.loop) {
    push(composition.loop.startTick, 0, meta(6, [...encoder.encode('LOOP_START')]));
    push(composition.loop.endTick, 0, meta(6, [...encoder.encode('LOOP_END')]));
  }
  for (const note of composition.notes) {
    const channel = MIDI_CHANNEL_BY_LAYER[note.layer];
    push(note.tick, 2, [0x90 | channel, note.pitch, note.velocity]);
    push(note.tick + note.gate, 1, [0x80 | channel, note.pitch, 0]);
  }
  push(composition.lengthTicks, 3, meta(0x2f, []));
  events.sort((a, b) => a.tick - b.tick || a.priority - b.priority || a.order - b.order);
  const payload = [];
  let previous = 0;
  for (const event of events) {
    payload.push(...vlq(event.tick - previous), ...event.bytes);
    previous = event.tick;
  }
  const bytes = new Uint8Array(22 + payload.length);
  bytes.set([77, 84, 104, 100, 0, 0, 0, 6, 0, 0, 0, 1, 0, 96, 77, 84, 114, 107]);
  new DataView(bytes.buffer).setUint32(18, payload.length, false);
  bytes.set(payload, 22);
  return bytes;
}

/** Fixture sintético original del editor: no es una lectura de firmware. */
export function createDemoComposition() {
  const rows = [[0, 60, 57, 100], [72, 36, 60, 82], [144, 48, 64, 91],
    [288, 60, 59, 100], [360, 36, 62, 82], [432, 48, 65, 91]];
  return validateComposition({
    format: 'sinteserrano-composition', version: 1, ppqn: 96,
    title: 'Motivo y respuesta', lengthTicks: 576,
    loop: { startTick: 0, endTick: 576 },
    tempo: [{ tick: 0, bpmMilli: 120000, pulse: 'quarter' }],
    meter: [{ tick: 0, numerator: 3, denominator: 4 }],
    notes: rows.map(([tick, gate, pitch, velocity], index) => ({ id: `n${index + 1}`, tick, gate, pitch, velocity, layer: 4 })),
  });
}
