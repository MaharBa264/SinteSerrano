// SPDX-License-Identifier: GPL-3.0-only
const METERS = {
  '2/4': { cycle: 192, beat: 96, sway: 4, accents: [0, 2] },
  '3/4': { cycle: 288, beat: 96, sway: 6, accents: [0, 2, 4] },
  '6/8': { cycle: 288, beat: 144, sway: 6, accents: [0, 3] },
};

export function serranaFrame(tick, meter, reduced = false) {
  const shape = METERS[meter];
  if (!Number.isSafeInteger(tick) || tick < 0 || !shape) {
    throw new RangeError('Tick o métrica de la escena fuera de rango.');
  }
  if (reduced) return { eighth: 0, pulse: 0, sway: 0 };
  const phase = tick % shape.cycle;
  const sinceBeat = phase % shape.beat;
  const half = shape.cycle / 2;
  const quarter = shape.cycle / 4;
  const wave = phase <= quarter ? phase : (phase <= half + quarter ? half - phase : phase - shape.cycle);
  const sway = Math.trunc(wave / shape.sway);
  return { eighth: Math.floor(phase / 48), pulse: Math.max(0, 18 - sinceBeat), sway: sway || 0 };
}

export function mountSerrana(doc, motion, clock) {
  const get = (id) => doc.getElementById(id);
  const play = get('serrana-play');
  const meter = get('serrana-meter');
  const scarf = get('serrana-scarf');
  const pulse = get('serrana-pulse');
  const hint = get('serrana-motion');
  const dots = [...doc.querySelectorAll('[data-serrana-eighth]')];
  let elapsed = 0;
  let origin = 0;
  let request;
  let running = false;

  function paint(ms) {
    const tick = Math.floor(Math.max(0, ms) * (96 * 120 / 60000));
    const frame = serranaFrame(tick, meter.value, motion.matches);
    scarf.setAttribute('transform', `rotate(${frame.sway} 55 62)`);
    pulse.setAttribute('r', String(17 - frame.pulse / 6));
    pulse.setAttribute('opacity', String(frame.pulse / 18 * 0.7));
    const shape = METERS[meter.value] ?? METERS['3/4'];
    for (let i = 0; i < dots.length; i += 1) {
      dots[i].dataset.current = String(!motion.matches && i === frame.eighth);
      dots[i].dataset.accent = String(shape.accents.includes(i));
      dots[i].dataset.inactive = String(i >= shape.cycle / 48);
    }
  }

  function animate(now) {
    if (!running) return;
    paint(elapsed + now - origin);
    request = clock.requestFrame(animate);
  }

  function stop() {
    if (running) {
      elapsed += Math.max(0, clock.now() - origin);
      clock.cancelFrame(request);
      running = false;
    }
    play.textContent = 'Animar';
    paint(elapsed);
  }

  function motionChanged() {
    play.disabled = motion.matches;
    hint.hidden = !motion.matches;
    if (motion.matches) stop();
    else paint(elapsed);
  }

  play.addEventListener('click', () => {
    if (motion.matches) return;
    if (running) {
      stop();
      return;
    }
    origin = clock.now();
    running = true;
    play.textContent = 'Pausar';
    request = clock.requestFrame(animate);
  });
  meter.addEventListener('change', () => {
    elapsed = 0;
    origin = clock.now();
    paint(elapsed);
  });
  motion.addEventListener('change', motionChanged);
  doc.addEventListener('visibilitychange', () => {
    if (doc.hidden) stop();
  });
  motionChanged();
}

if (typeof window !== 'undefined' && document.getElementById('serrana-play')) {
  mountSerrana(document, window.matchMedia('(prefers-reduced-motion: reduce)'), {
    now: () => performance.now(),
    requestFrame: (callback) => window.requestAnimationFrame(callback),
    cancelFrame: (id) => window.cancelAnimationFrame(id),
  });
}
