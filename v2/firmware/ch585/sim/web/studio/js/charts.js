/**
 * Hafif Canvas 2D gerçek zamanlı sinyal geçmişi grafiği.
 * Native.swift içindeki Swift Charts (0–4095 ham ADC, sağ eksen 0/1000/2000/3000/4000,
 * son 120 örnek, çizgi + alan dolgusu) görünümünü ve davranışını taşır.
 */

const DEFAULT_TICKS = [0, 1000, 2000, 3000, 4000];

function readThemePalette(el) {
  const isLight =
    document.documentElement.dataset.theme === 'light' ||
    document.body?.dataset?.theme === 'light' ||
    document.documentElement.classList.contains('theme-light') ||
    (typeof window !== 'undefined' &&
      window.matchMedia &&
      window.matchMedia('(prefers-color-scheme: light)').matches &&
      document.documentElement.dataset.theme !== 'dark');

  let accent = isLight ? '#086e4f' : '#a6f0cf';
  let grid = isLight ? 'rgba(15, 23, 42, 0.10)' : 'rgba(255, 255, 255, 0.09)';
  let label = isLight ? 'rgba(15, 23, 42, 0.60)' : 'rgba(255, 255, 255, 0.55)';
  let guide = isLight ? 'rgba(217, 119, 6, 0.45)' : 'rgba(246, 200, 136, 0.45)';

  if (el && typeof getComputedStyle === 'function') {
    const cs = getComputedStyle(el);
    const cssAccent = cs.getPropertyValue('--accent').trim();
    const cssMuted = cs.getPropertyValue('--muted').trim();
    const cssBorder = cs.getPropertyValue('--border').trim();
    if (cssAccent) accent = cssAccent;
    if (cssMuted) label = cssMuted;
    if (cssBorder) grid = cssBorder;
  }

  return { accent, grid, label, guide };
}

