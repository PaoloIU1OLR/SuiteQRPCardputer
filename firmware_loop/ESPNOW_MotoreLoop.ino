// OLR_LoopRX_Dual.ino - ricevitore ESP32 per Loop Magnetica
// Doppio uso: ESP-NOW (dal Cardputer) + Access Point + pagina web (dal cellulare)
// --------------------------------------------------------------------
// Scheda: HEEMOL ESP32-WROOM-32 USB-C 38-pin (ESP32 classic)
// Driver: ULN2003 + motore 28BYJ-48 (5V)
//
// Cablaggio:
//   ULN2003 IN1 -> ESP32 GPIO 14
//   ULN2003 IN2 -> ESP32 GPIO 27
//   ULN2003 IN3 -> ESP32 GPIO 26
//   ULN2003 IN4 -> ESP32 GPIO 25
//   ULN2003 VCC -> alimentatore esterno 5V (NON dai 5V della ESP32)
//   ULN2003 GND -> GND comune (ESP32 + alimentatore)
//
// Primo avvio:
//   - LED lampeggia lento = AP attivo, pronto per pairing
//   - Dal telefono collegati alla rete "OLR_Loop" (pass: "loopmagn")
//   - Apri http://192.168.4.1 nel browser
//   - Dal Cardputer: menu Loop -> "Cerca ricevitore" (quando sara' pronta la 2.58)

#include <WiFi.h>
#include <WebServer.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <Preferences.h>

// ============ Pin motore ============
constexpr int MOTOR_PIN[4] = {14, 27, 26, 25};
constexpr int LED_PIN = 2;
constexpr uint8_t HALF_STEP[8][4] = {
    {1,0,0,0}, {1,1,0,0}, {0,1,0,0}, {0,1,1,0},
    {0,0,1,0}, {0,0,1,1}, {0,0,0,1}, {1,0,0,1}
};

// ============ Protocollo ESP-NOW ============
constexpr uint8_t MAGIC = 0xBC;
enum : uint8_t { CMD_MOVE=1, CMD_GOTO=2, CMD_HOME=3, CMD_STOP=4,
                 CMD_GET=5, CMD_SET_MIN=6, CMD_SET_MAX=7, CMD_SAVE=8, CMD_PAIR=9 };
struct __attribute__((packed)) Pkt { uint8_t magic; uint8_t type; int32_t value; uint32_t seq; };
struct __attribute__((packed)) Status { uint8_t magic; uint8_t type; int32_t position; int32_t minLimit; int32_t maxLimit; uint8_t moving; uint8_t _pad[3]; };

// ============ Stato ============
Preferences prefs;
WebServer http(80);

volatile int32_t curPos = 0, targetPos = 0;
int32_t minLimit = 0, maxLimit = 10000;
int stepIdx = 0;
unsigned long lastStepMs = 0, coilOffMs = 0;
int stepIntervalMs = 2;
bool coilsEnergized = false;

constexpr int MEM_N = 8;
struct Memory { char name[12]; int32_t position; };
Memory memories[MEM_N];
const char* defaultMemNames[MEM_N] = {"40m","30m","20m","17m","15m","12m","11m","10m"};

char apSsid[33] = "OLR_Loop";
char apPass[64] = "loopmagn";

uint8_t masterMac[6] = {0,0,0,0,0,0};
bool paired = false;
uint32_t lastSeq = 0;
unsigned long lastStatusMs = 0, ledMs = 0;
bool ledState = false;
constexpr int AP_CHANNEL = 1;

// ============ Motore ============
void setMotorPins(const uint8_t s[4]) { for (int i=0;i<4;i++) digitalWrite(MOTOR_PIN[i], s[i]); }
void energize(bool on) {
    coilsEnergized = on;
    if (on) setMotorPins(HALF_STEP[stepIdx]);
    else { const uint8_t off[4]={0,0,0,0}; setMotorPins(off); }
}
int32_t clampTarget(int32_t t) {
    if (t < minLimit) t = minLimit;
    if (t > maxLimit) t = maxLimit;
    return t;
}

