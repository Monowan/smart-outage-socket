#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Рендери Web UI SmartSocket через Chrome DevTools Protocol (CDP).
Реальний рендер з мок-даними, очікування завантаження.
"""
import json
import os
import subprocess
import sys
import threading
import time
import urllib.request
from http.server import HTTPServer, SimpleHTTPRequestHandler

BASE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA_DIR = os.path.join(BASE, 'data')
OUT_DIR = os.path.join(BASE, 'docs', 'assets')
os.makedirs(OUT_DIR, exist_ok=True)

PORT = 8765
CDP_PORT = 9333
CHROME = '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome'

# Мок-дані (як раніше)
MOCK_STATUS = {
    "tempC": 22.4, "humidity": 48, "dhtValid": True,
    "voltageV": 229.1, "voltageAlert": False,
    "relayOn": True, "relayReason": "THM_HEAT",
    "effectiveTargetTempC": 22.0, "outageBoostActive": False,
    "outageConflictDetected": False, "advisorNote": "THM_HEAT",
    "calibPhase": 0, "calibElapsedMin": 0,
    "wifiConnected": True, "apModeActive": False,
    "ipStr": "192.168.1.45", "rssi": -58,
    "timeSynced": True, "currentEpoch": 1733900000,
    "lastNtpSyncEpoch": 1733899000, "tzString": "EET-2EEST",
    "totalWh": 2840.5, "freeHeap": 29696, "minFreeHeap": 28000,
    "manualOverrideActive": False, "manualOverrideOn": False,
    "thermostatEnabled": True, "schedulesEnabled": True, "outageEnabled": True,
    "outageCurrentState": 0
}

MOCK_HISTORY = {
    "history": {
        "t": list(range(1733900000 - 86400, 1733900000, 600)),
        "temp": [19.5 + 4.1 * (i / 144) for i in range(144)],
        "hum": [44 + 23 * (i / 144) for i in range(144)],
        "volt": [218 + 15 * (i / 144) for i in range(144)],
        "duty": [30 + 40 * (i % 3) for i in range(144)]
    },
    "calibPoints": [[i * 2, 19.0 + i * 0.15] for i in range(25)],
    "outageToday": [0]*12 + [1]*4 + [0]*8 + [2]*4 + [0]*20,
    "outageTomorrow": [0]*48
}

MOCK_AUTOMATION = {
    "relays": [
        {"id": 0, "name": "Обігрівач", "gpioPin": 14, "activeLow": False,
         "enabled": True, "isOn": True, "reason": "THM_HEAT",
         "totalWh": 1840.2, "onSecondsToday": 14400,
         "useThermostat": True, "useTimer": True, "useSchedule": True,
         "useOptimalStart": True, "useOutageAdvisor": True, "useVoltProtect": True},
        {"id": 1, "name": "Витяжка", "gpioPin": 13, "activeLow": False,
         "enabled": True, "isOn": False, "reason": "IDLE",
         "totalWh": 120.5, "onSecondsToday": 1800,
         "useThermostat": False, "useTimer": True, "useSchedule": True,
         "useOptimalStart": False, "useOutageAdvisor": False, "useVoltProtect": True},
        {"id": 2, "name": "Світло", "gpioPin": 16, "activeLow": False,
         "enabled": True, "isOn": True, "reason": "LATCH",
         "totalWh": 45.3, "onSecondsToday": 7200,
         "useThermostat": False, "useTimer": False, "useSchedule": True,
         "useOptimalStart": False, "useOutageAdvisor": False, "useVoltProtect": True}
    ],
    "inputs": [
        {"id": 0, "name": "Кнопка D3", "gpioPin": 0, "enabled": True,
         "mode": 1, "currentValue": 1.0, "latchedState": True},
        {"id": 1, "name": "Фоторезистор", "gpioPin": 17, "enabled": True,
         "mode": 2, "currentValue": 412.0, "latchedState": False}
    ],
    "rules": [
        {"id": 0, "name": "Витяжка по вологості", "enabled": True,
         "targetRelayId": 1, "priority": 50, "src1Type": 1, "op1": 0,
         "val1": 65.0, "actionOnMatch": 1},
        {"id": 1, "name": "Світло від кнопки", "enabled": True,
         "targetRelayId": 2, "priority": 60, "src1Type": 3, "op1": 7,
         "val1": 0.0, "actionOnMatch": 1},
        {"id": 2, "name": "Фоторезистор темно", "enabled": True,
         "targetRelayId": 2, "priority": 40, "src1Type": 3, "op1": 2,
         "val1": 300.0, "actionOnMatch": 1}
    ]
}

MOCK_PINS = {
    "pins": [
        {"gpio": 0, "name": "D3", "note": "Boot pin! FLASH button", "busy": True},
        {"gpio": 2, "name": "D4", "note": "Boot pin! Built-in LED", "busy": True},
        {"gpio": 4, "name": "D2", "note": "I2C SDA", "busy": True},
        {"gpio": 5, "name": "D1", "note": "I2C SCL", "busy": True},
        {"gpio": 12, "name": "D6", "note": "DHT11", "busy": True},
        {"gpio": 13, "name": "D7", "note": "System button", "busy": True},
        {"gpio": 14, "name": "D5", "note": "Relay default", "busy": False},
        {"gpio": 15, "name": "D8", "note": "Boot pin! LED", "busy": True},
        {"gpio": 16, "name": "D0", "note": "No pullup! Wake", "busy": False},
        {"gpio": 17, "name": "A0", "note": "Analog input", "busy": False}
    ]
}

MOCK_SETTINGS = {
    "apPass": "***", "deviceName": "smart-socket",
    "tzString": "EET-2EEST,M3.5.0/3,M10.5.0/4",
    "ntpServer1": "pool.ntp.org", "ntpServer2": "time.google.com",
    "ntpSyncIntervalMin": 60, "relayActiveLow": False,
    "powerRestoreMode": 0, "minSwitchSec": 30, "ratedPowerWatts": 1000,
    "maxSafeTempC": 32.0, "dhtType": 11, "voltCalibFactor": 118.0,
    "voltMinV": 185.0, "voltMaxV": 250.0, "voltProtectEnabled": True,
    "targetTempC": 22.0, "hysteresisC": 0.5, "safetyMarginPct": 15,
    "boostDeltaC": 2.0, "outageProvider": 1, "outageRegion": "25",
    "outageDso": "902", "outageQueue": "3.1", "outageCustomUrl": "",
    "outageScenario": 0, "thermostatEnabled": True, "schedulesEnabled": True,
    "mqttPort": 1883, "mqttPrefix": "smart_socket",
    "oledEnabled": True, "oledAddr": 60, "oledTimeoutSec": 60,
    "oledAutoRotate": True,
    "schedules": [{"startMin": 360, "endMin": 1320}] * 8
}


class MockHandler(SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=DATA_DIR, **kwargs)

    def do_GET(self):
        if self.path == '/api/status':
            self.send_json(MOCK_STATUS)
        elif self.path == '/api/history':
            self.send_json(MOCK_HISTORY)
        elif self.path == '/api/automation':
            self.send_json(MOCK_AUTOMATION)
        elif self.path == '/api/pins':
            self.send_json(MOCK_PINS)
        elif self.path == '/api/settings':
            self.send_json(MOCK_SETTINGS)
        else:
            super().do_GET()

    def do_POST(self):
        self.send_json({"ok": True})

    def send_json(self, data):
        self.send_response(200)
        self.send_header('Content-Type', 'application/json')
        self.end_headers()
        self.wfile.write(json.dumps(data).encode())

    def log_message(self, format, *args):
        pass


def start_server():
    server = HTTPServer(('127.0.0.1', PORT), MockHandler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    return server


def start_chrome(width=1280, height=860):
    """Запустити Chrome з CDP."""
    import tempfile
    profile = tempfile.mkdtemp(prefix='chrome_cdp_')
    cmd = [
        CHROME,
        '--headless',
        '--disable-gpu',
        '--no-sandbox',
        f'--remote-debugging-port={CDP_PORT}',
        '--remote-allow-origins=*',
        f'--user-data-dir={profile}',
        f'--window-size={width},{height}',
        'about:blank'
    ]
    proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(2)
    return proc


def cdp_send(ws_url, method, params=None):
    """Відправити CDP команду через websocket."""
    import websocket
    ws = websocket.create_connection(ws_url, timeout=10)
    msg = {"id": 1, "method": method, "params": params or {}}
    ws.send(json.dumps(msg))
    resp = ws.recv()
    ws.close()
    return json.loads(resp)


def get_page_ws():
    """Отримати websocket URL для page target."""
    resp = urllib.request.urlopen(f'http://127.0.0.1:{CDP_PORT}/json')
    targets = json.loads(resp.read())
    print('Available targets:', [(t.get('type'), t.get('url')) for t in targets])
    for t in targets:
        if t.get('type') == 'page':
            return t['webSocketDebuggerUrl']
    return None


def screenshot_cdp(url, out_path, width, height, tab_name=None):
    """Скріншот через CDP з перемиканням вкладки."""
    ws_url = get_page_ws()
    if not ws_url:
        print('No page target found', file=sys.stderr)
        return False

    import websocket
    ws = websocket.create_connection(ws_url, timeout=30)

    # Navigate
    ws.send(json.dumps({"id": 1, "method": "Page.navigate", "params": {"url": url}}))
    ws.recv()

    # Wait for load
    time.sleep(3)

    # Click tab if needed
    if tab_name:
        # Пряме перемикання вкладки через JS
        js = f'''
        (function() {{
            document.querySelectorAll('.tabBtn').forEach(b => b.classList.remove('active'));
            document.querySelectorAll('.tab').forEach(t => t.classList.remove('active'));
            const btn = document.querySelector('[data-tab="{tab_name}"]');
            if (btn) {{
                btn.classList.add('active');
                const tab = document.getElementById('tab-' + btn.dataset.tab);
                if (tab) {{
                    tab.classList.add('active');
                    // Даємо час на відображення вкладки перед малюванням
                    setTimeout(() => {{
                        if (btn.dataset.tab === 'charts') {{
                            if (typeof updateCharts === 'function') {{
                                updateCharts();
                                console.log('Charts updated, history length:', (state.history?.t?.length || 0));
                            }}
                        }}
                    }}, 100);
                }}
            }}
        }})();
        '''
        ws.send(json.dumps({"id": 2, "method": "Runtime.evaluate", "params": {"expression": js}}))
        ws.recv()
        time.sleep(2)

    # Wait for charts to draw
    time.sleep(5)

    # Set viewport (може скинути стан вкладки, тому робимо ПЕРЕД перемиканням)
    # ws.send(json.dumps({"id": 3, "method": "Emulation.setDeviceMetricsOverride",
    #                     "params": {"width": width, "height": height, "deviceScaleFactor": 1, "mobile": False}}))
    # ws.recv()

    # Get console logs + перевірка canvas + DOM + поточний URL
    ws.send(json.dumps({"id": 4, "method": "Runtime.evaluate", "params": {"expression": "JSON.stringify({historyLen: state.history?.t?.length, relaysLen: state.relays?.length, inputsLen: state.inputs?.length, chartsActive: document.getElementById('tab-charts')?.classList?.contains('active'), dashboardActive: document.getElementById('tab-dashboard')?.classList?.contains('active'), canvasVisible: document.getElementById('chartTempHum')?.getBoundingClientRect()?.width, canvasDrawn: document.getElementById('chartTempHum')?.width, chartsDisplay: getComputedStyle(document.getElementById('tab-charts'))?.display, dashboardDisplay: getComputedStyle(document.getElementById('tab-dashboard'))?.display, currentUrl: window.location.href, activeElement: document.activeElement?.tagName})"}}))
    log_resp = ws.recv()
    print('Debug:', log_resp[:600])

    # Screenshot (примусово оновлюємо кадр)
    # Спочатку робимо невеликий скрол, щоб примусити оновлення
    ws.send(json.dumps({"id": 5, "method": "Runtime.evaluate", "params": {"expression": "window.scrollTo(0, 1); window.scrollTo(0, 0);"}}))
    ws.recv()
    time.sleep(0.3)
    # Перевіряємо, що вкладка charts дійсно відображається
    ws.send(json.dumps({"id": 6, "method": "Runtime.evaluate", "params": {"expression": "document.getElementById('tab-charts').style.display"}}))
    display_resp = ws.recv()
    print('Display check:', display_resp[:200])
    # Робимо скріншот з clip для примусового оновлення
    ws.send(json.dumps({"id": 7, "method": "Page.captureScreenshot", "params": {"format": "png", "fromSurface": True, "captureBeyondViewport": True, "clip": {"x": 0, "y": 0, "width": width, "height": height, "scale": 1}}}))
    resp = json.loads(ws.recv())
    # Якщо все ще дашборд, робимо повний reload і чекаємо
    if 'result' in resp and 'data' in resp['result']:
        import base64
        data = base64.b64decode(resp['result']['data'])
        # Перевіряємо, чи скріншот містить графіки (простий heuristic: розмір файлу)
        if len(data) < 50000:  # Малий розмір = ймовірно дашборд
            print('Screenshot too small, retrying with reload...')
            ws.send(json.dumps({"id": 8, "method": "Page.reload", "params": {"ignoreCache": True}}))
            ws.recv()
            time.sleep(3)
            # Повторюємо перемикання вкладки
            if tab_name:
                js2 = f'''
                (function() {{
                    document.querySelectorAll('.tabBtn').forEach(b => b.classList.remove('active'));
                    document.querySelectorAll('.tab').forEach(t => t.classList.remove('active'));
                    const btn = document.querySelector('[data-tab="{tab_name}"]');
                    if (btn) {{
                        btn.classList.add('active');
                        const tab = document.getElementById('tab-' + btn.dataset.tab);
                        if (tab) tab.classList.add('active');
                        if (btn.dataset.tab === 'charts') {{
                            if (typeof updateCharts === 'function') updateCharts();
                        }}
                    }}
                }})();
                '''
                ws.send(json.dumps({"id": 9, "method": "Runtime.evaluate", "params": {"expression": js2}}))
                ws.recv()
                time.sleep(3)
            ws.send(json.dumps({"id": 10, "method": "Page.captureScreenshot", "params": {"format": "png", "fromSurface": True, "captureBeyondViewport": True}}))
            resp = json.loads(ws.recv())
        # Зберігаємо фінальний скріншот
        with open(out_path, 'wb') as f:
            f.write(base64.b64decode(resp['result']['data']))
        return True
    return False


def screenshot_simple(url, out_path, width, height, tab_name=None):
    """Простий скріншот без CDP — через --screenshot."""
    # Створюємо тимчасову HTML-сторінку з активною вкладкою
    with open(os.path.join(DATA_DIR, 'index.html'), 'r') as f:
        html = f.read()
    
    if tab_name:
        # Додаємо клас active до потрібної вкладки
        html = html.replace(f'data-tab="{tab_name}"', f'data-tab="{tab_name}" class="tabBtn active"')
        html = html.replace('class="tabBtn active" data-tab="dashboard"', 'class="tabBtn" data-tab="dashboard"')
        html = html.replace('id="tab-dashboard" class="tab active"', 'id="tab-dashboard" class="tab"')
        html = html.replace(f'id="tab-{tab_name}" class="tab"', f'id="tab-{tab_name}" class="tab active"')
    
    # Додаємо авто-виклик updateCharts для charts
    if tab_name == 'charts':
        html = html.replace('</body>', '''<script>
        window.addEventListener('DOMContentLoaded', () => {
            setTimeout(() => {
                if (typeof updateCharts === 'function') updateCharts();
            }, 1000);
        });
        </script></body>''')
    
    with open(os.path.join(DATA_DIR, '_render.html'), 'w') as f:
        f.write(html)
    
    cmd = [
        CHROME,
        '--headless',
        '--disable-gpu',
        '--no-sandbox',
        f'--window-size={width},{height}',
        f'--screenshot={out_path}',
        '--timeout=10000',
        '--hide-scrollbars',
        f'http://127.0.0.1:{PORT}/_render.html'
    ]
    result = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
    
    # Видаляємо тимчасовий файл
    try:
        os.remove(os.path.join(DATA_DIR, '_render.html'))
    except:
        pass
    
    return os.path.exists(out_path)


def screenshot_direct(url, out_path, width, height, tab_name=None):
    """Прямий скріншот через --screenshot з модифікованим HTML."""
    # Створюємо тимчасову HTML-сторінку з активною вкладкою
    with open(os.path.join(DATA_DIR, 'index.html'), 'r') as f:
        html = f.read()
    
    if tab_name:
        # Видаляємо клас active з dashboard
        html = html.replace('class="tabBtn active" data-tab="dashboard"', 'class="tabBtn" data-tab="dashboard"')
        html = html.replace('id="tab-dashboard" class="tab active"', 'id="tab-dashboard" class="tab"')
        # Додаємо клас active до потрібної вкладки
        html = html.replace(f'data-tab="{tab_name}"', f'data-tab="{tab_name}" class="tabBtn active"')
        html = html.replace(f'id="tab-{tab_name}" class="tab"', f'id="tab-{tab_name}" class="tab active"')
    
    # Додаємо авто-виклик updateCharts для charts
    if tab_name == 'charts':
        html = html.replace('</body>', '''<script>
        window.addEventListener('DOMContentLoaded', () => {
            setTimeout(() => {
                if (typeof updateCharts === 'function') updateCharts();
            }, 2000);
        });
        </script></body>''')
    
    with open(os.path.join(DATA_DIR, '_render.html'), 'w') as f:
        f.write(html)
    
    cmd = [
        CHROME,
        '--headless',
        '--disable-gpu',
        '--no-sandbox',
        f'--window-size={width},{height}',
        f'--screenshot={out_path}',
        '--timeout=15000',
        '--hide-scrollbars',
        f'http://127.0.0.1:{PORT}/_render.html'
    ]
    result = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
    
    # Видаляємо тимчасовий файл
    try:
        os.remove(os.path.join(DATA_DIR, '_render.html'))
    except:
        pass
    
    return os.path.exists(out_path)

    ws.close()

    if 'result' in resp and 'data' in resp['result']:
        import base64
        with open(out_path, 'wb') as f:
            f.write(base64.b64decode(resp['result']['data']))
        return True
    return False


def main():
    print('Starting mock server on port', PORT)
    server = start_server()
    time.sleep(1)

    print('Starting Chrome with CDP...')
    chrome_proc = start_chrome(1280, 1100)
    time.sleep(2)

    base_url = f'http://127.0.0.1:{PORT}/'
    shots = [
        ('ui_dashboard.png', 1280, 860, ''),
        ('ui_charts.png', 1280, 1100, 'charts'),
        ('ui_rules.png', 1280, 960, 'rules'),
        ('ui_schedules.png', 1280, 900, 'schedule'),
        ('ui_settings.png', 1280, 980, 'settings'),
        ('ui_mobile.png', 390, 844, ''),
    ]

    try:
        for name, w, h, tab in shots:
            out = os.path.join(OUT_DIR, name)
            print(f'Rendering {name} ({w}x{h})...')
            # Використовуємо простий метод з модифікованим HTML
            ok = screenshot_simple(base_url, out, w, h, tab)
            if ok:
                size = os.path.getsize(out)
                print(f'  -> {name}: {size} bytes')
            else:
                print(f'  -> FAILED: {name}')
    finally:
        chrome_proc.terminate()
        server.shutdown()

    print('Done!')


if __name__ == '__main__':
    main()
