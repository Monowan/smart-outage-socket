// Smart Socket — Web App (pure JS, no CDN)

const API = {
  status: '/api/status',
  history: '/api/history',
  relay: '/api/relay',
  timer: '/api/timer',
  settings: '/api/settings',
  timeSync: '/api/time/sync',
  calibStart: '/api/calibrate/start',
  calibStop: '/api/calibrate/stop',
  voltageCalib: '/api/voltage/calibrate',
  exportCsv: '/api/export/csv',
  backup: '/api/backup',
  restore: '/api/restore',
  reboot: '/api/reboot',
  pins: '/api/pins',
  automation: '/api/automation',
  relays: '/api/relays',
  inputs: '/api/inputs',
  rules: '/api/rules'
};

let state = {
  temp: 0, humidity: 0, voltage: 0, dhtValid: false, voltageAlert: false,
  relayOn: false, relayReason: '', targetTemp: 22,
  wifiConnected: false, apModeActive: false, timeSynced: false,
  calibPhase: 0, calibElapsedMin: 0, totalWh: 0, freeHeap: 0,
  manualOverrideActive: false, manualOverrideOn: false,
  thermostatEnabled: false, schedulesEnabled: false, dhtEnabled: false,
  timerEnabled: false, timerRemainingSec: 0, timerCyclic: false, timerPhaseOn: true,
  currentEpoch: 0, lastNtpSyncEpoch: 0, tzString: '',
  history: { t: [], temp: [], hum: [], volt: [], duty: [] },
  calibPoints: [],
  relayEvents: [],
  relayTimeline: [],
  settings: {},
  relays: [], inputs: [], rules: [], pins: []
};

// --- Helpers ---

function toast(msg) {
  const el = document.getElementById('toast');
  if (!el) return;
  el.textContent = msg;
  el.classList.add('show');
  setTimeout(() => el.classList.remove('show'), 2500);
}

function $el(id) { return document.getElementById(id); }

async function fetchJson(path, method = 'GET', body = null) {
  const opts = { method, headers: {} };
  if (body) {
    opts.headers['Content-Type'] = 'application/json';
    opts.body = JSON.stringify(body);
  }
  const res = await fetch(path, opts);
  if (!res.ok) throw new Error('HTTP ' + res.status);
  return res.json();
}

async function fetchRaw(path, method = 'GET', body = null) {
  const opts = { method, headers: {} };
  if (body) {
    opts.headers['Content-Type'] = 'application/json';
    opts.body = JSON.stringify(body);
  }
  const res = await fetch(path, opts);
  return res.text();
}

// --- API Calls ---

async function loadStatus() {
  try {
    const d = await fetchJson(API.status);
    state.temp = d.tempC ?? 0;
    state.humidity = d.humidity ?? 0;
    state.dhtValid = d.dhtValid ?? false;
    state.voltage = d.voltageV ?? 0;
    state.voltageAlert = d.voltageAlert ?? false;
    state.relayOn = d.relayOn ?? false;
    state.relayReason = d.relayReason ?? '';
    state.targetTemp = d.effectiveTargetTempC ?? 0;
    state.calibPhase = d.calibPhase ?? 0;
    state.calibElapsedMin = d.calibElapsedMin ?? 0;
    state.wifiConnected = d.wifiConnected ?? false;
    state.apModeActive = d.apModeActive ?? false;
    state.timeSynced = d.timeSynced ?? false;
    state.currentEpoch = d.currentEpoch ?? 0;
    state.lastNtpSyncEpoch = d.lastNtpSyncEpoch ?? 0;
    state.tzString = d.tzString ?? '';
    state.totalWh = d.totalWh ?? 0;
    state.freeHeap = d.freeHeap ?? 0;
    state.manualOverrideActive = d.manualOverrideActive ?? false;
    state.manualOverrideOn = d.manualOverrideOn ?? false;
    state.thermostatEnabled = d.thermostatEnabled ?? false;
    state.schedulesEnabled = d.schedulesEnabled ?? false;
    state.dhtEnabled = d.dhtEnabled ?? false;
    state.timerEnabled = d.timerEnabled ?? false;
    state.timerRemainingSec = d.timerRemainingSec ?? 0;
    state.timerCyclic = d.timerCyclic ?? false;
    state.timerPhaseOn = d.timerPhaseOn ?? true;
    state.relayTimeline = d.relayTimeline || [];

    updateDashboard();
    updateCharts();
    renderRelayTimelines();
  } catch (e) {
    console.error('status error', e);
  }
}

