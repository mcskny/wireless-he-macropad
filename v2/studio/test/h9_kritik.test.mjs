// Neon incelemesindeki kritik hataların gerilemesini önler (21.11.2026).
import test from 'node:test';
import assert from 'node:assert/strict';
import { createDefaultConfig, normalizeConfig } from '../js/config.js';

test('farklı sayıda katman kaydı tüm ayarları sıfırlamaz: 6 katman -> ilk 4 korunur', () => {
  const cfg = createDefaultConfig();
  cfg.calibration[0] = { ...cfg.calibration[0], free: 1234, pressed: 3456 };
  cfg.layers[0].keys[0] = 'Kopyala';
  const fazla = { ...cfg, layers: [...cfg.layers, structuredClone(cfg.layers[0]), structuredClone(cfg.layers[1])] };
  const out = normalizeConfig(fazla);
  assert.equal(out.layers.length, 4);
  assert.equal(out.layers[0].keys[0], 'Kopyala');
  assert.equal(out.calibration[0].free, 1234);
});

test('eksik katman varsayılanla tamamlanır: 2 katman -> 4', () => {
  const cfg = createDefaultConfig();
  cfg.calibration[1] = { ...cfg.calibration[1], pressed: 3000 };
  const eksik = { ...cfg, layers: cfg.layers.slice(0, 2) };
  const out = normalizeConfig(eksik);
  assert.equal(out.layers.length, 4);
  assert.equal(out.layers[3].name, 'Layer 4');
  assert.equal(out.calibration[1].pressed, 3000);
});
