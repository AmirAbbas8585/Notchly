(() => {
'use strict';
const { invoke } = window.__TAURI__.core;
const { listen } = window.__TAURI__.event;
const $ = (s) => document.querySelector(s);

const S = 'fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"';
const ICONS = {
  general: `<circle ${S} cx="12" cy="12" r="3"/><path ${S} d="M12 2.5v2M12 19.5v2M2.5 12h2M19.5 12h2M5.3 5.3l1.4 1.4M17.3 17.3l1.4 1.4M18.7 5.3l-1.4 1.4M6.7 17.3l-1.4 1.4"/>`,
  appearance: `<path ${S} d="M12 3a9 9 0 1 0 9 9 2 2 0 0 1-2-2 2.5 2.5 0 0 0-2.5-2.5H15a3 3 0 0 1-3-3z"/><circle fill="currentColor" cx="8.5" cy="10.5" r="1.1"/><circle fill="currentColor" cx="8" cy="14.5" r="1.1"/><circle fill="currentColor" cx="12" cy="16.5" r="1.1"/>`,
  layout: `<rect ${S} x="3" y="6" width="18" height="12" rx="6"/><path ${S} d="M8 12h.01M12 12h.01M16 12h.01"/>`,
  smart: `<path ${S} d="M12 3l2.2 5.4L20 10l-4.4 3.8L17 20l-5-3-5 3 1.4-6.2L4 10l5.8-1.6z"/>`,
  screenshot: `<path ${S} d="M4 8V6a2 2 0 0 1 2-2h2M16 4h2a2 2 0 0 1 2 2v2M20 16v2a2 2 0 0 1-2 2h-2M8 20H6a2 2 0 0 1-2-2v-2"/><circle ${S} cx="12" cy="12" r="2.6"/>`,
  clip: `<rect ${S} x="6" y="5" width="12" height="15.5" rx="2.5"/><path ${S} d="M9.5 5V4.2a1 1 0 0 1 1-1h3a1 1 0 0 1 1 1V5M9.2 11h5.6M9.2 15h3.4"/>`,
  notes: `<path ${S} d="M6 4h12a2 2 0 0 1 2 2v8l-6 6H6a2 2 0 0 1-2-2V6a2 2 0 0 1 2-2zM20 14h-4a2 2 0 0 0-2 2v4M8 9h8M8 13h4"/>`,
  shelf: `<path ${S} d="M4 13l2.2-7a2 2 0 0 1 1.9-1.4h7.8A2 2 0 0 1 17.8 6L20 13v4.5a2 2 0 0 1-2 2H6a2 2 0 0 1-2-2z"/>`,
  notifs: `<path ${S} d="M9.5 19.5a2.6 2.6 0 0 0 5 0M6 16.5h12c-1-1.3-1.6-2.6-1.6-5V10a4.4 4.4 0 0 0-8.8 0v1.5c0 2.4-.6 3.7-1.6 5z"/>`,
  track: `<path ${S} d="M9 18V6l10-2v12"/><circle ${S} cx="6.5" cy="18" r="2.5"/><circle ${S} cx="16.5" cy="16" r="2.5"/>`,
  play: `<polygon fill="currentColor" points="7,5 19,12 7,19"/>`,
  settings: `<circle ${S} cx="12" cy="12" r="2.8"/><path ${S} d="M12 3.5v2.2M12 18.3v2.2M3.5 12h2.2M18.3 12h2.2"/>`,
};
const svg = (name) => `<svg viewBox="0 0 24 24">${ICONS[name] || ''}</svg>`;

const THEME_DEFS = {
  none:    { name: 'None (Style)', swatch: 'linear-gradient(135deg,rgba(255,255,255,.16),rgba(0,0,0,.85))', acc: '#7c5cff', acc2: '#a98bff', rgb: '124, 92, 255' },
  black:   { name: 'Black',       swatch: '#09090b',                                                  acc: '#7c5cff', acc2: '#a98bff', rgb: '124, 92, 255' },
  sky:     { name: 'Night Sky',   swatch: 'linear-gradient(135deg,#2d1896,#6c47ff)',                  acc: '#6c47ff', acc2: '#9a7dff', rgb: '108, 71, 255' },
  nebula:  { name: 'Nebula',      swatch: 'radial-gradient(circle at 30% 35%,#ff4f9a,#7a1fd1 60%,#12051f)', acc: '#c0269a', acc2: '#ff4f9a', rgb: '255, 79, 154' },
  crystal: { name: 'Sapphire',    swatch: 'linear-gradient(135deg,#2b36d9,#9a6bff)',                  acc: '#5a48f0', acc2: '#9a6bff', rgb: '154, 107, 255' },
  ember:   { name: 'Ember',       swatch: 'linear-gradient(135deg,#5a050f,#ff4a3d)',                  acc: '#dc1230', acc2: '#ff4a3d', rgb: '255, 74, 61' },
  crimson: { name: 'Crimson',     swatch: 'linear-gradient(135deg,#660714,#ff5978)',                  acc: '#d91b38', acc2: '#ff5978', rgb: '255, 89, 120' },
  cyber:   { name: 'Cyber',       swatch: 'linear-gradient(135deg,#006d77,#00b4d8,#ff007f)',          acc: '#00b4d8', acc2: '#ff007f', rgb: '0, 180, 216' },
  reactor: { name: 'Reactor',     swatch: 'linear-gradient(135deg,#1d5c0b,#b6ff3a)',                  acc: '#6fd61f', acc2: '#b6ff3a', rgb: '182, 255, 58' },
  venom:   { name: 'Venom',       swatch: 'radial-gradient(circle at 32% 30%,#e6eaf2 0 12%,#3a3d47 35%,#050507)', acc: '#8a8f9c', acc2: '#e6eaf2', rgb: '230, 234, 242' },
  cloud:   { name: 'Storm Cloud', swatch: 'linear-gradient(135deg,#566885,#b9c8e0,#ffffff)',          acc: '#7f93b3', acc2: '#d5e1f5', rgb: '185, 200, 224', light: true },
  water:   { name: 'Water',       swatch: 'linear-gradient(135deg,#0b49b8,#5fe0e6)',                  acc: '#1aa6e8', acc2: '#5fe0e6', rgb: '95, 224, 230' },
  lava:    { name: 'Lava',        swatch: 'linear-gradient(160deg,#2c0803,#e24a0e,#ffd24a)',          acc: '#ff7a18', acc2: '#ffd24a', rgb: '255, 122, 24' },
  ice:     { name: 'Ice',         swatch: 'linear-gradient(160deg,#f4fbff,#5aa9e6)',                  acc: '#5aa9e6', acc2: '#9fd3f7', rgb: '159, 211, 247', light: true },
};

const DEFAULT_ORDER = [
  { id: 'screenshot', side: 'left' }, { id: 'clip', side: 'left' },
  { id: 'track', side: 'left' }, { id: 'play', side: 'left' },
  { id: 'notes', side: 'right' }, { id: 'shelf', side: 'right' },
  { id: 'notifs', side: 'right' }, { id: 'settings', side: 'right' },
];
const CANON = { shot: 'screenshot', clips: 'clip', inbox: 'notifs', gear: 'settings' };

let cfg = {};
let monitors = [];
let activeTab = 'general';
let updateVer = '';
let dragId = null;

function T(k, vars) {
  const lang = ['en', 'fa', 'fingilish'].includes(cfg.lang) ? cfg.lang : 'en';
  return window.notchlyT ? window.notchlyT(lang, k, vars) : k;
}
function setPref(key, value) {
  cfg[key] = value;
  invoke('settings_set', { key, value }).catch(() => {});
  renderAll();
}
function normalizeOrder(raw) {
  const seen = new Set(), out = [];
  if (Array.isArray(raw)) {
    for (const r of raw) {
      const id = CANON[r.id] || r.id;
      if (!ICONS[id] || seen.has(id)) continue;
      seen.add(id);
      const side = ['left', 'right', 'hide'].includes(r.side || r.pos) ? (r.side || r.pos) : 'left';
      out.push({ id, side });
    }
  }
  for (const d of DEFAULT_ORDER) {
    if (!seen.has(d.id)) out.push({ ...d });
  }
  return out;
}

function makeCard(rows) {
  const c = document.createElement('div');
  c.className = 'card';
  rows.forEach((r) => c.appendChild(r));
  return c;
}
function rowToggle(title, desc, key, getVal = () => cfg[key] !== false) {
  const row = document.createElement('div'); row.className = 'srow';
  const meta = document.createElement('div'); meta.className = 'meta';
  meta.innerHTML = `<div class="title">${title}</div>` + (desc ? `<div class="desc">${desc}</div>` : '');
  const on = !!getVal();
  const sw = document.createElement('button'); sw.className = 'sw' + (on ? ' on' : '');
  sw.addEventListener('click', () => setPref(key, !on));
  row.append(meta, sw);
  return row;
}
function rowSeg(title, desc, key, opts) {
  const row = document.createElement('div'); row.className = 'srow';
  const meta = document.createElement('div'); meta.className = 'meta';
  meta.innerHTML = `<div class="title">${title}</div>` + (desc ? `<div class="desc">${desc}</div>` : '');
  const seg = document.createElement('div'); seg.className = 'seg';
  const cur = cfg[key] || opts[0][0];
  opts.forEach(([val, lbl]) => {
    const bt = document.createElement('button'); bt.textContent = lbl;
    if (cur === val) bt.className = 'on';
    bt.addEventListener('click', () => setPref(key, val));
    seg.appendChild(bt);
  });
  row.append(meta, seg);
  return row;
}
function rowStep(title, key, min, max, suffix) {
  const row = document.createElement('div'); row.className = 'srow';
  const meta = document.createElement('div'); meta.className = 'meta';
  meta.innerHTML = `<div class="title">${title}</div>`;
  const val = Number(cfg[key] ?? 4);
  const st = document.createElement('div'); st.className = 'step';
  const b1 = document.createElement('button'); b1.textContent = '−';
  const sp = document.createElement('span'); sp.textContent = val + suffix;
  const b2 = document.createElement('button'); b2.textContent = '+';
  b1.addEventListener('click', () => setPref(key, Math.max(min, val - 1)));
  b2.addEventListener('click', () => setPref(key, Math.min(max, val + 1)));
  st.append(b1, sp, b2);
  row.append(meta, st);
  return row;
}
function rowRange(title, desc, key, min, max, step, fmt) {
  const row = document.createElement('div'); row.className = 'srow';
  const meta = document.createElement('div'); meta.className = 'meta';
  meta.innerHTML = `<div class="title">${title}</div>` + (desc ? `<div class="desc">${desc}</div>` : '');
  const cur = Number(cfg[key] ?? (min <= 1 && max >= 1 ? 1 : min));
  const wrap = document.createElement('div'); wrap.className = 'range-wrap';
  const inp = document.createElement('input');
  inp.type = 'range'; inp.min = String(min); inp.max = String(max); inp.step = String(step); inp.value = String(cur);
  const lbl = document.createElement('span'); lbl.className = 'range-val'; lbl.textContent = fmt(cur);
  inp.addEventListener('input', () => {
    const v = Number(inp.value);
    lbl.textContent = fmt(v);
    cfg[key] = v;
    invoke('settings_set', { key, value: v }).catch(() => {});
  });
  wrap.append(inp, lbl);
  row.append(meta, wrap);
  return row;
}
function rowSelect(title, desc, key, options) {
  const row = document.createElement('div'); row.className = 'srow';
  const meta = document.createElement('div'); meta.className = 'meta';
  meta.innerHTML = `<div class="title">${title}</div>` + (desc ? `<div class="desc">${desc}</div>` : '');
  const sel = document.createElement('select'); sel.className = 'sel';
  const cur = String(cfg[key] ?? options[0][0]);
  options.forEach(([val, lbl]) => {
    const opt = document.createElement('option');
    opt.value = String(val); opt.textContent = lbl;
    if (String(val) === cur) opt.selected = true;
    sel.appendChild(opt);
  });
  sel.addEventListener('change', () => setPref(key, Number(sel.value)));
  row.append(meta, sel);
  return row;
}
function rowBtn(title, desc, btnTxt, onClick) {
  const row = document.createElement('div'); row.className = 'srow';
  const meta = document.createElement('div'); meta.className = 'meta';
  meta.innerHTML = `<div class="title">${title}</div>` + (desc ? `<div class="desc">${desc}</div>` : '');
  const bt = document.createElement('button'); bt.className = 'btn-pill'; bt.textContent = btnTxt;
  bt.addEventListener('click', onClick);
  row.append(meta, bt);
  return row;
}

function renderGeneral(body) {
  const monOpts = [[-1, T('monitor_primary')]];
  monitors.forEach((m) => {
    const tag = m.primary ? ' ★' : '';
    monOpts.push([m.index, `${m.name} (${m.width}×${m.height})${tag}`]);
  });
  body.appendChild(makeCard([
    rowSeg(T('lang'), T('lang_desc'), 'lang', [['en', 'English'], ['fa', 'فارسی'], ['fingilish', 'Fingilish']]),
    rowSelect(T('monitor'), T('monitor_desc'), 'monitor', monOpts),
    rowRange(T('offsetY'), T('offsetY_desc'), 'offsetY', 0, 80, 2, (v) => `${Math.round(v)}px`),
    rowSeg(T('face'), '', 'face', [['eyes', T('face_eyes')], ['clock', T('face_clock')]]),
    rowSeg(T('calendar'), '', 'calendar', [['gregorian', 'Gregorian'], ['shamsi', 'Shamsi'], ['shamsi-fa', 'شمسی'], ['both', 'Both']]),
    rowStep(T('notifSec'), 'notifSeconds', 2, 15, 's'),
  ]));
  body.appendChild(makeCard([
    rowToggle(T('autostart'), T('autostart_desc'), 'autoStart', () => !!cfg.autoStartOn),
    rowToggle(T('autoupdate'), T('autoupdate_desc'), 'autoUpdate'),
    rowToggle(T('deviceAlerts'), '', 'deviceAlerts'),
    rowToggle(T('downloadAlerts'), '', 'downloadAlerts'),
    rowBtn(T('dnd'), T('dnd_desc'), T('dnd_btn'), () => invoke('action', { name: 'dnd' }).catch(() => {})),
  ]));
}

function renderAppearance(body) {
  const ph = document.createElement('div'); ph.className = 'sec-title'; ph.textContent = T('presets_sec');
  body.appendChild(ph);
  const prow = document.createElement('div'); prow.className = 'presets-row';
  [
    ['iphone', 'black', 'sky', 'preset_iphone', 'preset_iphone_s'],
    ['glass', 'ice', 'water', 'preset_glass', 'preset_glass_s'],
    ['neon', 'cyber', 'nebula', 'preset_neon', 'preset_neon_s'],
    ['minimal', 'venom', 'black', 'preset_minimal', 'preset_minimal_s'],
  ].forEach(([stVal, skVal, muVal, tKey, sKey]) => {
    const pb = document.createElement('button'); pb.className = 'preset-btn';
    pb.innerHTML = `<div class="pt">${T(tKey)}</div><div class="ps">${T(sKey)}</div>`;
    pb.addEventListener('click', () => {
      cfg.style = stVal; cfg.skin = skVal; cfg.musicTheme = muVal;
      invoke('settings_set', { key: 'style', value: stVal }).catch(() => {});
      invoke('settings_set', { key: 'skin', value: skVal }).catch(() => {});
      invoke('settings_set', { key: 'musicTheme', value: muVal }).catch(() => {});
      renderAll();
    });
    prow.appendChild(pb);
  });
  body.appendChild(prow);

  const h = document.createElement('div'); h.className = 'sec-title'; h.textContent = T('style_sec');
  body.appendChild(h);
  const grid = document.createElement('div'); grid.className = 'styles-grid';
  const curStyle = cfg.style || 'iphone';
  for (const id of ['iphone', 'glass', 'minimal', 'neon']) {
    const card = document.createElement('button');
    card.className = 'style-card' + (curStyle === id ? ' on' : '');
    card.innerHTML = `
      <div class="style-preview">
        <div class="mock-pill ${id}"><span>18:30</span><span class="mock-dots"><i></i><i></i></span></div>
      </div>
      <div>
        <div class="style-name">${T('style_' + id)}</div>
        <div class="style-desc">${T('style_' + id + '_desc')}</div>
      </div>`;
    card.addEventListener('click', () => setPref('style', id));
    grid.appendChild(card);
  }
  body.appendChild(grid);

  const allThemes = Object.keys(THEME_DEFS);
  const skinName = (id) => id === 'none' ? T('skin_none') : THEME_DEFS[id].name;
  const skinCard = document.createElement('div'); skinCard.className = 'card';
  skinCard.innerHTML = `<div class="srow"><div class="meta"><div class="title">${T('skin')}</div></div></div>`;
  const s1 = document.createElement('div'); s1.className = 'swatches';
  allThemes.forEach((id) => {
    const bt = document.createElement('button');
    bt.className = 'swatch' + ((cfg.skin || 'none') === id ? ' on' : '');
    bt.innerHTML = `<i style="background:${THEME_DEFS[id].swatch}"></i><span>${skinName(id)}</span>`;
    bt.addEventListener('click', () => setPref('skin', id));
    s1.appendChild(bt);
  });
  skinCard.appendChild(s1);
  body.appendChild(skinCard);

  const musCard = document.createElement('div'); musCard.className = 'card';
  musCard.innerHTML = `<div class="srow"><div class="meta"><div class="title">${T('musicTheme')}</div></div></div>`;
  const s2 = document.createElement('div'); s2.className = 'swatches';
  allThemes.forEach((id) => {
    const bt = document.createElement('button');
    bt.className = 'swatch' + ((cfg.musicTheme || 'sky') === id ? ' on' : '');
    bt.innerHTML = `<i style="background:${THEME_DEFS[id].swatch}"></i><span>${skinName(id)}</span>`;
    bt.addEventListener('click', () => setPref('musicTheme', id));
    s2.appendChild(bt);
  });
  musCard.appendChild(s2);
  body.appendChild(musCard);

  body.appendChild(makeCard([
    rowRange(T('scale'), T('scale_desc'), 'scale', 0.85, 1.35, 0.05, (v) => `${Math.round(v * 100)}%`),
    rowToggle(T('musicReact'), T('musicReact_desc'), 'musicReact'),
    rowToggle(T('visuals'), T('visuals_desc'), 'visuals'),
  ]));
}

function renderLayout(body) {
  let order = normalizeOrder(cfg.iconOrder);
  const saveOrder = (next) => {
    order = next;
    setPref('iconOrder', next);
  };

  const pWrap = document.createElement('div'); pWrap.className = 'preview-notch-wrap';
  const pLbl = document.createElement('div'); pLbl.className = 'preview-label'; pLbl.textContent = T('preview_lbl');
  const pBar = document.createElement('div'); pBar.className = 'preview-notch';
  const pLeft = document.createElement('div'); pLeft.className = 'pn-side';
  const pClock = document.createElement('div'); pClock.className = 'pn-clock'; pClock.textContent = nowHM();
  const pRight = document.createElement('div'); pRight.className = 'pn-side';
  order.forEach((it) => {
    if (it.side === 'left') pLeft.innerHTML += svg(it.id);
    else if (it.side === 'right') pRight.innerHTML += svg(it.id);
  });
  pBar.append(pLeft, pClock, pRight);
  pWrap.append(pLbl, pBar);
  body.appendChild(pWrap);

  const moveItemTo = (id, targetSide, beforeId) => {
    const idx = order.findIndex((x) => x.id === id);
    if (idx < 0) return;
    const [moved] = order.splice(idx, 1);
    moved.side = targetSide;
    if (beforeId) {
      const bIdx = order.findIndex((x) => x.id === beforeId);
      if (bIdx >= 0) order.splice(bIdx, 0, moved);
      else order.push(moved);
    } else {
      order.push(moved);
    }
    saveOrder(order);
  };

  const stepItem = (id, dir) => {
    const item = order.find((x) => x.id === id);
    if (!item) return;
    const sameSide = order.filter((x) => x.side === item.side);
    const pos = sameSide.findIndex((x) => x.id === id);
    const swapWith = sameSide[pos + dir];
    if (!swapWith) return;
    const a = order.indexOf(item), b = order.indexOf(swapWith);
    order[a] = swapWith; order[b] = item;
    saveOrder(order);
  };

  const grid = document.createElement('div'); grid.className = 'dnd-grid';
  for (const [side, titleKey, full] of [['left', 'zone_left', false], ['right', 'zone_right', false], ['hide', 'zone_hide', true]]) {
    const zone = document.createElement('div');
    zone.className = 'dnd-zone' + (full ? ' full' : '');
    const head = document.createElement('div'); head.className = 'dnd-zone-head';
    head.innerHTML = `<span>${T(titleKey)}</span>`;
    if (side === 'hide') {
      const rst = document.createElement('button'); rst.className = 'btn-pill'; rst.style.padding = '3px 9px'; rst.style.fontSize = '11px';
      rst.textContent = T('reset_layout');
      rst.addEventListener('click', () => saveOrder(DEFAULT_ORDER.map((x) => ({ ...x }))));
      head.appendChild(rst);
    }
    const list = document.createElement('div'); list.className = 'dnd-list';
    const items = order.filter((x) => x.side === side);
    if (!items.length) {
      const em = document.createElement('div'); em.className = 'dnd-empty'; em.textContent = T('drop_empty');
      list.appendChild(em);
    }
    items.forEach((it, i) => {
      const chip = document.createElement('div'); chip.className = 'chip-item'; chip.draggable = true;
      chip.innerHTML = `${svg(it.id)}<span>${T('ic_' + it.id)}</span>`;
      const arrows = document.createElement('span'); arrows.className = 'chip-arrows';
      const bL = document.createElement('button'); bL.textContent = '◀'; bL.disabled = i === 0;
      const bR = document.createElement('button'); bR.textContent = '▶'; bR.disabled = i === items.length - 1;
      bL.addEventListener('click', (e) => { e.stopPropagation(); stepItem(it.id, -1); });
      bR.addEventListener('click', (e) => { e.stopPropagation(); stepItem(it.id, 1); });
      arrows.append(bL, bR);
      chip.appendChild(arrows);

      chip.addEventListener('dragstart', (e) => {
        dragId = it.id; chip.classList.add('dragging');
        e.dataTransfer.effectAllowed = 'move';
        e.dataTransfer.setData('text/plain', it.id);
      });
      chip.addEventListener('dragend', () => { dragId = null; chip.classList.remove('dragging'); });
      chip.addEventListener('dragover', (e) => { e.preventDefault(); e.stopPropagation(); chip.classList.add('drag-over'); });
      chip.addEventListener('dragleave', () => chip.classList.remove('drag-over'));
      chip.addEventListener('drop', (e) => {
        e.preventDefault(); e.stopPropagation(); chip.classList.remove('drag-over');
        const id = dragId || e.dataTransfer.getData('text/plain');
        if (id && id !== it.id) moveItemTo(id, side, it.id);
      });
      list.appendChild(chip);
    });

    zone.addEventListener('dragover', (e) => { e.preventDefault(); zone.classList.add('over'); });
    zone.addEventListener('dragleave', () => zone.classList.remove('over'));
    zone.addEventListener('drop', (e) => {
      e.preventDefault(); zone.classList.remove('over');
      const id = dragId || e.dataTransfer.getData('text/plain');
      if (id) moveItemTo(id, side, null);
    });
    zone.append(head, list);
    grid.appendChild(zone);
  }
  body.appendChild(grid);
}

function renderSmart(body) {
  body.appendChild(makeCard([
    rowToggle(T('smartMode'), T('smartMode_desc'), 'smartMode'),
    rowToggle(T('smartCopy'), T('smartCopy_desc'), 'smartCopy'),
    rowToggle(T('clipHistory'), '', 'clipHistory'),
    rowToggle(T('copyPreview'), '', 'copyPreview'),
    rowToggle(T('shelf'), T('shelf_desc'), 'shelf'),
    rowToggle(T('noteHotkey'), T('noteHotkey_desc'), 'noteHotkey'),
  ]));
  body.appendChild(makeCard([
    rowToggle(T('autoHide'), T('autoHide_desc'), 'autoHide'),
    rowToggle(T('keepMusicVisible'), T('keepMusicVisible_desc'), 'keepMusicVisible', () => !!cfg.keepMusicVisible),
    rowToggle(T('hideVideo'), T('hideVideo_desc'), 'hideVideo'),
  ]));
}

function nowHM() {
  const d = new Date();
  return String(d.getHours()).padStart(2, '0') + ':' + String(d.getMinutes()).padStart(2, '0');
}
function syncClocks() {
  const hm = nowHM();
  const lnClk = $('#ln-clock'), dockClk = $('#dc-clock');
  if (lnClk) lnClk.textContent = hm;
  if (dockClk) dockClk.textContent = hm;
}

function applyThemeToWindow() {
  document.body.dataset.style = cfg.style || 'iphone';
  const pal = THEME_DEFS[cfg.skin] || THEME_DEFS.black;
  const r = document.documentElement.style;
  r.setProperty('--acc', pal.acc);
  r.setProperty('--acc2', pal.acc2);
  r.setProperty('--acc-rgb', pal.rgb);
}

function renderAll() {
  const lang = ['en', 'fa', 'fingilish'].includes(cfg.lang) ? cfg.lang : 'en';
  document.documentElement.lang = lang === 'fa' ? 'fa' : 'en';
  document.body.dir = lang === 'fa' ? 'rtl' : 'ltr';
  applyThemeToWindow();
  $('#ver').textContent = 'v' + (cfg.version || '1.1.0');
  const tbTitle = $('#tb-title');
  if (tbTitle) tbTitle.textContent = T('tb_title');
  const ln = $('#live-notch');
  if (ln) ln.classList.toggle('clock', cfg.face === 'clock');
  const dockLbl = $('#dock-lbl'), dockPill = $('#dock-pill'), dockL = $('#dock-left'), dockR = $('#dock-right');
  if (dockLbl) dockLbl.textContent = T('live_dock');
  if (dockPill) {
    dockPill.classList.toggle('clock', cfg.face === 'clock');
    const sk = THEME_DEFS[cfg.skin];
    const hasSkinBg = cfg.skin && cfg.skin !== 'none' && cfg.skin !== 'black' && sk;
    dockPill.style.background = hasSkinBg ? sk.swatch : '';
    dockPill.classList.toggle('light', !!(hasSkinBg && sk.light));
  }
  syncClocks();
  if (dockL && dockR) {
    dockL.innerHTML = ''; dockR.innerHTML = '';
    normalizeOrder(cfg.iconOrder).forEach((it) => {
      if (it.side === 'left') dockL.innerHTML += svg(it.id);
      else if (it.side === 'right') dockR.innerHTML += svg(it.id);
    });
  }

  const nav = $('#nav'); nav.textContent = '';
  for (const id of ['general', 'appearance', 'layout', 'smart']) {
    const b = document.createElement('button');
    b.className = 'nav-item' + (activeTab === id ? ' on' : '');
    b.innerHTML = `${svg(id)}<span>${T('nav_' + id)}</span>`;
    b.addEventListener('click', () => { activeTab = id; renderAll(); });
    nav.appendChild(b);
  }

  $('#page-title').textContent = T('nav_' + activeTab);
  $('#page-sub').textContent = T('sub_' + activeTab);

  const upd = $('#upd-btn');
  upd.className = 'upd-btn' + (updateVer ? ' ready' : '');
  upd.textContent = updateVer ? T('install_upd', { v: updateVer }) : T('check_upd');

  const body = $('#body'); body.textContent = '';
  if (activeTab === 'general') renderGeneral(body);
  else if (activeTab === 'appearance') renderAppearance(body);
  else if (activeTab === 'layout') renderLayout(body);
  else renderSmart(body);
}

$('#upd-btn').addEventListener('click', async () => {
  const upd = $('#upd-btn');
  if (updateVer) { invoke('update_install').catch(() => {}); return; }
  upd.textContent = T('checking');
  const r = await invoke('update_check').catch(() => 'failed');
  if (typeof r === 'string' && r.startsWith('ready')) { updateVer = r.slice(6); renderAll(); }
  else upd.textContent = r === 'none' ? T('up_to_date') : T('upd_err');
});

const curWin = window.__TAURI__?.window?.getCurrentWindow?.();
$('#win-min')?.addEventListener('click', () => curWin?.minimize());
$('#win-max')?.addEventListener('click', () => curWin?.toggleMaximize());
$('#win-close')?.addEventListener('click', () => curWin?.close());

let resizeT = 0;
window.addEventListener('resize', () => {
  clearTimeout(resizeT);
  resizeT = setTimeout(() => {
    if (window.innerWidth < 700 || window.innerHeight < 480) return;
    invoke('settings_set', { key: 'settingsW', value: Math.round(window.innerWidth) }).catch(() => {});
    invoke('settings_set', { key: 'settingsH', value: Math.round(window.innerHeight) }).catch(() => {});
  }, 260);
});

// Interactive live mini-notch eyes & clock in titlebar + bottom dock
const ln = $('#live-notch'), lnEyes = $('#ln-eyes'), e1 = $('#ln-e1'), e2 = $('#ln-e2');
document.addEventListener('pointermove', (ev) => {
  if (!ln || cfg.face === 'clock') return;
  const r = ln.getBoundingClientRect();
  const dx = Math.max(-3.5, Math.min(3.5, (ev.clientX - (r.left + r.width / 2)) / 65));
  const dy = Math.max(-2.2, Math.min(2.2, (ev.clientY - (r.top + r.height / 2)) / 65));
  if (e1) e1.style.transform = `translate(${dx.toFixed(1)}px, ${dy.toFixed(1)}px)`;
  if (e2) e2.style.transform = `translate(${dx.toFixed(1)}px, ${dy.toFixed(1)}px)`;
});
setInterval(() => {
  if (!lnEyes || cfg.face === 'clock') return;
  lnEyes.classList.add('blink');
  setTimeout(() => lnEyes.classList.remove('blink'), 130);
}, 3800);
setInterval(syncClocks, 5000);
ln?.addEventListener('click', () => {
  ln.classList.add('pop');
  setTimeout(() => ln.classList.remove('pop'), 360);
});

const stTip = $('#st-tip');
let stTipT = 0;
document.addEventListener('pointerover', (e) => {
  const el = e.target.closest('[data-st-tip]');
  if (!el || !stTip) return;
  clearTimeout(stTipT);
  stTipT = setTimeout(() => {
    const r = el.getBoundingClientRect();
    stTip.textContent = el.dataset.stTip;
    stTip.style.left = Math.round(r.left + r.width / 2) + 'px';
    stTip.style.top = Math.round(r.bottom + 8) + 'px';
    stTip.classList.add('on');
  }, 160);
});
document.addEventListener('pointerout', (e) => {
  if (e.target.closest('[data-st-tip]') && stTip) { clearTimeout(stTipT); stTip.classList.remove('on'); }
});

listen('settings', (e) => { cfg = e.payload || {}; renderAll(); });
listen('helper', (e) => {
  if (e.payload && e.payload.t === 'update') { updateVer = e.payload.version || ''; renderAll(); }
});
Promise.all([
  invoke('settings_get').catch(() => ({})),
  invoke('monitors_get').catch(() => []),
]).then(([s, m]) => {
  cfg = s || {};
  monitors = Array.isArray(m) ? m : [];
  renderAll();
});
})();