async function loadHistory() {
  try {
    const d = await fetchJson(API.history);
    if (d.history) state.history = d.history;
    if (d.calibPoints) state.calibPoints = d.calibPoints;
    if (d.relayEvents) state.relayEvents = d.relayEvents;
    updateCharts();
    renderRelayTimelines();
  } catch (e) {
    console.error('history error', e);
  }
}

async function loadSettings() {
  try {
    state.settings = await fetchJson(API.settings);
    updateSettingsForm();
  } catch (e) {
    console.error('settings error', e);
  }
}

async function loadAutomation() {
  try {
    const d = await fetchJson(API.automation);
    state.relays = d.relays || [];
    state.inputs = d.inputs || [];
    state.rules = d.rules || [];
    updateDashboardRelays();
    updateDashboardInputs();
    updateRulesTab();
  } catch (e) {
    console.error('automation error', e);
  }
}

async function loadPins() {
  try {
    const d = await fetchJson(API.pins);
    state.pins = d.pins || [];
  } catch (e) {
    console.error('pins error', e);
  }
}

// --- UI Updates ---

function updateDashboard() {
  // Time
  const now = new Date();
  $el('chipTime').textContent = now.toLocaleTimeString('uk-UA', { hour12: false });
  $el('chipDate').textContent = now.toLocaleDateString('uk-UA');

  // NTP / WiFi badges
  const ntpBadge = $el('chipNtp');
  ntpBadge.textContent = 'NTP: ' + (state.timeSynced ? 'OK' : '—');
  ntpBadge.className = 'badge ' + (state.timeSynced ? 'online' : 'offline');

  const wifiBadge = $el('chipWifi');
  wifiBadge.textContent = 'WiFi: ' + (state.wifiConnected ? 'OK' : '—');
  wifiBadge.className = 'badge ' + (state.wifiConnected ? 'online' : 'offline');

  $el('chipHeap').textContent = 'Heap: ' + Math.round(state.freeHeap / 1024) + ' KB';

  // Sensor cards
  $el('valTemp').textContent = state.dhtValid ? state.temp.toFixed(1) + ' °C' : '—';
  $el('valHum').textContent = 'Вологість: ' + (state.dhtValid ? state.humidity.toFixed(0) : '—') + ' %';
  $el('valVolt').textContent = state.voltage.toFixed(1) + ' V';
  const voltAlertEl = $el('valVoltAlert');
  if (state.voltageAlert || state.voltage < 185 || state.voltage > 250) {
    voltAlertEl.textContent = '⚠ Напруга поза нормою!';
    voltAlertEl.style.color = '#ef4444';
  } else {
    voltAlertEl.textContent = 'Норма';
    voltAlertEl.style.color = '#4ade80';
  }

  // Relay
  const relayVal = $el('valRelay');
  const relayReason = $el('valRelayReason');
  if (state.relayOn) {
    relayVal.textContent = 'УВІМК';
    relayVal.style.color = '#22c55e';
  } else {
    relayVal.textContent = 'ВИМК';
    relayVal.style.color = '#ef4444';
  }
  relayReason.textContent = state.relayReason || '—';

  // Timer countdown
  const timerDisplay = $el('timerDisplay');
  if (timerDisplay) {
    if (state.timerEnabled) {
      if (state.timerCyclic) {
        timerDisplay.textContent = 'Циклічний таймер активний (зараз: ' + (state.timerPhaseOn ? 'УВІМК' : 'ВИМК') + ')';
      } else {
        const m = Math.floor(state.timerRemainingSec / 60);
        const s = state.timerRemainingSec % 60;
        timerDisplay.textContent = 'Зворотний відлік: ' + m.toString().padStart(2,'0') + ':' + s.toString().padStart(2,'0') + ' (до ' + (state.timerPhaseOn ? 'УВІМК' : 'ВИМК') + ')';
      }
    } else {
      timerDisplay.textContent = 'Таймер не активний';
    }
  }

  // Target temp slider
  const slider = $el('sliderTarget');
  if (slider) {
    slider.value = state.targetTemp;
    $el('sliderVal').textContent = state.targetTemp + ' °C';
  }

  // Calib status
  const calibStatus = $el('calibStatus');
  if (calibStatus) {
    const phases = ['IDLE', 'HEATING', 'COOLING', 'ERROR', 'DONE'];
    calibStatus.textContent = 'Калібрування: ' + (phases[state.calibPhase] || '?') + (state.calibElapsedMin > 0 ? ' (' + state.calibElapsedMin + ' хв)' : '');
  }
}

