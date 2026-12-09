// SPDX-License-Identifier: GPL-3.0-only
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import {
  CODE, TYPE, XFER, TransferError, crc32, crcPcm16, decodeCaps, decodeFrame, decodeReply,
  decodeStatus, encodeBegin, encodeChunk, encodeFinish, encodeFrame, manifestFromWave, sendSample,
} from '../../web/editor/transfer.mjs';
import { parseWave, encodeWave } from '../../web/editor/wave.mjs';

const hex = (bytes) => Buffer.from(bytes).toString('hex');
const unhex = (text) => new Uint8Array(Buffer.from(text, 'hex'));

function loadVectors() {
  const url = new URL('../transfer/vectors.txt', import.meta.url);
  const entries = [];
  for (const line of readFileSync(url, 'utf8').split(/\r?\n/)) {
    if (!line || line.startsWith('#')) continue;
    const [name, value] = line.split(' ');
    entries.push([name, value]);
  }
  return new Map(entries);
}

const SESSION = 0x53530001;
const vectorPcm = Int16Array.from({ length: 12 }, (_, i) => ((i * 5381) % 65536) - 32768);
const vectorMeta = {
  assetId: Uint8Array.from({ length: 16 }, (_, i) => i),
  expectedGeneration: 0n,
  tonalMode: 'pitched',
  rootMidi: 69,
  rootCents: -12,
  loopMode: 'forward',
  loopStart: 2n,
  loopEnd: 12n,
  name: 'Vidala ñ',
};

test('CRC-32/ISO-HDLC coincide con el vector de verificación y con C', () => {
  const vectors = loadVectors();
  assert.equal(crc32(unhex(vectors.get('crc.123456789'))), 0xcbf43926);
});

test('el emisor produce exactamente los bytes dorados del receptor C', () => {
  const v = loadVectors();
  const manifest = manifestFromWave({ sampleRate: 22050, pcm: vectorPcm }, vectorMeta);
  assert.equal(hex(encodeFrame(TYPE.HELLO, SESSION, 0)), v.get('hello'));
  assert.equal(hex(encodeFrame(TYPE.BEGIN, SESSION, 0, encodeBegin(manifest))), v.get('begin'));
  assert.equal(hex(encodeFrame(TYPE.CHUNK, SESSION, 1, encodeChunk(0n, vectorPcm.subarray(0, 8)))), v.get('chunk1'));
  assert.equal(hex(encodeFrame(TYPE.CHUNK, SESSION, 2, encodeChunk(8n, vectorPcm.subarray(8)))), v.get('chunk2'));
  assert.equal(hex(encodeFrame(TYPE.FINISH, SESSION, 3, encodeFinish(12n, manifest.totalCrc32))), v.get('finish'));
  assert.equal(hex(encodeFrame(TYPE.STATUS, SESSION, 4)), v.get('status'));
  assert.equal(hex(encodeFrame(TYPE.CANCEL, SESSION, 5)), v.get('cancel'));
});

test('decodifica las respuestas doradas del receptor C', () => {
  const v = loadVectors();
  const caps = decodeCaps(decodeFrame(unhex(v.get('hello.caps'))));
  assert.deepEqual(caps, {
    versionMajor: 1, versionMinor: 0, formats: 1, maxNameBytes: 32, maxChunkFrames: 8, retryLimit: 3,
    minRateHz: 8000, maxRateHz: 48000, maxFrames: 8192n, timeoutTicks: 1000,
  });
  const bad = decodeReply(decodeFrame(unhex(v.get('chunk1.badcrc.nak'))));
  assert.equal(bad.ok, false);
  assert.equal(bad.code, CODE.CHUNK_CRC);
  assert.equal(bad.request, TYPE.CHUNK);
  const chunk2 = decodeReply(decodeFrame(unhex(v.get('chunk2.ack'))));
  assert.equal(chunk2.value, 12n);
  assert.equal(chunk2.nextSeq, 3);
  const finish = decodeFrame(unhex(v.get('finish.ack')));
  assert.equal(finish.session, SESSION);
  assert.equal(finish.seq, 3);
  assert.equal(decodeReply(finish).value, 1n);
  const status = decodeStatus(decodeFrame(unhex(v.get('status.reply'))));
  assert.equal(status.activeGeneration, 1n);
  assert.equal(status.state, 0);
  const cancel = decodeReply(decodeFrame(unhex(v.get('cancel.nak'))));
  assert.equal(cancel.codeName, 'ALREADY_COMMITTED');
  assert.equal(cancel.value, 1n);
});

