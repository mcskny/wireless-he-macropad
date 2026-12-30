/**
 * Wireless HE Studio — "Özellikler" sayfası (Native.swift FeaturesView karşılığı).
 * Macropad'in 3D parçalarını 5 aşamada katman katman inceler.
 */

import { store } from './state.js';

const STAGES = [
  {
    title: 'Birleştirilmiş',
    description: 'Macropad’in tamamlanmış görünümü.',
  },
  {
    title: 'Tuş kapakları',
    description: 'Tuş kapakları kaldırıldı; altlarındaki switchler görünüyor.',
  },
  {
    title: 'Switchler ve üst kapak',
    description: 'Switchler ve üst kapak kaldırıldı; altlarındaki plate görünüyor.',
  },
  {
    title: 'Plate ve PCB',
    description: 'Plate de kaldırıldı; PCB ve bileşenlerini inceleyebilirsin.',
  },
  {
    title: 'PCB ve alt kapak',
    description: 'PCB de kaldırıldı; alt kapaktaki köpük ve pil görünüyor.',
  },
];

let stage = 0;
let rootEl = null;
let modelView = null;
let mounted = false;

function renderStageFallback(container, message) {
  const box = document.createElement('div');
  box.className = 'features-stage-fallback';

  const heading = document.createElement('strong');
  heading.textContent = STAGES[stage].title;

  const desc = document.createElement('p');
  desc.textContent = message;

  box.append(heading, desc);
  container.replaceChildren(box);
}

function applyExplodedStage() {
  if (!modelView) return;
  if (typeof modelView.setExplodedStage === 'function') {
    modelView.setExplodedStage(stage);
  } else if (typeof modelView.setStage === 'function') {
    modelView.setStage(stage);
  }
}

function updateUI() {
  if (!rootEl) return;
  const counterEl = rootEl.querySelector('#features-stage-counter');
  const titleEl = rootEl.querySelector('#features-stage-title');
  const descEl = rootEl.querySelector('#features-stage-desc');
  const backBtn = rootEl.querySelector('#features-btn-back');
  const nextBtn = rootEl.querySelector('#features-btn-next');

  const current = STAGES[stage];
  if (counterEl) counterEl.textContent = `${stage + 1} / ${STAGES.length}`;
  if (titleEl) titleEl.textContent = current.title;
  if (descEl) descEl.textContent = current.description;
  if (backBtn) backBtn.hidden = stage === 0;
  if (nextBtn) nextBtn.textContent = stage === STAGES.length - 1 ? 'Başa dön' : 'Parçaları kaldır';

  applyExplodedStage();

  const viewport = rootEl.querySelector('#features-viewport');
  if (viewport && !modelView && viewport.querySelector('.features-stage-fallback strong')) {
    viewport.querySelector('.features-stage-fallback strong').textContent = current.title;
  }
}

async function init3DViewport(viewport) {
  try {
    const mod = await import('./model3d.js');
    if (!mounted || !rootEl) return;
    if (typeof mod.createModelView !== 'function') {
      renderStageFallback(viewport, '3D model görünümü (createModelView) henüz hazır değil.');
      return;
    }
    modelView = await mod.createModelView(viewport, {
      explodedStage: stage,
      onKeyClick(i) {
        store.set('selected', i);
      },
    });
    if (!mounted) {
      modelView?.dispose?.();
      modelView = null;
      return;
    }
    const currentLayer = store.get('layer');
    if (typeof currentLayer === 'number') {
      modelView?.setLayer?.(currentLayer);
    }
    applyExplodedStage();
  } catch {
    if (!mounted) return;
    renderStageFallback(
      viewport,
      '3D model modülü (js/model3d.js / assets/macropad.glb) henüz yüklenemedi. Aşama açıklamalarını aşağıdan inceleyebilirsiniz.'
    );
  }
}

export function mount(el) {
  unmount();
  mounted = true;
  rootEl = el;
  stage = 0;

  const card = document.createElement('section');
  card.className = 'glass-card';
  card.innerHTML = `
    <div class="card-header-row">
      <div class="section-title">
        <h2>İç yapıyı keşfet</h2>
        <p>Blender modelindeki parçalar · sürükleyerek döndür</p>
      </div>
      <span class="stage-counter mono-num" id="features-stage-counter">1 / ${STAGES.length}</span>
    </div>

    <div class="features-stage-viewport" id="features-viewport" aria-label="Macropad 3B iç yapı görünümü">
      <div class="features-stage-fallback">
        <div class="h4-chart-empty-icon" aria-hidden="true">
          <svg viewBox="0 0 24 24" width="18" height="18" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">
            <path d="m12 2 8 4.5v11L12 22l-8-4.5v-11Z"/>
            <path d="M12 22V11m0 0 8-4.5M12 11 4 6.5"/>
          </svg>
        </div>
        <strong>Yükleniyor…</strong>
        <p>3B model hazırlanıyor.</p>
      </div>
    </div>

    <div class="features-stage-footer">
      <div class="features-stage-info">
        <h3 id="features-stage-title">${STAGES[0].title}</h3>
        <p id="features-stage-desc">${STAGES[0].description}</p>
      </div>
      <div class="features-stage-controls">
        <button type="button" class="btn btn-secondary" id="features-btn-back" hidden>Geri</button>
        <button type="button" class="btn btn-primary" id="features-btn-next">Parçaları kaldır</button>
      </div>
    </div>
  `;

  el.replaceChildren(card);

  const backBtn = card.querySelector('#features-btn-back');
  const nextBtn = card.querySelector('#features-btn-next');
  const viewport = card.querySelector('#features-viewport');

  backBtn.addEventListener('click', () => {
    if (stage > 0) {
      stage -= 1;
      updateUI();
    }
  });

  nextBtn.addEventListener('click', () => {
    stage = stage === STAGES.length - 1 ? 0 : stage + 1;
    updateUI();
  });

  updateUI();
  init3DViewport(viewport);
}

export function unmount() {
  mounted = false;
  if (modelView && typeof modelView.dispose === 'function') {
    try {
      modelView.dispose();
    } catch (err) {
      console.error('[Özellikler] 3B görünüm kapatılırken hata:', err);
    }
  }
  modelView = null;
  if (rootEl) {
    rootEl.replaceChildren();
    rootEl = null;
  }
}