function renderRelayTimelines() {
  const container = $el('relayTimelines');
  if (!container) return;
  container.innerHTML = '';

  const now = new Date();
  const nowMin = now.getHours() * 60 + now.getMinutes();

  const timelines = state.relayTimeline || [];
  const events = state.relayEvents || [];

  // Midnight today in epoch seconds
  const todayMidnight = new Date(now.getFullYear(), now.getMonth(), now.getDate());
  const todayMidnightEpoch = Math.floor(todayMidnight.getTime() / 1000);

  for (const rt of timelines) {
    const cells = new Array(48).fill(null); // null = unknown
    const relayId = rt.id;

    // Replay events for today
    for (const ev of events) {
      if (ev.relayId !== relayId) continue;
      const diff = ev.epoch - todayMidnightEpoch;
      if (diff < 0 || diff >= 86400) continue;
      const cellIdx = Math.floor(diff / 1800);
      if (cellIdx >= 0 && cellIdx < 48) {
        cells[cellIdx] = ev.isOn ? 1 : 0;
      }
    }

    // Hold forward from last known state
    let lastState = null;
    for (let i = 0; i < 48; i++) {
      if (cells[i] !== null) lastState = cells[i];
      else if (lastState !== null) cells[i] = lastState;
    }

    // Fill any remaining unknown with current state
    if (lastState === null) lastState = rt.isOn ? 1 : 0;
    for (let i = 0; i < 48; i++) {
      if (cells[i] === null) cells[i] = lastState;
    }

    const card = document.createElement('div');
    card.className = 'relay-timeline';

    const stateCls = rt.isOn ? 'on' : 'off';
    const stateText = rt.isOn ? 'УВІМК' : 'ВИМК';

    let nextHtml = '';
    if (rt.nextSwitchEpoch > 0) {
      const nextDate = new Date(rt.nextSwitchEpoch * 1000);
      const nextMin = nextDate.getHours() * 60 + nextDate.getMinutes();
      const nextText = rt.nextSwitchOn ? 'УВІМК' : 'ВИМК';
      const diffMin = nextMin - nowMin;
      const diffStr = diffMin > 0 ? 'за ' + diffMin + ' хв' : (diffMin < 0 ? 'уже' : 'зараз');
      nextHtml = '<div class="relay-next active">Наступне перемикання: ' + nextText + ' о ' + nextDate.toLocaleTimeString('uk-UA', { hour12: false, hour: '2-digit', minute: '2-digit' }) + ' (' + diffStr + ')</div>';
    }

    card.innerHTML = `
      <div class="relay-timeline-head">
        <div class="relay-timeline-name">#${rt.id} ${escapeHtml(rt.name)}</div>
        <div class="relay-timeline-state ${stateCls}">${stateText}</div>
      </div>
      ${nextHtml}
      <div class="relay-timeline-track">
        ${cells.map((v, i) => {
          const cellMin = i * 30;
          let cls = 'relay-timeline-cell unknown';
          if (v === 1) cls = 'relay-timeline-cell on';
          else if (v === 0) cls = 'relay-timeline-cell off';
          if (cellMin === nowMin) cls += ' now';
          return '<div class="' + cls + '"></div>';
        }).join('')}
      </div>
      <div class="relay-timeline-axis">${Array.from({ length: 5 }, (_, k) => (k * 6).toString().padStart(2, '0') + ':00').join('')}</div>
    `;
    container.appendChild(card);
  }

  if (timelines.length === 0) {
    container.innerHTML = '<div class="empty-state">Немає налаштованих реле</div>';
  }
}

// --- Canvas Charts (pure JS) ---

