// SPDX-License-Identifier: GPL-3.0-only
export const keys = [
  ['KeyA', 'A', 'Do4', 60], ['KeyW', 'W', 'Do♯4', 61],
  ['KeyS', 'S', 'Re4', 62], ['KeyE', 'E', 'Re♯4', 63],
  ['KeyD', 'D', 'Mi4', 64], ['KeyF', 'F', 'Fa4', 65],
  ['KeyT', 'T', 'Fa♯4', 66], ['KeyG', 'G', 'Sol4', 67],
  ['KeyY', 'Y', 'Sol♯4', 68], ['KeyH', 'H', 'La4', 69],
  ['KeyU', 'U', 'La♯4', 70], ['KeyJ', 'J', 'Si4', 71],
  ['KeyK', 'K', 'Do5', 72],
];
const keyNotes = new Map(keys.map(([code, , , note]) => [code, note]));

export function playKey(event) {
  if (event.ctrlKey || event.altKey || event.metaKey || event.repeat) return undefined;
  return keyNotes.get(event.code);
}

export function outputIsAvailable(port) {
  return port?.state === 'connected' && typeof port.send === 'function';
}

export class MidiNotes {
  #port = null;
  #channel = 1;
  #tokens = new Map();
  #counts = new Map();

  get ready() {
    return outputIsAvailable(this.#port);
  }

  select(port) {
    if (port !== null && !outputIsAvailable(port)) throw new Error('La salida MIDI no está disponible.');
    if (port === this.#port) return;
    this.releaseAll();
    this.#port = port;
  }

  dropDisconnected() {
    if (this.#port === null || this.ready) return false;
    this.#port = null;
    this.#tokens.clear();
    this.#counts.clear();
    return true;
  }

  setChannel(channel) {
    if (!Number.isInteger(channel) || channel < 1 || channel > 16) {
      throw new RangeError('Canal MIDI fuera del rango 1–16.');
    }
    if (channel === this.#channel) return;
    this.releaseAll();
    this.#channel = channel;
  }

  press(token, note, velocity = 96) {
    if (!Number.isInteger(note) || note < 0 || note > 127 ||
        !Number.isInteger(velocity) || velocity < 1 || velocity > 127) {
      throw new RangeError('Nota o velocidad MIDI fuera de rango.');
    }
    if (!this.ready || this.#tokens.has(token)) return false;
    const count = this.#counts.get(note) ?? 0;
    if (count === 0) this.#port.send([0x90 + this.#channel - 1, note, velocity]);
    this.#counts.set(note, count + 1);
    this.#tokens.set(token, note);
    return true;
  }

  release(token) {
    if (!this.#tokens.has(token) || this.dropDisconnected()) return false;
    const note = this.#tokens.get(token);
    const count = this.#counts.get(note);
    if (count === 1) {
      this.#port.send([0x80 + this.#channel - 1, note, 0]);
      this.#counts.delete(note);
    } else {
      this.#counts.set(note, count - 1);
    }
    this.#tokens.delete(token);
    return true;
  }

  releaseAll() {
    let failure;
    for (const token of this.#tokens.keys()) {
      try {
        this.release(token);
      } catch (error) {
        failure ??= error;
      }
    }
    if (failure) throw failure;
  }
}
