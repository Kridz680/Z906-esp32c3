#include <WiFi.h>
#include <WebServer.h>
#include "Z906.h"

// --- Saját WiFi Access Point ---
const char* AP_SSID = "Logitech-Z906-C3";
const char* AP_PASS = "12345678";

// --- ESP32-C3 Super Mini lábkiosztás ---
const int Z906_RX_PIN = 20;   // DE-15 Pin 12 -> ESP32-C3 RX
const int Z906_TX_PIN = 21;   // DE-15 Pin 13 -> ESP32-C3 TX
const int Z906_EN_PIN = 4;    // DE-15 Pin 15 -> Amp Enable (LOW = ON, HIGH = High-Z)

HardwareSerial Z906Serial(1);
Z906 LOGI(Z906Serial);
WebServer server(80);

struct State {
  bool power = false;
  bool mute = false;
  int mainVol = 15;
  int subVol = 21;
  int centerVol = 21;
  int rearVol = 21; // A Z906.h-ban a csatorna makrója READ_LEVEL (0x04)
  int input = 1;    // 0..5 -> SELECT_INPUT_1..AUX
  int effect = 3;   // 0=3D, 1=2.1, 2=4.1, 3=None
  int temp = 0;
  int version = 0;
} st;

void applyInput(int inp) {
  st.input = constrain(inp, 0, 5);
  switch (st.input) {
    case 0: LOGI.cmd(SELECT_INPUT_1); break;
    case 1: LOGI.cmd(SELECT_INPUT_2); break;
    case 2: LOGI.cmd(SELECT_INPUT_3); break;
    case 3: LOGI.cmd(SELECT_INPUT_4); break;
    case 4: LOGI.cmd(SELECT_INPUT_5); break;
    case 5: LOGI.cmd(SELECT_INPUT_AUX); break;
  }
}

void applyEffect(int eff) {
  st.effect = constrain(eff, 0, 3);
  switch (st.effect) {
    case 0: LOGI.cmd(SELECT_EFFECT_3D); break;
    case 1: LOGI.cmd(SELECT_EFFECT_21); break;
    case 2: LOGI.cmd(SELECT_EFFECT_41); break;
    case 3: LOGI.cmd(SELECT_EFFECT_NO); break;
  }
}

void applyMute(bool m) {
  st.mute = m;
  LOGI.cmd(m ? MUTE_ON : MUTE_OFF);
}

void applyVolume(int ch, int val) {
  val = constrain(val, 0, 43);
  if (ch == 0) { st.mainVol = val;   LOGI.cmd(MAIN_LEVEL, val); }
  if (ch == 1) { st.subVol = val;    LOGI.cmd(SUB_LEVEL, val); }
  if (ch == 2) { st.centerVol = val; LOGI.cmd(CENTER_LEVEL, val); }
  if (ch == 3) { st.rearVol = val;   LOGI.cmd(READ_LEVEL, val); }
}

void applyPower(bool on) {
  st.power = on;
  if (on) {
    pinMode(Z906_EN_PIN, OUTPUT_OPEN_DRAIN);
    digitalWrite(Z906_EN_PIN, LOW);
    unsigned long start = millis();
    st.version = 0;
    while (millis() - start < 5000) {
      int v = LOGI.request(VERSION);
      if (v != 0) {
        st.version = v;
        break;
      }
      delay(250);
    }
    LOGI.cmd(PWM_ON);
    applyInput(st.input);
    applyEffect(st.effect);
    applyMute(st.mute);
    applyVolume(0, st.mainVol);
    applyVolume(1, st.subVol);
    applyVolume(2, st.centerVol);
    applyVolume(3, st.rearVol);
    st.temp = LOGI.main_sensor();
  } else {
    LOGI.cmd(MUTE_ON);
    LOGI.cmd(PWM_OFF);
    delay(150);
    digitalWrite(Z906_EN_PIN, HIGH);
  }
}

