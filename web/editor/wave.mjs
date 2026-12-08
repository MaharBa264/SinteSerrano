// SPDX-License-Identifier: GPL-3.0-only
export const WAVE_LIMITS = Object.freeze({
  maxFileBytes: 16 * 1024 * 1024,
  maxFrames: 4_194_304,
  minSampleRate: 8000,
  maxSampleRate: 192000,
  maxChunks: 1024,
});

export class WaveError extends Error {
  constructor(code, message) {
    super(message);
    this.name = 'WaveError';
    this.code = code;
  }
}

// Stubs de TDD previos a implementación.
export function parseWave() {
  throw new WaveError('NOT_IMPLEMENTED', 'Parser todavía no implementado.');
}
export function encodeWave() {
  throw new WaveError('NOT_IMPLEMENTED', 'Encoder todavía no implementado.');
}
