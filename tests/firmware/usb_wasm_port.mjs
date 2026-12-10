// SPDX-License-Identifier: GPL-3.0-only
import assert from 'node:assert/strict';
import { openSerialTransport } from '../../web/editor/serial.mjs';
import { CODE, TYPE, crcPcm16, decodeCaps, decodeFrame, decodeReply, decodeStatus,
  encodeBegin, encodeFrame, manifestFromWave, sendSample } from '../../web/editor/transfer.mjs';
import { encodeWave, parseWave } from '../../web/editor/wave.mjs';

function firmwareSerialPort(dev) {
  assert.equal(typeof dev.web_ssusb_open, 'function', 'el emulador expone el puerto USB DEV');
  let output;
  let dtr = false;
  const port = {
    async open({ baudRate }) {
      assert.equal(baudRate, 115200);
      this.readable = new ReadableStream({ start(controller) { output = controller; } });
      this.writable = new WritableStream({ write: (bytes) => this.feed(bytes) });
    },
    async setSignals({ dataTerminalReady }) {
      dtr = dataTerminalReady;
      if (dtr) assert.equal(dev.web_ssusb_open(), 1);
      else dev.web_ssusb_close();
    },
    feed(bytes) {
      assert.ok(dtr, 'el host abre el enlace CDC antes de transmitir');
      let offset = 0;
      while (offset < bytes.length) {
        const count = Math.min(1 + (offset % 64), bytes.length - offset);
        new Uint8Array(dev.memory.buffer, dev.web_ssusb_rx_ptr(), count).set(bytes.subarray(offset, offset + count));
        const used = dev.web_ssusb_rx(count);
        assert.ok(used >= 0 && used <= count, 'el endpoint sólo consume bytes entregados');
        offset += used;
        const hadReply = dev.web_ssusb_tx_len() !== 0;
        while (dev.web_ssusb_tx_len() !== 0) {
          const length = Math.min(dev.web_ssusb_tx_len(), 7);
          const data = new Uint8Array(dev.memory.buffer, dev.web_ssusb_tx_ptr(), length).slice();
          output.enqueue(data);
          dev.web_ssusb_tx_take(length);
        }
        assert.ok(used || hadReply, 'el endpoint consume datos o ofrece una respuesta');
      }
    },
    async close() {
      assert.equal(dtr, false);
    },
  };
  return port;
}

export async function verifySamplesThroughSerial(dev) {
  const port = firmwareSerialPort(dev);
  let transport = await openSerialTransport({ port, timeoutMs: 500 });
  const request = async (type, session, payload) => decodeFrame(await transport(encodeFrame(type, session, 0, payload)));
  const status = async () => decodeStatus(await request(TYPE.STATUS, 91));
  try {
    const caps = decodeCaps(await request(TYPE.HELLO, 91));
    assert.equal(caps.maxFrames, 4096n);
    assert.equal(caps.maxChunkFrames, 512);
    assert.equal((await status()).activeGeneration, 0n);
    const pcm = Int16Array.from({ length: 4096 }, (_, i) => (i * 2191) % 65536 - 32768);
    const wave = parseWave(encodeWave({ pcm, sampleRate: 44100 }));
    const meta = { assetId: Uint8Array.from({ length: 16 }, (_, i) => i + 1),
      expectedGeneration: 0n, rootMidi: 57, rootCents: -7,
      loopMode: 'forward', loopStart: 15n, loopEnd: 4080n, name: 'Caja DEV' };
    const result = await sendSample({ transport, wave, meta, session: 111 });
    assert.equal(result.generation, 1n);
    assert.equal(result.frames, pcm.length);
    assert.equal((await status()).activeGeneration, 1n);
    assert.equal(dev.web_ssusb_active_frames(), pcm.length);
    assert.equal(dev.web_ssusb_active_crc() >>> 0, crcPcm16(pcm));
    assert.equal(dev.web_ssusb_active_root(), 57 | (0xfff9 << 8));
    assert.equal(dev.web_ssusb_active_loop(), (15 << 16) | 4080);

    const replacement = { ...meta, expectedGeneration: 1n };
    await assert.rejects(sendSample({
      transport, wave: { ...wave, pcm: new Int16Array(pcm.length + 1) }, meta: replacement, session: 112,
    }), { code: 'LIMIT' });
    const cancelled = new AbortController();
    await assert.rejects(sendSample({
      transport, wave, meta: replacement, session: 113, signal: cancelled.signal,
      onProgress({ phase }) { if (phase === 'chunk') cancelled.abort(); },
    }), { code: 'CANCELLED' });
    assert.equal((await status()).state, 0);
    assert.equal((await status()).activeGeneration, 1n);

    const bad = encodeFrame(TYPE.HELLO, 114, 0);
    bad[bad.length - 1] ^= 1;
    assert.equal(decodeReply(decodeFrame(await transport(bad))).code, CODE.FRAME);
    const begin = encodeBegin(manifestFromWave(wave, replacement), caps);
    assert.equal(decodeReply(await request(TYPE.BEGIN, 115, begin)).ok, true);
    assert.equal((await status()).state, 1);
    port.feed(encodeFrame(TYPE.STATUS, 115, 1).subarray(0, 11));
    await transport.close();
    transport = await openSerialTransport({ port, timeoutMs: 500 });
    assert.equal((await status()).state, 0);
    assert.equal((await status()).activeGeneration, 1n);
    assert.equal(dev.web_ssusb_active_crc() >>> 0, crcPcm16(pcm));
    assert.equal((await sendSample({ transport, wave, meta: replacement, session: 116 })).generation, 2n);
    assert.equal((await status()).activeGeneration, 2n);
    console.log(`USB DEV WASM: ${pcm.length} frames WAV PCM16, CRC ${crcPcm16(pcm).toString(16)}, generaciones 1 y 2, límite, cancelación y reconexión verificados`);
  } finally {
    await transport.close();
  }
}

