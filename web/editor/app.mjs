// SPDX-License-Identifier: GPL-3.0-only
import { MidiNotes, keys, outputIsAvailable, playKey } from './midi.mjs';
import { WAVE_LIMITS, encodeWave, parseWave } from './wave.mjs';
import { clampRootCents, framesForSeconds, trimWave } from './edit.mjs';
import { TYPE, decodeFrame, decodeStatus, encodeFrame, sendSample } from './transfer.mjs';
import { openSerialTransport } from './serial.mjs';
import {
  MAX_COMPOSITION_JSON_BYTES, compositionToJSON, compositionToMIDI,
  createDemoComposition, parseCompositionJSON,
} from './composition.mjs';

const find = (id) => document.getElementById(id);
const notes = new MidiNotes();
const outputSelect = find('midi-output');
const channelSelect = find('midi-channel');
const keysElement = find('keyboard');
const keysByNote = new Map();
const held = new Map();
let midiAccess;
let currentPort = null;
let currentChannel = 1;
let portRequest = 0;

function status(id, message, error = false) {
  const element = find(id);
  element.textContent = message;
  element.dataset.error = String(error);
}

function refreshKeys() {
  const activeNotes = new Set(held.values());
  for (const [note, button] of keysByNote) {
    button.disabled = !notes.ready;
    button.dataset.held = String(activeNotes.has(note));
  }
  find('release').disabled = !notes.ready;
}

function showMidiError(error) {
  status('midi-status', error.message || 'No se pudo usar MIDI.', true);
}

function press(token, note) {
  try {
    if (notes.press(token, note)) {
      held.set(token, note);
      refreshKeys();
    }
  } catch (error) {
    showMidiError(error);
  }
}

function release(token) {
  try {
    notes.release(token);
    held.delete(token);
    refreshKeys();
  } catch (error) {
    showMidiError(error);
  }
}

function releaseAll() {
  try {
    notes.releaseAll();
    held.clear();
    refreshKeys();
  } catch (error) {
    showMidiError(error);
  }
}

function refreshOutputs() {
  notes.dropDisconnected();
  if (currentPort !== null && !notes.ready) {
    currentPort = null;
    held.clear();
    status('midi-status', 'Salida desconectada. Volvé a elegir el instrumento al reconectar.');
  }
  const outputs = [...midiAccess.outputs.values()].filter(outputIsAvailable);
  outputSelect.replaceChildren(new Option('Elegí una salida', ''));
  for (const output of outputs) {
    outputSelect.add(new Option(output.name || output.manufacturer || 'Salida MIDI', output.id));
  }
  outputSelect.value = currentPort?.id ?? '';
  outputSelect.disabled = outputs.length === 0;
  channelSelect.disabled = !notes.ready;
  refreshKeys();
  return outputs.length;
}

async function enableMidi() {
  const button = find('enable-midi');
  if (!navigator.requestMIDIAccess) {
    status('midi-status', 'Web MIDI requiere un navegador compatible y HTTPS o localhost.', true);
    return;
  }
  button.disabled = true;
  try {
    midiAccess = await navigator.requestMIDIAccess({ sysex: false });
    midiAccess.addEventListener('statechange', refreshOutputs);
    const count = refreshOutputs();
    status('midi-status', count
      ? 'Elegí la salida correspondiente al FM‑1.'
      : 'No hay salidas MIDI. Conectá el instrumento por USB o emparejalo en el sistema.');
    button.textContent = 'MIDI habilitado';
  } catch (error) {
    button.disabled = false;
    showMidiError(error);
  }
}

outputSelect.addEventListener('change', async () => {
  const id = outputSelect.value;
  const request = ++portRequest;
  const port = id ? midiAccess.outputs.get(id) : null;
  try {
    if (port) await port.open();
    if (request !== portRequest) return;
    if (id && !outputIsAvailable(port)) throw new Error('La salida elegida se desconectó.');
    notes.select(port);
    currentPort = port;
    held.clear();
    refreshOutputs();
    status('midi-status', port
      ? `Salida activa: ${port.name || 'MIDI'}, canal ${currentChannel}.`
      : 'Elegí la salida correspondiente al FM‑1.');
  } catch (error) {
    if (request !== portRequest) return;
    refreshOutputs();
    showMidiError(error);
  }
});