function colorWithAlpha(color, alpha) {
  if (!color) return `rgba(166, 240, 207, ${alpha})`;
  const hex = color.trim();
  if (hex.startsWith('#')) {
    const raw = hex.slice(1);
    if (raw.length === 3) {
      const r = parseInt(raw[0] + raw[0], 16);
      const g = parseInt(raw[1] + raw[1], 16);
      const b = parseInt(raw[2] + raw[2], 16);
      return `rgba(${r}, ${g}, ${b}, ${alpha})`;
    }
    if (raw.length >= 6) {
      const r = parseInt(raw.slice(0, 2), 16);
      const g = parseInt(raw.slice(2, 4), 16);
      const b = parseInt(raw.slice(4, 6), 16);
      if (Number.isFinite(r) && Number.isFinite(g) && Number.isFinite(b)) {
        return `rgba(${r}, ${g}, ${b}, ${alpha})`;
      }
    }
  }
  const rgbMatch = color.match(/rgba?\((\d+)\s*,\s*(\d+)\s*,\s*(\d+)/i);
  if (rgbMatch) {
    return `rgba(${rgbMatch[1]}, ${rgbMatch[2]}, ${rgbMatch[3]}, ${alpha})`;
  }
  return color;
}

/**
 * Verilen örnek dizisi için çizim koordinatlarını hesaplar (test edilebilir saf yardımcı).
 * @param {Array<number|{value:number}>} points
 * @param {{width:number,height:number,min?:number,max?:number,padTop?:number,padBottom?:number,padLeft?:number,padRight?:number}} opts
 */
export function computeChartGeometry(points, opts) {
  const {
    width,
    height,
    min = 0,
    max = 4095,
    padTop = 10,
    padBottom = 12,
    padLeft = 4,
    padRight = 44,
  } = opts;
  const plotW = Math.max(1, width - padLeft - padRight);
  const plotH = Math.max(1, height - padTop - padBottom);
  const span = max > min ? max - min : 1;

  const coords = [];
  const count = points.length;
  for (let i = 0; i < count; i++) {
    const raw = typeof points[i] === 'number' ? points[i] : points[i]?.value;
    if (!Number.isFinite(raw)) continue;
    const clamped = Math.max(min, Math.min(max, raw));
    const normY = (clamped - min) / span;
    const x = count <= 1 ? padLeft + plotW : padLeft + (i / (count - 1)) * plotW;
    const y = padTop + (1 - normY) * plotH;
    coords.push({ x, y, value: raw });
  }
  return {
    plotLeft: padLeft,
    plotRight: padLeft + plotW,
    plotTop: padTop,
    plotBottom: padTop + plotH,
    plotW,
    plotH,
    coords,
  };
}

/**
 * Gerçek zamanlı Canvas 2D sinyal grafiği oluşturur.
 * @param {HTMLElement} container
 * @param {object} [options]
 */
export function createSignalChart(container, options = {}) {
  const cfg = {
    min: 0,
    max: 4095,
    maxPoints: 120,
    ticks: DEFAULT_TICKS,
    guides: [],
    ariaLabel: 'Seçili tuşun ham ADC sinyal geçmişi grafiği',
    ...options,
  };

  const canvas = document.createElement('canvas');
  canvas.style.width = '100%';
  canvas.style.height = '100%';
  canvas.style.display = 'block';
  canvas.setAttribute('role', 'img');
  canvas.setAttribute('aria-label', cfg.ariaLabel);
  canvas.textContent = cfg.ariaLabel;

  container.appendChild(canvas);

  let points = [];
  let rafId = 0;
  let dirty = false;
  let disposed = false;

  const drawNow = () => {
    rafId = 0;
    if (disposed || (typeof document !== 'undefined' && document.hidden)) return;
    dirty = false;

    const width = canvas.clientWidth || container.clientWidth || 320;
    const height = canvas.clientHeight || container.clientHeight || 160;
    if (width <= 0 || height <= 0) return;

    const dpr = Math.min(3, (typeof window !== 'undefined' && window.devicePixelRatio) || 1);
    const targetW = Math.round(width * dpr);
    const targetH = Math.round(height * dpr);
    if (canvas.width !== targetW || canvas.height !== targetH) {
      canvas.width = targetW;
      canvas.height = targetH;
    }

    const ctx = canvas.getContext('2d');
    if (!ctx) return;

    ctx.save();
    ctx.scale(dpr, dpr);
    ctx.clearRect(0, 0, width, height);

    const palette = readThemePalette(container);
    const accent = cfg.accentColor || palette.accent;
    const span = cfg.max > cfg.min ? cfg.max - cfg.min : 1;

    const geom = computeChartGeometry(points, {
      width,
      height,
      min: cfg.min,
      max: cfg.max,
    });

    // Yatay eksen çizgileri ve sağdaki eksen etiketleri (Swift Charts trailing axis)
    ctx.font = '11px ui-monospace, SFMono-Regular, Menlo, Consolas, monospace';
    ctx.textBaseline = 'middle';
    ctx.textAlign = 'left';

    for (const tick of cfg.ticks) {
      if (tick < cfg.min || tick > cfg.max) continue;
      const norm = (tick - cfg.min) / span;
      const y = Math.round(geom.plotTop + (1 - norm) * geom.plotH) + 0.5;
      ctx.strokeStyle = palette.grid;
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.moveTo(geom.plotLeft, y);
      ctx.lineTo(geom.plotRight, y);
      ctx.stroke();

      ctx.fillStyle = palette.label;
      ctx.fillText(String(tick), geom.plotRight + 6, y);
    }

    // İsteğe bağlı kalibrasyon/referans çizgileri (örn. serbest / basılı ADC)
    if (Array.isArray(cfg.guides)) {
      for (const g of cfg.guides) {
        if (!g || !Number.isFinite(g.value)) continue;
        const norm = Math.max(0, Math.min(1, (g.value - cfg.min) / span));
        const y = Math.round(geom.plotTop + (1 - norm) * geom.plotH) + 0.5;
        ctx.save();
        ctx.setLineDash([4, 4]);
        ctx.strokeStyle = g.color || palette.guide;
        ctx.lineWidth = 1;
        ctx.beginPath();
        ctx.moveTo(geom.plotLeft, y);
        ctx.lineTo(geom.plotRight, y);
        ctx.stroke();
        ctx.restore();
      }
    }

    // Alan dolgusu ve çizgi
    if (geom.coords.length >= 2) {
      const grad = ctx.createLinearGradient(0, geom.plotTop, 0, geom.plotBottom);
      grad.addColorStop(0, colorWithAlpha(accent, 0.22));
      grad.addColorStop(1, colorWithAlpha(accent, 0.01));

      ctx.beginPath();
      ctx.moveTo(geom.coords[0].x, geom.plotBottom);
      for (const pt of geom.coords) {
        ctx.lineTo(pt.x, pt.y);
      }
      ctx.lineTo(geom.coords[geom.coords.length - 1].x, geom.plotBottom);
      ctx.closePath();
      ctx.fillStyle = grad;
      ctx.fill();

      ctx.beginPath();
      geom.coords.forEach((pt, idx) => {
        if (idx === 0) ctx.moveTo(pt.x, pt.y);
        else ctx.lineTo(pt.x, pt.y);
      });
      ctx.strokeStyle = accent;
      ctx.lineWidth = 2;
      ctx.lineJoin = 'round';
      ctx.lineCap = 'round';
      ctx.stroke();
    } else if (geom.coords.length === 1) {
      const pt = geom.coords[0];
      ctx.fillStyle = accent;
      ctx.beginPath();
      ctx.arc(pt.x, pt.y, 3, 0, Math.PI * 2);
      ctx.fill();
    }

    ctx.restore();
  };

  const scheduleDraw = () => {
    dirty = true;
    if (disposed || rafId) return;
    if (typeof document !== 'undefined' && document.hidden) return;
    if (typeof requestAnimationFrame === 'function') {
      rafId = requestAnimationFrame(drawNow);
    } else {
      drawNow();
    }
  };

  const onVisibilityChange = () => {
    if (typeof document !== 'undefined' && !document.hidden && dirty) {
      scheduleDraw();
    }
  };
  if (typeof document !== 'undefined') {
    document.addEventListener('visibilitychange', onVisibilityChange);
  }

  let resizeObserver = null;
  if (typeof ResizeObserver === 'function') {
    resizeObserver = new ResizeObserver(() => scheduleDraw());
    resizeObserver.observe(container);
  }

  let themeObserver = null;
  if (typeof MutationObserver === 'function' && typeof document !== 'undefined') {
    themeObserver = new MutationObserver(() => scheduleDraw());
    themeObserver.observe(document.documentElement, {
      attributes: true,
      attributeFilter: ['data-theme', 'class'],
    });
    const colorSchemeMeta = document.querySelector('meta[name="color-scheme"]');
    if (colorSchemeMeta) {
      themeObserver.observe(colorSchemeMeta, {
        attributes: true,
        attributeFilter: ['content'],
      });
    }
  }

  scheduleDraw();

  return {
    setData(nextPoints) {
      points = Array.isArray(nextPoints) ? nextPoints.slice(-cfg.maxPoints) : [];
      scheduleDraw();
    },
    push(val) {
      points.push(val);
      if (points.length > cfg.maxPoints) {
        points.splice(0, points.length - cfg.maxPoints);
      }
      scheduleDraw();
    },
    clear() {
      points = [];
      scheduleDraw();
    },
    setOptions(next) {
      Object.assign(cfg, next);
      if (next?.ariaLabel) {
        canvas.setAttribute('aria-label', next.ariaLabel);
      }
      scheduleDraw();
    },
    redraw() {
      scheduleDraw();
    },
    dispose() {
      disposed = true;
      if (rafId && typeof cancelAnimationFrame === 'function') {
        cancelAnimationFrame(rafId);
        rafId = 0;
      }
      resizeObserver?.disconnect();
      themeObserver?.disconnect();
      if (typeof document !== 'undefined') {
        document.removeEventListener('visibilitychange', onVisibilityChange);
      }
      canvas.remove();
    },
  };
}
