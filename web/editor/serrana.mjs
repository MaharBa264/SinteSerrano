// SPDX-License-Identifier: GPL-3.0-only
export function serranaFrame(tick, meter, reduced = false) {
  if (!Number.isSafeInteger(tick) || tick < 0 || (meter !== '3/4' && meter !== '6/8')) {
    throw new RangeError('Tick o métrica de la escena fuera de rango.');
  }
  if (reduced) return { eighth: 0, pulse: 0, sway: 0 };
  const phase = tick % 288;
  const sinceBeat = phase % (meter === '3/4' ? 96 : 144);
  const wave = phase <= 72 ? phase : (phase <= 216 ? 144 - phase : phase - 288);
  const sway = Math.trunc(wave / 6);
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
    const accents = meter.value === '3/4' ? [0, 2, 4] : [0, 3];
    for (let i = 0; i < dots.length; i += 1) {
      dots[i].dataset.current = String(!motion.matches && i === frame.eighth);
      dots[i].dataset.accent = String(accents.includes(i));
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