test('sendSample recorre el flujo dorado byte a byte', async () => {
  const v = loadVectors();
  const responses = new Map();
  const names = [...v.keys()];
  for (let i = 0; i + 1 < names.length; i += 1) {
    if (!names[i].includes('.')) responses.set(v.get(names[i]), v.get(names[i + 1]));
  }
  const sent = [];
  const transport = async (bytes) => {
    sent.push(hex(bytes));
    const answer = responses.get(hex(bytes));
    assert.ok(answer, `petición inesperada ${hex(bytes)}`);
    return unhex(answer);
  };
  const progress = [];
  const result = await sendSample({
    transport, wave: { sampleRate: 22050, pcm: vectorPcm }, meta: vectorMeta, session: SESSION,
    maxChunkFrames: 64, onProgress: (p) => progress.push(p.phase),
  });
  assert.deepEqual(sent, ['hello', 'begin', 'chunk1', 'chunk2', 'finish'].map((n) => v.get(n)));
  assert.equal(result.generation, 1n);
  assert.equal(result.reconciled, false);
  assert.deepEqual(progress, ['begin', 'chunk', 'chunk', 'committed']);
});

test('frame dañado o truncado se rechaza antes de leer campos', () => {
  const frame = encodeFrame(TYPE.HELLO, 1, 2);
  const broken = frame.slice();
  broken[5] ^= 1;
  assert.throws(() => decodeFrame(broken), (e) => e instanceof TransferError && e.code === 'FRAME');
  assert.throws(() => decodeFrame(frame.subarray(0, 19)), { code: 'FRAME' });
  const other = frame.slice();
  other[0] = 2;
  new DataView(other.buffer).setUint32(16, crc32(other, 0, 16), true);
  assert.throws(() => decodeFrame(other), { code: 'VERSION' });
});

test('encodeBegin valida límites como el receptor', () => {
  const base = manifestFromWave({ sampleRate: 22050, pcm: new Int16Array(100) }, {
    ...vectorMeta, loopEnd: 100n,
  });
  assert.equal(encodeBegin(base).length, 64 + 9);
  assert.throws(() => encodeBegin({ ...base, frameCount: 0n }), { code: 'LIMIT' });
  assert.throws(() => encodeBegin({ ...base, frameCount: 100 }), { code: 'INVALID_INPUT' });
  assert.throws(() => encodeBegin({ ...base, frameCount: 1n << 64n }), { code: 'INVALID_INPUT' });
  assert.throws(() => encodeBegin(base, { maxFrames: 99n }), { code: 'LIMIT' });
  assert.throws(() => encodeBegin({ ...base, sampleRate: 7999 }), { code: 'LIMIT' });
  assert.throws(() => encodeBegin({ ...base, rootMidi: 128 }), { code: 'LIMIT' });
  assert.throws(() => encodeBegin({ ...base, rootCents: 100 }), { code: 'LIMIT' });
  assert.throws(() => encodeBegin({ ...base, tonalMode: 'unpitched' }), { code: 'LIMIT' });
  assert.equal(encodeBegin({ ...base, tonalMode: 'unpitched', rootMidi: null, rootCents: 0 })[61], 0xff);
  assert.throws(() => encodeBegin({ ...base, loopStart: 99n, loopEnd: 100n }), { code: 'LOOP' });
  assert.throws(() => encodeBegin({ ...base, loopStart: 0n, loopEnd: 101n }), { code: 'LOOP' });
  assert.throws(() => encodeBegin({ ...base, loopStart: 50n, loopEnd: 50n }), { code: 'LOOP' });
  assert.throws(() => encodeBegin({ ...base, loopMode: 'off' }), { code: 'LOOP' });
  assert.equal(encodeBegin({ ...base, loopMode: 'off', loopStart: 0n, loopEnd: 0n })[60], 0);
  assert.throws(() => encodeBegin({ ...base, loopMode: 'pingpong' }), { code: 'LOOP' });
  assert.throws(() => encodeBegin({ ...base, name: 'a'.repeat(33) }), { code: 'NAME' });
  assert.throws(() => encodeBegin({ ...base, name: 'ñ'.repeat(17) }), { code: 'NAME' });
  assert.throws(() => encodeBegin({ ...base, name: '' }), { code: 'NAME' });
  assert.throws(() => encodeBegin({ ...base, name: 'a\nb' }), { code: 'NAME' });
  assert.throws(() => encodeBegin({ ...base, name: 'a\ud800' }), { code: 'NAME' });
  assert.throws(() => encodeBegin({ ...base, name: 'a\u0085' }), { code: 'NAME' });
  assert.throws(() => encodeBegin(base, { maxNameBytes: 4 }), { code: 'NAME' });
  assert.throws(() => encodeBegin({ ...base, assetId: new Uint8Array(15) }), { code: 'INVALID_INPUT' });
  assert.throws(() => encodeChunk(0n, new Int16Array(XFER.maxChunkFrames + 1)), { code: 'INVALID_INPUT' });
});

