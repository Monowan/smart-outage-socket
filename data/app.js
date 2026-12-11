// Smart Outage Socket — Web App (pure JS, no CDN)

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
  outageRefresh: '/api/outage/refresh',
  outageManual: '/api/outage/manual',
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
  temp: 0, humidity: 0, voltage: 0, dhtValid: false,
  relayOn: false, relayReason: '', targetTemp: 22,
  outageBoostActive: false, outageConflictDetected: false,
  wifiConnected: false, apModeActive: false, timeSynced: false,
  calibPhase: 0, totalWh: 0, freeHeap: 0,
  manualOverrideActive: false, manualOverrideOn: false,
  thermostatEnabled: false, schedulesEnabled: false, outageEnabled: false,
  history: { t: [], temp: [], hum: [], volt: [], duty: [] },
  calibPoints: [],
  outageToday: [], outageTomorrow: [],
  settings: {},
  timerRunning: false, timerEndMs: 0,
  lastUpdate: 0,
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
    state.relayOn = d.relayOn ?? false;
    state.relayReason = d.relayReason ?? '';
    state.targetTemp = d.effectiveTargetTempC ?? 0;
    state.outageBoostActive = d.outageBoostActive ?? false;
    state.outageConflictDetected = d.outageConflictDetected ?? false;
    state.wifiConnected = d.wifiConnected ?? false;
    state.apModeActive = d.apModeActive ?? false;
    state.timeSynced = d.timeSynced ?? false;
    state.calibPhase = d.calibPhase ?? 0;
    state.totalWh = d.totalWh ?? 0;
    state.freeHeap = d.freeHeap ?? 0;
    state.manualOverrideActive = d.manualOverrideActive ?? false;
    state.manualOverrideOn = d.manualOverrideOn ?? false;
    state.thermostatEnabled = d.thermostatEnabled ?? false;
    state.schedulesEnabled = d.schedulesEnabled ?? false;
    state.outageEnabled = d.outageEnabled ?? false;

    updateDashboard();
    updateCharts();
  } catch (e) {
    console.error('status error', e);
  }
}

