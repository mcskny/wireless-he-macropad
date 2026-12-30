import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

import { createDefaultConfig } from '../js/config.js';
import { store } from '../js/state.js';
import {
  DESKTOP_APP_URL,
  DESKTOP_ONLY_FEATURES,
  getDesktopFeatureInfo,
  hasWebBluetooth,
  hasWebSerial,
  notifyDesktopOnly,
} from '../js/desktop_notice.js';
import { mount as mountGuc, unmount as unmountGuc } from '../js/page_guc.js';
import { mount as mountGelismis, unmount as unmountGelismis } from '../js/page_gelismis.js';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const WHESTUDIO_INDEX = path.resolve(__dirname, '..', '..', 'yayin', 'whestudio_site', 'index.html');

function makeGucMockRoot() {
  const nodesById = new Map();
  let modeButtons = [];

  function makeElement(tagName = 'div') {
    const listeners = new Map();
    const attrs = new Map();
    const classes = new Set();
    let _innerHTML = '';
    let _textContent = '';

    const el = {
      tagName: tagName.toUpperCase(),
      dataset: {},
      disabled: false,
      hidden: false,
      value: '',
      classList: {
        add: (...cls) => cls.forEach((c) => classes.add(c)),
        remove: (...cls) => cls.forEach((c) => classes.delete(c)),
        toggle: (c, force) => {
          if (force === undefined) {
            if (classes.has(c)) classes.delete(c);
            else classes.add(c);
          } else if (force) {
            classes.add(c);
          } else {
            classes.delete(c);
          }
        },
        contains: (c) => classes.has(c),
      },
      setAttribute(k, v) {
        attrs.set(k, String(v));
      },
      getAttribute(k) {
        return attrs.get(k) ?? null;
      },
      addEventListener(type, fn) {
        if (!listeners.has(type)) listeners.set(type, []);
        listeners.get(type).push(fn);
      },
      dispatch(type, extra = {}) {
        for (const fn of listeners.get(type) || []) {
          fn({ target: el, ...extra });
        }
      },
      get textContent() {
        return _textContent;
      },
      set textContent(v) {
        _textContent = String(v ?? '');
      },
      get innerHTML() {
        return _innerHTML;
      },
      set innerHTML(html) {
        _innerHTML = String(html ?? '');
        if (el === root) {
          nodesById.clear();
          modeButtons = [];
          for (const id of ['h7-rate-state', 'h7-rate-body', 'h7-idle-val', 'h7-brightness-val', 'h7-idle-range', 'h7-brightness-range']) {
            nodesById.set(id, makeElement('div'));
          }
          const btnRegex = /data-power-mode="([^"]+)"([^>]*)>/g;
          let m;
          while ((m = btnRegex.exec(_innerHTML)) !== null) {
            const btn = makeElement('button');
            btn.dataset.powerMode = m[1];
            btn.disabled = /\bdisabled\b/.test(m[2]);
            modeButtons.push(btn);
          }
        }
      },
      querySelector(sel) {
        if (sel.startsWith('#')) return nodesById.get(sel.slice(1)) || null;
        return null;
      },
      querySelectorAll(sel) {
        if (sel === '[data-power-mode]') return modeButtons;
        return [];
      },
    };
    return el;
  }

  const root = makeElement('div');
  return root;
}

function makeGelismisMockHost() {
  let html = '';
  let controls = {};

  function createControl(id, attrs = {}) {
    const listeners = new Map();
    return {
      id,
      dataset: attrs.dataset || {},
      checked: Boolean(attrs.checked),
      value: attrs.value ?? '',
      addEventListener(type, fn) {
        if (!listeners.has(type)) listeners.set(type, []);
        listeners.get(type).push(fn);
      },
      trigger(type, extra = {}) {
        for (const fn of listeners.get(type) || []) {
          fn({ target: this, ...extra });
        }
      },
    };
  }

  return {
    get innerHTML() {
      return html;
    },
    set innerHTML(val) {
      html = String(val);
      controls = {
        '#h8-socd-enabled': createControl('h8-socd-enabled'),
        '#h8-socd-a': createControl('h8-socd-a'),
        '#h8-socd-b': createControl('h8-socd-b'),
        '#h8-joy-xm': createControl('h8-joy-xm'),
        '#h8-joy-xp': createControl('h8-joy-xp'),
        '#h8-joy-ym': createControl('h8-joy-ym'),
        '#h8-joy-yp': createControl('h8-joy-yp'),
        '#h8-macro-editor': createControl('h8-macro-editor'),
        '#h8-macro-apply': createControl('h8-macro-apply'),
        '#h8-export-config': createControl('h8-export-config'),
      };
    },
    querySelector(sel) {
      return controls[sel] || null;
    },
    querySelectorAll() {
      return [];
    },
    control(sel) {
      return controls[sel];
    },
  };
}