for (let channel = 1; channel <= 16; channel += 1) {
  channelSelect.add(new Option(String(channel), String(channel)));
}
channelSelect.addEventListener('change', () => {
  try {
    const channel = Number(channelSelect.value);
    notes.setChannel(channel);
    currentChannel = channel;
    held.clear();
    refreshKeys();
    status('midi-status', `Salida activa: ${currentPort?.name || 'MIDI'}, canal ${channel}.`);
  } catch (error) {
    channelSelect.value = String(currentChannel);
    showMidiError(error);
  }
});
find('enable-midi').addEventListener('click', enableMidi);
find('release').addEventListener('click', releaseAll);

function makeKeys() {
  let naturals = 0;
  for (const [, shortcut, pitch, note] of keys) {
    const button = document.createElement('button');
    const sharp = pitch.includes('♯');
    button.type = 'button';
    button.className = sharp ? 'sharp' : 'natural';
    if (sharp) button.style.left = `${naturals * 12.5}%`;
    else naturals += 1;
    button.setAttribute('aria-label', `${pitch}, tecla ${shortcut}`);

    const pitchLabel = document.createElement('span');
    const shortcutLabel = document.createElement('span');
    pitchLabel.className = 'pitch';
    pitchLabel.textContent = pitch;
    shortcutLabel.className = 'shortcut';
    shortcutLabel.textContent = shortcut;
    button.append(pitchLabel, shortcutLabel);
    keysElement.append(button);
    keysByNote.set(note, button);

    button.addEventListener('pointerdown', (event) => {
      if (!notes.ready || event.button !== 0) return;
      button.setPointerCapture(event.pointerId);
      press(`pointer:${event.pointerId}`, note);
    });
    for (const type of ['pointerup', 'pointercancel', 'lostpointercapture']) {
      button.addEventListener(type, (event) => release(`pointer:${event.pointerId}`));
    }
    button.addEventListener('keydown', (event) => {
      if (event.key !== ' ' && event.key !== 'Enter') return;
      event.preventDefault();
      if (!event.repeat) press(`focus:${event.code}`, note);
    });
    button.addEventListener('blur', () => {
      release('focus:Space');
      release('focus:Enter');
      release('focus:NumpadEnter');
    });
  }
  refreshKeys();
}

window.addEventListener('keydown', (event) => {
  if (!notes.ready || event.target.closest?.('input, select, textarea, [contenteditable]')) return;
  const note = playKey(event);
  if (note === undefined) return;
  event.preventDefault();
  press(`key:${event.code}`, note);
});
window.addEventListener('keyup', (event) => {
  release(`key:${event.code}`);
  release(`focus:${event.code}`);
});
window.addEventListener('blur', releaseAll);
window.addEventListener('pagehide', releaseAll);
document.addEventListener('visibilitychange', () => {
  if (document.hidden) releaseAll();
});
makeKeys();

function download(content, type, name) {
  const url = URL.createObjectURL(new Blob([content], { type }));
  const link = document.createElement('a');
  link.href = url;
  link.download = name;
  document.body.append(link);
  link.click();
  link.remove();
  setTimeout(() => URL.revokeObjectURL(url), 30000);
}

const waveFile = find('wave-file');
const waveDownload = find('wave-download');
const trimStart = find('trim-start');
const trimEnd = find('trim-end');
const trimApply = find('trim-apply');
const trimReset = find('trim-reset');
let wave;
let loadedWave;
let waveRequest = 0;

function describeWave() {
  const seconds = (wave.pcm.length / wave.sampleRate).toLocaleString('es-AR', { maximumFractionDigits: 3 });
  return `${seconds} s · ${wave.sampleRate.toLocaleString('es-AR')} Hz · PCM16 mono`;
}

function resetTrimFields() {
  trimStart.value = '0';
  trimEnd.value = wave ? String(wave.pcm.length / wave.sampleRate) : '0';
  status('trim-status', '');
}