const AUDIO_RATE = 44100;
const AUDIO_BLOCK = 1024;
const WHITE_C = 1 << 0;
const WHITE_D = 1 << 2;

// Fixtures originales, 64 frames/ciclo. El crossfade de 64 frames mezcla el
// mismo ciclo, sin cambiar su altura. El oráculo usa la tasa entera real
// redondeada y los cents del manifest, no una altura ideal implícita.
function pitchedFixture(rootMidi, rootCents, amplitude, harmonic = 0) {
  const period = 64;
  const realHz = 440 * 2 ** ((rootMidi - 69 + rootCents / 100) / 12);
  const sampleRate = Math.round(realHz * period);
  const pcm = Int16Array.from({ length: 4096 }, (_, i) => {
    const phase = 2 * Math.PI * (i % period) / period;
    return Math.round(32767 * amplitude * (Math.sin(phase) + harmonic * Math.sin(2 * phase)));
  });
  return {
    wave: parseWave(encodeWave({ pcm, sampleRate })), rootMidi, rootCents,
    hzAt(midi) { return sampleRate / period * 2 ** ((midi - rootMidi - rootCents / 100) / 12); },
  };
}

function readAudio(dev) {
  dev.web_render(AUDIO_BLOCK);
  const left = new Float32Array(dev.memory.buffer, dev.web_out_l(), AUDIO_BLOCK).slice();
  const right = new Float32Array(dev.memory.buffer, dev.web_out_r(), AUDIO_BLOCK);
  for (let i = 0; i < left.length; i += 1) {
    assert.ok(Number.isFinite(left[i]) && Math.abs(left[i]) <= 0.251,
      'PCM importado finito y con ganancia DEV acotada');
    assert.equal(left[i], right[i], 'la voz mono importada llega a ambos canales');
  }
  return left;
}

function audioStats(samples) {
  let peak = 0;
  const crossings = [];
  for (let i = 0; i < samples.length; i += 1) {
    peak = Math.max(peak, Math.abs(samples[i]));
    if (i > 0 && samples[i - 1] < 0 && samples[i] >= 0) {
      // Interpolar evita tolerar un ciclo/ventana y ocultar los cents.
      crossings.push(i - 1 - samples[i - 1] / (samples[i] - samples[i - 1]));
    }
  }
  const hz = crossings.length > 1
    ? (crossings.length - 1) * AUDIO_RATE / (crossings.at(-1) - crossings[0]) : 0;
  return { peak, hz };
}

function renderPair(dev, reference, blocks, identical, label) {
  const actual = new Float32Array(blocks * AUDIO_BLOCK);
  const expected = new Float32Array(actual.length);
  for (let b = 0; b < blocks; b += 1) {
    const a = readAudio(dev);
    const r = readAudio(reference);
    if (identical) {
      for (let i = 0; i < a.length; i += 1) {
        assert.equal(a[i], r[i], `${label}: PCM continuo en frame ${b * AUDIO_BLOCK + i}`);
      }
    }
    actual.set(a, b * AUDIO_BLOCK);
    expected.set(r, b * AUDIO_BLOCK);
  }
  return { actual: audioStats(actual), reference: audioStats(expected) };
}

function assertPitch(stats, fixture, midi, label) {
  assert.ok(stats.peak > 0.005, `${label}: fuente importada audible (${stats.peak})`);
  assert.ok(Math.abs(stats.hz - fixture.hzAt(midi)) < 0.35,
    `${label}: ${stats.hz.toFixed(4)} Hz, esperado ${fixture.hzAt(midi).toFixed(4)} Hz por raíz/cents`);
}

