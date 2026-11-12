// ESPNOW_Rotore.ino - ricevitore ESP32 per il rotore az/el satellitare (antenna Arrow-style)
// Stesso schema della Loop (OLR_LoopRX): ESP-NOW dal Cardputer + Access Point/pagina web di scorta
// per puntamento manuale sul campo. Protocollo indipendente da quello della Loop (RotorProto.h):
// MAC e pairing separati, cosi' le due ESP32 si agganciano/sganciano senza interferire.
// --------------------------------------------------------------------
// Scheda: ESP32-WROOM-32 (stessa famiglia della Loop)
// Servi: 2x DS3230 Pro 270 gradi, direct drive (nessun riduttore/cinghia)
//
// Cablaggio:
//   Servo AZ segnale -> GPIO 32
//   Servo EL segnale -> GPIO 33
//   Servi: alimentazione 5-6.8V DEDICATA (power bank / BEC), NON dai 5V della ESP32
//   GND servi in comune con GND ESP32
//
// Libreria richiesta (Library Manager): "ESP32Servo" di Kevin Harrington / madhephaestus
//
// Filosofia: il rotore e' "muto". Riceve due angoli SERVO gia' pronti (0..270.0 gradi,
// RCMD_GOTO) dal Cardputer, che fa tutta l'astronomia e la calibrazione del centro azimut.
// RCMD_PARK porta entrambi i servi al centro (135 gradi = riferimento fisico di calibrazione)
// e spegne il PWM. Se il link cade (nessun comando per ROTOR_TIMEOUT_MS durante
// l'aggancio) il rotore si centra da solo per sicurezza.
//
// Primo avvio:
//   - LED lampeggia lento = AP attivo, pronto per pairing
//   - Dal telefono collegati alla rete "OLR_Rotor" (pass: "rotoresat")
//   - Apri http://192.168.4.1 nel browser per puntamento manuale
//   - Dal Cardputer: schermata ROTORE -> "Cerca ricevitore"

#include <WiFi.h>
#include <WebServer.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <Preferences.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include <ESP32Servo.h>
#include "RotorProto.h"

// ============ Pin ============
constexpr int PIN_SERVO_AZ = 32;
constexpr int PIN_SERVO_EL = 33;
constexpr int LED_PIN = 2;

// ============ Taratura impulso servo (verificare sul proprio DS3230 Pro 270) ============
// Molti DS3218/25/30 "Pro 270" usano 500-2500us per 0-270 gradi: punto di partenza,
// da affinare se a fine corsa il servo sbatte o non arriva al fondo.
constexpr int SERVO_US_MIN = 500;    // corrisponde a 0.0 gradi
constexpr int SERVO_US_MAX = 2500;   // corrisponde a 270.0 gradi
constexpr int32_t SERVO_CENTER_DECIDEG = 1350;   // 135.0 gradi: posizione di park/calibrazione
constexpr int32_t SERVO_MIN_DECIDEG = 0;
constexpr int32_t SERVO_MAX_DECIDEG = 2700;

constexpr unsigned long ROTOR_TIMEOUT_MS = 10000;   // se agganciato ma senza comandi: park di sicurezza
constexpr unsigned long PARK_SETTLE_MS = 700;       // attesa che il servo arrivi al centro prima di spegnere il PWM

// ============ Stato ============
Preferences prefs;
WebServer http(80);
Servo servoAz, servoEl;

int32_t curAz = SERVO_CENTER_DECIDEG, curEl = SERVO_CENTER_DECIDEG;  // decimi di grado
bool servoAttached = false;
bool parked = true;
unsigned long parkDueMs = 0;   // quando spegnere il PWM dopo un park (0 = non in attesa)

char apSsid[33] = "OLR_Rotor";
char apPass[64] = "rotoresat";

