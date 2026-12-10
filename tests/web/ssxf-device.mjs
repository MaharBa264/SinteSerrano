// SPDX-License-Identifier: GPL-3.0-only
// Equipo SSXF simulado para pruebas de la app. Copia de fakeDevice de
// tests/web/transfer.test.mjs (sample_audio); unificar cuando se estabilice.
import { CODE, TYPE, crc32, crcPcm16, decodeFrame, encodeFrame } from '../../web/editor/transfer.mjs';

export function fakeDevice({ maxChunkFrames = 64, retryLimit = 4, generation = 0n } = {}) {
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
          total: Number(view.getBigUint64(24, true)), crc: view.getUint32(52, true),
          manifest: {
            frameCount: Number(view.getBigUint64(24, true)),
            rootCents: view.getInt16(56, true),
            tonalMode: req.payload[59],
            loopMode: req.payload[60],
            rootMidi: req.payload[61],
          } });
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