// ============ Preferences ============
void savePrefs() {
    prefs.putInt("pos", curPos);
    prefs.putInt("min", minLimit);
    prefs.putInt("max", maxLimit);
    prefs.putBytes("mac", masterMac, 6);
    prefs.putBool("paired", paired);
    for (int i=0; i<MEM_N; i++) {
        char k[8]; snprintf(k, sizeof(k), "n%d", i); prefs.putString(k, memories[i].name);
        snprintf(k, sizeof(k), "p%d", i); prefs.putInt(k, memories[i].position);
    }
    prefs.putString("ssid", apSsid);
    prefs.putString("pass", apPass);
}
void loadPrefs() {
    curPos = prefs.getInt("pos", 0);
    minLimit = prefs.getInt("min", 0);
    maxLimit = prefs.getInt("max", 10000);
    size_t sz = prefs.getBytes("mac", masterMac, 6);
    paired = prefs.getBool("paired", false) && sz == 6;
    targetPos = curPos;
    for (int i=0; i<MEM_N; i++) {
        char k[8]; snprintf(k, sizeof(k), "n%d", i);
        String n = prefs.getString(k, defaultMemNames[i]);
        strncpy(memories[i].name, n.c_str(), sizeof(memories[i].name)-1);
        memories[i].name[sizeof(memories[i].name)-1] = 0;
        snprintf(k, sizeof(k), "p%d", i);
        memories[i].position = prefs.getInt(k, 0);
    }
    String s = prefs.getString("ssid", apSsid);  strncpy(apSsid, s.c_str(), sizeof(apSsid)-1); apSsid[sizeof(apSsid)-1]=0;
    String p = prefs.getString("pass", apPass);  strncpy(apPass, p.c_str(), sizeof(apPass)-1); apPass[sizeof(apPass)-1]=0;
}

// ============ ESP-NOW ============
void addPeer(const uint8_t* mac) {
    esp_now_peer_info_t p = {};
    memcpy(p.peer_addr, mac, 6);
    p.channel = AP_CHANNEL; p.encrypt = false;
    esp_now_del_peer(mac);
    esp_now_add_peer(&p);
}
void sendStatus() {
    if (!paired) return;
    Status st; st.magic = MAGIC; st.type = 0xA0;
    st.position = curPos; st.minLimit = minLimit; st.maxLimit = maxLimit;
    st.moving = (curPos != targetPos) ? 1 : 0;
    memset(st._pad, 0, 3);
    esp_now_send(masterMac, (uint8_t*)&st, sizeof(st));
}
void onRecv(const esp_now_recv_info* info, const uint8_t* data, int len) {
    const uint8_t* mac = info->src_addr;
    if (len != sizeof(Pkt)) return;
    const Pkt* p = (const Pkt*)data;
    if (p->magic != MAGIC) return;
    if (p->type == CMD_PAIR) {
        memcpy(masterMac, mac, 6); paired = true;
        addPeer(masterMac); savePrefs(); sendStatus();
        return;
    }
    if (!paired || memcmp(mac, masterMac, 6) != 0) return;
    if (p->seq != 0 && p->seq == lastSeq) return;
    lastSeq = p->seq;
    switch (p->type) {
        case CMD_MOVE: targetPos = clampTarget(curPos + p->value); break;
        case CMD_GOTO: targetPos = clampTarget(p->value); break;
        case CMD_HOME: curPos = 0; targetPos = 0; savePrefs(); break;
        case CMD_STOP: targetPos = curPos; break;
        case CMD_SET_MIN: minLimit = p->value; savePrefs(); break;
        case CMD_SET_MAX: maxLimit = p->value; savePrefs(); break;
        case CMD_SAVE: savePrefs(); break;
    }
    sendStatus();
}