function drawChart(canvasId, labels, datasets, options = {}) {
  const canvas = $el(canvasId);
  if (!canvas) return;
  const ctx = canvas.getContext('2d');
  const dpr = window.devicePixelRatio || 1;
  let rect = canvas.getBoundingClientRect();
  if (rect.width === 0 || rect.height === 0) {
    rect = { width: 800, height: 160 };
  }
  canvas.width = rect.width * dpr;
  canvas.height = rect.height * dpr;
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  const w = rect.width, h = rect.height;

  ctx.clearRect(0, 0, w, h);

  const pad = { left: 35, right: 10, top: 10, bottom: 25 };
  const plotW = w - pad.left - pad.right;
  const plotH = h - pad.top - pad.bottom;

  // Grid
  ctx.strokeStyle = '#1f2933';
  ctx.lineWidth = 1;
  for (let y = 0; y <= 4; y++) {
    const yy = pad.top + (plotH * y) / 4;
    ctx.beginPath();
    ctx.moveTo(pad.left, yy);
    ctx.lineTo(w - pad.right, yy);
    ctx.stroke();
  }

  // Draw datasets
  for (const ds of datasets) {
    ctx.beginPath();
    ctx.strokeStyle = ds.color || '#38bdf8';
    ctx.lineWidth = 2;
    let first = true;
    for (let i = 0; i < labels.length; i++) {
      let val = 0;
      if (ds.getValue) val = ds.getValue(i);
      else val = ds.values[i] ?? 0;

      let ny = 0;
      if (ds.min !== undefined && ds.max !== undefined) {
        ny = (val - ds.min) / (ds.max - ds.min);
      } else {
        ny = val / 100;
      }
      ny = Math.max(0, Math.min(1, ny));
      const px = pad.left + (plotW * i) / Math.max(1, labels.length - 1);
      const py = pad.top + plotH - plotH * ny;

      if (first) { ctx.moveTo(px, py); first = false; }
      else ctx.lineTo(px, py);
    }
    ctx.stroke();

    // Points
    ctx.fillStyle = ds.color || '#38bdf8';
    for (let i = 0; i < labels.length; i++) {
      let val = 0;
      if (ds.getValue) val = ds.getValue(i);
      else val = ds.values[i] ?? 0;
      let ny = 0;
      if (ds.min !== undefined && ds.max !== undefined) {
        ny = (val - ds.min) / (ds.max - ds.min);
      } else {
        ny = val / 100;
      }
      ny = Math.max(0, Math.min(1, ny));
      const px = pad.left + (plotW * i) / Math.max(1, labels.length - 1);
      const py = pad.top + plotH - plotH * ny;
      ctx.beginPath();
      ctx.arc(px, py, 2, 0, Math.PI * 2);
      ctx.fill();
    }
  }

  // Axis labels
  ctx.fillStyle = '#9ca3af';
  ctx.font = '10px sans-serif';
  ctx.textAlign = 'right';
  if (options.yLabels) {
    for (let i = 0; i < options.yLabels.length; i++) {
      const yy = pad.top + (plotH * i) / 4;
      ctx.fillText(options.yLabels[i], pad.left - 5, yy + 3);
    }
  }
}

function updateCharts() {
  const h = state.history || {};
  const labels = h.t || [];
  if (!h.temp) h.temp = [];
  if (!h.hum) h.hum = [];
  if (!h.volt) h.volt = [];
  if (!h.duty) h.duty = [];

  // Chart 1: Temperature + Humidity
  if (labels.length > 0) {
    drawChart('chartTempHum', labels, [
      {
        color: '#ef4444',
        min: 0, max: 40,
        getValue: (i) => h.temp[i] ?? 0
      },
      {
        color: '#3b82f6',
        min: 0, max: 100,
        getValue: (i) => h.hum[i] ?? 0
      }
    ], { yLabels: ['40', '30', '20', '10', '0'] });
  }

  // Chart 2: Voltage
  if (labels.length > 0) {
    const vMin = 160, vMax = 270;
    drawChart('chartVolt', labels, [
      {
        color: '#f59e0b',
        min: vMin, max: vMax,
        getValue: (i) => h.volt[i] ?? 0
      }
    ], { yLabels: [vMax, ((vMax + vMin) / 2).toFixed(0), vMin] });
  }

  // Chart 3: Relay duty
  if (labels.length > 0) {
    drawChart('chartRelay', labels, [
      { color: '#22c55e', min: 0, max: 100, getValue: (i) => h.duty[i] ?? 0 }
    ], { yLabels: ['100', '75', '50', '25', '0'] });
  }

  // Chart 4: Calibration points
  if (state.calibPoints && state.calibPoints.length > 0) {
    const cpLabels = state.calibPoints.map((_, i) => i.toString());
    drawChart('chartCalib', cpLabels, [
      { color: '#a855f7', min: 0, max: 40, getValue: (i) => state.calibPoints[i].tempC ?? 0 }
    ], { yLabels: ['40', '30', '20', '10', '0'] });
  }
}

// --- Actions ---

async function relayToggle(id, mode) {
  try {
    await fetchJson(API.relays, 'POST', { action: mode === 'auto' ? 'auto' : 'toggle', id });
    toast('Реле #' + id + ': ' + mode);
    loadAutomation();
  } catch (e) {
    toast('Помилка: ' + e.message);
  }
}

async function relayDelete(id) {
  if (!confirm('Видалити реле #' + id + '?')) return;
  try {
    await fetchJson(API.relays, 'POST', { action: 'delete', id });
    toast('Реле видалено');
    loadAutomation();
  } catch (e) {
    toast('Помилка: ' + e.message);
  }
}