const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="hu">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1">
<title>Z906 C3 Controller</title>
<style>
  :root{--bg:#0b0f14;--card:#141a23;--acc:#22d3ee;--acc2:#0284c7;--txt:#f1f5f9;--mut:#94a3b8;--ok:#22c55e;--bad:#ef4444;--b:#263040}
  *{box-sizing:border-box;font-family:system-ui,-apple-system,sans-serif;margin:0;padding:0}
  body{background:var(--bg);color:var(--txt);padding:14px;display:flex;justify-content:center}
  .app{width:100%;max-width:460px;display:flex;flex-direction:column;gap:12px}
  .top,.card{background:var(--card);border:1px solid var(--b);border-radius:16px;padding:14px}
  .top{display:flex;justify-content:space-between;align-items:center}
  h1{font-size:1.1rem}.sub{font-size:.75rem;color:var(--mut)}
  h2{font-size:.75rem;text-transform:uppercase;letter-spacing:.9px;color:var(--mut);margin-bottom:10px}
  .pwr{border:1px solid var(--b);background:#1e293b;color:var(--txt);padding:10px 14px;border-radius:12px;font-weight:700;cursor:pointer}
  .pwr.on{background:var(--ok);color:#052e16;border-color:var(--ok)}
  .row{margin-bottom:12px}.row:last-child{margin-bottom:0}
  .rhead{display:flex;justify-content:space-between;font-size:.9rem;margin-bottom:5px}
  .val{color:var(--acc);font-weight:700}
  input[type=range]{width:100%;accent-color:var(--acc)}
  .g3{display:grid;grid-template-columns:repeat(3,1fr);gap:8px}
  .g2{display:grid;grid-template-columns:repeat(2,1fr);gap:8px}
  .btn{background:#1e293b;color:var(--txt);border:1px solid var(--b);padding:10px 6px;border-radius:10px;font-size:.82rem;cursor:pointer}
  .btn.active{background:linear-gradient(135deg,var(--acc),var(--acc2));color:#04131c;font-weight:700;border-color:transparent}
  .btn.mute.active{background:var(--bad);color:#fff}
  .meta{display:flex;justify-content:space-between;font-size:.85rem;color:var(--mut);margin-bottom:10px}
  .meta b{color:var(--acc)}
  .act{display:flex;gap:8px}.act .btn{flex:1}
</style>
</head>
<body>
<div class="app">
  <div class="top">
    <div><h1>LOGITECH Z906</h1><div class="sub" id="ver">ESP32-C3 • Verzió: --</div></div>
    <button id="pwr" class="pwr" onclick="call('/api/power?on='+(s.power?0:1))">OFF</button>
  </div>
  <div class="card">
    <h2>Hangerő (0–43)</h2>
    <div class="row"><div class="rhead"><span>Main</span><span class="val" id="v0">15</span></div><input id="r0" type="range" min="0" max="43" value="15" oninput="vol(0,this.value)"></div>
    <div class="row"><div class="rhead"><span>Sub</span><span class="val" id="v1">21</span></div><input id="r1" type="range" min="0" max="43" value="21" oninput="vol(1,this.value)"></div>
    <div class="row"><div class="rhead"><span>Center</span><span class="val" id="v2">21</span></div><input id="r2" type="range" min="0" max="43" value="21" oninput="vol(2,this.value)"></div>
    <div class="row"><div class="rhead"><span>Rear / Read</span><span class="val" id="v3">21</span></div><input id="r3" type="range" min="0" max="43" value="21" oninput="vol(3,this.value)"></div>
  </div>
  <div class="card">
    <h2>Bemenet</h2>
    <div class="g3">
      <button class="btn i" onclick="call('/api/input?val=0')">1 • 5.1</button>
      <button class="btn i" onclick="call('/api/input?val=1')">2 • RCA</button>
      <button class="btn i" onclick="call('/api/input?val=2')">3 • Opt 1</button>
      <button class="btn i" onclick="call('/api/input?val=3')">4 • Opt 2</button>
      <button class="btn i" onclick="call('/api/input?val=4')">5 • Coax</button>
      <button class="btn i" onclick="call('/api/input?val=5')">6 • AUX</button>
    </div>
  </div>
  <div class="card">
    <h2>Effekt</h2>
    <div class="g2">
      <button class="btn e" onclick="call('/api/effect?val=0')">3D</button>
      <button class="btn e" onclick="call('/api/effect?val=1')">2.1</button>
      <button class="btn e" onclick="call('/api/effect?val=2')">4.1</button>
      <button class="btn e" onclick="call('/api/effect?val=3')">Nincs</button>
    </div>
  </div>
  <div class="card">
    <div class="meta"><span>Hőmérséklet: <b id="tmp">-- °C</b></span><span>AP: 192.168.4.1</span></div>
    <div class="act">
      <button id="mute" class="btn mute" onclick="call('/api/mute?on='+(s.mute?0:1))">Némítás</button>
      <button class="btn" onclick="call('/api/save')">Mentés</button>
      <button class="btn" onclick="call('/api/status')">Frissít</button>
    </div>
  </div>
</div>
<script>
let s={power:false,mute:false,mainVol:15,subVol:21,centerVol:21,rearVol:21,input:1,effect:3,temp:0,version:0};
async function call(u){const r=await fetch(u);s=await r.json();draw();}
function draw(){
  const p=document.getElementById('pwr');
  p.textContent=s.power?'BE':'KI';
  p.className='pwr'+(s.power?' on':'');
  document.getElementById('ver').textContent='ESP32-C3 • Verzió: '+(s.version||'--');
  document.getElementById('tmp').textContent=s.temp+' °C';
  [s.mainVol,s.subVol,s.centerVol,s.rearVol].forEach((v,i)=>{
    document.getElementById('r'+i).value=v;document.getElementById('v'+i).textContent=v;
  });
  document.querySelectorAll('.i').forEach((b,i)=>b.classList.toggle('active',i===s.input));
  document.querySelectorAll('.e').forEach((b,i)=>b.classList.toggle('active',i===s.effect));
  document.getElementById('mute').classList.toggle('active',s.mute);
}
let tm;
function vol(c,v){document.getElementById('v'+c).textContent=v;clearTimeout(tm);tm=setTimeout(()=>call(`/api/vol?ch=${c}&val=${v}`),80);}
call('/api/status');
</script>
</body>
</html>
)rawliteral";

void jsonOut() {
  String j = "{\"power\":" + String(st.power ? "true" : "false") +
             ",\"mute\":" + String(st.mute ? "true" : "false") +
             ",\"mainVol\":" + String(st.mainVol) +
             ",\"subVol\":" + String(st.subVol) +
             ",\"centerVol\":" + String(st.centerVol) +
             ",\"rearVol\":" + String(st.rearVol) +
             ",\"input\":" + String(st.input) +
             ",\"effect\":" + String(st.effect) +
             ",\"temp\":" + String(st.temp) +
             ",\"version\":" + String(st.version) + "}";
  server.send(200, "application/json", j);
}

void setup() {
  pinMode(Z906_EN_PIN, OUTPUT_OPEN_DRAIN);
  digitalWrite(Z906_EN_PIN, HIGH);

  Z906Serial.begin(BAUD_RATE, SERIAL_CONFIG, Z906_RX_PIN, Z906_TX_PIN);
  Z906Serial.setTimeout(SERIAL_TIME_OUT);

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);

  server.on("/", []() { server.send_P(200, "text/html", INDEX_HTML); });
  server.on("/api/status", []() {
    if (st.power) {
      st.temp = LOGI.main_sensor();
      if (st.version == 0) st.version = LOGI.request(VERSION);
    }
    jsonOut();
  });
  server.on("/api/power", []() { if (server.hasArg("on")) applyPower(server.arg("on") == "1"); jsonOut(); });
  server.on("/api/vol", []() { if (server.hasArg("ch") && server.hasArg("val")) applyVolume(server.arg("ch").toInt(), server.arg("val").toInt()); jsonOut(); });
  server.on("/api/input", []() { if (server.hasArg("val")) applyInput(server.arg("val").toInt()); jsonOut(); });
  server.on("/api/effect", []() { if (server.hasArg("val")) applyEffect(server.arg("val").toInt()); jsonOut(); });
  server.on("/api/mute", []() { if (server.hasArg("on")) applyMute(server.arg("on") == "1"); jsonOut(); });
  server.on("/api/save", []() { LOGI.cmd(EEPROM_SAVE); jsonOut(); });
  server.begin();
}

void loop() {
  server.handleClient();
}
