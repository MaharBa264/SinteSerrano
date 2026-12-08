import assert from 'node:assert/strict';
import test from 'node:test';
import { MidiNotes, outputIsAvailable, playKey } from '../../web/editor/midi.mjs';

function port() {
  return { sent: [], state: 'connected', send(bytes) { this.sent.push(bytes); } };
}

test('envía una sola pareja de eventos si dos controles sostienen la misma nota', () => {
  const midi = new MidiNotes();
  const output = port();
  midi.select(output);
  assert.equal(midi.press('key', 60, 90), true);
  assert.equal(midi.press('key', 62, 127), false);
  assert.equal(midi.press('pointer', 60, 110), true);
  assert.equal(midi.release('key'), true);
  assert.deepEqual(output.sent, [[0x90, 60, 90]]);
  midi.release('pointer');
  assert.equal(midi.release('pointer'), false);
  assert.deepEqual(output.sent, [[0x90, 60, 90], [0x80, 60, 0]]);
});

test('apaga las notas en el puerto y canal anteriores antes de cambiar', () => {
  const midi = new MidiNotes();
  const a = port();
  const b = port();
  midi.select(a);
  midi.setChannel(16);
  midi.press('finger', 72);
  midi.setChannel(2);
  midi.press('finger', 71);
  midi.select(b);
  midi.press('finger', 70);
  midi.releaseAll();
  assert.deepEqual(a.sent, [[0x9f, 72, 96], [0x8f, 72, 0], [0x91, 71, 96], [0x81, 71, 0]]);
  assert.deepEqual(b.sent, [[0x91, 70, 96], [0x81, 70, 0]]);
});

test('si falla un apagado, libera las demás notas y permite reintentar la pendiente', () => {
  const midi = new MidiNotes();
  const output = port();
  let fail = true;
  const send = output.send.bind(output);
  output.send = (bytes) => {
    if (fail && bytes[0] === 0x80 && bytes[1] === 60) throw new Error('fallo temporal');
    send(bytes);
  };
  midi.select(output);
  midi.press('one', 60);
  midi.press('two', 61);
  assert.throws(() => midi.releaseAll(), /temporal/);
  assert.deepEqual(output.sent.at(-1), [0x80, 61, 0]);
  fail = false;
  midi.releaseAll();
  assert.deepEqual(output.sent.at(-1), [0x80, 60, 0]);
});

test('tras desconexión descarta referencias y nunca repite ataques al reconectar', () => {
  const midi = new MidiNotes();
  const a = port();
  const b = port();
  midi.select(a);
  midi.press('key', 60);
  a.state = 'disconnected';
  assert.equal(midi.ready, false);
  assert.equal(midi.dropDisconnected(), true);
  assert.equal(midi.release('key'), false);
  midi.select(b);
  assert.deepEqual(b.sent, []);
  assert.equal(midi.press('key', 60), true);
});

test('valida rangos y compara teclas físicas sin activar atajos de edición', () => {
  const midi = new MidiNotes();
  const out = port();
  assert.equal(midi.press('a', 60), false);
  midi.select(out);
  assert.throws(() => midi.press('a', 128), RangeError);
  assert.throws(() => midi.press('a', 0, 0), RangeError);
  assert.throws(() => midi.setChannel(0), RangeError);
  assert.deepEqual(out.sent, []);
  assert.equal(outputIsAvailable({ state: 'connected' }), false);
  assert.equal(playKey({ code: 'KeyW' }), 61);
  assert.equal(playKey({ code: 'KeyW', ctrlKey: true }), undefined);
  assert.equal(playKey({ code: 'KeyW', repeat: true }), undefined);
});