uint8_t masterMac[6] = {0,0,0,0,0,0};
bool paired = false;
uint32_t lastSeq = 0;
unsigned long lastCmdMs = 0, ledMs = 0;
bool ledState = false;
constexpr int AP_CHANNEL = 1;

// Coda RX (come la Loop): la callback ESP-NOW gira nel task WiFi e deve fare
// SOLO una copia veloce in coda. Chiamare da li' dentro altre API esp_now
// (send/add_peer/del_peer), scrivere su flash (Preferences) o muovere i servi
// e' esattamente quello che la doc ESP-IDF sconsiglia - ed e' il sospetto
// principale per cui il pairing non arrivava mai a buon fine: lo stack
// ESP-NOW puo' restare instabile/silenzioso dopo una callback "pesante"
// come quella che c'era qui prima. Dichiarata qui, PRIMA di qualunque
// funzione, perche' il generatore di prototipi di Arduino inserisce le sue
// dichiarazioni anticipate subito dopo gli include: se RxItem arrivasse piu'
// in basso (dopo altre funzioni), quelle dichiarazioni anticipate non la
// conoscerebbero ancora e la compilazione fallisce.
struct RxItem { uint8_t mac[6]; uint8_t len; uint8_t data[32]; };
QueueHandle_t rotorRxQueue = nullptr;

// ============ Servo ============
static int32_t clampDeg(int32_t d) {
    if (d < SERVO_MIN_DECIDEG) d = SERVO_MIN_DECIDEG;
    if (d > SERVO_MAX_DECIDEG) d = SERVO_MAX_DECIDEG;
    return d;
}
static void servoWrite(Servo& s, int32_t decideg) {
    int us = SERVO_US_MIN + (int)((long)(SERVO_US_MAX - SERVO_US_MIN) * decideg / SERVO_MAX_DECIDEG);
    s.writeMicroseconds(us);
}
static void attachServos() {
    if (servoAttached) return;
    servoAz.setPeriodHertz(50);
    servoEl.setPeriodHertz(50);
    servoAz.attach(PIN_SERVO_AZ, SERVO_US_MIN, SERVO_US_MAX);
    servoEl.attach(PIN_SERVO_EL, SERVO_US_MIN, SERVO_US_MAX);
    servoAttached = true;
}
static void detachServos() {
    if (!servoAttached) return;
    servoAz.detach();
    servoEl.detach();
    servoAttached = false;
}
static void moveTo(int32_t az, int32_t el) {
    attachServos();
    curAz = clampDeg(az);
    curEl = clampDeg(el);
    servoWrite(servoAz, curAz);
    servoWrite(servoEl, curEl);
    parked = (curAz == SERVO_CENTER_DECIDEG && curEl == SERVO_CENTER_DECIDEG);
    parkDueMs = 0;
}
static void parkServos() {
    moveTo(SERVO_CENTER_DECIDEG, SERVO_CENTER_DECIDEG);
    parked = true;
    parkDueMs = millis() + PARK_SETTLE_MS;   // spegne il PWM da loop() dopo l'assestamento
}

// ============ Preferences ============
void savePrefs() {
    prefs.putBytes("mac", masterMac, 6);
    prefs.putBool("paired", paired);
    prefs.putString("ssid", apSsid);
    prefs.putString("pass", apPass);
}
void loadPrefs() {
    size_t sz = prefs.getBytes("mac", masterMac, 6);
    paired = prefs.getBool("paired", false) && sz == 6;
    String s = prefs.getString("ssid", apSsid);  strncpy(apSsid, s.c_str(), sizeof(apSsid)-1); apSsid[sizeof(apSsid)-1]=0;
    String p = prefs.getString("pass", apPass);  strncpy(apPass, p.c_str(), sizeof(apPass)-1); apPass[sizeof(apPass)-1]=0;
}