function refreshWaveControls() {
  waveDownload.disabled = !wave;
  waveFile.disabled = !!sending;
  trimApply.disabled = !wave || !!sending;
  trimReset.disabled = !wave || wave === loadedWave || !!sending;
  refreshSend();
}

waveFile.addEventListener('change', async () => {
  if (sending) return;
  const request = ++waveRequest;
  const file = waveFile.files[0];
  wave = undefined;
  loadedWave = undefined;
  resetTrimFields();
  status('wave-status', '');
  if (!file) {
    refreshWaveControls();
    return;
  }
  try {
    if (file.size > WAVE_LIMITS.maxFileBytes) throw new Error('El WAV supera el límite local de 16 MiB.');
    const bytes = await file.arrayBuffer();
    if (request !== waveRequest) return;
    wave = parseWave(bytes);
    loadedWave = wave;
    resetTrimFields();
    status('wave-status', describeWave());
  } catch (error) {
    if (request === waveRequest) status('wave-status', error.message, true);
  } finally {
    if (request === waveRequest) refreshWaveControls();
  }
});

trimApply.addEventListener('click', () => {
  if (!wave || sending) return;
  try {
    const start = framesForSeconds(Number(trimStart.value), wave.sampleRate);
    const end = framesForSeconds(Number(trimEnd.value), wave.sampleRate);
    const before = wave.pcm.length;
    wave = trimWave(wave, start, end);
    trimStart.value = '0';
    trimEnd.value = String(wave.pcm.length / wave.sampleRate);
    status('wave-status', describeWave());
    status('trim-status', `Recorte: ${before} → ${wave.pcm.length} frames.`);
    refreshWaveControls();
  } catch (error) {
    status('trim-status', error.message, true);
  }
});

trimReset.addEventListener('click', () => {
  if (!loadedWave || sending) return;
  wave = loadedWave;
  resetTrimFields();
  status('wave-status', describeWave());
  status('trim-status', 'Recorte restaurado.');
  refreshWaveControls();
});

// Envío SSXF. El transporte puede venir de Web Serial (USB) o, en pruebas,
// de globalThis.sinteSerranoSampleTransport. Sin transporte el envío queda
// deshabilitado. Nunca se informa "guardado" sin ACK de FINISH.
const sampleSend = find('sample-send');
const sampleCancel = find('sample-cancel');
const sampleProgress = find('sample-progress');
const serialConnect = find('serial-connect');
let sending;
let serialConnecting = false;

function sampleTransport() {
  const transport = globalThis.sinteSerranoSampleTransport;
  return typeof transport === 'function' ? transport : undefined;
}

function refreshSend(explainUnavailable = true) {
  sampleSend.disabled = !wave || !!sending || serialConnecting || !sampleTransport();
  sampleCancel.disabled = !sending;
  if (serialConnect) serialConnect.disabled = !!sending || serialConnecting;
  if (explainUnavailable && wave && !sending && !serialConnecting && !sampleTransport()) {
    status('sample-send-status', 'Conectá el FM‑1 por USB y elegí el puerto del firmware con transferencia de muestras.');
  }
}

serialConnect?.addEventListener('click', async () => {
  if (sending || serialConnecting) return;
  const serial = globalThis.navigator?.serial;
  if (!serial?.requestPort) {
    status('sample-send-status', 'Este navegador no ofrece Web Serial. Usá Chrome o Edge en localhost o HTTPS.', true);
    return;
  }
  serialConnecting = true;
  refreshSend();
  try {
    const port = await serial.requestPort();
    const previous = sampleTransport();
    if (previous) {
      delete globalThis.sinteSerranoSampleTransport;
      await previous.close?.();
    }
    const transport = await openSerialTransport({ port });
    globalThis.sinteSerranoSampleTransport = transport;
    status('sample-send-status', 'FM‑1 conectado por USB.');
    refreshSend();
  } catch (error) {
    status('sample-send-status', error.message, true);
  } finally {
    serialConnecting = false;
    refreshSend(false);
  }
});