test('CRC PCM coincide con el WAV preparado por wave.mjs', () => {
  const wave = parseWave(encodeWave({ sampleRate: 22050, pcm: vectorPcm }));
  assert.equal(crcPcm16(wave.pcm), crcPcm16(vectorPcm));
  const manifest = manifestFromWave(wave, vectorMeta);
  assert.equal(manifest.frameCount, 12n);
  assert.equal(typeof manifest.frameCount, 'bigint');
});

// ------------------------------------------------------------ dispositivo simulado
// Modelo mínimo en JS para inyectar fallos del transporte; la semántica
// normativa y la paridad de bytes las fija el receptor C y los vectores.
function fakeDevice({ maxChunkFrames = 64, retryLimit = 4, generation = 0n } = {}) {
  const device = { generation, active: null, session: 0, next: 0, written: 0, total: 0, crc: 0,
    committed: null, pcm: [], log: [] };
  const reply = (req, ok, code, value) => {
    const p = new Uint8Array(16);
    const view = new DataView(p.buffer);
    p[0] = req.type; p[1] = code; p[2] = device.session ? 1 : 0;
    view.setUint32(4, device.session ? device.next : 0, true);
    view.setBigUint64(8, value, true);
    return encodeFrame(ok ? TYPE.ACK : TYPE.NAK, req.session, req.seq, p);
  };
  device.handle = (bytes) => {
    let req;
    try { req = decodeFrame(bytes); } catch {
      return reply({ type: 0, session: 0, seq: 0 }, false, CODE.FRAME, 0n);
    }
    device.log.push(req.type);
    const view = new DataView(req.payload.buffer, req.payload.byteOffset, req.payload.byteLength);
    switch (req.type) {
      case TYPE.HELLO: {
        const p = new Uint8Array(32);
        const v = new DataView(p.buffer);
        p[0] = 1; p[2] = 1; p[3] = 32;
        v.setUint16(4, maxChunkFrames, true); v.setUint16(6, retryLimit, true);
        v.setUint32(8, 8000, true); v.setUint32(12, 48000, true);
        v.setBigUint64(16, 1n << 20n, true); v.setUint32(24, 1000, true);
        return encodeFrame(TYPE.CAPS, req.session, req.seq, p);
      }
      case TYPE.BEGIN:
        if (device.session === req.session) return reply(req, true, CODE.DUPLICATE, 0n);
        if (view.getBigUint64(16, true) !== device.generation) return reply(req, false, CODE.GENERATION, device.generation);
        Object.assign(device, { session: req.session, next: 1, written: 0, pcm: [],
          total: Number(view.getBigUint64(24, true)), crc: view.getUint32(52, true) });
        return reply(req, true, CODE.OK, 0n);
      case TYPE.CHUNK: {
        if (req.session !== device.session) return reply(req, false, CODE.STATE, 0n);
        const frames = view.getUint16(8, true);
        const data = req.payload.subarray(16, 16 + frames * 2);
        if (crc32(data) !== view.getUint32(12, true)) return reply(req, false, CODE.CHUNK_CRC, BigInt(device.written));
        if (req.seq === device.next - 1) return reply(req, true, CODE.DUPLICATE, BigInt(device.written));
        if (req.seq !== device.next) return reply(req, false, CODE.ORDER, BigInt(device.written));
        for (let i = 0; i < frames; i += 1) device.pcm.push(new DataView(data.buffer, data.byteOffset).getInt16(i * 2, true));
        device.written += frames; device.next += 1;
        return reply(req, true, CODE.OK, BigInt(device.written));
      }
      case TYPE.FINISH:
        if (device.committed && device.committed.session === req.session) {
          return reply(req, true, CODE.DUPLICATE, device.committed.generation);
        }
        if (req.session !== device.session) return reply(req, false, CODE.STATE, 0n);
        if (device.written !== device.total) return reply(req, false, CODE.INCOMPLETE, BigInt(device.written));
        if (crcPcm16(Int16Array.from(device.pcm)) !== device.crc) {
          device.session = 0;
          return reply(req, false, CODE.TOTAL_CRC, device.generation);
        }
        device.generation += 1n;
        device.active = Int16Array.from(device.pcm);
        device.committed = { session: req.session, generation: device.generation };
        device.session = 0;
        return reply(req, true, CODE.OK, device.generation);
      case TYPE.CANCEL:
        if (device.session === req.session) device.session = 0;
        device.cancelled = (device.cancelled ?? 0) + 1;
        return reply(req, true, CODE.OK, device.generation);
      case TYPE.STATUS: {
        const p = new Uint8Array(40);
        const v = new DataView(p.buffer);
        p[0] = device.session ? 1 : 0;
        v.setBigUint64(32, device.generation, true);
        return encodeFrame(TYPE.STATUS_REPLY, req.session, req.seq, p);
      }
      default:
        return reply(req, false, CODE.TYPE, 0n);
    }
  };
  return device;
}

