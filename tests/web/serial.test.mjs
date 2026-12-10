import assert from 'node:assert/strict';
import test from 'node:test';
import {
  createFrameReader, createSerialTransport, openSerialTransport, SerialError, SERIAL_MAX_FRAME,
} from '../../web/editor/serial.mjs';

function frame(payloadLength, fill = 0) {
  const bytes = new Uint8Array(16 + payloadLength + 4);
  new DataView(bytes.buffer).setUint16(12, payloadLength, true);
  bytes.fill(fill, 16, 16 + payloadLength);
  return bytes;
}

function controllableReader() {
  const waiting = [];
  const ready = [];
  return {
    read() {
      if (ready.length > 0) return Promise.resolve(ready.shift());
      return new Promise((resolve, reject) => waiting.push({ resolve, reject }));
    },
    push(bytes) {
      const item = { value: bytes, done: false };
      const waiter = waiting.shift();
      if (waiter) waiter.resolve(item); else ready.push(item);
      return Promise.resolve();
    },
    cancel() {
      while (waiting.length > 0) waiting.shift().resolve({ value: undefined, done: true });
      return Promise.resolve();
    },
    releaseLock() {},
  };
}

function memoryWriter() {
  const writes = [];
  return {
    writes,
    write(bytes) { writes.push(bytes); return Promise.resolve(); },
    releaseLock() {},
  };
}

test('reensambla tramas partidas y varias por lectura', () => {
  const reader = createFrameReader();
  const one = frame(4, 1);
  const two = frame(2, 2);
  assert.deepEqual(reader.push(one.subarray(0, 7)), []);
  assert.deepEqual(reader.push(one.subarray(7)), [one]);
  const both = new Uint8Array(one.length + two.length);
  both.set(one, 0); both.set(two, one.length);
  assert.deepEqual(reader.push(both), [one, two]);
  assert.equal(reader.pendingBytes, 0);
  assert.equal(SERIAL_MAX_FRAME, 1060);
});

test('rechaza un largo imposible y conserva el búfer si falta una trama', () => {
  const reader = createFrameReader();
  const partial = frame(3, 9);
  assert.deepEqual(reader.push(partial.subarray(0, 18)), []);
  assert.equal(reader.pendingBytes, 18);
  reader.reset();
  const forged = new Uint8Array(16);
  new DataView(forged.buffer).setUint16(12, 2000, true);
  assert.throws(() => reader.push(forged), (error) => error instanceof SerialError && error.code === 'FRAME');
});

test('escribe la petición y devuelve la respuesta aunque llegue en dos partes', async () => {
  const reader = controllableReader();
  const writer = memoryWriter();
  const transport = createSerialTransport(null, { reader, writer, timeoutMs: 200 });
  const request = frame(1, 7);
  const response = frame(5, 8);
  const pending = transport(request);
  await Promise.resolve();
  assert.equal(writer.writes.length, 1);
  assert.deepEqual(writer.writes[0], request);
  await reader.push(response.subarray(0, 9));
  await reader.push(response.subarray(9));
  assert.deepEqual(new Uint8Array(await pending), response);
  await transport.close();
});

test('un timeout no deja lecturas colgadas: la respuesta tardía sirve al reintento', async () => {
  const reader = controllableReader();
  const writer = memoryWriter();
  const transport = createSerialTransport(null, { reader, writer, timeoutMs: 15 });
  const first = transport(frame(1));
  await assert.rejects(first, (error) => error instanceof SerialError && error.code === 'TIMEOUT');
  const late = frame(2, 3);
  await reader.push(late);
  const second = transport(frame(1));
  assert.deepEqual(new Uint8Array(await second), late);
  await transport.close();
});

test('cerrar rechaza pendientes y llamadas posteriores', async () => {
  const reader = controllableReader();
  const writer = memoryWriter();
  const transport = createSerialTransport(null, { reader, writer, timeoutMs: 500 });
  const pending = transport(frame(1));
  await transport.close();
  await assert.rejects(pending, (error) => error instanceof SerialError && error.code === 'DISCONNECTED');
  await assert.rejects(transport(frame(1)), (error) => error.code === 'CLOSED');
});

test('openSerialTransport abre el puerto a 115200 y valida el puerto', async () => {
  const signals = [];
  const port = { opened: null, open(options) { this.opened = options; },
    async setSignals(value) { signals.push(value); } };
  await assert.rejects(openSerialTransport({}), (error) => error.code === 'PORT');
  const transport = await openSerialTransport({ port, reader: controllableReader(), writer: memoryWriter() });
  assert.deepEqual(port.opened, { baudRate: 115200 });
  assert.equal(typeof transport, 'function');
  assert.deepEqual(signals, [{ dataTerminalReady: true }]);
  await transport.close();
  assert.deepEqual(signals, [{ dataTerminalReady: true }, { dataTerminalReady: false }]);
});

test('cerrar libera el puerto real una sola vez y permite volver a abrirlo', async () => {
  let closes = 0;
  const port = {
    async open() {
      if (this.readable) throw new Error('Puerto ya abierto.');
      this.readable = new ReadableStream();
      this.writable = new WritableStream();
    },
    async close() {
      assert.equal(this.readable.locked, false);
      assert.equal(this.writable.locked, false);
      closes += 1;
      this.readable = null;
      this.writable = null;
    },
  };
  const first = await openSerialTransport({ port });
  await Promise.all([first.close(), first.close()]);
  assert.equal(closes, 1);
  const second = await openSerialTransport({ port });
  await second.close();
  assert.equal(closes, 2);
});

test('si falla la preparación del transporte, cierra el puerto recién abierto', async () => {
  let closes = 0;
  const port = { async open() {}, async close() { closes += 1; } };
  await assert.rejects(openSerialTransport({ port, timeoutMs: 0 }), RangeError);
  assert.equal(closes, 1);
});