// El mismo nombre identifica el mismo asset: reenviarlo lo reemplaza.
async function assetIdFor(name) {
  const digest = await globalThis.crypto.subtle.digest('SHA-256', new TextEncoder().encode(name));
  return new Uint8Array(digest).slice(0, 16);
}

async function activeGeneration(transport) {
  const session = globalThis.crypto.getRandomValues(new Uint32Array(1))[0] || 1;
  return decodeStatus(decodeFrame(await transport(encodeFrame(TYPE.STATUS, session, 0)))).activeGeneration;
}

sampleSend.addEventListener('click', async () => {
  const transport = sampleTransport();
  if (!wave || sending || serialConnecting || !transport) return;
  // Un único snapshot antes de cualquier await: los controles pueden cambiar
  // mientras llegan STATUS/CAPS, pero nunca mezclamos dos muestras o raíces.
  const selectedWave = wave;
  const unpitched = find('sample-unpitched').checked;
  const loop = find('sample-loop').checked;
  const name = find('sample-name').value.trim() || 'muestra';
  const rootMidi = unpitched ? null : Number(find('sample-root').value);
  const loopEnd = loop ? BigInt(selectedWave.pcm.length) : 0n;
  let rootCents = 0;
  try {
    rootCents = unpitched ? 0 : clampRootCents(Number(find('sample-root-cents').value || 0));
  } catch (error) {
    status('sample-send-status', error.message, true);
    return;
  }
  sending = new AbortController();
  refreshWaveControls();
  sampleProgress.value = 0;
  status('sample-send-status', 'Conectando…');
  try {
    const result = await sendSample({
      transport,
      wave: selectedWave,
      signal: sending.signal,
      meta: {
        assetId: await assetIdFor(name),
        expectedGeneration: await activeGeneration(transport),
        tonalMode: unpitched ? 'unpitched' : 'pitched',
        rootMidi,
        rootCents,
        loopMode: loop ? 'forward' : 'off',
        loopStart: 0n,
        loopEnd,
        name,
      },
      onProgress({ sent, total }) {
        sampleProgress.value = total ? sent / total : 0;
        status('sample-send-status', `Enviando… ${Math.round(100 * sampleProgress.value)} %`);
      },
    });
    sampleProgress.value = 1;
    status('sample-send-status', `Guardada en el FM‑1 · generación ${result.generation}`);
  } catch (error) {
    status('sample-send-status', error.message, true);
  } finally {
    sending = undefined;
    refreshWaveControls();
  }
});
sampleCancel.addEventListener('click', () => sending?.abort());

waveDownload.addEventListener('click', () => {
  if (!wave) return;
  try {
    download(encodeWave(wave), 'audio/wav', 'sample-mono.wav');
  } catch (error) {
    status('wave-status', error.message, true);
  }
});

const songFile = find('song-file');
const songJson = find('song-json');
const songMidi = find('song-midi');
let song;
let songRequest = 0;

function setSong(value, provenance) {
  song = value;
  songJson.disabled = !song;
  songMidi.disabled = !song;
  status('song-status', song ? `${provenance} · ${song.title} · ${song.notes.length} notas` : '');
}

songFile.addEventListener('change', async () => {
  const request = ++songRequest;
  const file = songFile.files[0];
  setSong(null);
  if (!file) return;
  try {
    if (file.size > MAX_COMPOSITION_JSON_BYTES) throw new Error('La composición supera el límite local de 16 MiB.');
    const contents = await file.text();
    if (request === songRequest) setSong(parseCompositionJSON(contents), 'Archivo local');
  } catch (error) {
    if (request === songRequest) status('song-status', error.message, true);
  }
});
find('song-demo').addEventListener('click', () => {
  songRequest += 1;
  songFile.value = '';
  setSong(createDemoComposition(), 'Ejemplo');
});
songJson.addEventListener('click', () => {
  if (song) download(compositionToJSON(song), 'application/json', 'sinteserrano-composicion.json');
});
songMidi.addEventListener('click', () => {
  if (!song) return;
  try {
    download(compositionToMIDI(song), 'audio/midi', 'sinteserrano-composicion.mid');
  } catch (error) {
    status('song-status', error.message, true);
  }
});
