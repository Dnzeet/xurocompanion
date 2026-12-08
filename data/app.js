const DS4_BTNS = ["NONE","CROSS","CIRCLE","SQUARE","TRIANGLE","L1","R1","L2","R2","SHARE","OPTIONS","L3","R3","PS","TOUCHPAD","DPAD_UP","DPAD_DOWN","DPAD_LEFT","DPAD_RIGHT"];
let cfg = null;
let ws = null;
const gyroHist = { x: [], y: [], z: [] };

document.querySelectorAll('.tab').forEach(b => {
  b.onclick = () => {
    document.querySelectorAll('.tab, .panel').forEach(el => el.classList.remove('active'));
    b.classList.add('active');
    document.getElementById('tab-' + b.dataset.tab).classList.add('active');
  };
});

function populateBtnSelect(id) {
  const s = document.getElementById(id);
  s.innerHTML = DS4_BTNS.map(b => `<option value="${b}">${b}</option>`).join('');
}
populateBtnSelect('g-act');
populateBtnSelect('g-rec');

function activeProfile() {
  return cfg.profiles.find(p => p.id === cfg.device.activeProfile) || cfg.profiles[0];
}

async function loadConfig() {
  const res = await fetch('/api/config');
  cfg = await res.json();
  renderForm();
}

function rgbToHex(r, g, b) {
  return '#' + [r, g, b].map(v => v.toString(16).padStart(2, '0')).join('');
}
function hexToRgb(hex) {
  const n = parseInt(hex.slice(1), 16);
  return { r: (n >> 16) & 255, g: (n >> 8) & 255, b: n & 255 };
}

function renderForm() {
  const p = activeProfile();
  const g = p.gyro;
  document.getElementById('g-mode').value = g.mode;
  document.getElementById('g-ax').value = g.axisX;
  document.getElementById('g-ay').value = g.axisY;
  document.getElementById('g-sx').value = g.sensitivity.x;
  document.getElementById('g-sy').value = g.sensitivity.y;
  document.getElementById('g-sz').value = g.sensitivity.z;
  document.getElementById('g-ix').checked = g.invert.x;
  document.getElementById('g-iy').checked = g.invert.y;
  document.getElementById('g-iz').checked = g.invert.z;
  document.getElementById('g-dz').value = g.deadzone;
  document.getElementById('g-sm').value = g.smoothing;
  document.getElementById('g-cv').value = g.curve;
  document.getElementById('g-act').value = g.activationButton;
  document.getElementById('g-rec').value = g.recenterButton;

  document.getElementById('st-ldz').value = p.sticks.leftDeadzone;
  document.getElementById('st-rdz').value = p.sticks.rightDeadzone;
  document.getElementById('tp-mode').value = p.touchpad.mode;
  document.getElementById('tp-btn').value = p.touchpad.clickButton;

  const d = cfg.device;
  document.getElementById('d-color').value = rgbToHex(d.lightbar.r, d.lightbar.g, d.lightbar.b);
  document.getElementById('d-lb').value = d.lightbar.brightness;
  document.getElementById('d-db').value = d.display.brightness;
  document.getElementById('d-theme').value = d.display.theme;
  document.getElementById('w-mode').value = d.wifi.mode;
  document.getElementById('w-ap-ssid').value = d.wifi.apSsid;
  document.getElementById('w-ap-pass').value = d.wifi.apPass;
  document.getElementById('w-sta-ssid').value = d.wifi.staSsid;
  document.getElementById('w-sta-pass').value = d.wifi.staPass;

  renderRemaps(p.remaps || []);
  renderProfiles();
}

function renderRemaps(remaps) {
  const list = document.getElementById('remap-list');
  list.innerHTML = '';
  remaps.forEach((r, idx) => {
    const row = document.createElement('div');
    row.className = 'row';
    row.innerHTML = `
      <select class="rm-src">${DS4_BTNS.map(b => `<option value="${b}" ${b===r.src?'selected':''}>${b}</option>`).join('')}</select>
      <input type="number" class="rm-dst" min="0" max="16" value="${r.dst}" style="width:60px" />
      <select class="rm-mode">
        ${['normal','disabled','toggle','turbo'].map(m => `<option value="${m}" ${m===r.mode?'selected':''}>${m}</option>`).join('')}
      </select>
      <button class="btn danger" onclick="this.parentElement.remove()">X</button>
    `;
    list.appendChild(row);
  });
}