async function loadHistory() {
  try {
    const d = await fetchJson(API.history);
    if (d.history) state.history = d.history;
    if (d.calibPoints) state.calibPoints = d.calibPoints;
    if (d.outageToday) state.outageToday = d.outageToday;
    if (d.outageTomorrow) state.outageTomorrow = d.outageTomorrow;
    updateOutageTimeline();
    updateCharts();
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
  if (state.voltage < 185 || state.voltage > 250) {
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

  // Target temp slider
  const slider = $el('sliderTarget');
  slider.value = state.targetTemp;
  $el('sliderVal').textContent = state.targetTemp + ' °C';

  // Calib status
  const calibStatus = $el('calibStatus');
  const phases = ['IDLE', 'HEATING', 'COOLING', 'ERROR', 'DONE'];
  calibStatus.textContent = 'Калібрування: ' + (phases[state.calibPhase] || '?');
}

function updateOutageTimeline() {
  const container = $el('outageTimeline');
  if (!container) return;
  container.innerHTML = '';

  const now = new Date();
  const nowMin = now.getHours() * 60 + now.getMinutes();

  // Use outageToday (48 cells, 30 min each)
  const cells = state.outageToday || new Array(48).fill(0);
  for (let i = 0; i < 48; i++) {
    const cell = document.createElement('div');
    cell.className = 'cell';
    const cellMin = i * 30;
    if (cellMin === nowMin) cell.classList.add('now');

    const v = cells[i];
    if (v === 0) cell.classList.add('on');      // PWR_ON — green
    else if (v === 1) cell.classList.add('off'); // PWR_OFF — red
    else if (v === 2) cell.classList.add('possible'); // PWR_POSSIBLE — yellow
    else cell.style.background = '#171e2b';      // PWR_UNKNOWN

    container.appendChild(cell);
  }

  // Hint
  const hint = $el('outageHint');
  if (state.outageConflictDetected) {
    hint.textContent = '⚠ Виявлено конфлікт з графіком відключень';
    hint.style.color = '#fbbf24';
  } else if (state.outageBoostActive) {
    hint.textContent = '↑ Режим перегріву активний';
    hint.style.color = '#4ade80';
  } else {
    hint.textContent = 'Відключень не очікується';
    hint.style.color = '#4ade80';
  }
}

// --- Canvas Charts (pure JS) ---

function drawChart(canvasId, labels, datasets, options = {}) {
  const canvas = $el(canvasId);
  if (!canvas) return;
  const ctx = canvas.getContext('2d');
  const dpr = window.devicePixelRatio || 1;
  let rect = canvas.getBoundingClientRect();
  // Якщо canvas прихований (display:none), використовуємо фіксовані розміри
  if (rect.width === 0 || rect.height === 0) {
    rect = { width: 800, height: 160 };
  }
  canvas.width = rect.width * dpr;
  canvas.height = rect.height * dpr;
  ctx.scale(dpr, dpr);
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

      // Normalize value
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
    ], { yLabels: [vMax, ((vMax+vMin)/2).toFixed(0), vMin] });
  }
  // Add min/max dashed lines - drawn as part of dataset with min/max
  const vc = $el('chartVolt');
  if (vc) {
    const ctx = vc.getContext('2d');
    const dpr = window.devicePixelRatio || 1;
    const rect = vc.getBoundingClientRect();
    ctx.scale(dpr, dpr);
    const w = rect.width, h = rect.height;
    const pad = { left: 35, right: 10, top: 10, bottom: 25 };
    const plotH = h - pad.top - pad.bottom;
    // Min line
    ctx.strokeStyle = '#ef4444';
    ctx.setLineDash([4, 4]);
    const yMin = pad.top + plotH * (vMax - 185) / (vMax - vMin);
    ctx.beginPath(); ctx.moveTo(pad.left, yMin); ctx.lineTo(w - pad.right, yMin); ctx.stroke();
    // Max line
    const yMax = pad.top + plotH * (vMax - 250) / (vMax - vMin);
    ctx.beginPath(); ctx.moveTo(pad.left, yMax); ctx.lineTo(w - pad.right, yMax); ctx.stroke();
    ctx.setLineDash([]);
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

  // Chart 5: Outage timeline (as bars)
  if (state.outageToday && state.outageToday.length > 0) {
    const outLabels = [];
    for (let i = 0; i < 48; i++) outLabels.push(i.toString());
    drawChart('chartOutage', outLabels, [
      { color: '#22c55e', min: 0, max: 1, getValue: (i) => (state.outageToday[i] === 0 ? 1 : 0) },
      { color: '#ef4444', min: 0, max: 1, getValue: (i) => (state.outageToday[i] === 1 ? 1 : 0) }
    ], { yLabels: ['1', '0'] });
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
    if (mode === 'Зворотний відлік') {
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

async function outageRefresh() {
  try {
    await fetchJson(API.outageRefresh, 'POST');
    toast('Оновлення відключень');
    loadHistory();
  } catch (e) {
    toast('Помилка: ' + e.message);
  }
}

async function outageManualEdit() {
  // Simple manual slot editor via prompt
  const today = prompt('Введіть 48 значень сьогодні (0=світло,1=відкл,2=можливе), розділені комами:');
  if (!today) return;
  try {
    await fetchJson(API.outageManual, 'POST', { today: today.split(',').map(Number) });
    toast('Слоти встановлено');
    loadHistory();
  } catch (e) {
    toast('Помилка: ' + e.message);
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
  const btn = document.querySelector('.actions .btn-outline');
  // Find the restore button - it's the second btn-outline in actions
  const restoreBtn = Array.from(document.querySelectorAll('.actions button')).find(b => b.textContent.includes('Відновити'));
  if (restoreBtn) {
    restoreBtn.onclick = (e) => { e.preventDefault(); $el('settingsRestoreFile').click(); };
  }

  // Settings form change -> save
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
  // Collect all inputs
  const inputs = form.querySelectorAll('input, select');
  inputs.forEach(inp => {
    if (inp.type === 'checkbox') cfg[inp.id] = inp.checked;
    else if (inp.type === 'number') cfg[inp.id] = parseFloat(inp.value) || 0;
    else cfg[inp.id] = inp.value;
  });
  // Map IDs to API field names
  const apiCfg = {
    apPass: cfg['setPass'] || '***',
    deviceName: cfg['setHostname'] || '',
    tzString: cfg['setTzPreset'] === 'custom' ? (cfg['setTzCustom'] || '') : cfg['setTzPreset'],
    ntpSyncIntervalMin: parseInt(cfg['setNtpInterval']) || 60,
    thermostatEnabled: cfg['setThermostat'] || false,
    schedulesEnabled: cfg['setSchedules'] || false,
    outageEnabled: cfg['setOutage'] || false,
    targetTempC: parseFloat($el('sliderTarget').value) || 22,
    minSwitchSec: parseInt(cfg['setMinSwitch']) || 30,
    maxSafeTempC: parseFloat(cfg['setMaxTemp']) || 32,
    voltCalibFactor: parseFloat(cfg['setVoltActual']) || 118,
    outageProvider: 1,
    outageScenario: parseInt($el('outageScenario').value) || 0,
    boostDeltaC: parseFloat($el('outageBoostDelta').value) || 2
  };

  try {
    await fetchJson(API.settings, 'POST', apiCfg);
    toast('Налаштування збережено');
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
      <div class="relay-name">${r.name}</div>
      <div class="relay-state ${r.isOn ? 'on' : 'off'}">${r.isOn ? 'УВІМК' : 'ВИМК'}</div>
      <div class="relay-reason">${r.reason || '—'}</div>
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
      <div class="input-name">${inp.name}</div>
      <div class="input-value">${val}</div>
    `;
    container.appendChild(card);
  }
}

function updateRulesTab() {
  // Relays
  const rc = $el('relaysContainer');
  if (rc) {
    rc.innerHTML = '';
    for (const r of state.relays) {
      const div = document.createElement('div');
      div.className = 'rule-card';
      div.innerHTML = `
        <div class="rule-name">#${r.id} ${r.name}</div>
        <div class="rule-desc">GPIO: ${r.gpioPin} | ${r.activeLow ? 'Active LOW' : 'Active HIGH'} | ${r.ratedPowerWatts}W</div>
        <div class="rule-desc">Модулі: ${r.useThermostat ? 'THM ' : ''}${r.useTimer ? 'TMR ' : ''}${r.useSchedule ? 'SCH ' : ''}${r.useVoltProtect ? 'VP' : ''}</div>
        <button class="btn btn-sm btn-danger" onclick="relayDelete(${r.id})">Видалити</button>
      `;
      rc.appendChild(div);
    }
  }
  // Inputs
  const ic = $el('inputsContainer');
  if (ic) {
    ic.innerHTML = '';
    for (const inp of state.inputs) {
      const div = document.createElement('div');
      div.className = 'rule-card';
      const modes = ['Прямий', 'Latch', 'A0 raw', 'A0 scaled'];
      div.innerHTML = `
        <div class="rule-name">#${inp.id} ${inp.name}</div>
        <div class="rule-desc">GPIO: ${inp.gpioPin} | ${modes[inp.mode] || '?'} | Значення: ${inp.currentValue.toFixed(0)}</div>
        <button class="btn btn-sm" onclick="inputResetLatch(${inp.id})">Скинути защіпку</button>
        <button class="btn btn-sm btn-danger" onclick="inputDelete(${inp.id})">Видалити</button>
      `;
      ic.appendChild(div);
    }
  }
  // Rules
  const ruleC = $el('rulesContainer');
  if (ruleC) {
    ruleC.innerHTML = '';
    for (const rule of state.rules) {
      const div = document.createElement('div');
      div.className = 'rule-card';
      const srcTypes = ['Темп', 'Волог', 'Напр', 'Вхід', 'Реле', 'Світло', 'Час'];
      const ops = ['>', '>=', '<', '<=', '==', '!=', 'between', 'edge'];
      div.innerHTML = `
        <div class="rule-name">${rule.name}</div>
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

  // TZ preset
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
  $el('setOutage').checked = s.outageEnabled || false;
  $el('setMinSwitch').value = s.minSwitchSec || 30;
  $el('setMaxTemp').value = s.maxSafeTempC || 32;
  $el('setOledEnabled').checked = s.oledEnabled || false;
  $el('setOledTimeout').value = s.oledTimeoutSec || 60;
  $el('setOledAutoRotate').checked = s.oledAutoRotate || false;

  // Outage
  $el('outageEnabled').checked = s.outageEnabled || false;
  $el('outageProvider').value = s.outageProvider || 1;
  $el('outageRegion').value = s.outageRegion || '';
  $el('outageDso').value = s.outageDso || '';
  $el('outageQueue').value = s.outageQueue || '';
  $el('outageScenario').value = s.outageScenario || 0;
  $el('outageBoostDelta').value = s.boostDeltaC || 2;

  // NTP last sync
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
  setInterval(updateDashboard, 1000); // update clock every second
  setInterval(loadAutomation, 5000); // refresh automation every 5s
});