// ============ Pagina web ============
const char PAGE_HTML[] PROGMEM = R"HTML(
<!doctype html><html lang="it"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>OLR Loop</title>
<style>
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent;}
body{margin:0;padding:12px;font-family:system-ui,sans-serif;background:#111;color:#eee;max-width:640px;margin:auto}
h1{margin:0 0 10px;font-size:18px;color:#8f8}
.card{background:#1b1b1b;border:1px solid #333;border-radius:8px;padding:12px;margin-bottom:10px}
#pos{font-size:72px;font-weight:bold;text-align:center;color:#8f8;line-height:1}
#posSub{text-align:center;color:#aaa;font-size:12px;margin-top:4px}
.bar{height:14px;background:#222;border:1px solid #444;border-radius:4px;overflow:hidden;margin-top:8px}
.fill{height:100%;background:#4a4;transition:width 0.3s}
.row{display:flex;gap:6px;margin-top:8px}
.row>*{flex:1}
button{background:#2a2a2a;color:#fff;border:1px solid #444;border-radius:6px;padding:14px 6px;font-size:16px;font-weight:bold;cursor:pointer;min-height:48px}
button:active{background:#444}
button.on{background:#4a4;color:#000}
button.red{background:#833;color:#fff}
.mem{display:grid;grid-template-columns:1fr 1fr 1fr 1fr;gap:6px}
.mem button{padding:12px 2px;font-size:13px;display:flex;flex-direction:column}
.mem button .n{font-size:16px}
.mem button .p{font-size:10px;color:#aaa;margin-top:2px}
label{display:block;margin:6px 0 2px;font-size:12px;color:#aaa}
input{width:100%;background:#222;color:#fff;border:1px solid #444;border-radius:4px;padding:8px;font-size:14px}
.moving{color:#f80;font-size:12px;text-align:center}
.hidden{display:none}
details{margin-top:8px}
summary{cursor:pointer;color:#aaa;font-size:13px}
</style></head><body>
<h1>OLR Loop Magnetica</h1>

<div class="card">
  <div id="pos">----</div>
  <div id="posSub"><span id="posMin">0</span> ... <span id="posMax">10000</span></div>
  <div class="bar"><div class="fill" id="fill" style="width:0%"></div></div>
  <div class="moving hidden" id="moving">in movimento...</div>
</div>

<div class="card">
  <div class="row">
    <button onclick="mv(-10)">◀◀</button>
    <button onclick="mv(-1)">◀</button>
    <button class="red" onclick="cmd('stop')">■</button>
    <button onclick="mv(1)">▶</button>
    <button onclick="mv(10)">▶▶</button>
  </div>
  <label>Passo:</label>
  <div class="row">
    <button id="s1" onclick="setStep(1)">1</button>
    <button id="s10" onclick="setStep(10)">10</button>
    <button id="s100" onclick="setStep(100)">100</button>
    <button id="s500" onclick="setStep(500)">500</button>
  </div>
  <div class="row">
    <button onclick="if(confirm('Azzerare posizione?'))cmd('home')">HOME</button>
  </div>
</div>

<div class="card">
  <label>Memorie bande (tocca = vai, tocca lungo = modifica):</label>
  <div class="mem" id="mem"></div>
</div>

<details class="card"><summary>Limiti</summary>
  <label>Posizione minima:</label>
  <div class="row"><input type="number" id="lmin"><button onclick="setLim('min')">OK</button></div>
  <label>Posizione massima:</label>
  <div class="row"><input type="number" id="lmax"><button onclick="setLim('max')">OK</button></div>
</details>

<details class="card"><summary>Rete WiFi (serve riavvio)</summary>
  <label>Nome rete (SSID):</label><input type="text" id="apS" maxlength="32">
  <label>Password (min 8):</label><input type="text" id="apP" maxlength="63">
  <div class="row"><button onclick="setWifi()">Salva e riavvia</button></div>
</details>

<script>
let step=10, memNames=[], memPos=[];
function setStep(n){step=n;for(let s of [1,10,100,500])document.getElementById('s'+s).classList.toggle('on',s==n);}
setStep(10);
function api(u){return fetch(u).then(r=>r.text());}
function mv(mult){api('/api/move?n='+(mult*step)).then(poll)}
function cmd(c){api('/api/'+c).then(poll)}
function setLim(w){let v=document.getElementById('l'+w).value;api('/api/limit?'+w+'='+v).then(poll)}
function setWifi(){let s=document.getElementById('apS').value,p=document.getElementById('apP').value;
  if(p.length<8){alert('Password: minimo 8 caratteri');return;}
  api('/api/wifi?ssid='+encodeURIComponent(s)+'&pass='+encodeURIComponent(p)).then(()=>alert('Salvato, la scheda si riavvia'));
}
function memGo(i){api('/api/mem/go?i='+i).then(poll)}
function memEdit(i){
  let name=prompt('Nome memoria '+(i+1)+':', memNames[i]);
  if(name===null)return;
  let p=prompt('Posizione (vuoto=usa quella attuale):', memPos[i]);
  if(p===null)return;
  let url='/api/mem/set?i='+i+'&n='+encodeURIComponent(name);
  if(p!=='')url+='&p='+p;
  api(url).then(poll);
}
let pressTimer=null;
function memPress(i){pressTimer=setTimeout(()=>{pressTimer=null;memEdit(i)},600)}
function memRelease(i){if(pressTimer){clearTimeout(pressTimer);pressTimer=null;memGo(i)}}
function renderMem(){
  let h='';
  for(let i=0;i<8;i++){
    h+='<button onpointerdown="memPress('+i+')" onpointerup="memRelease('+i+')" onpointerleave="if(pressTimer){clearTimeout(pressTimer);pressTimer=null}">';
    h+='<span class="n">'+memNames[i]+'</span><span class="p">'+memPos[i]+'</span></button>';
  }
  document.getElementById('mem').innerHTML=h;
}
function poll(){
  fetch('/api/status').then(r=>r.json()).then(s=>{
    document.getElementById('pos').textContent=s.pos;
    document.getElementById('posMin').textContent=s.min;
    document.getElementById('posMax').textContent=s.max;
    let pct=(s.max>s.min)?(100*(s.pos-s.min)/(s.max-s.min)):0;
    document.getElementById('fill').style.width=Math.max(0,Math.min(100,pct))+'%';
    document.getElementById('moving').classList.toggle('hidden',!s.moving);
    document.getElementById('lmin').value=s.min;
    document.getElementById('lmax').value=s.max;
    document.getElementById('apS').value=s.ssid;
    document.getElementById('apP').value=s.pass;
    memNames=s.memN; memPos=s.memP; renderMem();
  });
}
setInterval(poll,500);poll();
</script></body></html>
)HTML";

// ============ Handlers HTTP ============
String jesc(const char* s) {
    String r;
    for (const char* p = s; *p; p++) {
        if (*p == '"' || *p == '\\') { r += '\\'; r += *p; }
        else if ((uint8_t)*p < 32) r += ' ';
        else r += *p;
    }
    return r;
}
void hStatus() {
    String j = "{";
    j += "\"pos\":" + String((long)curPos);
    j += ",\"min\":" + String((long)minLimit);
    j += ",\"max\":" + String((long)maxLimit);
    j += ",\"moving\":" + String(curPos != targetPos ? "true" : "false");
    j += ",\"ssid\":\"" + jesc(apSsid) + "\"";
    j += ",\"pass\":\"" + jesc(apPass) + "\"";
    j += ",\"memN\":[";
    for (int i=0;i<MEM_N;i++){ if(i)j+=","; j+="\""+jesc(memories[i].name)+"\""; }
    j += "],\"memP\":[";
    for (int i=0;i<MEM_N;i++){ if(i)j+=","; j+=String((long)memories[i].position); }
    j += "]}";
    http.send(200, "application/json", j);
}
void hRoot() { http.send_P(200, "text/html; charset=utf-8", PAGE_HTML); }
void hMove() { targetPos = clampTarget(curPos + http.arg("n").toInt()); sendStatus(); http.send(200,"text/plain","OK"); }
void hGoto() { targetPos = clampTarget(http.arg("p").toInt()); sendStatus(); http.send(200,"text/plain","OK"); }
void hStop() { targetPos = curPos; sendStatus(); http.send(200,"text/plain","OK"); }
void hHome() { curPos = 0; targetPos = 0; savePrefs(); sendStatus(); http.send(200,"text/plain","OK"); }
void hMemGo() { int i = http.arg("i").toInt(); if (i<0||i>=MEM_N) { http.send(400,"","bad"); return; } targetPos = clampTarget(memories[i].position); sendStatus(); http.send(200,"text/plain","OK"); }
void hMemSet() {
    int i = http.arg("i").toInt(); if (i<0||i>=MEM_N) { http.send(400,"","bad"); return; }
    if (http.hasArg("n")) { String n = http.arg("n"); strncpy(memories[i].name, n.c_str(), sizeof(memories[i].name)-1); memories[i].name[sizeof(memories[i].name)-1]=0; }
    if (http.hasArg("p")) memories[i].position = http.arg("p").toInt();
    else memories[i].position = curPos;
    savePrefs(); http.send(200,"text/plain","OK");
}
void hLimit() {
    if (http.hasArg("min")) minLimit = http.arg("min").toInt();
    if (http.hasArg("max")) maxLimit = http.arg("max").toInt();
    if (maxLimit < minLimit) { int32_t t = minLimit; minLimit = maxLimit; maxLimit = t; }
    targetPos = clampTarget(targetPos); curPos = clampTarget(curPos);
    savePrefs(); http.send(200,"text/plain","OK");
}
void hWifi() {
    if (http.hasArg("ssid")) { String s = http.arg("ssid"); strncpy(apSsid, s.c_str(), sizeof(apSsid)-1); apSsid[sizeof(apSsid)-1]=0; }
    if (http.hasArg("pass")) { String p = http.arg("pass"); if (p.length()>=8) { strncpy(apPass, p.c_str(), sizeof(apPass)-1); apPass[sizeof(apPass)-1]=0; } }
    savePrefs(); http.send(200,"text/plain","REBOOT"); delay(500); ESP.restart();
}

// ============ Setup / Loop ============
void setup() {
    Serial.begin(115200); delay(200);
    Serial.println("OLR LoopRX Dual avvio");

    for (int i=0;i<4;i++) { pinMode(MOTOR_PIN[i], OUTPUT); digitalWrite(MOTOR_PIN[i], 0); }
    pinMode(LED_PIN, OUTPUT);

    prefs.begin("looprx", false);
    loadPrefs();

    // AP + ESP-NOW condividono il canale AP_CHANNEL
    WiFi.mode(WIFI_AP);
    WiFi.softAP(apSsid, apPass, AP_CHANNEL, 0, 4);
    IPAddress ip = WiFi.softAPIP();
    Serial.print("AP: "); Serial.print(apSsid); Serial.print("  IP: "); Serial.println(ip);
    Serial.print("MAC: "); Serial.println(WiFi.softAPmacAddress());

    if (esp_now_init() != ESP_OK) { Serial.println("ESP-NOW init KO"); }
    else {
        esp_now_register_recv_cb(onRecv);
        uint8_t bcast[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
        addPeer(bcast);
        if (paired) addPeer(masterMac);
    }

    http.on("/", hRoot);
    http.on("/api/status", hStatus);
    http.on("/api/move", hMove);
    http.on("/api/goto", hGoto);
    http.on("/api/stop", hStop);
    http.on("/api/home", hHome);
    http.on("/api/mem/go", hMemGo);
    http.on("/api/mem/set", hMemSet);
    http.on("/api/limit", hLimit);
    http.on("/api/wifi", hWifi);
    http.begin();

    Serial.printf("Pos=%ld min=%ld max=%ld paired=%d\n",
                  (long)curPos, (long)minLimit, (long)maxLimit, paired?1:0);
}

void loop() {
    http.handleClient();
    unsigned long now = millis();

    if (curPos != targetPos && now - lastStepMs >= (unsigned long)stepIntervalMs) {
        lastStepMs = now;
        if (!coilsEnergized) energize(true);
        int dir = (targetPos > curPos) ? 1 : -1;
        stepIdx = (stepIdx + 8 + dir) % 8;
        setMotorPins(HALF_STEP[stepIdx]);
        curPos += dir;
        if (curPos == targetPos) { coilOffMs = now + 1500; sendStatus(); }
    }
    if (coilsEnergized && curPos == targetPos && coilOffMs && now > coilOffMs) {
        energize(false); coilOffMs = 0;
    }

    if (paired && now - lastStatusMs > 1000) { lastStatusMs = now; sendStatus(); }

    unsigned long blinkT = (curPos != targetPos) ? 100 : (paired ? 1500 : 400);
    if (now - ledMs > blinkT) { ledMs = now; ledState = !ledState; digitalWrite(LED_PIN, ledState); }
}