test('DESKTOP_APP_URL ve özellik haritası doğru tanımlı', () => {
  assert.equal(DESKTOP_APP_URL, 'https://whestudio.mlickn.com');

  for (const key of Object.keys(DESKTOP_ONLY_FEATURES)) {
    const info = getDesktopFeatureInfo(key);
    assert.equal(info.key, key);
    assert.equal(info.title, 'Bu özellik uygulamada çalışır');
    assert.equal(info.url, 'https://whestudio.mlickn.com');
    assert.ok(info.featureLabel.length > 0);
    assert.ok(info.reason.length > 10);
    assert.ok(info.detail.length > 10);
  }

  const fallback = getDesktopFeatureInfo('bilinmeyen-ozellik');
  assert.equal(fallback.key, 'bilinmeyen-ozellik');
  assert.equal(fallback.title, 'Bu özellik uygulamada çalışır');
  assert.equal(fallback.url, 'https://whestudio.mlickn.com');
  assert.ok(fallback.reason.length > 10);
});

test('hasWebSerial ve hasWebBluetooth tarayıcı desteğini doğru sınar', () => {
  assert.equal(hasWebSerial({}), false);
  assert.equal(hasWebSerial({ serial: {} }), true);
  assert.equal(hasWebSerial(null), false);

  assert.equal(hasWebBluetooth({}), false);
  assert.equal(hasWebBluetooth({ bluetooth: {} }), true);
  assert.equal(hasWebBluetooth(undefined), false);
});

test('notifyDesktopOnly store üzerinden app:desktop-only olayı yayınlar', () => {
  const events = [];
  const onNotice = (ev) => events.push(ev);
  store.on('app:desktop-only', onNotice);
  try {
    const res = notifyDesktopOnly('firmware-update');
    assert.equal(events.length, 1);
    assert.equal(events[0].key, 'firmware-update');
    assert.equal(events[0].url, 'https://whestudio.mlickn.com');
    assert.deepEqual(res, events[0]);
  } finally {
    store.off('app:desktop-only', onNotice);
  }
});

test('Güç ve pil ile Gelişmiş sayfaları tarayıcı sınırında app:desktop-only yayar', () => {
  const prevDoc = globalThis.document;
  globalThis.document = undefined;
  const events = [];
  const onNotice = (ev) => events.push(ev);
  store.on('app:desktop-only', onNotice);

  try {
    store.set('config', createDefaultConfig());
    store.emit('conn:status', { kind: null, connected: false });

    const gucRoot = makeGucMockRoot();
    mountGuc(gucRoot);
    const agresifBtn = gucRoot.querySelectorAll('[data-power-mode]').find((b) => b.dataset.powerMode === 'Agresif');
    agresifBtn.dispatch('click');
    const idleRange = gucRoot.querySelector('#h7-idle-range');
    idleRange.value = '30';
    idleRange.dispatch('change');
    unmountGuc();

    const gelHost = makeGelismisMockHost();
    mountGelismis(gelHost);
    gelHost.control('#h8-joy-xm').value = '2';
    gelHost.control('#h8-joy-xm').trigger('change');
    gelHost.control('#h8-macro-apply').trigger('click');
    unmountGelismis();

    assert.equal(events.length, 4);
    assert.deepEqual(
      events.map((e) => [e.key, e.url]),
      [
        ['power-behavior', 'https://whestudio.mlickn.com'],
        ['power-behavior', 'https://whestudio.mlickn.com'],
        ['joystick-axes', 'https://whestudio.mlickn.com'],
        ['macro-editor', 'https://whestudio.mlickn.com'],
      ],
    );
  } finally {
    store.off('app:desktop-only', onNotice);
    store.set('config', createDefaultConfig());
    store.emit('conn:status', { kind: null, connected: false });
    globalThis.document = prevDoc;
  }
});

test('whestudio_site/index.html color-scheme, alan adı, macOS DMG indirmesi ve Windows kısıtına uyar', (t) => {
  if (!fs.existsSync(WHESTUDIO_INDEX)) {
    t.skip('yayin/whestudio_site bu depoda bulunmuyor');
    return;
  }
  const html = fs.readFileSync(WHESTUDIO_INDEX, 'utf8');
  assert.match(html, /<meta\s+name="color-scheme"\s+content="light dark"/i);
  assert.match(html, /whestudio\.mlickn\.com/);
  assert.match(html, /href="\.\/downloads\/Wireless-HE-Studio-0\.2\.0-arm64\.dmg"/);
  assert.match(html, /href="\.\/downloads\/Wireless-HE-Studio-0\.2\.0-arm64\.dmg\.sha256"/);
  assert.ok(fs.existsSync(path.resolve(__dirname, '..', '..', 'yayin', 'whestudio_site', 'downloads', 'Wireless-HE-Studio-0.2.0-arm64.dmg')));
  assert.doesNotMatch(html, /href=["'][^"']*\.(exe|msi|zip|tar\.gz|appimage)["']/i);
});