// ============ ESP-NOW ============
void addPeer(const uint8_t* mac) {
    esp_now_peer_info_t p = {};
    memcpy(p.peer_addr, mac, 6);
    p.channel = AP_CHANNEL; p.encrypt = false;
    p.ifidx = WIFI_IF_AP;      // la scheda e' solo Access Point: senza questo l'invio fallisce (ESP_ERR_ESPNOW_IF)
    esp_now_del_peer(mac);
    esp_now_add_peer(&p);
}
void sendStatus() {
    if (!paired) return;
    RotorStatus st{};
    st.magic = ROTOR_MAGIC; st.type = RRSP_STATUS; st.proto = ROTOR_PROTO;
    st.flags = (paired ? RFLAG_PAIRED : 0) | (parked ? RFLAG_PARKED : 0);
    st.az = (int16_t)curAz; st.el = (int16_t)curEl;
    st.fwVersion = 100;
    st.lastSeq = lastSeq;
    esp_err_t r = esp_now_send(masterMac, (uint8_t*)&st, sizeof(st));
    Serial.printf("[ROTORE-TX] sendStatus r=%d to=%02X:%02X:%02X:%02X:%02X:%02X\n",
                  (int)r, masterMac[0], masterMac[1], masterMac[2], masterMac[3], masterMac[4], masterMac[5]);
}

void onRecv(const esp_now_recv_info* info, const uint8_t* data, int len) {
    if (!rotorRxQueue || len <= 0 || len > 32) return;
    RxItem it;
    memcpy(it.mac, info->src_addr, 6);
    it.len = (uint8_t)len;
    memcpy(it.data, data, len);
    xQueueSend(rotorRxQueue, &it, 0);
}