// PCM por web_keys -> UI -> bridge -> voz. No llama al helper de audio ni
// sustituye sonido por metadatos. La referencia jamás recibe B/C: publicar B
// durante A debe conservar exactamente fase, envolvente y timbre de A.
export async function verifyImportedPlaybackThroughSerial(dev, reference) {
  const transport = await openSerialTransport({ port: firmwareSerialPort(dev), timeoutMs: 500 });
  const refTransport = await openSerialTransport({ port: firmwareSerialPort(reference), timeoutMs: 500 });
  const a = pitchedFixture(57, 25, 0.60);
  const b = pitchedFixture(65, -35, 0.17, 0.2);
  const c = pitchedFixture(69, 10, 0.32);
  const meta = (fixture, generation, id) => ({
    assetId: Uint8Array.from({ length: 16 }, (_, i) => i + id),
    expectedGeneration: generation, rootMidi: fixture.rootMidi, rootCents: fixture.rootCents,
    loopMode: 'forward', loopStart: 0n, loopEnd: 4096n, name: `Tono original ${id}`,
  });
  const send = (wire, fixture, generation, id) => sendSample({
    transport: wire, wave: fixture.wave, meta: meta(fixture, generation, id), session: 200 + id,
  });
  const keys = (mask) => { dev.web_keys(mask); reference.web_keys(mask); };
  const status = async () => decodeStatus(decodeFrame(await transport(encodeFrame(TYPE.STATUS, 299, 0))));
  try {
    assert.equal((await send(transport, a, 0n, 1)).generation, 1n);
    assert.equal((await send(refTransport, a, 0n, 1)).generation, 1n);
    keys(WHITE_C);
    renderPair(dev, reference, 16, true, 'ataque A idéntico');
    const original = renderPair(dev, reference, 64, true, 'A antes de publicar B');
    assertPitch(original.actual, a, 60, 'Do4 de A');

    assert.equal((await send(transport, b, 1n, 2)).generation, 2n);
    assert.equal((await status()).activeGeneration, 2n);
    // Este puerto no avanza audio al transferir: el siguiente frame debe
    // coincidir con la referencia, incluso después de cambiar el banco activo.
    const held = renderPair(dev, reference, 64, true, 'B no altera A sostenida');
    assertPitch(held.actual, a, 60, 'A conserva raíz/cents');
    assert.equal(held.actual.peak, held.reference.peak);
    await assert.rejects(send(transport, c, 2n, 3), { code: 'BUSY' },
      'un tercer envío no sobrescribe el banco de A mientras su nota está activa');
    assert.equal((await status()).activeGeneration, 2n);
    renderPair(dev, reference, 16, true, 'BUSY tampoco corrompe A');

    keys(0);
    renderPair(dev, reference, 16, true, 'release A conserva su banco');
    assert.equal(renderPair(dev, reference, 8, true, 'note-off A').actual.peak, 0);
    keys(WHITE_D);
    renderPair(dev, reference, 16, false, 'nuevo ataque B');
    const next = renderPair(dev, reference, 64, false, 'B sólo en el nuevo ON');
    assertPitch(next.actual, b, 62, 'Re4 de B con otra raíz/cents');
    assertPitch(next.reference, a, 62, 'Re4 de referencia A');
    assert.ok(next.actual.peak < next.reference.peak * 0.5,
      `nuevo ON usa B (${next.actual.peak} frente a ${next.reference.peak})`);

    // A ya fue liberada; su banco admite C mientras B sigue sonando.
    assert.equal((await send(transport, c, 2n, 4)).generation, 3n,
      'tras liberar A el tercer envío dispone de un banco');
    assert.equal((await status()).activeGeneration, 3n);
    dev.en_panic(); reference.en_panic();
    // Cada instancia aún puede entregar un bloque ya renderizado de B/A.
    // Drenarlo antes de exigir silencio idéntico tras el ACK de pánico.
    renderPair(dev, reference, 8, false, 'pánico importado');
    assert.equal(renderPair(dev, reference, 8, true, 'tecla sostenida tras pánico').actual.peak, 0);
    keys(0);
    renderPair(dev, reference, 8, true, 'soltar tras pánico');
    keys(WHITE_C);
    renderPair(dev, reference, 16, false, 'reataque después de pánico');
    const final = renderPair(dev, reference, 64, false, 'C en el siguiente ataque');
    assertPitch(final.actual, c, 60, 'Do4 de C tras pánico');
    // B está acotada por .17*(1+.2)=.204, frente a .32 de C. Tras
    // estabilizar el ataque, 1.35 deja margen para interpolación y detecta
    // que B siga seleccionada aunque ambas fuentes afinen el mismo Do.
    assert.ok(final.actual.peak > next.actual.peak * 1.35,
      `el nuevo ON adopta C, no B: pico C ${final.actual.peak}, pico B ${next.actual.peak}`);
    keys(0);
    renderPair(dev, reference, 16, false, 'release final');
    assert.equal(renderPair(dev, reference, 8, true, 'silencio final').actual.peak, 0);
    console.log(`USB/teclado WASM: A ${original.actual.hz.toFixed(3)} Hz, PCM idéntico tras B, ` +
      `B ${next.actual.hz.toFixed(3)} Hz/pico ${next.actual.peak.toFixed(4)}, BUSY/liberación, C y pánico verificados`);
  } finally {
    dev.web_keys(0); reference.web_keys(0);
    await transport.close();
    await refTransport.close();
  }
}