async function relayAdd() {
  const name = prompt('Назва реле:');
  if (!name) return;
  const gpio = parseInt(prompt('GPIO пін:'));
  if (isNaN(gpio)) return;
  try {
    await fetchJson(API.relays, 'POST', { action: 'add', id: state.relays.length, name, gpioPin: gpio });
    toast('Реле додано');
    loadAutomation();
  } catch (e) {
    toast('Помилка: ' + e.message);
  }
}

async function inputDelete(id) {
  if (!confirm('Видалити вхід #' + id + '?')) return;
  try {
    await fetchJson(API.inputs, 'POST', { action: 'delete', id });
    toast('Вхід видалено');
    loadAutomation();
  } catch (e) {
    toast('Помилка: ' + e.message);
  }
}

async function inputResetLatch(id) {
  try {
    await fetchJson(API.inputs, 'POST', { action: 'resetLatch', id });
    toast('Защіпку скинуто');
    loadAutomation();
  } catch (e) {
    toast('Помилка: ' + e.message);
  }
}

async function inputAdd() {
  const name = prompt('Назва входу:');
  if (!name) return;
  const gpio = parseInt(prompt('GPIO пін (A0=17):'));
  if (isNaN(gpio)) return;
  const mode = parseInt(prompt('Тип: 0=Прямий, 1=Latch, 2=A0 raw, 3=A0 scaled'));
  try {
    await fetchJson(API.inputs, 'POST', { action: 'add', id: state.inputs.length, name, gpioPin: gpio, mode });
    toast('Вхід додано');
    loadAutomation();
  } catch (e) {
    toast('Помилка: ' + e.message);
  }
}

async function ruleDelete(id) {
  if (!confirm('Видалити правило?')) return;
  try {
    await fetchJson(API.rules, 'POST', { action: 'delete', id });
    toast('Правило видалено');
    loadAutomation();
  } catch (e) {
    toast('Помилка: ' + e.message);
  }
}

async function ruleAdd() {
  const name = prompt('Назва правила:');
  if (!name) return;
  try {
    await fetchJson(API.rules, 'POST', { action: 'add', id: state.rules.length, name });
    toast('Правило додано');
    loadAutomation();
  } catch (e) {
    toast('Помилка: ' + e.message);
  }
}

async function relaySet(mode) {
  try {
    await fetchJson(API.relay, 'POST', { mode });
    toast('Реле: ' + mode);
    loadStatus();
  } catch (e) {
    toast('Помилка реле: ' + e.message);
  }
}

async function timerStart() {
  const sec = parseInt($el('timerSec').value) || 0;
  const mode = $el('timerMode').value;
  if (sec <= 0) { toast('Вкажіть секунди'); return; }
  try {
    if (mode === 'countdown') {
      await fetchJson(API.timer, 'POST', { mode: 'countdown', remainingSec: sec, targetOn: true });
    } else {
      await fetchJson(API.timer, 'POST', { mode: 'cyclic', onMin: sec, offMin: sec });
    }
    toast('Таймер запущено');
  } catch (e) {
    toast('Помилка таймера: ' + e.message);
  }
}

async function timerStop() {
  try {
    await fetchJson(API.timer, 'POST', { mode: 'stop' });
    toast('Таймер зупинено');
  } catch (e) {
    toast('Помилка: ' + e.message);
  }
}

async function calibStart() {
  try {
    await fetchJson(API.calibStart, 'POST', { durationMin: 30 });
    toast('Калібрування запущено');
    loadStatus();
  } catch (e) {
    toast('Помилка калібрування: ' + e.message);
  }
}

async function calibStop() {
  try {
    await fetchJson(API.calibStop, 'POST');
    toast('Калібрування зупинено');
    loadStatus();
  } catch (e) {
    toast('Помилка: ' + e.message);
  }
}

async function ntpSync() {
  try {
    await fetchJson(API.timeSync, 'POST');
    toast('Синхронізація часу');
    loadStatus();
  } catch (e) {
    toast('Помилка NTP: ' + e.message);
  }
}

async function voltageCalib() {
  const actual = parseFloat($el('setVoltActual').value);
  if (!actual || actual < 1) { toast('Вкажіть правильне напругу'); return; }
  try {
    const res = await fetchJson(API.voltageCalib, 'POST', { actualVolt: actual });
    toast('Коефіцієнт: ' + res.voltCalibFactor.toFixed(2));
    $el('voltCalibResult').textContent = 'Новий коефіцієнт: ' + res.voltCalibFactor.toFixed(2);
    loadStatus();
    loadSettings();
  } catch (e) {
    toast('Пом калібрування: ' + e.message);
  }
}