void handlePacket(const RxItem& it) {
    const uint8_t* mac = it.mac;
    const uint8_t* data = it.data;
    int len = it.len;
    Serial.printf("[ROTORE-RX] len=%d (atteso %d) magic=%02X type=%02X from=%02X:%02X:%02X:%02X:%02X:%02X\n",
                  len, (int)sizeof(RotorCmd), len > 0 ? data[0] : 0, len > 1 ? data[1] : 0,
                  mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    if (len != sizeof(RotorCmd)) return;
    RotorCmd p; memcpy(&p, data, sizeof(p));
    if (p.magic != ROTOR_MAGIC) return;
    if (p.type == RCMD_PAIR) {
        memcpy(masterMac, mac, 6); paired = true;
        addPeer(masterMac); savePrefs();
        parkServos();                 // appena agganciato: centro di riferimento, come da taratura
        sendStatus();
        return;
    }
    if (!paired || memcmp(mac, masterMac, 6) != 0) return;
    if (p.seq != 0 && p.seq == lastSeq) { sendStatus(); return; }  // ritrasmissione: solo risposta
    lastSeq = p.seq;
    lastCmdMs = millis();
    switch (p.type) {
        case RCMD_GOTO: moveTo(p.az, p.el); break;
        case RCMD_PARK: parkServos(); break;
        case RCMD_STOP: /* resta dove e': i servi di posizione non hanno "stop" intermedio */ break;
        case RCMD_GET:  break;
    }
    sendStatus();
}

// ============ Pagina web (puntamento manuale di scorta) ============
const char PAGE_HTML[] PROGMEM = R"HTML(
<!doctype html><html lang="it"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>OLR Rotore</title>
<style>
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent;}
body{margin:0;padding:12px;font-family:system-ui,sans-serif;background:#111;color:#eee;max-width:640px;margin:auto}
h1{margin:0 0 10px;font-size:18px;color:#8f8}
.card{background:#1b1b1b;border:1px solid #333;border-radius:8px;padding:12px;margin-bottom:10px}
label{display:block;margin:6px 0 2px;font-size:12px;color:#aaa}
.row{display:flex;gap:6px;margin-top:8px}
.row>*{flex:1}
button{background:#2a2a2a;color:#fff;border:1px solid #444;border-radius:6px;padding:14px 6px;font-size:16px;font-weight:bold;cursor:pointer;min-height:48px}
button:active{background:#444}
button.red{background:#833;color:#fff}
input[type=range]{width:100%}
.big{font-size:42px;font-weight:bold;text-align:center;color:#8f8}
.lbl{text-align:center;color:#aaa;font-size:12px}
</style></head><body>
<h1>OLR Rotore az/el</h1>
<div class="card">
  <div class="lbl">AZIMUT servo</div>
  <div class="big" id="azv">--</div>
  <input type="range" id="az" min="0" max="270" step="0.5" oninput="azv.textContent=this.value" onchange="send()">
  <div class="lbl">ELEVAZIONE servo</div>
  <div class="big" id="elv">--</div>
  <input type="range" id="el" min="0" max="270" step="0.5" oninput="elv.textContent=this.value" onchange="send()">
  <div class="row">
    <button onclick="park()">CENTRA (135/135)</button>
  </div>
</div>
<script>
function send(){
  let az=document.getElementById('az').value, el=document.getElementById('el').value;
  fetch('/api/goto?az='+az+'&el='+el).then(poll);
}
function park(){ fetch('/api/park').then(poll); }
function poll(){
  fetch('/api/status').then(r=>r.json()).then(s=>{
    document.getElementById('az').value=s.az; document.getElementById('azv').textContent=s.az.toFixed(1);
    document.getElementById('el').value=s.el; document.getElementById('elv').textContent=s.el.toFixed(1);
  });
}
setInterval(poll,1000);poll();
</script></body></html>
)HTML";

void hStatus() {
    String j = "{";
    j += "\"az\":" + String(curAz/10.0, 1);
    j += ",\"el\":" + String(curEl/10.0, 1);
    j += ",\"parked\":" + String(parked ? "true" : "false");
    j += "}";
    http.send(200, "application/json", j);
}
void hRoot() { http.send_P(200, "text/html; charset=utf-8", PAGE_HTML); }
void hGoto() {
    double az = http.hasArg("az") ? http.arg("az").toDouble() : curAz/10.0;
    double el = http.hasArg("el") ? http.arg("el").toDouble() : curEl/10.0;
    lastCmdMs = millis();
    moveTo((int32_t)lround(az*10), (int32_t)lround(el*10));
    http.send(200,"text/plain","OK");
}
void hPark() { lastCmdMs = millis(); parkServos(); http.send(200,"text/plain","OK"); }

// ============ Setup / Loop ============
void setup() {
    Serial.begin(115200); delay(200);
    Serial.println("OLR Rotore avvio");

    pinMode(LED_PIN, OUTPUT);

    prefs.begin("rotorrx", false);
    loadPrefs();

    rotorRxQueue = xQueueCreate(8, sizeof(RxItem));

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

    parkServos();   // all'avvio: posizione nota, sicura

    http.on("/", hRoot);
    http.on("/api/status", hStatus);
    http.on("/api/goto", hGoto);
    http.on("/api/park", hPark);
    http.begin();

    Serial.printf("paired=%d\n", paired?1:0);
}

void loop() {
    http.handleClient();

    RxItem it;
    while (rotorRxQueue && xQueueReceive(rotorRxQueue, &it, 0) == pdTRUE) handlePacket(it);

    unsigned long now = millis();

    // spegne il PWM dopo che il park si e' assestato (il servo non deve "scaldare" fermo)
    if (parkDueMs && now > parkDueMs) { detachServos(); parkDueMs = 0; }

    // sicurezza: agganciato ma nessun comando da troppo tempo -> si centra da solo
    if (paired && !parked && lastCmdMs && now - lastCmdMs > ROTOR_TIMEOUT_MS) {
        parkServos();
    }

    unsigned long blinkT = paired ? 1500 : 400;
    if (now - ledMs > blinkT) { ledMs = now; ledState = !ledState; digitalWrite(LED_PIN, ledState); }
}
