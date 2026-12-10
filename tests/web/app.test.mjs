import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import test from 'node:test';
import { encodeWave, parseWave } from '../../web/editor/wave.mjs';
import { TYPE, decodeFrame } from '../../web/editor/transfer.mjs';
import { fakeDevice } from './ssxf-device.mjs';

// Minimal surface for the app's DOM wiring, file picks, and fake MIDI output.
class Element {
  listeners = new Map();
  children = [];
  files = [];
  dataset = {};
  style = {};
  value = '';
  disabled = false;

  addEventListener(type, listener) {
    const callbacks = this.listeners.get(type) ?? [];
    callbacks.push(listener);
    this.listeners.set(type, callbacks);
  }
  async fire(type, data = {}) {
    for (const listener of this.listeners.get(type) ?? []) {
      await listener({ target: this, preventDefault() {}, ...data });
    }
  }
  replaceChildren(...children) { this.children = children; this.value = ''; }
  append(...children) { this.children.push(...children); }
  add(child) { this.append(child); }
  setAttribute() {}
  setPointerCapture() {}
  remove() {}
}

test('la app abre una salida MIDI y descarga WAV, JSON y MIDI desde sus controles', async (t) => {
  const html = await readFile(new URL('../../web/editor/index.html', import.meta.url), 'utf8');
  const controls = new Map([...html.matchAll(/ id="([^"]+)"/g)].map(([, id]) => [id, new Element()]));
  const downloads = new Map();
  const sent = [];
  const wing = new Element();
  const body = new Element();
  let blob;
  const output = { id: 'test', name: 'FM-1 de prueba', state: 'connected',
    async open() {}, send(bytes) { sent.push(bytes); } };
  const access = new Element();
  access.outputs = new Map([[output.id, output]]);
  const setGlobal = (key, value) => {
    const old = Object.getOwnPropertyDescriptor(globalThis, key);
    Object.defineProperty(globalThis, key, { configurable: true, value });
    t.after(() => {
      if (old) Object.defineProperty(globalThis, key, old);
      else delete globalThis[key];
    });
  };
  setGlobal('window', wing);
  setGlobal('document', Object.assign(new Element(), {
    body,
    getElementById(id) { return controls.get(id); },
    createElement(tag) {
      const element = new Element();
      if (tag === 'a') element.click = () => downloads.set(element.download, blob);
      return element;
    },
  }));
  setGlobal('navigator', {
    async requestMIDIAccess(options) {
      assert.deepEqual(options, { sysex: false });
      return access;
    },
  });
  setGlobal('Option', function Option(text, value) { this.text = text; this.value = value; });
  t.mock.method(URL, 'createObjectURL', (value) => { blob = value; return 'blob:test'; });
  t.mock.method(globalThis, 'setTimeout', () => {});
  await import('../../web/editor/app.mjs');

  await controls.get('enable-midi').fire('click');
  const select = controls.get('midi-output');
  assert.equal(select.children[1].text, 'FM-1 de prueba');
  select.value = output.id;
  await select.fire('change');
  assert.match(controls.get('midi-status').textContent, /Salida activa/);

  await wing.fire('keydown', { code: 'KeyA' });
  const firstKey = controls.get('keyboard').children[0];
  await firstKey.fire('pointerdown', { pointerId: 9, button: 0 });
  await wing.fire('keyup', { code: 'KeyA' });
  assert.deepEqual(sent, [[0x90, 60, 96]]);
  await wing.fire('blur');
  assert.deepEqual(sent.at(-1), [0x80, 60, 0]);
  await wing.fire('keydown', { code: 'KeyS' });
  output.state = 'disconnected';
  await wing.fire('keyup', { code: 'KeyS' });
  await access.fire('statechange');
  assert.equal(firstKey.disabled, true);
  assert.match(controls.get('midi-status').textContent, /desconectada/);
  output.state = 'connected';
  await access.fire('statechange');
  assert.equal(select.value, '');

  const pcm = new Int16Array([-20000, 0, 20000, 10000]);
  const sample = encodeWave({ sampleRate: 24000, pcm });
  const waveFile = controls.get('wave-file');
  waveFile.files = [new Blob([sample])];
  await waveFile.fire('change');
  await controls.get('wave-download').fire('click');
  const waveBlob = downloads.get('sample-mono.wav');
  assert.deepEqual(parseWave(await waveBlob.arrayBuffer()).pcm, pcm);
  assert.equal(controls.get('trim-apply').disabled, false);
  assert.equal(controls.get('trim-reset').disabled, true);

  // Sin endpoint de firmware el envío queda deshabilitado y lo explica.
  const sendButton = controls.get('sample-send');
  assert.equal(sendButton.disabled, true);
  assert.match(controls.get('sample-send-status').textContent, /firmware todavía no expone/);
  // Con un equipo SSXF simulado, "guardada" aparece sólo tras el commit.
  const device = fakeDevice({ maxChunkFrames: 2, generation: 4n });
  setGlobal('sinteSerranoSampleTransport', async (bytes) => device.handle(bytes));
  controls.get('sample-root').value = '60';
  controls.get('sample-root-cents').value = '7';
  await waveFile.fire('change');
  assert.equal(sendButton.disabled, false);
  await sendButton.fire('click');
  assert.match(controls.get('sample-send-status').textContent, /Guardada en el FM‑1 · generación 5/);
  assert.deepEqual(device.active, pcm);
  assert.deepEqual(device.manifest, { frameCount: 4, rootCents: 7, tonalMode: 0, loopMode: 0, rootMidi: 60 });
  assert.equal(controls.get('sample-progress').value, 1);
  assert.equal(controls.get('sample-cancel').disabled, true);
  // Si otra fuente publicó entre STATUS y BEGIN, se informa error, no guardado.
  const stale = fakeDevice({ generation: 9n });
  const handle = stale.handle;
  stale.handle = (bytes) => {
    const reply = handle(bytes);
    if (decodeFrame(bytes).type === TYPE.STATUS) stale.generation = 10n;
    return reply;
  };
  setGlobal('sinteSerranoSampleTransport', async (bytes) => stale.handle(bytes));
  await sendButton.fire('click');
  assert.equal(controls.get('sample-send-status').dataset.error, 'true');
  assert.equal(stale.active, null);

  // Recorte y restauración trabajan sobre la copia en memoria, no sobre el archivo.
  controls.get('trim-start').value = String(1 / 24000);
  controls.get('trim-end').value = String(3 / 24000);
  await controls.get('trim-apply').fire('click');
  assert.match(controls.get('trim-status').textContent, /4 → 2 frames/);
  assert.equal(controls.get('trim-reset').disabled, false);
  await controls.get('wave-download').fire('click');
  assert.deepEqual(parseWave(await downloads.get('sample-mono.wav').arrayBuffer()).pcm,
    Int16Array.from([0, 20000]));
  controls.get('trim-start').value = String(4 / 24000);
  controls.get('trim-end').value = String(1 / 24000);
  await controls.get('trim-apply').fire('click');
  assert.equal(controls.get('trim-status').dataset.error, 'true');
  await controls.get('trim-reset').fire('click');
  assert.equal(controls.get('trim-reset').disabled, true);
  await controls.get('wave-download').fire('click');
  assert.deepEqual(parseWave(await downloads.get('sample-mono.wav').arrayBuffer()).pcm, pcm);

  await controls.get('song-demo').fire('click');
  await controls.get('song-json').fire('click');
  await controls.get('song-midi').fire('click');
  const jsonBlob = downloads.get('sinteserrano-composicion.json');
  const midiBlob = downloads.get('sinteserrano-composicion.mid');
  assert.equal(JSON.parse(await jsonBlob.text()).notes.length, 6);
  assert.equal(await midiBlob.slice(0, 4).text(), 'MThd');

  const songFile = controls.get('song-file');
  songFile.files = [new Blob(['{"broken":'])];
  await songFile.fire('change');
  assert.equal(controls.get('song-status').dataset.error, 'true');
  assert.equal(controls.get('song-midi').disabled, true);
});