async function settingsBackup() {
  window.location.href = API.backup;
}

async function settingsExportCsv() {
  window.location.href = API.exportCsv;
}

async function settingsReboot() {
  if (!confirm('Перезавантажити пристрій?')) return;
  try {
    await fetchJson(API.reboot, 'POST');
    toast('Перезавантаження...');
  } catch (e) {
    toast('Помилка: ' + e.message);
  }
}

async function settingsRestore() {
  const fileInput = $el('settingsRestoreFile');
  if (!fileInput.files || fileInput.files.length === 0) { toast('Оберіть файл'); return; }
  const file = fileInput.files[0];
  const text = await file.text();
  try {
    await fetchRaw(API.restore, 'POST', text);
    toast('Конфігу відновлено');
    loadSettings();
    loadStatus();
  } catch (e) {
    toast('Пом відновлення: ' + e.message);
  }
}

// Wire restore button
document.addEventListener('DOMContentLoaded', () => {
  const restoreBtn = Array.from(document.querySelectorAll('.actions button')).find(b => b.textContent.includes('Відновити'));
  if (restoreBtn) {
    restoreBtn.onclick = (e) => { e.preventDefault(); $el('settingsRestoreFile').click(); };
  }

  // Settings form change -> save (debounced)
  const settingsInputs = $el('tab-settings').querySelectorAll('input, select');
  settingsInputs.forEach(inp => {
    inp.addEventListener('change', saveSettingsDebounced);
  });
});

let settingsSaveTimeout;
function saveSettingsDebounced() {
  clearTimeout(settingsSaveTimeout);
  settingsSaveTimeout = setTimeout(saveSettings, 1000);
}

async function saveSettings() {
  const cfg = {};
  const form = $el('tab-settings');
  const inputs = form.querySelectorAll('input, select');
  inputs.forEach(inp => {
    if (inp.type === 'checkbox') cfg[inp.id] = inp.checked;
    else if (inp.type === 'number') cfg[inp.id] = parseFloat(inp.value) || 0;
    else cfg[inp.id] = inp.value;
  });

  const apiCfg = {
    apPass: cfg['setApPass'] || '***',
    wifiSsid: cfg['setSsid'] || '',
    wifiPass: cfg['setPass'] || '***',
    deviceName: cfg['setHostname'] || '',
    tzString: cfg['setTzPreset'] === 'custom' ? (cfg['setTzCustom'] || '') : cfg['setTzPreset'],
    ntpServer1: cfg['setNtp1'] || '',
    ntpServer2: cfg['setNtp2'] || '',
    ntpSyncIntervalMin: parseInt(cfg['setNtpInterval']) || 60,
    dhtEnabled: cfg['setDhtEnabled'] || false,
    dhtType: parseInt(cfg['setDhtType']) || 11,
    tempOffsetC: parseFloat(cfg['setTempOffset']) || 0,
    humOffset: parseFloat(cfg['setHumOffset']) || 0,
    thermostatEnabled: cfg['setThermostat'] || false,
    targetTempC: parseFloat($el('sliderTarget').value) || 22,
    hysteresisC: parseFloat(cfg['setHysteresis']) || 0.5,
    schedulesEnabled: cfg['setSchedules'] || false,
    minSwitchSec: parseInt(cfg['setMinSwitch']) || 30,
    ratedPowerWatts: parseInt(cfg['setRatedPower']) || 1000,
    maxSafeTempC: parseFloat(cfg['setMaxTemp']) || 32,
    safetyMarginPct: 15,
    voltProtectEnabled: cfg['setVoltProtect'] || false,
    voltMinV: parseFloat(cfg['setVoltMin']) || 185,
    voltMaxV: parseFloat(cfg['setVoltMax']) || 250,
    voltCalibFactor: parseFloat(cfg['setVoltActual']) || 118,
    relayActiveLow: cfg['setRelayActiveLow'] || false,
    powerRestoreMode: parseInt(cfg['setPowerRestore']) || 0,
    mqttEnabled: cfg['setMqttEnabled'] || false,
    mqttServer: cfg['setMqttHost'] || '',
    mqttPort: parseInt(cfg['setMqttPort']) || 1883,
    mqttPrefix: cfg['setMqttPrefix'] || '',
    tgEnabled: cfg['setTgEnabled'] || false,
    tgToken: cfg['setTgToken'] || '***',
    tgChatId: cfg['setTgChatId'] || '',
    tgUserId: cfg['setTgUserIds'] || '',
    oledEnabled: cfg['setOledEnabled'] || false,
    oledAddr: parseInt(cfg['setOledAddr']) || 0x3C,
    oledTimeoutSec: parseInt(cfg['setOledTimeout']) || 60,
    oledAutoRotate: cfg['setOledAutoRotate'] || false,
  };

  // Schedules from slot rows
  const slots = [];
  const slotRows = document.querySelectorAll('.slot-row');
  slotRows.forEach(row => {
    const start = row.querySelector('.slot-start').value;
    const end = row.querySelector('.slot-end').value;
    if (!start || !end) return;
    const [sh, sm] = start.split(':').map(Number);
    const [eh, em] = end.split(':').map(Number);
    slots.push({ startMin: sh * 60 + sm, endMin: eh * 60 + em });
  });
  apiCfg.schedules = slots;

  try {
    const res = await fetchJson(API.settings, 'POST', apiCfg);
    toast('Налаштування збережено' + (res.restartRequired ? ' (потрібне перезавантаження)' : ''));
    loadSettings();
    loadStatus();
  } catch (e) {
    toast('Пом збереження: ' + e.message);
  }
}

