// SPDX-License-Identifier: GPL-3.0-only
// Transporte USB/Serial para tramas SSXF. No abre ni elige puertos: recibe un
// puerto Web Serial ya abierto por la interfaz. El firmware todavía no expone
// el endpoint; esto es el adaptador de host y se prueba con un puerto simulado.

export const SERIAL_MAX_FRAME = 1060; // Igual que SS_XFER_MAX_FRAME del receptor C.

export class SerialError extends Error {
  constructor(code, message, options) {
    super(message ?? code, options);
    this.name = 'SerialError';
    this.code = code;
  }
}

function concat(first, second) {
  if (first.length === 0) return new Uint8Array(second);
  const out = new Uint8Array(first.length + second.length);
  out.set(first, 0);
  out.set(second, first.length);
  return out;
}

/**
 * Reensambla tramas SSXF de un flujo de bytes. No busca sincronía: el enlace
 * debe empezar en el primer byte de una trama. Un largo imposible es un error
 * de enlace (SerialError FRAME), no se descarta en silencio.
 */
export function createFrameReader({ maxFrame = SERIAL_MAX_FRAME } = {}) {
  if (!Number.isInteger(maxFrame) || maxFrame < 20) {
    throw new RangeError('maxFrame fuera de rango.');
  }
  let buffer = new Uint8Array(0);
  return {
    push(bytes) {
      if (!(bytes instanceof Uint8Array)) throw new TypeError('Se esperaban bytes.');
      buffer = concat(buffer, bytes);
      const frames = [];
      while (buffer.length >= 16) {
        const view = new DataView(buffer.buffer, buffer.byteOffset, buffer.byteLength);
        const total = 16 + view.getUint16(12, true) + 4;
        if (total > maxFrame) {
          throw new SerialError('FRAME', `Trama de ${total} B supera el límite ${maxFrame} B.`);
        }
        if (buffer.length < total) break;
        frames.push(buffer.slice(0, total));
        buffer = buffer.slice(total);
      }
      return frames;
    },
    get pendingBytes() { return buffer.length; },
    reset() { buffer = new Uint8Array(0); },
  };
}

function acquire(port, receiver, sender) {
  let acquiredReader = false;
  try {
    if (!receiver && port?.readable) {
      receiver = port.readable.getReader();
      acquiredReader = true;
    }
    if (!sender && port?.writable) sender = port.writable.getWriter();
    if (!receiver || !sender) {
      throw new SerialError('PORT', 'El puerto necesita readable y writable.');
    }
  } catch (error) {
    if (acquiredReader) receiver.releaseLock();
    throw error;
  }
  return { receiver, sender };
}

/**
 * Crea una función `transport(bytes) => Promise<Uint8Array>` compatible con
 * `sendSample` de transfer.mjs. Un lector en segundo plano encola las tramas
 * completas, de modo que un timeout de una petición no deje lecturas colgadas.
 * close() libera los locks y cierra también el puerto recibido.
 * options: { reader, writer, timeoutMs, maxFrame }
 */
export function createSerialTransport(port, options = {}) {
  const { timeoutMs = 2000, maxFrame = SERIAL_MAX_FRAME } = options;
  if (!(timeoutMs > 0)) throw new RangeError('timeoutMs debe ser positivo.');
  const parser = createFrameReader({ maxFrame });
  const frames = [];
  const waiters = [];
  let failure = null;
  let closing = false;
  let closePromise;

  const result = acquire(port, options.reader, options.writer);
  const receiver = result.receiver;
  const sender = result.sender;

  function settle(error) {
    failure = error;
    while (waiters.length > 0) waiters.shift().reject(error);
  }

  function deliver(frame) {
    if (waiters.length > 0) waiters.shift().resolve(frame);
    else frames.push(frame);
  }

  (async () => {
    try {
      for (;;) {
        const { value, done } = await receiver.read();
        if (done) { settle(new SerialError('DISCONNECTED', 'El puerto se cerró.')); return; }
        if (!(value instanceof Uint8Array) || value.length === 0) continue;
        for (const frame of parser.push(value)) deliver(frame);
      }
    } catch (error) {
      settle(new SerialError('DISCONNECTED', 'Falló la lectura del puerto.', { cause: error }));
    }
  })();

  function next(timeoutMsValue) {
    if (frames.length > 0) return Promise.resolve(frames.shift());
    if (failure) return Promise.reject(failure);
    return new Promise((resolve, reject) => {
      const waiter = { resolve, reject };
      const timer = setTimeout(() => {
        const index = waiters.indexOf(waiter);
        if (index >= 0) waiters.splice(index, 1);
        reject(new SerialError('TIMEOUT', 'El FM-1 no respondió a tiempo.'));
      }, timeoutMsValue);
      waiter.resolve = (frame) => { clearTimeout(timer); resolve(frame); };
      waiter.reject = (error) => { clearTimeout(timer); reject(error); };
      waiters.push(waiter);
    });
  }

  function close() {
    if (closePromise) return closePromise;
    closing = true;
    closePromise = (async () => {
      try {
        try { await receiver.cancel(); } catch { /* ya cerrado */ }
        try { receiver.releaseLock(); } catch { /* ya liberado */ }
        try { sender.releaseLock(); } catch { /* ya liberado */ }
        try { await port?.setSignals?.({ dataTerminalReady: false }); } catch { /* enlace perdido */ }
        await port?.close?.();
      } finally {
        frames.length = 0;
        parser.reset();
        settle(new SerialError('CLOSED', 'Transporte cerrado.'));
      }
    })();
    return closePromise;
  }

  const transport = async (bytes) => {
    if (closing) throw new SerialError('CLOSED', 'Transporte cerrado.');
    if (failure) throw failure;
    try {
      const written = sender.write(bytes);
      if (written && typeof written.then === 'function') await written;
    } catch (error) {
      throw new SerialError('DISCONNECTED', 'Falló la escritura del puerto.', { cause: error });
    }
    return next(timeoutMs);
  };
  transport.close = close;
  Object.defineProperty(transport, 'pendingFrames', { get: () => frames.length });
  return transport;
}

/** Abre un puerto Web Serial a la velocidad indicada y devuelve el transporte. */
export async function openSerialTransport(options = {}) {
  const port = options.port;
  if (!port || typeof port.open !== 'function') {
    throw new SerialError('PORT', 'Falta el puerto Web Serial.');
  }
  await port.open({ baudRate: options.baudRate ?? 115200 });
  try {
    await port.setSignals?.({ dataTerminalReady: true });
    return createSerialTransport(port, options);
  } catch (error) {
    try { await port.close?.(); } catch { /* conservar el error de preparación */ }
    throw error;
  }
}