function addRemapRow() {
  const p = activeProfile();
  p.remaps = p.remaps || [];
  p.remaps.push({ src: 'CROSS', dst: 1, mode: 'normal', turboHz: 12 });
  renderRemaps(p.remaps);
}

function renderProfiles() {
  const el = document.getElementById('profile-list');
  el.innerHTML = '';
  cfg.profiles.forEach(p => {
    const active = p.id === cfg.device.activeProfile;
    const div = document.createElement('div');
    div.className = 'prof-item';
    div.innerHTML = `
      <span><b>${p.name}</b> ${active ? '(Active)' : ''}</span>
      <div class="row" style="margin:0">
        <button class="btn" onclick="selectProfile(${p.id})">Use</button>
        <button class="btn" onclick="dupProfile(${p.id})">Dup</button>
        <button class="btn danger" onclick="delProfile(${p.id})">Del</button>
      </div>
    `;
    el.appendChild(div);
  });
}

async function saveConfig() {
  const p = activeProfile();
  p.gyro.mode = document.getElementById('g-mode').value;
  p.gyro.axisX = +document.getElementById('g-ax').value;
  p.gyro.axisY = +document.getElementById('g-ay').value;
  p.gyro.sensitivity.x = +document.getElementById('g-sx').value;
  p.gyro.sensitivity.y = +document.getElementById('g-sy').value;
  p.gyro.sensitivity.z = +document.getElementById('g-sz').value;
  p.gyro.invert.x = document.getElementById('g-ix').checked;
  p.gyro.invert.y = document.getElementById('g-iy').checked;
  p.gyro.invert.z = document.getElementById('g-iz').checked;
  p.gyro.deadzone = +document.getElementById('g-dz').value;
  p.gyro.smoothing = +document.getElementById('g-sm').value;
  p.gyro.curve = +document.getElementById('g-cv').value;
  p.gyro.activationButton = document.getElementById('g-act').value;
  p.gyro.recenterButton = document.getElementById('g-rec').value;

  p.sticks.leftDeadzone = +document.getElementById('st-ldz').value;
  p.sticks.rightDeadzone = +document.getElementById('st-rdz').value;
  p.touchpad.mode = document.getElementById('tp-mode').value;
  p.touchpad.clickButton = +document.getElementById('tp-btn').value;

  p.remaps = Array.from(document.querySelectorAll('#remap-list .row')).map(row => ({
    src: row.querySelector('.rm-src').value,
    dst: +row.querySelector('.rm-dst').value,
    mode: row.querySelector('.rm-mode').value,
    turboHz: 12
  }));

  const rgb = hexToRgb(document.getElementById('d-color').value);
  cfg.device.lightbar = { ...rgb, brightness: +document.getElementById('d-lb').value };
  cfg.device.display = { brightness: +document.getElementById('d-db').value, theme: document.getElementById('d-theme').value };
  cfg.device.wifi = {
    mode: document.getElementById('w-mode').value,
    apSsid: document.getElementById('w-ap-ssid').value,
    apPass: document.getElementById('w-ap-pass').value,
    staSsid: document.getElementById('w-sta-ssid').value,
    staPass: document.getElementById('w-sta-pass').value
  };

  await fetch('/api/config', { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(cfg) });
}