function updateDashboardRelays() {
  const container = $el('dashboardRelays');
  if (!container) return;
  container.innerHTML = '';
  for (const r of state.relays) {
    const card = document.createElement('div');
    card.className = 'relay-card';
    card.innerHTML = `
      <div class="relay-name">${escapeHtml(r.name)}</div>
      <div class="relay-state ${r.isOn ? 'on' : 'off'}">${r.isOn ? 'УВІМК' : 'ВИМК'}</div>
      <div class="relay-reason">${escapeHtml(r.reason || '—')}</div>
      <div class="relay-power">${(r.totalWh / 1000).toFixed(2)} кВт·год</div>
      <div class="relay-btns">
        <button class="btn btn-on" onclick="relayToggle(${r.id}, 'on')">УВІМК</button>
        <button class="btn btn-auto" onclick="relayToggle(${r.id}, 'auto')">АВТО</button>
        <button class="btn btn-off" onclick="relayToggle(${r.id}, 'off')">ВИМК</button>
      </div>
    `;
    container.appendChild(card);
  }
}

function updateDashboardInputs() {
  const container = $el('dashboardInputs');
  if (!container) return;
  container.innerHTML = '';
  for (const inp of state.inputs) {
    const card = document.createElement('div');
    card.className = 'input-card';
    const val = inp.mode === 2 || inp.mode === 3 ? inp.currentValue.toFixed(0) : (inp.latchedState ? '1' : '0');
    card.innerHTML = `
      <div class="input-name">${escapeHtml(inp.name)}</div>
      <div class="input-value">${val}</div>
    `;
    container.appendChild(card);
  }
}

function updateRulesTab() {
  const rc = $el('relaysContainer');
  if (rc) {
    rc.innerHTML = '';
    for (const r of state.relays) {
      const div = document.createElement('div');
      div.className = 'rule-card';
      div.innerHTML = `
        <div class="rule-name">#${r.id} ${escapeHtml(r.name)}</div>
        <div class="rule-desc">GPIO: ${r.gpioPin} | ${r.activeLow ? 'Active LOW' : 'Active HIGH'} | ${r.ratedPowerWatts}W</div>
        <div class="rule-desc">Модулі: ${r.useThermostat ? 'THM ' : ''}${r.useTimer ? 'TMR ' : ''}${r.useSchedule ? 'SCH ' : ''}${r.useVoltProtect ? 'VP' : ''}</div>
        <button class="btn btn-sm btn-danger" onclick="relayDelete(${r.id})">Видалити</button>
      `;
      rc.appendChild(div);
    }
  }
  const ic = $el('inputsContainer');
  if (ic) {
    ic.innerHTML = '';
    for (const inp of state.inputs) {
      const div = document.createElement('div');
      div.className = 'rule-card';
      const modes = ['Прямий', 'Latch', 'A0 raw', 'A0 scaled'];
      div.innerHTML = `
        <div class="rule-name">#${inp.id} ${escapeHtml(inp.name)}</div>
        <div class="rule-desc">GPIO: ${inp.gpioPin} | ${modes[inp.mode] || '?'} | Значення: ${inp.currentValue.toFixed(0)}</div>
        <button class="btn btn-sm" onclick="inputResetLatch(${inp.id})">Скинути защіпку</button>
        <button class="btn btn-sm btn-danger" onclick="inputDelete(${inp.id})">Видалити</button>
      `;
      ic.appendChild(div);
    }
  }
  const ruleC = $el('rulesContainer');
  if (ruleC) {
    ruleC.innerHTML = '';
    for (const rule of state.rules) {
      const div = document.createElement('div');
      div.className = 'rule-card';
      const srcTypes = ['Темп', 'Волог', 'Напр', 'Вхід', 'Реле', 'Світло', 'Час'];
      const ops = ['>', '>=', '<', '<=', '==', '!=', 'between', 'edge'];
      div.innerHTML = `
        <div class="rule-name">${escapeHtml(rule.name)}</div>
        <div class="rule-desc">ЯКЩО ${srcTypes[rule.src1Type] || '?'} ${ops[rule.op1] || '?'} ${rule.val1} -> Реле #${rule.targetRelayId}</div>
        <div class="rule-target">Пріоритет: ${rule.priority}</div>
        <button class="btn btn-sm btn-danger" onclick="ruleDelete(${rule.id})">Видалити</button>
      `;
      ruleC.appendChild(div);
    }
  }
}

