// SPDX-License-Identifier: GPL-3.0-only
import assert from 'node:assert/strict';
import { openSerialTransport } from '../../web/editor/serial.mjs';
import { CODE, TYPE, crcPcm16, decodeCaps, decodeFrame, decodeReply, decodeStatus,
  encodeBegin, encodeFrame, manifestFromWave, sendSample } from '../../web/editor/transfer.mjs';
import { encodeWave, parseWave } from '../../web/editor/wave.mjs';

export async function verifySamplesThroughSerial(dev) {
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