async function selectProfile(id) { await fetch('/api/profile/select?id=' + id, { method: 'POST' }); await loadConfig(); }
async function dupProfile(id) { await fetch('/api/profile/duplicate?id=' + id, { method: 'POST' }); await loadConfig(); }
async function delProfile(id) { await fetch('/api/profile/delete?id=' + id, { method: 'POST' }); await loadConfig(); }
async function createProfile() {
  const name = document.getElementById('new-prof-name').value || 'Profile';
  await fetch('/api/profile/create?name=' + encodeURIComponent(name), { method: 'POST' });
  await loadConfig();
}
async function calibrateGyro() { await fetch('/api/calibrate', { method: 'POST' }); }
async function recenterGyro() { await fetch('/api/recenter', { method: 'POST' }); }
async function factoryReset() {
  if (confirm('Factory reset all profiles and settings?')) {
    await fetch('/api/factory-reset', { method: 'POST' });
    await loadConfig();
  }
}
function exportJson() { document.getElementById('json-box').value = JSON.stringify(cfg, null, 2); }
async function importJson() {
  cfg = JSON.parse(document.getElementById('json-box').value);
  await fetch('/api/config', { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(cfg) });
  await loadConfig();
}

function drawStick(canvasId, x, y) {
  const c = document.getElementById(canvasId);
  const ctx = c.getContext('2d');
  const w = c.width, h = c.height, cx = w / 2, cy = h / 2, r = w * 0.42;
  ctx.clearRect(0, 0, w, h);
  ctx.strokeStyle = '#334155';
  ctx.beginPath(); ctx.arc(cx, cy, r, 0, Math.PI * 2); ctx.stroke();
  const px = cx + (x / 32767) * r;
  const py = cy + (y / 32767) * r;
  ctx.fillStyle = '#3b82f6';
  ctx.beginPath(); ctx.arc(px, py, 6, 0, Math.PI * 2); ctx.fill();
}

function drawGyro(gx, gy, gz) {
  const c = document.getElementById('gyroCanvas');
  const ctx = c.getContext('2d');
  gyroHist.x.push(gx); gyroHist.y.push(gy); gyroHist.z.push(gz);
  if (gyroHist.x.length > 80) { gyroHist.x.shift(); gyroHist.y.shift(); gyroHist.z.shift(); }
  ctx.clearRect(0, 0, c.width, c.height);
  const colors = { x: '#ef4444', y: '#22c55e', z: '#3b82f6' };
  for (const k of ['x', 'y', 'z']) {
    ctx.strokeStyle = colors[k];
    ctx.beginPath();
    gyroHist[k].forEach((v, i) => {
      const px = (i / 80) * c.width;
      const py = c.height / 2 - (Math.max(-250, Math.min(250, v)) / 250) * (c.height * 0.45);
      i === 0 ? ctx.moveTo(px, py) : ctx.lineTo(px, py);
    });
    ctx.stroke();
  }
}

function connectWs() {
  ws = new WebSocket(`ws://${location.host}/ws`);
  ws.onmessage = ev => {
    const t = JSON.parse(ev.data);
    const ds4El = document.getElementById('st-ds4');
    ds4El.textContent = 'DS4: ' + (t.ds4 ? 'OK' : 'OFF');
    ds4El.className = 'badge' + (t.ds4 ? ' ok' : '');
    const bleEl = document.getElementById('st-ble');
    bleEl.textContent = 'BLE: ' + (t.ble ? 'OK' : 'ADV');
    bleEl.className = 'badge' + (t.ble ? ' ok' : '');
    document.getElementById('st-hz').textContent = t.hz;
    document.getElementById('st-heap').textContent = Math.round(t.heap / 1024);
    document.getElementById('st-bat').textContent = t.batMv > 2800 ? `${t.batPct}% (${t.batMv}mV)` : 'USB';
    document.getElementById('cal-status').textContent = t.cal ? `Calibrating ${Math.round(t.calProg * 100)}%...` : 'Idle';

    document.getElementById('bar-l2').value = t.l2;
    document.getElementById('bar-r2').value = t.r2;
    drawStick('stickL', t.lx, t.ly);
    drawStick('stickR', t.rx, t.ry);
    drawGyro(t.gyro[0], t.gyro[1], t.gyro[2]);

    const pills = document.getElementById('btn-pills');
    let html = '';
    for (let i = 0; i < 16; i++) {
      const on = (t.btn & (1 << i)) !== 0;
      html += `<span class="pill ${on ? 'on' : ''}">B${i + 1}</span>`;
    }
    pills.innerHTML = html;
  };
  ws.onclose = () => setTimeout(connectWs, 1500);
}

loadConfig();
connectWs();