function updateSettingsForm() {
  const s = state.settings;
  if (!s) return;

  const tzSel = $el('setTzPreset');
  const tzCustom = $el('setTzCustom');
  if (s.tzString) {
    tzSel.value = s.tzString;
    tzCustom.style.display = tzSel.value === 'custom' ? 'block' : 'none';
    tzCustom.value = s.tzString;
  }
  tzSel.onchange = () => {
    tzCustom.style.display = tzSel.value === 'custom' ? 'block' : 'none';
    if (tzSel.value !== 'custom') tzCustom.value = tzSel.value;
  };

  $el('setNtpInterval').value = s.ntpSyncIntervalMin || 60;
  $el('setThermostat').checked = s.thermostatEnabled || false;
  $el('setSchedules').checked = s.schedulesEnabled || false;
  $el('setMinSwitch').value = s.minSwitchSec || 30;
  $el('setMaxTemp').value = s.maxSafeTempC || 32;
  $el('setOledEnabled').checked = s.oledEnabled || false;
  $el('setOledTimeout').value = s.oledTimeoutSec || 60;
  $el('setOledAutoRotate').checked = s.oledAutoRotate || false;

  $el('ntpLastSync').textContent = 'Остання синхронізація: ' + (state.timeSynced ? 'вийшло' : '—');
}

// --- Tabs ---

document.querySelectorAll('.tabBtn').forEach(btn => {
  btn.addEventListener('click', () => {
    document.querySelectorAll('.tabBtn').forEach(b => b.classList.remove('active'));
    document.querySelectorAll('.tab').forEach(t => t.classList.remove('active'));
    btn.classList.add('active');
    $el('tab-' + btn.dataset.tab).classList.add('active');
    if (btn.dataset.tab === 'charts') updateCharts();
    if (btn.dataset.tab === 'dashboard') loadStatus();
  });
});

// --- Schedule slots ---

function slotAdd() {
  const container = $el('slotsContainer');
  const idx = container.querySelectorAll('.slot-row').length;
  const row = document.createElement('div');
  row.className = 'slot-row';
  row.innerHTML = `
    <div class="slot-number">${idx + 1}</div>
    <input type="time" class="slot-start" value="08:00">
    <input type="time" class="slot-end" value="09:00">
    <button class="btn btn-sm btn-danger" onclick="this.closest('.slot-row').remove()">Видалити</button>
  `;
  container.appendChild(row);
}

function scheduleSave() {
  saveSettings();
}

function updateTimerInputs() {
  const mode = $el('timerMode').value;
  $el('countdownInputs').classList.toggle('hidden', mode !== 'countdown');
  $el('cyclicInputs').classList.toggle('hidden', mode !== 'cyclic');
}

function chartsRefresh() {
  updateCharts();
  toast('Графіки оновлено');
}

// --- Escape helper ---

function escapeHtml(text) {
  if (!text) return '';
  const div = document.createElement('div');
  div.textContent = text;
  return div.innerHTML;
}

// --- Main loop ---

setInterval(() => {
  loadStatus();
}, 5000);

setInterval(() => {
  loadHistory();
}, 30000);

setInterval(() => {
  loadSettings();
}, 60000);

// Initial load
window.addEventListener('DOMContentLoaded', () => {
  loadStatus();
  loadHistory();
  loadSettings();
  loadAutomation();
  loadPins();
  setInterval(updateDashboard, 1000);
  setInterval(loadAutomation, 5000);

  // Add default slot if none
  const container = $el('slotsContainer');
  if (container && container.querySelectorAll('.slot-row').length === 0) {
    slotAdd();
  }
});