const pcm = Int16Array.from({ length: 1000 }, (_, i) => Math.round(8000 * Math.sin(i / 7)));
const meta = { ...vectorMeta, loopStart: 0n, loopEnd: 1000n };

test('camino feliz con bloques negociados por CAPS', async () => {
  const device = fakeDevice({ maxChunkFrames: 64 });
  const result = await sendSample({ transport: async (b) => device.handle(b), wave: { sampleRate: 22050, pcm },
    meta, session: 9, maxChunkFrames: 512 });
  assert.equal(result.generation, 1n);
  assert.deepEqual(device.active, pcm);
  assert.equal(device.log.filter((t) => t === TYPE.CHUNK).length, Math.ceil(1000 / 64));
});

test('respuesta perdida, corrupta o petición dañada se reintentan', async () => {
  const device = fakeDevice();
  let n = 0;
  const transport = async (bytes) => {
    n += 1;
    if (n === 3) throw new Error('timeout simulado');            // ACK de BEGIN perdido
    if (n === 6) { const b = device.handle(bytes); b[18] ^= 1; return b; } // respuesta dañada
    if (n === 9) { const b = bytes.slice(); b[30] ^= 0x10; return device.handle(b); } // petición dañada
    return device.handle(bytes);
  };
  const result = await sendSample({ transport, wave: { sampleRate: 22050, pcm }, meta, session: 9 });
  assert.equal(result.generation, 1n);
  assert.equal(result.retries, 3);
  assert.deepEqual(device.active, pcm);
});

test('agotar reintentos cancela y no informa guardado', async () => {
  const device = fakeDevice({ retryLimit: 2 });
  let chunks = 0;
  const transport = async (bytes) => {
    if (bytes[2] === TYPE.CHUNK && ++chunks > 2) throw new Error('sin respuesta');
    return device.handle(bytes);
  };
  await assert.rejects(sendSample({ transport, wave: { sampleRate: 22050, pcm }, meta, session: 9 }),
    { code: 'RETRIES' });
  assert.equal(device.active, null);
  assert.equal(device.cancelled, 1);
});

test('NAK no recuperable se propaga con su código y mensaje', async () => {
  const device = fakeDevice({ generation: 4n });
  await assert.rejects(sendSample({ transport: async (b) => device.handle(b),
    wave: { sampleRate: 22050, pcm }, meta, session: 9 }), (e) => e.code === 'GENERATION' &&
    /cambió/.test(e.message) && e.reply.value === 4n);
});

test('cancelación por AbortSignal envía CANCEL y conserva la anterior', async () => {
  const device = fakeDevice();
  const controller = new AbortController();
  const result = sendSample({ transport: async (b) => device.handle(b), wave: { sampleRate: 22050, pcm }, meta,
    session: 9, maxChunkFrames: 64,
    onProgress: (p) => { if (p.phase === 'chunk' && p.sent >= 128) controller.abort(); },
    signal: controller.signal });
  await assert.rejects(result, { code: 'CANCELLED' });
  assert.equal(device.cancelled, 1);
  assert.equal(device.generation, 0n);
});

test('ACK de FINISH perdido se reconcilia por reintento idempotente o STATUS', async () => {
  const device = fakeDevice({ retryLimit: 3 });
  let finishes = 0;
  const transport = async (bytes) => {
    const answer = device.handle(bytes);
    if (bytes[2] === TYPE.FINISH && ++finishes === 1) throw new Error('ACK perdido');
    return answer;
  };
  const result = await sendSample({ transport, wave: { sampleRate: 22050, pcm }, meta, session: 9 });
  assert.equal(result.generation, 1n);
  assert.equal(finishes, 2);

  const quiet = fakeDevice({ retryLimit: 1 });
  const transport2 = async (bytes) => {
    const answer = quiet.handle(bytes);
    if (bytes[2] === TYPE.FINISH) throw new Error('ACK perdido');
    return answer;
  };
  const reconciled = await sendSample({ transport: transport2, wave: { sampleRate: 22050, pcm }, meta, session: 9 });
  assert.equal(reconciled.generation, 1n);
  assert.equal(reconciled.reconciled, true);
});

test('entradas inválidas fallan antes de transmitir', async () => {
  await assert.rejects(sendSample({ wave: { sampleRate: 22050, pcm }, meta }), { code: 'INVALID_INPUT' });
  let called = false;
  const transport = async () => { called = true; return new Uint8Array(); };
  await assert.rejects(sendSample({ transport, wave: { sampleRate: 22050, pcm }, meta, session: 0 }),
    { code: 'INVALID_INPUT' });
  assert.equal(called, false);
});
