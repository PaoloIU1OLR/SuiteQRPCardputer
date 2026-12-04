// =====================================================================
//  cwassist.h - CW Assist dentro la OLR Suite QRP  (IU1OLR)
//  Decodifica il CW dall'audio della radio (IC-705 via WiFi o microfono del
//  Cardputer), propone il testo e trasmette via CAT con l'operatore presente.
//
//  Deriva dal firmware separato CW Assist v1.0: stesso decoder (cwdecoder.h),
//  stesse schermate e stessi tasti. Nella suite:
//   - impostazioni nel file unico /suite_config.txt (chiavi CWA_*), la radio
//     e' quella della pagina RADIO (stessi campi RSSID / RIP / RUSER ...)
//   - display esterno e luminosita' si regolano nei Settaggi della suite
//   - ESC (quando non c'e' nulla da fermare) torna al menu principale
//  Tutto il codice sta nello spazio dei nomi cwa:: per non scontrarsi con la suite.
// =====================================================================
#pragma once
#include "i18n.h"   // v2.9: T("it","en")
#include "cwdecoder.h"
#include "cwactx.h"        // parole tipiche del CW e contesto del QSO (provato al PC in test/ctxtest.cpp)

#define CWA_VERSION "1.9"

namespace cwa {

#define scr SCR                       // si disegna sulla tela della suite (240x135)

// colori
#define C_BG      TFT_BLACK
#define C_DIM     0x4208
#define C_RX      0xFFFF
#define C_TX      0xFD20
#define C_UNK     0xF9A6
#define C_PRO     0xC99F
#define C_TITLE   0xFACD
#define C_BAR     0x18E3
#define C_CALL    0x07FF
#define C_RST     0x07E0
#define C_KW      0xFFE0     // parole del QSO: CQ DE K GM 73 TNX ...
#define C_INFO    0x5D7F     // NAME QTH RIG ANT PWR WX e il loro valore

struct WLine { char c[40]; uint8_t a[40]; uint8_t n; };   // una riga di testo impaginata (caratteri e colori)


M5Canvas gSpr(&extLcd);               // grafico dell'inviluppo sul display esterno (320x60)
static bool wantExit = false;         // ESC: torna al launcher a fine giro
static bool decInit = false;
static bool canvasMadeHere = false;   // tela creata da CW Assist (display esterno spento)

// ---------------- impostazioni proprie (chiavi CWA_* nel config della suite)
int cwaSrc = 0;                             // 0 = IC-705 WiFi, 1 = microfono
int cwaSens = 5;                            // 1..9
int cwaToneMode = cwdec::Decoder::TONE_NEAR;
int cwaWpm = 20;                            // velocita' di partenza del decoder
int cwaText = 0;                            // 0 = testo grande, 1 = piccolo
bool cwaAutoConn = true;                    // collega la 705 entrando in CW Assist
int txWpm = 18;                             // velocita' di trasmissione (scelta dall'operatore)
int micPga = 4;                             // guadagno microfono ES8311: 0..10 = 0..30 dB
// Il modo CQ (Normale/POTA/SOTA/Contest) non si sceglie piu' a mano (era Fn+6):
// si ricava da quali di questi campi sono compilati. Contest ha la precedenza su
// POTA/SOTA se sono compilati entrambi (scambio di gara, niente riferimenti extra).
char cqRst[4] = "599";                      // rapporto da inviare (macro 3)
char cqPotaRef[16] = "";                    // riferimento parco (POTA), vuoto = non in attivazione POTA
char cqSotaRef[16] = "";                    // riferimento summit (SOTA), vuoto = non in attivazione SOTA
bool cqContest = false;                     // SI = modo Contest (CQ TEST, scambio = numero di serie)
char cqName[16] = "";                       // i miei dati per le risposte ai QSO
char cqQth[24] = "";
char cqRig[24] = "";
char cqAnt[24] = "";
char cqPwr[8] = "";
// numero di serie del contest: condiviso con il Light QRP Log (variabile globale della suite,
// cosi' un solo progressivo vale sia per i QSO fatti da qui sia per quelli loggati a mano)
static bool cfgSeen = false;

void parseKey(const String& k, const String& v) {
    cfgSeen = true;
    if (k == "CWA_SRC") cwaSrc = constrain((int)v.toInt(), 0, 1);
    else if (k == "CWA_SENS") cwaSens = constrain((int)v.toInt(), 1, 9);
    else if (k == "CWA_TONEMODE") cwaToneMode = constrain((int)v.toInt(), 0, 2);
    else if (k == "CWA_WPM") cwaWpm = constrain((int)v.toInt(), 5, 50);
    else if (k == "CWA_TEXT") cwaText = constrain((int)v.toInt(), 0, 1);
    else if (k == "CWA_AUTOCON") cwaAutoConn = v.toInt() != 0;
    else if (k == "CWA_TXWPM") txWpm = constrain((int)v.toInt(), 6, 48);
    else if (k == "CWA_MICPGA") micPga = constrain((int)v.toInt(), 0, 10);
    else if (k == "CWA_RST") copyStr(cqRst, sizeof(cqRst), v);
    else if (k == "CWA_POTAREF") copyStr(cqPotaRef, sizeof(cqPotaRef), v);
    else if (k == "CWA_SOTAREF") copyStr(cqSotaRef, sizeof(cqSotaRef), v);
    else if (k == "CWA_CONTEST") cqContest = v.toInt() != 0;
    else if (k == "CWA_NAME") copyStr(cqName, sizeof(cqName), v);
    else if (k == "CWA_QTH") copyStr(cqQth, sizeof(cqQth), v);
    else if (k == "CWA_RIG") copyStr(cqRig, sizeof(cqRig), v);
    else if (k == "CWA_ANT") copyStr(cqAnt, sizeof(cqAnt), v);
    else if (k == "CWA_PWR") copyStr(cqPwr, sizeof(cqPwr), v);
}
void writeKeys(File& f) {
    f.printf("CWA_SRC=%d\n", cwaSrc);
    f.printf("CWA_SENS=%d\n", cwaSens);
    f.printf("CWA_TONEMODE=%d\n", cwaToneMode);
    f.printf("CWA_WPM=%d\n", cwaWpm);
    f.printf("CWA_TEXT=%d\n", cwaText);
    f.printf("CWA_AUTOCON=%d\n", cwaAutoConn ? 1 : 0);
    f.printf("CWA_TXWPM=%d\n", txWpm);
    f.printf("CWA_MICPGA=%d\n", micPga);
    f.printf("CWA_RST=%s\n", cqRst);
    f.printf("CWA_POTAREF=%s\n", cqPotaRef);
    f.printf("CWA_SOTAREF=%s\n", cqSotaRef);
    f.printf("CWA_CONTEST=%d\n", cqContest ? 1 : 0);
    f.printf("CWA_NAME=%s\n", cqName);
    f.printf("CWA_QTH=%s\n", cqQth);
    f.printf("CWA_RIG=%s\n", cqRig);
    f.printf("CWA_ANT=%s\n", cqAnt);
    f.printf("CWA_PWR=%s\n", cqPwr);
}
// Prima volta nella suite: si riprendono le impostazioni CWA_* del CW Assist separato (/config.txt)
bool importLegacy() {
    if (cfgSeen || !sdOk || !SD.exists("/config.txt")) return false;
    File f = SD.open("/config.txt", FILE_READ);
    if (!f) return false;
    bool any = false;
    while (f.available()) {
        String line = f.readStringUntil('\n');
        line.trim();
        int eq = line.indexOf('=');
        if (eq < 1 || !line.startsWith("CWA_")) continue;
        String k = line.substring(0, eq), v = line.substring(eq + 1);
        k.trim(); v.trim();
        parseKey(k, v);
        any = true;
    }
    f.close();
    return any;
}

// ---------------- display esterno: cornice e passaggio specchio / nativo
static void extCacheReset();
static void extFrame() {
    extLcd.fillScreen(C_BG);
    extLcd.drawRect(EXT_OX - 1, EXT_OY - 1, 242, 137, C_DIM);
    extLcd.setTextColor(C_DIM, C_BG);
    extLcd.setTextSize(1);
    extLcd.drawCentreString("IU1OLR - CW Assist", 160, 28);
}
static void extBeginMirror() { if (extNative) { extNative = false; if (extUp && extEnabled) extFrame(); uiForce = true; } }
// id = quale schermata nativa sta disegnando (SCR_MAIN/SCR_SET/SCR_HELP/SCR_START).
// Serve a pulire il display esterno anche passando da una schermata nativa a un'altra
// (es. Help -> Main): extNative resta true in entrambe, quindi senza quest'id la vecchia
// non veniva mai cancellata (restava "in sovraimpressione" finche' non si usciva e rientrava).
static int extNativeId = -1;
static void extBeginNative(int id) {
    if (!extNative || extNativeId != id) {
        extNative = true;
        if (extUp && extEnabled) extLcd.fillScreen(C_BG);
        extCacheReset();
        uiForce = true;
    }
    extNativeId = id;
}

// prototipi (nel firmware separato li generava l'IDE)
static bool escPressed();
static char typedChar();
static int keyRepeatDir();
static void drawHintAt(LovyanGFX& g, int x, int y, float sz, const char* s, uint16_t col);
static void drawHint(const char* s);
static void ringPush(const int16_t* s, int n);
static int ringPop(int16_t* d, int maxN);
static void audioSink(const int16_t* p, int n);
static void micRelease(void*, void* data, size_t len);
static void codecW(uint8_t r, uint8_t v);
static uint8_t codecR(uint8_t r);
static void micGainApply();
static void micDiag();
static void micGainTick();
static void micStart();
static void micStop();
static void inMeter(const int16_t* s, int n);
static void textAdd(char c, uint8_t a);
static char textLast();
static void textClear();
static bool isCallsign(const char* w);
static bool isMyCall(const char* w);
static void callsReset();
static bool callLike(const char* w);
static int hamming1(const char* a, const char* b);
static void callVote(const char* c, int pts);
static void colorCall(uint32_t from, uint32_t to);
static void wordDone();
static void addRx(const char* s, int n);
static bool radioModeIsCw();
static int effToneMode();
static void applyDecoderSettings();
static void demoSet(bool on);
static void demoPump();
static void wavHeader(File& f, uint32_t dataBytes);
static void recFlush();
static void recStop();
static void recStart();
static void recWrite(const int16_t* s, int n);
static void civSend(uint8_t cmd, const uint8_t* data, int n);
static uint32_t bcdToU(const uint8_t* d, int n);
static void newFreq(uint32_t f);
static const char* txMorse(char c);
static int elemUnits(char c);
static String txSanitize(const String& in);
static void txSetSpeed();
static void txBkinReply(uint8_t v);
static void txAbort(bool quiet);
static void txArm(bool on);
static void txSubmit(const String& text);
static void txPump();
static bool txMuted();
static void civParse(const uint8_t* b, int len);
static void radioService();
static void showWifi(const char* m);
static bool abortKey();
static int wifiConnectBest();
static void radioConnect();
static void radioDisconnect();
static void applySource();
static void radioStatus(char* b, size_t n, uint16_t& col);
static void notify(const char* m, uint16_t col);
static void batteryTick();
static uint16_t battCol();
static void busyMsg(const char* m, uint16_t col);
static int wrapText(int cols, int rows, WLine* out);
static uint16_t attrCol(uint8_t a);
static void drawLine(LovyanGFX& g, int x, int y, float sz, const WLine& l);
static const char* toneModeName(int m, bool shortName);
static bool wpmValid();
static void drawLevelBar(LovyanGFX& g, int x, int y, int w, int h);
static void drawInputLine(LovyanGFX& g, int x, int y, float sz, int cols);
static void drawMain();
static void extCacheReset();
static void exField(char* cache, size_t cn, const char* s, int x, int y, int w, int h, float sz, uint16_t col, uint16_t bg, uint16_t* lastCol = nullptr);
static void drawGraphExt();
static void drawMainExt();
static void settingRow(int id, char* name, char* val);
static bool settingUnused(int id);
static void drawSettings();
static void drawSettingsExt();
static void startEdit(const char* title, char* dst, size_t sz, bool upper);
static void drawEdit();
static void drawHelp();
static void handleHelpInput();
static void drawStart();
static void handleStartInput();
static void handleMainInput();
static void handleSettingsInput();
static void handleEditInput();
static bool buildMacro(int n, String& out, const char** err);
static void sendMacro(int n);
static void cycleMacro();
static void sendActiveMacro();
static void ctxUpdate();
static uint32_t settingsStatusSig();
static int actMacro();
static void colorAttr(uint32_t from, uint32_t to, uint8_t attr);

// =====================================================================
//  TASTIERA
// =====================================================================
static bool lastRepeatWasFirst = false;
static bool escPressed() {
    auto& kb = M5Cardputer.Keyboard;
    return kb.isKeyPressed(KEY_ESC) || kb.isKeyPressed('`') || kb.isKeyPressed('~');
}
static char typedChar() {
    auto st = M5Cardputer.Keyboard.keysState();
    if (st.fn) return 0;
    if (!st.word.empty()) return st.word[0];
    return 0;
}
// freccia sinistra (,) o '-' = -1, freccia destra (/) o '=' = +1, con ripetizione se tenuti premuti
static int keyRepeatDir() {
    static unsigned long holdT = 0, lastT = 0;
    static int lastDir = 0;
    auto& kb = M5Cardputer.Keyboard;
    int dir = (kb.isKeyPressed('-') || kb.isKeyPressed(',')) ? -1 : ((kb.isKeyPressed('=') || kb.isKeyPressed('/')) ? 1 : 0);
    lastRepeatWasFirst = false;
    if (dir == 0) { lastDir = 0; return 0; }
    unsigned long now = millis();
    if (dir != lastDir) { lastDir = dir; holdT = lastT = now; lastRepeatWasFirst = true; return dir; }
    if (now - holdT > 400 && now - lastT > 80) { lastT = now; return dir; }
    return 0;
}

#define K_UP "\001"
#define K_DN "\002"
#define K_LF "\003"
#define K_RT "\004"
static void drawHintAt(LovyanGFX& g, int x, int y, float sz, const char* s, uint16_t col) {
    g.setTextSize(sz);
    g.setTextColor(col, C_BG);
    int cw = (int)(6 * sz), th = (int)(6 * sz);
    g.setCursor(x, y);
    for (const char* p = s; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c >= 1 && c <= 4) {
            if (c == 1)      g.fillTriangle(x + th / 2, y, x, y + th, x + th, y + th, col);
            else if (c == 2) g.fillTriangle(x, y, x + th, y, x + th / 2, y + th, col);
            else if (c == 3) g.fillTriangle(x, y + th / 2, x + th, y, x + th, y + th, col);
            else             g.fillTriangle(x + th, y + th / 2, x, y, x, y + th, col);
            x += th + 2;
            g.setCursor(x, y);
        } else { g.print((char)c); x += cw; }
    }
    g.setTextSize(1);
}
static void drawHint(const char* s) {
    drawHintAt(scr, 3, 125, 1, s, TFT_LIGHTGREY);
    // Specchio sul display esterno (schermata nativa CW Assist): riga in fondo
    if (extEnabled && extUp && extNative) {
        extLcd.fillRect(0, 231, 320, 9, C_BG);
        drawHintAt(extLcd, 6, 232, 1, s, TFT_LIGHTGREY);
    }
}

// =====================================================================
//  AUDIO: anello a 8 kHz riempito dalla radio (compito di rete) o dal microfono
// =====================================================================
static const int RING = 4096;                 // circa 0,5 s (nella suite la RAM e' contata)
static int16_t ring[RING];
static volatile uint32_t ringW = 0;
static uint32_t ringR = 0;
static uint32_t ringOver = 0;

static void ringPush(const int16_t* s, int n) {
    uint32_t w = ringW;
    for (int i = 0; i < n; i++) ring[(w + i) & (RING - 1)] = s[i];
    __sync_synchronize();
    ringW = w + n;
}
static int ringPop(int16_t* d, int maxN) {
    uint32_t w = ringW;
    __sync_synchronize();
    uint32_t avail = w - ringR;
    if (avail > (uint32_t)(RING - 512)) { ringR = w - 2048; avail = 2048; ringOver++; }   // in ritardo: si salta avanti
    int n = avail < (uint32_t)maxN ? (int)avail : maxN;
    for (int i = 0; i < n; i++) d[i] = ring[(ringR + i) & (RING - 1)];
    ringR += n;
    return n;
}

static cwdec::Decim6 dec48;
static volatile bool sinkOn = false;          // audio della radio verso il decoder
static volatile bool demoOn = false;
static void audioSink(const int16_t* p, int n) {    // chiamata dal compito di rete (48 kHz)
    if (!sinkOn || demoOn) return;
    int16_t o[96];
    while (n > 0) {
        int c = n > 480 ? 480 : n;
        int m = dec48.process(p, c, o);
        ringPush(o, m);
        p += c; n -= c;
    }
}

// microfono: lavora a 16 kHz (la frequenza collaudata da M5Unified per il codec ES8311 dell'ADV)
// e si riduce a 8 kHz. Due buffer che si alternano: quando uno e' pieno si riduce e si rimette in coda.
static const int MIC_RATE = 16000;
static const int MIC_N = 512;
static int16_t micBuf[2][MIC_N];
static volatile bool micOn = false;
static bool micStarted = false;
static volatile uint32_t micBlocks = 0;
static cwdec::Decim6 dec16;
// Si cattura in stereo e si usa il canale che porta davvero il segnale (il codec ES8311
// dell'ADV mette l'ADC su un solo canale: quale dipende dalla configurazione).
static volatile float micPowL = 0, micPowR = 0;  // potenza (senza continua) dei due canali
static volatile int micChan = -1;                // -1 non ancora deciso, 0 sinistro, 1 destro
static void micRelease(void*, void* data, size_t len) {
    if (!micOn) return;
    micBlocks = micBlocks + 1;
    const int16_t* d = (const int16_t*)data;
    int pairs = (int)len / 2;
    float mL = 0, mR = 0;
    for (int i = 0; i < pairs; i++) { mL += d[2 * i]; mR += d[2 * i + 1]; }
    mL /= pairs; mR /= pairs;
    float pL = 0, pR = 0;
    for (int i = 0; i < pairs; i++) { float a = d[2 * i] - mL, b = d[2 * i + 1] - mR; pL += a * a; pR += b * b; }
    pL /= pairs; pR /= pairs;
    micPowL = micPowL * 0.9f + pL * 0.1f;
    micPowR = micPowR * 0.9f + pR * 0.1f;
    int ch = micChan;
    if (ch < 0 || (ch == 0 && micPowR > 4 * micPowL) || (ch == 1 && micPowL > 4 * micPowR)) micChan = ch = (micPowR > micPowL ? 1 : 0);
    if (!demoOn) {
        int16_t mono[MIC_N / 2];
        for (int i = 0; i < pairs; i++) mono[i] = d[2 * i + ch];
        int16_t o[MIC_N / 4 + 2];
        int m = dec16.process(mono, pairs, o);
        ringPush(o, m);
    }
    M5.Mic.record((int16_t*)data, len, MIC_RATE, true);
}

// guadagno del preamplificatore del microfono nel codec ES8311 (registro 0x14: 0..10 = 0..30 dB)
static bool micGainDirty = true;
static uint32_t micGainMs = 0;
// ingresso del codec: 0 = microfono analogico (MIC1), 1 = microfono digitale (DMIC)
int micInput = 0;
static void codecW(uint8_t r, uint8_t v) { M5.In_I2C.writeRegister8(0x18, r, v, 100000); }
static uint8_t codecR(uint8_t r) { return M5.In_I2C.readRegister8(0x18, r, 100000); }
// Impostazione dell'ADC del codec ES8311 (registri verificati sull'ADV dal progetto cardputer-studio):
// rispetto a M5Unified si scrive anche la scala digitale dell'ADC (0x16), senza la quale il livello e' minimo.
static void micGainApply() {
    codecW(0x00, 0x80);                                   // macchina a stati accesa, modo slave
    codecW(0x01, 0xBA);                                   // MCLK dal BCLK, clock dell'ADC accesi
    codecW(0x02, 0x18);                                   // MCLK = BCLK x 8
    codecW(0x09, 0x0C);                                   // I2S 16 bit
    codecW(0x0A, 0x0C);
    codecW(0x0D, 0x01);                                   // parte analogica accesa
    codecW(0x0E, 0x0A);                                   // PGA e modulatore dell'ADC accesi
    codecW(0x14, (uint8_t)((micInput ? 0x50 : 0x10) | micPga));   // ingresso MIC1 (o DMIC) + guadagno PGA
    codecW(0x16, 0x06);                                   // scala digitale dell'ADC
    codecW(0x15, 0x00);                                   // niente rampa
    codecW(0x18, 0x00);                                   // controllo automatico di livello spento
    codecW(0x19, 0x00);
    codecW(0x17, 0xBF);                                   // volume ADC 0 dB
    codecW(0x1C, 0x7F);                                   // filtro passa-alto, via la continua
}
// riga di diagnosi nel testo: scheda, bus interno, identificativo e registri del codec
static void micDiag() {
    char b[120];
    uint8_t id1 = codecR(0xFD), id2 = codecR(0xFE);
    int bd = (int)M5.getBoard();
    snprintf(b, sizeof(b), "\n[MIC scheda %d%s i2c %d/%d id %02X%02X r00=%02X 01=%02X 0A=%02X 0D=%02X 0E=%02X 10=%02X 14=%02X 17=%02X %s]\n",
             bd, bd == (int)m5::board_t::board_M5CardputerADV ? "ADV" : "", (int)M5.In_I2C.getSDA(), (int)M5.In_I2C.getSCL(), id1, id2,
             codecR(0x00), codecR(0x01), codecR(0x0A), codecR(0x0D), codecR(0x0E), codecR(0x10), codecR(0x14), codecR(0x17),
             micInput ? "DMIC" : "ANALOG");
    for (const char* q = b; *q; q++) textAdd(*q, 3);
}
static void micGainTick() {
    if (!micStarted || micBlocks < 4) return;
    // si riscrive subito dopo l'avvio e ancora dopo 1 s (l'avvio del microfono reimposta il codec)
    if (micGainDirty || (micGainMs && millis() - micGainMs > 1000)) {
        micGainApply();
        if (!micGainDirty) micDiag();                      // dopo la seconda scrittura: com'e' davvero il codec
        micGainMs = micGainDirty ? millis() : 0;
        micGainDirty = false;
    }
}
static void micStart() {
    if (micStarted) return;
    M5.Speaker.end();
    auto mc = M5.Mic.config();
    mc.sample_rate = MIC_RATE;
    mc.noise_filter_level = 0;
    mc.magnification = 4;
    mc.input_channel = m5::input_channel_t::input_stereo;
    M5.Mic.config(mc);
    M5.Mic.setBufferReleaseCallback(nullptr, micRelease);
    gpio_hold_dis(GPIO_NUM_46);                           // GPIO46 = dati del microfono: deve essere un ingresso
    gpio_reset_pin(GPIO_NUM_46);
    gpio_set_direction(GPIO_NUM_46, GPIO_MODE_INPUT);
    dec16.begin(2, MIC_RATE);
    micChan = -1; micPowL = micPowR = 0; micBlocks = 0;
    if (!M5.Mic.begin()) return;
    micOn = true;
    micStarted = true;
    micGainDirty = true;
    M5.Mic.record(micBuf[0], MIC_N, MIC_RATE, true);
    M5.Mic.record(micBuf[1], MIC_N, MIC_RATE, true);
}
static void micStop() {
    if (!micStarted) return;
    micOn = false;
    M5.Mic.end();
    micStarted = false;
}

// =====================================================================
//  DECODER, TESTO, DEMO
// =====================================================================
cwdec::Decoder dec;
cwdec::Synth demo;
static uint32_t demoStartMs = 0, demoDone = 0;
static uint32_t lastRxCharMs = 0;
static uint32_t srcSamples = 0, srcRate = 0, srcRateMs = 0;
static double inSq = 0;                        // livello dell'audio in ingresso (prima del decoder)
static int inPk = 0;
static uint32_t inN = 0;
static float inDb = -99, inPkDb = -99;         // dBFS: media e picco dell'ultimo mezzo secondo
static void inMeter(const int16_t* s, int n) {
    for (int i = 0; i < n; i++) {
        int v = s[i];
        inSq += (double)v * v;
        if (abs(v) > inPk) inPk = abs(v);
    }
    inN += n;
    if (inN >= 4000) {
        inDb = 10.0f * log10f((float)(inSq / inN) / (32768.0f * 32768.0f) + 1e-12f);
        inPkDb = 20.0f * log10f(inPk / 32768.0f + 1e-6f);
        inSq = 0; inPk = 0; inN = 0;
    }
}

static const int TLOG = 4096;
static char tl[TLOG];
static uint8_t ta[TLOG];                      // 0 ricevuto, 1 trasmesso, 2 carattere non riconosciuto, 3 prosegno
static uint32_t tlen = 0;
static uint32_t textVer = 0;                  // cambia a ogni carattere nuovo (per ridisegnare)

static uint8_t lastAttr = 0;
static void textAdd(char c, uint8_t a) {
    if (c != '\n') lastAttr = (a == 1) ? 1 : 0;
    tl[tlen % TLOG] = c;
    ta[tlen % TLOG] = a;
    tlen++;
    textVer++;
}
static char textLast() { return tlen ? tl[(tlen - 1) % TLOG] : '\n'; }
static char wordBuf[24];
static int wordLen = 0;
static uint32_t wordStart = 0;
static char dxCall[16] = "", prevCall[16] = "";   // ultimo nominativo sentito (non il mio) e quello prima
static void callsReset();
static cwactx::Ctx qc;                          // contesto del QSO in corso
static int pendingMacro = 0;                    // macro in invio (0 = testo libero), per aggiornare il contesto
static char infoLabel[8] = "";                   // etichetta in attesa del suo valore (NAME, QTH...)
static int expectVal = 0;                       // dopo NAME/QTH/RIG... la parola successiva e' il valore
static void textClear() { tlen = 0; textVer++; wordLen = 0; dxCall[0] = prevCall[0] = 0; callsReset(); cwactx::reset(qc); expectVal = 0; }

static File recF, recT;
static bool recOn = false;
static uint32_t recSamples = 0, recStartMs = 0;
static int recNum = 0;
static int16_t recBuf[1024];
static int recFill = 0;

// ---------------- riconoscimento dei nominativi ----------------
// Forma: prefisso (1-3 caratteri con almeno una lettera) + cifra + suffisso di 1-4 lettere,
// con eventuali aggiunte /P /QRP /MM o prefisso di paese (es. F/IU1OLR, IU1OLR/P).
static bool isCallsign(const char* w) {
    char b[24];
    strncpy(b, w, sizeof(b) - 1);
    b[sizeof(b) - 1] = 0;
    char* base = b;
    char* parts[4];
    int np = 0;
    for (char* t = strtok(b, "/"); t && np < 4; t = strtok(nullptr, "/")) parts[np++] = t;
    if (np == 0) return false;
    for (int i = 1; i < np; i++) if (strlen(parts[i]) > strlen(base)) base = parts[i];   // la parte piu' lunga
    if (np == 1) base = parts[0];
    int n = strlen(base);
    if (n < 3 || n > 8) return false;
    int ld = -1, digits = 0;
    for (int i = 0; i < n; i++) {
        if (!isalnum((unsigned char)base[i])) return false;
        if (isdigit((unsigned char)base[i])) { ld = i; digits++; }
    }
    if (ld < 1 || digits > 2) return false;
    int suf = n - ld - 1;
    if (suf < 1 || suf > 4) return false;
    for (int i = ld + 1; i < n; i++) if (!isalpha((unsigned char)base[i])) return false;
    int letters = 0;
    for (int i = 0; i < ld; i++) if (isalpha((unsigned char)base[i])) letters++;
    if (letters == 0 || ld > 3) return false;
    return true;
}
static bool isMyCall(const char* w) {
    if (!opCallsign[0]) return false;
    char me[16];
    copyStr(me, sizeof(me), opCallsign);
    char* sl = strchr(me, '/');
    if (sl) *sl = 0;
    return strstr(w, me) != nullptr;
}

// ---------------- nominativi: regole da operatore ----------------
//  - la parola dopo DE e' il nominativo di chi trasmette (anche se non ha la forma classica)
//  - "X DE Y" con X = il mio nominativo: Y chiama me (DX sicuro)
//  - una parola ripetuta due volte di fila e' quasi certamente un nominativo
//  - parole attaccate: "DEIK1ABC" -> DE + IK1ABC, "IK1ABCIK1ABC" -> IK1ABC ripetuto
//  - voto: vince il nominativo sentito piu' spesso; una lettera di differenza conta come lo stesso
static uint32_t dxMs = 0;
struct CallCand { char call[12]; int score; uint32_t ms; };
static const int NCAND = 8;
static CallCand cands[NCAND];
static char prevWord[24] = "", prev2Word[24] = "";
static void callsReset() {
    for (int i = 0; i < NCAND; i++) { cands[i].call[0] = 0; cands[i].score = 0; }
    prevWord[0] = prev2Word[0] = 0;
    dxCall[0] = prevCall[0] = 0;
}
// sembra un nominativo, in senso largo: 3-10 caratteri, lettere e cifre (e /), almeno una cifra e una lettera
static bool callLike(const char* w) {
    int n = strlen(w), d = 0, l = 0;
    if (n < 3 || n > 10) return false;
    for (int i = 0; i < n; i++) {
        char c = w[i];
        if (isdigit((unsigned char)c)) d++;
        else if (isalpha((unsigned char)c)) l++;
        else if (c != '/') return false;
    }
    if (!d || !l) return false;
    // numeri di rapporto e parole note non sono nominativi
    static const char* const no[] = {"5NN", "599", "579", "559", "589", "569", "73", "88", "IC705", "QMX", "5W", "10W", "TU5NN"};
    for (auto x : no) if (!strcmp(w, x)) return false;
    return true;
}
// "599", "5NN", "579"...: lettura 1-5, il resto cifre o N (la "9" si abbrevia spesso in N)
static bool isRst(const char* w) {
    if (strlen(w) != 3) return false;
    if (w[0] < '1' || w[0] > '5') return false;
    for (int i = 1; i < 3; i++) if (!isdigit((unsigned char)w[i]) && w[i] != 'N') return false;
    return true;
}
static void colorRst(uint32_t from, uint32_t to) {
    for (uint32_t p = from; p < to && p < tlen; p++) if (ta[p % TLOG] == 0) ta[p % TLOG] = 5;
    textVer++;
}
static void colorAttr(uint32_t from, uint32_t to, uint8_t attr) {
    for (uint32_t p = from; p < to && p < tlen; p++) if (ta[p % TLOG] == 0) ta[p % TLOG] = attr;
    textVer++;
}
static int hamming1(const char* a, const char* b) {      // 1 se differiscono di un solo carattere (stessa lunghezza)
    if (strlen(a) != strlen(b)) return 0;
    int d = 0;
    for (int i = 0; a[i]; i++) if (a[i] != b[i]) d++;
    return d == 1;
}
static void callVote(const char* c, int pts) {
    if (isMyCall(c)) return;
    uint32_t now = millis();
    int idx = -1;
    for (int i = 0; i < NCAND; i++) if (cands[i].call[0] && !strcmp(cands[i].call, c)) idx = i;
    if (idx < 0) {
        for (int i = 0; i < NCAND; i++) if (cands[i].call[0] && hamming1(cands[i].call, c) && cands[i].score > pts) {
            cands[i].score += pts / 2 + 1; cands[i].ms = now; idx = -2;   // probabile errore di decodifica: rinforza l'altro
        }
        if (idx == -2) goto pick;
        int worst = 0;
        for (int i = 0; i < NCAND; i++) {
            if (!cands[i].call[0]) { worst = i; break; }
            if (cands[i].score < cands[worst].score || (cands[i].score == cands[worst].score && cands[i].ms < cands[worst].ms)) worst = i;
        }
        idx = worst;
        copyStr(cands[idx].call, sizeof(cands[idx].call), c);
        cands[idx].score = 0;
    }
    cands[idx].score += pts;
    cands[idx].ms = now;
pick:
    // il migliore tra quelli sentiti negli ultimi 3 minuti
    int best = -1;
    for (int i = 0; i < NCAND; i++) {
        if (!cands[i].call[0] || now - cands[i].ms > 180000) continue;
        if (best < 0 || cands[i].score > cands[best].score || (cands[i].score == cands[best].score && cands[i].ms > cands[best].ms)) best = i;
    }
    if (best >= 0 && strcmp(dxCall, cands[best].call) != 0) {
        strcpy(prevCall, dxCall);
        copyStr(dxCall, sizeof(dxCall), cands[best].call);
        if (recOn && recT) recT.printf("{DX %s}", dxCall);
    }
    dxMs = now;
}
// correzione manuale (Fn+N): il nominativo scritto a mano vince per 3 minuti,
// cosi' il voto automatico non lo sovrascrive al primo carattere decodificato in modo diverso
static void reinforceDx(const String& sIn) {
    String s = sIn; s.trim(); s.toUpperCase();
    if (!s.length()) return;
    char c[12];
    copyStr(c, sizeof(c), s);
    int idx = -1;
    for (int i = 0; i < NCAND; i++) if (cands[i].call[0] && !strcmp(cands[i].call, c)) idx = i;
    if (idx < 0) {
        int worst = 0;
        for (int i = 0; i < NCAND; i++) {
            if (!cands[i].call[0]) { worst = i; break; }
            if (cands[i].score < cands[worst].score) worst = i;
        }
        idx = worst;
        copyStr(cands[idx].call, sizeof(cands[idx].call), c);
        cands[idx].score = 0;
    }
    cands[idx].score = 50;
    cands[idx].ms = millis();
    if (strcmp(dxCall, c) != 0) copyStr(prevCall, sizeof(prevCall), dxCall);
    copyStr(dxCall, sizeof(dxCall), c);
    dxMs = millis();
}
static void colorCall(uint32_t from, uint32_t to) {
    for (uint32_t p = from; p < to && p < tlen; p++) if (ta[p % TLOG] == 0) ta[p % TLOG] = 4;
    textVer++;
}
static void wordDone() {
    if (wordLen == 0) return;
    wordBuf[wordLen] = 0;
    int n = wordLen;
    wordLen = 0;
    char w[24];
    strcpy(w, wordBuf);
    uint32_t start = wordStart, cstart = wordStart;
    bool afterDe = !strcmp(prevWord, "DE");
    // "DEIK1ABC": DE attaccato al nominativo
    if (n > 5 && w[0] == 'D' && w[1] == 'E' && callLike(w + 2)) { memmove(w, w + 2, n - 1); n -= 2; afterDe = true; cstart = start + 2; }
    // "IK1ABCIK1ABC": nominativo ripetuto senza spazio
    bool doubled = false;
    if (n >= 6 && n % 2 == 0 && !strncmp(w, w + n / 2, n / 2)) {
        char h[12];
        memcpy(h, w, n / 2); h[n / 2] = 0;
        if (callLike(h)) { strcpy(w, h); doubled = true; }
    }
    bool repeated = callLike(w) && !strcmp(w, prevWord);
    bool glued = cstart != start;
    int pts = 0;
    if (afterDe && callLike(w)) {
        pts = 4;
        if (isMyCall(glued ? prevWord : prev2Word)) pts = 6;   // "IU1OLR DE IK1ABC": chiama me
    }
    if (doubled || repeated) pts += 3;
    if (!pts && isCallsign(w)) pts = 1;
    char nw[24];
    cwactx::norm(w, nw, sizeof(nw));
    cwactx::Kind kind = cwactx::kindOf(nw);
    bool mine = isMyCall(w);
    if (pts) {
        colorCall(cstart, tlen);
        callVote(w, pts);
        if (mine) cwactx::onMyCall(qc, afterDe); else cwactx::onOtherCall(qc, afterDe);
    } else if (mine) { colorCall(cstart, tlen); cwactx::onMyCall(qc, afterDe); }
    else if (isRst(w)) { colorRst(cstart, tlen); cwactx::onRst(qc, w); expectVal = 0; }
    else if (kind != cwactx::K_NONE) {
        colorAttr(cstart, tlen, kind == cwactx::K_INFO ? 7 : 6);
        cwactx::onKeyword(qc, kind, nw);
        expectVal = (kind == cwactx::K_INFO) ? 2 : 0;
        if (kind == cwactx::K_INFO) copyStr(infoLabel, sizeof(infoLabel), nw);
    } else if (expectVal > 0) {                           // valore di NAME / QTH / RIG ...
        if (strcmp(nw, "IS") && strcmp(nw, "=")) { colorAttr(cstart, tlen, 7); expectVal = 0; cwactx::onInfoValue(qc, infoLabel, nw); }
        cwactx::onKeyword(qc, cwactx::K_MISC, nw);
    } else if (strlen(nw) >= 2) cwactx::onKeyword(qc, cwactx::K_MISC, nw);
    copyStr(prev2Word, sizeof(prev2Word), prevWord);
    copyStr(prevWord, sizeof(prevWord), w);
}

static void addRx(const char* s, int n) {
    bool pro = false;
    if (lastAttr == 1 && textLast() != '\n') textAdd('\n', 0);   // dopo la propria trasmissione si va a capo
    for (int i = 0; i < n; i++) {
        char c = s[i];
        if (c == '<') pro = true;
        uint8_t a = pro ? 3 : (c == '*' ? 2 : 0);
        if (c == ' ' || c == '\n') wordDone();
        else {
            if (wordLen == 0) wordStart = tlen;
            if (wordLen < (int)sizeof(wordBuf) - 1) wordBuf[wordLen++] = c;
        }
        if (c == ' ' && (textLast() == ' ' || textLast() == '\n')) continue;
        textAdd(c, a);
        if (c == '>') pro = false;
        if (c != ' ') lastRxCharMs = millis();
    }
    if (recOn && recT) recT.write((const uint8_t*)s, n);
}

static uint32_t radioFreq = 0;
static int radioMode = -1;
static int radioPitch = 0;                    // Hz (0 = non ancora letto)

static bool radioModeIsCw() { return radioMode == 0x03 || radioMode == 0x07; }

// modo di ricerca del tono effettivamente usato
static int effToneMode() {
    int m = cwaToneMode;
    if (m == cwdec::Decoder::TONE_NEAR) {
        if (demoOn) return m;
        if (cwaSrc == 1) return cwdec::Decoder::TONE_AUTO;                 // microfono: si aggancia il tono piu' forte
        if (radioMode >= 0 && !radioModeIsCw()) return cwdec::Decoder::TONE_AUTO;   // radio non in CW (es. SSB)
    }
    return m;
}
static void applyDecoderSettings() {
    dec.setSens(cwaSens);
    float p = (cwaSrc == 0 && radioPitch > 0) ? radioPitch : 600;
    dec.setPitch(p);
    int m = effToneMode();
    if (m != dec.toneMode()) dec.setToneMode(m);
}

static void demoSet(bool on) {
    demoOn = on;
    if (on) {
        static char txt[220];
        const char* me = opCallsign[0] ? opCallsign : "IU1OLR";
        snprintf(txt, sizeof(txt), "CQ CQ DE IK1ABC IK1ABC K   IK1ABC DE %s %s K   %s DE IK1ABC GM TNX CALL UR RST 579 579 NAME MARIO QTH TORINO HW? %s DE IK1ABC <KN>", me, me, me, me);
        demo.fs = 8000; demo.hz = dec.pitch(); demo.wpm = 22; demo.eff = 22; demo.amp = 7000; demo.noiseAmp = 1800;
        demo.jitter = 0.06f; demo.qsbDepth = 0.3f; demo.qsbHz = 0.15f;
        demo.set(txt);
        demoStartMs = millis();
        demoDone = 0;
    }
    applyDecoderSettings();
}

static void demoPump() {
    if (!demoOn) return;
    uint32_t want = (millis() - demoStartMs) * 8;
    int guard = 0;
    while (demoDone + 256 <= want && guard++ < 16) {
        int16_t b[256];
        demo.render(b, 256);
        ringPush(b, 256);
        demoDone += 256;
    }
    if (want - demoDone > 8000) demoDone = want;     // dopo una pausa lunga non si recupera tutto
}

// ---------------- registrazione WAV ----------------
static void wavHeader(File& f, uint32_t dataBytes) {
    uint8_t h[44];
    auto w32 = [&](int o, uint32_t v) { h[o] = v; h[o + 1] = v >> 8; h[o + 2] = v >> 16; h[o + 3] = v >> 24; };
    auto w16 = [&](int o, uint16_t v) { h[o] = v; h[o + 1] = v >> 8; };
    memcpy(h, "RIFF", 4); w32(4, 36 + dataBytes); memcpy(h + 8, "WAVEfmt ", 8);
    w32(16, 16); w16(20, 1); w16(22, 1); w32(24, 8000); w32(28, 16000); w16(32, 2); w16(34, 16);
    memcpy(h + 36, "data", 4); w32(40, dataBytes);
    f.write(h, 44);
}

static void notify(const char* m, uint16_t col);
static void recFlush() {
    if (recFill > 0 && recF) recF.write((const uint8_t*)recBuf, recFill * 2);
    recFill = 0;
}
static void recStop() {
    if (!recOn) return;
    recOn = false;
    recFlush();
    if (recF) { recF.seek(0); wavHeader(recF, recSamples * 2); recF.close(); }
    if (recT) { recT.print("\n"); recT.close(); }
    char m[40];
    snprintf(m, sizeof(m), T("REC%03d salvato (%lus)", "REC%03d saved (%lus)"), recNum, (unsigned long)(recSamples / 8000));
    notify(m, TFT_GREEN);
}
static void recStart() {
    if (!sdOk) { notify(T("SD assente: niente registrazione", "No SD card: no recording"), TFT_RED); return; }
    SD.mkdir("/CWASSIST");
    char p[32];
    for (recNum = 1; recNum < 1000; recNum++) {
        snprintf(p, sizeof(p), "/CWASSIST/REC%03d.WAV", recNum);
        if (!SD.exists(p)) break;
    }
    if (recNum >= 1000) { notify(T("Troppe registrazioni sulla SD", "Too many recordings on the SD"), TFT_RED); return; }
    recF = SD.open(p, FILE_WRITE);
    if (!recF) { notify(T("Impossibile creare il file", "Cannot create the file"), TFT_RED); return; }
    wavHeader(recF, 0);
    snprintf(p, sizeof(p), "/CWASSIST/REC%03d.TXT", recNum);
    recT = SD.open(p, FILE_WRITE);
    if (recT) {
        recT.printf("CW Assist v%s  sorgente=%s  freq=%lu Hz  modo=%d  pitch=%d Hz  sens=%d  tono=%d  demo=%d\n",
                    CWA_VERSION, cwaSrc == 0 ? "IC-705" : "microfono", (unsigned long)radioFreq, radioMode, radioPitch,
                    cwaSens, cwaToneMode, demoOn ? 1 : 0);
    }
    recSamples = 0; recFill = 0;
    recStartMs = millis();
    recOn = true;
    snprintf(p, sizeof(p), T("Registro REC%03d.WAV", "Recording REC%03d.WAV"), recNum);
    notify(p, TFT_YELLOW);
}
static void recWrite(const int16_t* s, int n) {
    for (int i = 0; i < n; i++) {
        recBuf[recFill++] = s[i];
        if (recFill == 1024) recFlush();
    }
    recSamples += n;
    if (recSamples >= 8000UL * 60 * 15) recStop();       // massimo 15 minuti
}

// =====================================================================
//  RADIO (IC-705 via WiFi)
// =====================================================================
static String radioLocalErr = "";
static bool openedHere = false;           // il collegamento alla radio l'ha aperto CW Assist
static uint32_t lastPollMs = 0, lastPitchMs = 0, lastCivRx = 0;
static uint32_t audPktsPrev = 0, audRate = 0, audRateMs = 0;

static void civSend(uint8_t cmd, const uint8_t* data, int n) {
    uint8_t f[44];
    int k = 0;
    f[k++] = 0xFE; f[k++] = 0xFE; f[k++] = civAddr; f[k++] = 0xE0; f[k++] = cmd;
    for (int i = 0; i < n && k < 40; i++) f[k++] = data[i];
    f[k++] = 0xFD;
    icom705::sendCiv(f, k);
}
static uint32_t bcdToU(const uint8_t* d, int n) {
    uint32_t f = 0, mul = 1;
    for (int k = 0; k < n; k++) {
        f += (uint32_t)(d[k] & 0x0F) * mul; mul *= 10;
        f += (uint32_t)(d[k] >> 4) * mul; mul *= 10;
    }
    return f;
}
static void newFreq(uint32_t f) {
    if (radioFreq && (f > radioFreq + 1000 || f + 1000 < radioFreq)) {     // altra stazione: si va a capo
        dec.resetLetter();
        callsReset();
        cwactx::reset(qc);
        if (textLast() != '\n') textAdd('\n', 0);
    }
    radioFreq = f;
}
// =====================================================================
//  TRASMISSIONE con l'IC-705 (CI-V 0x17: la radio manipola il testo con il suo keyer)
//  - TAB arma/disarma la TX; disarmata, il Cardputer non trasmette mai
//  - testo libero + INVIO; i pezzi da 30 caratteri si mandano uno alla volta, a fine del precedente
//  - ESC ferma subito (0x17 0xFF)
//  - velocita' TX scelta dall'operatore (0x14 0x0C), non quella stimata in ricezione
// =====================================================================
bool txArmed = false;
static String txLine = "";               // riga in scrittura (anteprima)
static String txQueue = "";              // testo da trasmettere (prosegni come ^AR)
static bool txBusy = false;
static uint32_t txChunkEnd = 0, txLastEndMs = 0;
static char echoBuf[80];                 // eco del pezzo in corso: carattere e istante in cui finisce
static uint32_t echoT[80];
static int echoN = 0, echoPos = 0;
static int bkinSaved = -1;               // break-in originale della radio (da ripristinare), -1 = non toccato

static const char* txMorse(char c) {
    switch (c) {
    case '=': return "-...-";
    case '+': return ".-.-.";
    case '(': return "-.--.";
    case ')': return "-.--.-";
    default: return cwdec::morseOf(c);
    }
}
static int elemUnits(char c) {           // durata dei segni di un carattere, in punti (senza la pausa dopo)
    const char* m = txMorse(c);
    if (!m) return 0;
    int u = 0;
    for (int i = 0; m[i]; i++) u += (m[i] == '.' ? 1 : 3) + (m[i + 1] ? 1 : 0);
    return u;
}
// testo scritto -> testo per la radio: maiuscole, solo caratteri ammessi, <AR> -> ^AR
static String txSanitize(const String& in) {
    String o = "";
    for (int i = 0; i < (int)in.length(); i++) {
        char c = toupper(in[i]);
        if (c == '<') {
            int e = in.indexOf('>', i);
            if (e == i + 3) { o += '^'; o += (char)toupper(in[i + 1]); o += (char)toupper(in[i + 2]); i = e; }
            continue;
        }
        if (c == ' ' || (c != '!' && txMorse(c))) o += c;
    }
    return o;
}
static void txSetSpeed() {
    int lv = ((txWpm - 6) * 255 + 21) / 42;              // 6..48 wpm -> 0..255
    lv = constrain(lv, 0, 255);
    uint8_t d[3] = {0x0C, (uint8_t)(((lv / 1000) << 4) | (lv / 100 % 10)), (uint8_t)(((lv / 10 % 10) << 4) | (lv % 10))};
    civSend(0x14, d, 3);
}
static void txBkinReply(uint8_t v) {
    // senza break-in il comando 0x17 non manda in trasmissione: lo si attiva (semi) e poi si rimette com'era
    if (txArmed && v == 0 && bkinSaved < 0) {
        bkinSaved = 0;
        uint8_t d[2] = {0x47, 0x01};
        civSend(0x16, d, 2);
        notify(T("Break-in attivato (semi)", "Break-in enabled (semi)"), TFT_YELLOW);
    }
}
static void txAbort(bool quiet) {
    bool was = txBusy || txQueue.length();
    if (txBusy && icom705::ready()) { uint8_t ff = 0xFF; civSend(0x17, &ff, 1); }
    txQueue = "";
    txBusy = false;
    echoN = echoPos = 0;
    txLastEndMs = millis();
    if (was && !quiet) { textAdd(' ', 1); textAdd('#', 2); notify(T("TX interrotta", "TX stopped"), TFT_RED); }
}
static void txArm(bool on) {
    if (on) {
        if (!icom705::ready()) { notify(T("TX: IC-705 non collegata (Fn+C)", "TX: IC-705 not connected (Fn+C)"), TFT_RED); return; }
        if (radioMode >= 0 && !radioModeIsCw()) { notify(T("TX: metti la radio in CW", "TX: set the radio to CW"), TFT_RED); return; }
        txArmed = true;
        txSetSpeed();
        uint8_t q = 0x47;
        civSend(0x16, &q, 1);                                  // legge il break-in
        notify(T("TX ABILITATA", "TX ENABLED"), TFT_RED);
    } else {
        txAbort(true);
        txArmed = false;
        if (bkinSaved >= 0 && icom705::ready()) { uint8_t d[2] = {0x47, (uint8_t)bkinSaved}; civSend(0x16, d, 2); }
        bkinSaved = -1;
        notify(T("TX disabilitata", "TX disabled"), TFT_LIGHTGREY);
    }
}
static void txSubmit(const String& text) {
    String t = txSanitize(text);
    t.trim();
    if (!t.length()) return;
    txQueue += t;
    txQueue += ' ';
    cwactx::onTx(qc, pendingMacro);
    pendingMacro = 0;
    if (recOn && recT) recT.printf("[TX %s]", t.c_str());
}
static void txPump() {
    uint32_t now = millis();
    // eco nella chat, al ritmo della trasmissione
    while (echoPos < echoN && (int32_t)(now - echoT[echoPos]) >= 0) {
        if (lastAttr != 1 && textLast() != '\n') textAdd('\n', 0);
        char c = echoBuf[echoPos++];
        if (!(c == ' ' && textLast() == ' ')) textAdd(c, 1);
    }
    if (txBusy && (int32_t)(now - txChunkEnd) >= 0) { txBusy = false; txLastEndMs = now; }
    if (!txArmed && txQueue.length()) txQueue = "";
    if (txBusy || !txQueue.length() || !icom705::ready()) return;
    // prossimo pezzo: al massimo 30 caratteri, spezzato su uno spazio, senza tagliare un prosegno
    int len = txQueue.length(), lim = len < 30 ? len : 30;
    if (lim < len) {
        int sp = txQueue.lastIndexOf(' ', lim - 1);
        if (sp >= 8) lim = sp + 1;
        for (int i = lim - 2; i < lim; i++) if (i >= 0 && txQueue[i] == '^') { lim = i; break; }
    }
    if (lim <= 0) lim = len < 30 ? len : 30;
    String chunk = txQueue.substring(0, lim);
    txQueue.remove(0, lim);
    String sendc = chunk;
    if (!txQueue.length()) sendc.trim();                         // l'ultimo pezzo senza spazi finali
    if (!sendc.length()) return;
    civSend(0x17, (const uint8_t*)sendc.c_str(), sendc.length());
    // tempi stimati (PARIS): punto = 1200/wpm ms
    float dit = 1200.0f / txWpm;
    float t = 80;                                               // ritardo della radio
    echoN = echoPos = 0;
    for (int i = 0; i < (int)chunk.length() && echoN < 76; i++) {
        char c = chunk[i];
        if (c == ' ') { t += 4 * dit; echoBuf[echoN] = ' '; echoT[echoN++] = now + (uint32_t)t; continue; }
        if (c == '^' && i + 2 < (int)chunk.length()) {
            t += (elemUnits(chunk[i + 1]) + 1 + elemUnits(chunk[i + 2]) + 3) * dit;
            const char pro[4] = {'<', chunk[i + 1], chunk[i + 2], '>'};
            for (int q = 0; q < 4; q++) { echoBuf[echoN] = pro[q]; echoT[echoN++] = now + (uint32_t)t; }
            i += 2;
            continue;
        }
        t += (elemUnits(c) + 3) * dit;
        echoBuf[echoN] = c;
        echoT[echoN++] = now + (uint32_t)t;
    }
    txChunkEnd = now + (uint32_t)t;
    txBusy = true;
}
static bool txMuted() { return txBusy || millis() - txLastEndMs < 400; }   // il decoder non ascolta la propria TX

static void civParse(const uint8_t* b, int len) {
    int i = 0;
    while (i + 5 < len) {
        if (b[i] != 0xFE || b[i + 1] != 0xFE) { i++; continue; }
        int e = i + 2;
        while (e < len && b[e] != 0xFD) e++;
        if (e >= len) break;
        uint8_t to = b[i + 2], from = b[i + 3], cmd = b[i + 4];
        const uint8_t* d = b + i + 5;
        int dn = e - (i + 5);
        if ((to == 0xE0 || to == 0x00) && from == civAddr) {
            lastCivRx = millis();
            if ((cmd == 0x03 || cmd == 0x00) && dn >= 5) newFreq(bcdToU(d, 5));
            else if ((cmd == 0x04 || cmd == 0x01) && dn >= 1) { if (radioMode != d[0]) { radioMode = d[0]; applyDecoderSettings(); } }
            else if (cmd == 0x16 && dn >= 2 && d[0] == 0x47) txBkinReply(d[1]);
            else if (cmd == 0x14 && dn >= 3 && d[0] == 0x09) {
                int lv = (d[1] >> 4) * 1000 + (d[1] & 15) * 100 + (d[2] >> 4) * 10 + (d[2] & 15);
                int hz = 300 + (lv * 600 + 127) / 255;
                hz = (hz + 2) / 5 * 5;
                if (hz != radioPitch) { radioPitch = hz; applyDecoderSettings(); }
            }
        }
        i = e + 1;
    }
}

static void radioService() {
    uint8_t f[48];
    uint8_t len;
    while (icom705::recvCiv(f, len)) civParse(f, len);
    uint32_t now = millis();
    if (icom705::ready()) {
        if (now - lastPollMs >= 1000) {
            lastPollMs = now;
            civSend(0x03, nullptr, 0);
            civSend(0x04, nullptr, 0);
        }
        if (now - lastPitchMs >= 5000 || (radioPitch == 0 && now - lastPitchMs >= 1500)) {
            lastPitchMs = now;
            uint8_t sub = 0x09;
            civSend(0x14, &sub, 1);
        }
    }
    if (now - audRateMs >= 1000) {
        uint32_t p = icom705::g_audPkts;
        audRate = p - audPktsPrev;
        audPktsPrev = p;
        audRateMs = now;
        srcRate = srcSamples;
        srcSamples = 0;
    }
}

// =====================================================================
//  MACRO QSO (Fn+1..5) E LOG MINIMALE (Fn+L)
//  Il modo CQ (Normale/POTA/SOTA/POTA+SOTA/Contest) non si sceglie piu' a
//  mano: si ricava da cqPotaRef/cqSotaRef/cqContest (Settaggi). Contest ha
//  la precedenza su POTA/SOTA se sono compilati entrambi.
// =====================================================================
static const char* cqModeName() {
    if (cqContest) return "Contest";
    if (cqPotaRef[0] && cqSotaRef[0]) return "POTA+SOTA";
    if (cqPotaRef[0]) return "POTA";
    if (cqSotaRef[0]) return "SOTA";
    return T("Normale", "Normal");
}
static String cqModeTag() {                    // per {TAG} nella riga "CQ {TAG} CQ DE..."
    if (cqContest) return "TEST";
    String t = "";
    if (cqPotaRef[0]) t += "POTA";
    if (cqSotaRef[0]) { if (t.length()) t += " "; t += "SOTA"; }
    return t;
}
static bool cqIsNormal() { return !cqContest && !cqPotaRef[0] && !cqSotaRef[0]; }
static void notify(const char* m, uint16_t col);
// ---- modelli delle macro: /CWASSIST/macros.txt (modificabile dal PC), segnaposto in cwactx.h
static const char* const MACRO_DEF[6] = {
    "",
    "CQ {TAG} CQ DE {ME} {ME} K",
    "{DX} DE {ME} {ME} K",
    "{DX} {GREET} {HIS} UR RST {RST} {RST} {EXCH} {INFO} K",
    "{DX} TU 73 DE {ME} <SK>",
    "QRZ? DE {ME} {ME} K",
};
static char macroTpl[6][120];
static String lastTxText = "";                  // ultima macro trasmessa (su AGN si ripete identica)
static uint8_t builtInfoMask = 0;               // informazioni incluse nell'ultima macro costruita
static void loadMacros() {
    for (int i = 1; i <= 5; i++) copyStr(macroTpl[i], sizeof(macroTpl[i]), MACRO_DEF[i]);
    if (!sdOk) return;
    const char* path = "/CWASSIST/macros.txt";
    if (!SD.exists(path)) {                                   // prima volta: si crea il file con i modelli predefiniti
        SD.mkdir("/CWASSIST");
        File f = SD.open(path, FILE_WRITE);
        if (f) {
            f.print("# Macro di CW Assist (Fn+1..5). Una riga per macro: numero=testo\n");
            f.print("# Segnaposto: {ME} mio nominativo  {DX} nominativo dell'altro  {RST} rapporto che invio\n");
            f.print("#  {TAG} POTA/SOTA/TEST  {GREET} saluto uguale al suo (GM/GA/GE/GN)  {HIS} suo nome (se sentito)\n");
            f.print("#  {EXCH} riferimento POTA/SOTA o numero di serie del contest  {INFO} NAME/QTH/RIG/ANT/PWR scelti da soli\n");
            f.print("#  {NAME} {QTH} {RIG} {ANT} {PWR} {POTAREF} {SOTAREF} {SER} i dati singoli dei Settaggi CW Assist\n");
            f.print("# Un segnaposto vuoto non lascia spazi. Cancella il file per ripristinare i modelli predefiniti.\n");
            for (int i = 1; i <= 5; i++) f.printf("%d=%s\n", i, MACRO_DEF[i]);
            f.close();
        }
        return;
    }
    File f = SD.open(path, FILE_READ);
    if (!f) return;
    while (f.available()) {
        String l = f.readStringUntil('\n');
        l.trim();
        if (!l.length() || l[0] == '#') continue;
        int eq = l.indexOf('=');
        if (eq != 1) continue;
        int n = l[0] - '0';
        if (n < 1 || n > 5) continue;
        String t = l.substring(2);
        t.trim();
        if (t.length()) copyStr(macroTpl[n], sizeof(macroTpl[n]), t);
    }
    f.close();
}
// Costruisce il testo della macro n. false = manca qualcosa (err spiega cosa).
static bool buildMacro(int n, String& out, const char** err) {
    out = "";
    builtInfoMask = 0;
    if (err) *err = "";
    if (n < 1 || n > 5) return false;
    if (qc.tAgain && qc.lastMacro == n && lastTxText.length()) { out = lastTxText; return true; }   // "AGN": si ripete lo stesso testo
    cwactx::MacroVals v;
    v.me = opCallsign[0] ? opCallsign : "NOCALL";
    v.dx = dxCall;
    v.rst = cqRst;
    String tag = cqModeTag();
    v.tag = tag.c_str();
    v.greet = qc.greet;
    v.his = qc.hisName;
    char exch[32] = "";
    if (cqContest) snprintf(exch, sizeof(exch), "%03d", ::contestSerial);
    else if (cqPotaRef[0] && cqSotaRef[0]) snprintf(exch, sizeof(exch), "POTA %s SOTA %s", cqPotaRef, cqSotaRef);
    else if (cqPotaRef[0]) copyStr(exch, sizeof(exch), cqPotaRef);
    else if (cqSotaRef[0]) copyStr(exch, sizeof(exch), cqSotaRef);
    v.exch = exch;
    v.name = cqName; v.qth = cqQth; v.rig = cqRig; v.ant = cqAnt; v.pwr = cqPwr;
    v.potaRef = cqPotaRef; v.sotaRef = cqSotaRef;
    char ser[8]; snprintf(ser, sizeof(ser), "%03d", ::contestSerial);
    v.ser = ser;
    char info[100] = "";
    if (strstr(macroTpl[n], "{INFO}") || strstr(macroTpl[n], "{info}")) {
        uint8_t have = (cqName[0] ? cwactx::IB_NAME : 0) | (cqQth[0] ? cwactx::IB_QTH : 0) | (cqRig[0] ? cwactx::IB_RIG : 0) |
                       (cqAnt[0] ? cwactx::IB_ANT : 0) | (cqPwr[0] ? cwactx::IB_PWR : 0);
        uint8_t m = cwactx::infoWanted(qc, cqIsNormal(), have);
        int k = 0;
        auto add = [&](uint8_t bit, const char* lab, const char* val) {
            if (m & bit) k += snprintf(info + k, sizeof(info) - k, "%s%s %s", k ? " " : "", lab, val);
        };
        add(cwactx::IB_NAME, "NAME", cqName); add(cwactx::IB_QTH, "QTH", cqQth); add(cwactx::IB_RIG, "RIG", cqRig);
        add(cwactx::IB_ANT, "ANT", cqAnt); add(cwactx::IB_PWR, "PWR", cqPwr);
        builtInfoMask = m;
    }
    v.info = info;
    char buf[160];
    if (!cwactx::expandMacro(macroTpl[n], v, buf, sizeof(buf), err)) return false;
    out = buf;
    return true;
}
static void sendMacro(int n) {
    if (!txArmed) { notify(T("TX disabilitata: TAB per abilitare", "TX disabled: TAB to enable"), TFT_RED); return; }
    String txt;
    const char* err = "";
    if (!buildMacro(n, txt, &err)) { char m[40]; snprintf(m, sizeof(m), "Macro %d: %s", n, err); notify(m, TFT_RED); return; }
    pendingMacro = n;
    txSubmit(txt);
    pendingMacro = 0;
    cwactx::onTxInfo(qc, builtInfoMask);
    lastTxText = txt;
}

// ---- proposta della macro successiva (dal contesto del QSO) e scelta manuale (Fn+Spazio)
static int propId = 0;                    // macro proposta dal contesto
static int manualSel = 0;                 // macro scelta a mano (0 = si segue la proposta)
static uint32_t lastCtxVer = 0;
static String propText = "";              // anteprima del testo della macro attiva
static const char* propErr = "";          // se la macro attiva non si puo' costruire
static int actMacro() { return manualSel ? manualSel : propId; }
static uint32_t ctxSig(int a) {
    uint32_t h = 2166136261u ^ (uint32_t)a;
    auto mix = [&](const char* s) { for (; *s; s++) h = (h ^ (uint8_t)*s) * 16777619u; h = (h ^ 0xFF) * 16777619u; };
    mix(dxCall); mix(qc.greet); mix(cqRst); mix(cqPotaRef); mix(cqSotaRef); mix(opCallsign);
    h = (h ^ (uint32_t)(cqContest ? 1 : 0)) * 16777619u;
    h = (h ^ (uint32_t)::contestSerial) * 16777619u;
    return h;
}
static void ctxUpdate() {
    static uint32_t lastMs = 0, lastSig = 0;
    uint32_t now = millis();
    if (now - lastMs < 150) return;
    lastMs = now;
    bool txIdle = !txBusy && !txQueue.length();
    int p = cwactx::propose(qc, now, lastRxCharMs, txLastEndMs, txIdle);
    if (p != propId) { propId = p; needsRedraw = true; }
    if (qc.ver != lastCtxVer) { lastCtxVer = qc.ver; if (manualSel) { manualSel = 0; needsRedraw = true; } }
    int a = actMacro();
    uint32_t sig = ctxSig(a);
    if (sig == lastSig) return;                                 // niente di nuovo: l'anteprima resta com'e'
    lastSig = sig;
    String pt = "";
    const char* err = "";
    if (a) buildMacro(a, pt, &err);
    propText = pt; propErr = err;
    needsRedraw = true;
}
static void cycleMacro() {
    int cur = actMacro();
    manualSel = cur % 5 + 1;
    needsRedraw = true;
}
static void sendActiveMacro() {
    int a = actMacro();
    if (!a) return;
    sendMacro(a);
    manualSel = 0;
}
// riga minimale sulla SD: ora, frequenza, nominativo, RST inviato, riferimento/serie, modo.
// Volutamente senza ADIF: quando si aggancera' al Light QRP Log della Suite userà quello.
static void logQso() {
    if (!dxCall[0]) { notify(T("Nessun nominativo da loggare (Fn+N)", "No callsign to log (Fn+N)"), TFT_RED); return; }
    if (!sdOk) { notify(T("SD assente: QSO non loggato", "No SD card: QSO not logged"), TFT_RED); return; }
    SD.mkdir("/CWASSIST");
    File f = SD.open("/CWASSIST/cwa_log.txt", FILE_APPEND);
    if (!f) { notify(T("Impossibile scrivere il log", "Cannot write the log"), TFT_RED); return; }
    char ts[20] = "----------  --:--";
    if (::clockSet) {
        int Y, M, D, h, mi, s;
        ::clockNow(Y, M, D, h, mi, s);
        snprintf(ts, sizeof(ts), "%04d-%02d-%02d %02d:%02d", Y, M, D, h, mi);
    }
    char freqS[16] = "-";
    if (radioFreq) snprintf(freqS, sizeof(freqS), "%lu.%03lu", (unsigned long)(radioFreq / 1000000), (unsigned long)(radioFreq / 1000 % 1000));
    char refBuf[32] = "";
    if (cqContest) snprintf(refBuf, sizeof(refBuf), "#%03d", ::contestSerial);
    else if (cqPotaRef[0] && cqSotaRef[0]) snprintf(refBuf, sizeof(refBuf), "%s/%s", cqPotaRef, cqSotaRef);
    else if (cqPotaRef[0]) copyStr(refBuf, sizeof(refBuf), cqPotaRef);
    else if (cqSotaRef[0]) copyStr(refBuf, sizeof(refBuf), cqSotaRef);
    f.printf("%s  %7s kHz  %-10s  RST %-3s  RX %-3s  %-10s  %-8s  %-12s  %s\n", ts, freqS, dxCall, cqRst,
             qc.hisRst[0] ? qc.hisRst : "-", refBuf, qc.hisName[0] ? qc.hisName : "-", qc.hisQth[0] ? qc.hisQth : "-", cqModeName());
    f.close();
    if (cqContest) { ::contestSerial++; ::saveConfigToSD(); }
    char m[48];
    snprintf(m, sizeof(m), T("QSO loggato: %s", "QSO logged: %s"), dxCall);
    notify(m, TFT_GREEN);
    cwactx::reset(qc);                                       // prossimo QSO da zero
    lastTxText = "";
    callsReset();
    manualSel = 0;
}

static void busyMsg(const char* m, uint16_t col);
static void showWifi(const char* m) { busyMsg(m, TFT_YELLOW); }

static bool abortKey() { M5Cardputer.update(); return escPressed(); }

// rete di casa / hotspot (per il modo "stessa rete"): la piu' forte tra quelle salvate
static int wifiConnectBest() {
    int cand[MAX_WIFI], rs[MAX_WIFI], cc = 0;
    bool any = false;
    for (int i = 0; i < MAX_WIFI; i++) if (wifiSsid[i][0]) any = true;
    if (!any) return -1;
    showWifi(T("Ricerca reti WiFi...", "Scanning WiFi networks..."));
    WiFi.disconnect(true);
    delay(100);
    WiFi.mode(WIFI_STA);
    delay(100);
    int n = WiFi.scanNetworks();
    for (int i = 0; i < MAX_WIFI; i++) {
        if (!wifiSsid[i][0]) continue;
        int best = -1000;
        bool seen = n < 0;
        for (int j = 0; j < n; j++) if (WiFi.SSID(j) == String(wifiSsid[i])) { seen = true; if (WiFi.RSSI(j) > best) best = WiFi.RSSI(j); }
        if (seen) { cand[cc] = i; rs[cc] = best; cc++; }
    }
    WiFi.scanDelete();
    for (int a = 1; a < cc; a++) {
        int c0 = cand[a], r0 = rs[a], b = a - 1;
        while (b >= 0 && rs[b] < r0) { cand[b + 1] = cand[b]; rs[b + 1] = rs[b]; b--; }
        cand[b + 1] = c0; rs[b + 1] = r0;
    }
    if (cc == 0) return -3;
    for (int k = 0; k < cc; k++) {
        char m[48];
        snprintf(m, sizeof(m), "WiFi %s...", wifiSsid[cand[k]]);
        showWifi(m);
        WiFi.disconnect(true);
        delay(100);
        WiFi.mode(WIFI_STA);
        WiFi.begin(wifiSsid[cand[k]], wifiPass[cand[k]]);
        unsigned long t0 = millis();
        while (WiFi.status() != WL_CONNECTED && millis() - t0 < 12000) {
            if (abortKey()) return -2;
            delay(100);
        }
        if (WiFi.status() == WL_CONNECTED) return cand[k];
    }
    return -4;
}

static void radioConnect() {
    radioLocalErr = "";
    if (icom705::busy()) return;
    if (::radioType != RT_IC705) { radioLocalErr = T("Serve l'IC-705 (Radio: tipo)", "IC-705 required (Radio: type)"); return; }
    if (::engState != ENG_OFF) { radioLocalErr = T("Radio agganciata ai satelliti", "Radio busy with satellites"); return; }
    if (radioCfg.mode == icom705::MODE_USB) { radioLocalErr = T("USB non usabile: scegli AP o rete", "USB not usable: choose AP or LAN"); return; }
    if (!radioCfg.user[0]) { radioLocalErr = T("Manca l'utente radio (Fn+S)", "Radio user missing (Fn+S)"); return; }
    radioCfg.audio = 1;
    if (radioCfg.mode == icom705::MODE_AP && !radioCfg.ssid[0]) { radioLocalErr = T("Manca la rete del 705 (S = menu)", "705 network missing (S = menu)"); return; }
    if (radioCfg.mode == icom705::MODE_NET) {
        if (!radioCfg.ip[0]) { radioLocalErr = T("Manca l'IP della radio (S = menu)", "Radio IP missing (S = menu)"); return; }
#if FEAT_NET
        bgSyncCancel();
        ntpPending = false;
#endif
        if (WiFi.status() != WL_CONNECTED) {
            int wr = wifiConnectBest();
            if (wr < 0) {
                WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
                radioLocalErr = wr == -2 ? T("Annullato", "Cancelled") : (wr == -1 ? T("Nessuna rete WiFi salvata", "No saved WiFi network") : T("Rete di casa/hotspot non trovata", "Home network/hotspot not found"));
                return;
            }
        }
        ::radioNetWifi = true;               // a fine collegamento la suite chiude il WiFi
    }
    radioFreq = 0; radioMode = -1; radioPitch = 0;
    dec48.begin();
    icom705::setAppName("CW Assist");
    icom705::setAudioSink(audioSink);
    sinkOn = (cwaSrc == 0);
    lastPollMs = lastPitchMs = millis();
    icom705::start(radioCfg);
    openedHere = true;
}
static void txAbort(bool quiet);
static void radioDisconnect() { txAbort(true); icom705::stop(); }

static void applySource() {
    if (cwaSrc == 1) { sinkOn = false; micStart(); }
    else { micStop(); sinkOn = true; }
    applyDecoderSettings();
}

// stato della radio in una riga (con colore)
static void radioStatus(char* b, size_t n, uint16_t& col) {
    int st = icom705::g_state;
    uint32_t now = millis();
    if (cwaSrc == 1) {
        if (!micStarted) { snprintf(b, n, T("Microfono non avviato", "Microphone not started")); col = TFT_RED; return; }
        if (srcRate < 4000 && !demoOn) { snprintf(b, n, T("MIC nessun dato (%lu/s)", "MIC no data (%lu/s)"), (unsigned long)srcRate); col = TFT_RED; return; }
        snprintf(b, n, "MIC%c +%ddB liv%d pk%d", micChan == 1 ? 'R' : (micChan == 0 ? 'L' : '?'), micPga * 3, (int)inDb, (int)inPkDb);
        col = inPkDb < -50 ? TFT_YELLOW : TFT_GREEN;
        return;
    }
    if (st == icom705::ST_READY) {
        bool aud = icom705::audioReady() && now - icom705::g_audLastMs < 1500;
        if (radioFreq) {
            static const char* const mn[] = {"LSB", "USB", "AM", "CW", "RTTY", "FM", "WFM", "CW-R", "RTTY-R"};
            const char* m = (radioMode >= 0 && radioMode <= 8) ? mn[radioMode] : "";
            snprintf(b, n, "705 %lu.%03lu.%02lu %s%s", (unsigned long)(radioFreq / 1000000), (unsigned long)(radioFreq / 1000 % 1000),
                     (unsigned long)(radioFreq / 10 % 100), m, aud ? "" : " NO AUDIO");
        } else snprintf(b, n, T("705 collegata%s", "705 connected%s"), aud ? "" : " (audio...)");
        col = aud ? TFT_GREEN : TFT_YELLOW;
        return;
    }
    if (st == icom705::ST_ERROR) {
        const char* e = radioLocalErr.length() ? radioLocalErr.c_str() : icom705::errText(icom705::g_err);
        snprintf(b, n, "%s", e[0] ? e : T("Errore radio", "Radio error"));
        col = TFT_RED;
        return;
    }
    if (st == icom705::ST_IDLE && !icom705::busy()) {
        if (radioLocalErr.length()) { snprintf(b, n, "%s", radioLocalErr.c_str()); col = TFT_RED; }
        else { snprintf(b, n, T("705 non collegata (Fn+C)", "705 not connected (Fn+C)")); col = TFT_LIGHTGREY; }
        return;
    }
    snprintf(b, n, "%s", icom705::stateText(st));
    col = TFT_YELLOW;
}

// =====================================================================
//  SCHERMATE
// =====================================================================
enum Screen { SCR_START, SCR_MAIN, SCR_SET, SCR_EDIT, SCR_HELP };
Screen screen = SCR_MAIN;
bool needsRedraw = true;
static char notifyMsg[48] = "";
static uint16_t notifyCol = TFT_GREEN;
static uint32_t notifyMs = 0;
static void notify(const char* m, uint16_t col) { copyStr(notifyMsg, sizeof(notifyMsg), m); notifyCol = col; notifyMs = millis(); needsRedraw = true; }

static int battLevel = -1;
static uint32_t battMs = 0;
static void batteryTick() {
    if (battLevel < 0 ? millis() - battMs > 3000 : millis() - battMs > 20000) {
        int lv = M5.Power.getBatteryLevel();
        battLevel = (lv < 0 || lv > 100) ? -1 : lv;
        battMs = millis();
    }
}
static uint16_t battCol() { return battLevel > 50 ? TFT_GREEN : (battLevel >= 20 ? TFT_YELLOW : TFT_RED); }

static void busyMsg(const char* m, uint16_t col) {
    scr.fillRect(10, 52, 220, 30, C_BAR);
    scr.drawRect(10, 52, 220, 30, col);
    scr.setTextSize(1);
    scr.setTextColor(col, C_BAR);
    scr.drawCentreString(m, 120, 63);
    uiForce = true;
    uiPresentTick();
    if (extUp && extEnabled && extNative) {
        extLcd.fillRect(20, 100, 280, 40, C_BAR);
        extLcd.drawRect(20, 100, 280, 40, col);
        extLcd.setTextSize(2);
        extLcd.setTextColor(col, C_BAR);
        extLcd.drawCentreString(m, 160, 112);
        extLcd.setTextSize(1);
    }
}

// ---------------- impaginazione del testo (a capo sulle parole) ----------------
static int wrapText(int cols, int rows, WLine* out) {
    uint32_t end = tlen;
    uint32_t span = (uint32_t)cols * rows * 2;
    if (span > TLOG) span = TLOG;
    uint32_t start = end > span ? end - span : 0;
    int head = 0, count = 0;
    WLine cur; cur.n = 0;
    auto emit = [&](const WLine& l) {
        int idx = (head + count) % rows;
        if (count < rows) count++; else head = (head + 1) % rows;
        out[idx] = l;
    };
    for (uint32_t p = start; p < end; p++) {
        char ch = tl[p % TLOG];
        uint8_t a = ta[p % TLOG];
        if (ch == '\n') { emit(cur); cur.n = 0; continue; }
        if (ch == ' ' && cur.n == 0) continue;
        if (cur.n < cols) { cur.c[cur.n] = ch; cur.a[cur.n] = a; cur.n++; continue; }
        if (ch == ' ') { emit(cur); cur.n = 0; continue; }
        int k = -1;
        for (int i = cur.n - 1; i > 0; i--) if (cur.c[i] == ' ') { k = i; break; }
        WLine nx; nx.n = 0;
        if (k > 0) {
            for (int i = k + 1; i < cur.n; i++) { nx.c[nx.n] = cur.c[i]; nx.a[nx.n] = cur.a[i]; nx.n++; }
            cur.n = k;
        }
        emit(cur);
        cur = nx;
        cur.c[cur.n] = ch; cur.a[cur.n] = a; cur.n++;
    }
    emit(cur);
    // in ordine, dalla piu' vecchia
    WLine tmp[12];
    for (int i = 0; i < count; i++) tmp[i] = out[(head + i) % rows];
    for (int i = 0; i < count; i++) out[i] = tmp[i];
    return count;
}
static uint16_t attrCol(uint8_t a) { return a == 1 ? C_TX : (a == 2 ? C_UNK : (a == 3 ? C_PRO : (a == 4 ? C_CALL : (a == 5 ? C_RST : (a == 6 ? C_KW : (a == 7 ? C_INFO : C_RX)))))); }
static void drawLine(LovyanGFX& g, int x, int y, float sz, const WLine& l) {
    int cw = (int)(6 * sz);
    g.setTextSize(sz);
    int i = 0;
    while (i < l.n) {
        int j = i;
        while (j < l.n && l.a[j] == l.a[i]) j++;
        char buf[41];
        memcpy(buf, l.c + i, j - i);
        buf[j - i] = 0;
        g.setTextColor(attrCol(l.a[i]), C_BG);
        g.setCursor(x + i * cw, y);
        g.print(buf);
        i = j;
    }
    g.setTextSize(1);
}

// ---------------- schermata principale: schermo interno ----------------
static const char* toneModeName(int m, bool shortName) {
    if (m == cwdec::Decoder::TONE_FIXED) return shortName ? T("fisso", "fixed") : T("fissa", "fixed");
    if (m == cwdec::Decoder::TONE_AUTO) return shortName ? "auto" : T("automatica", "automatic");
    return shortName ? T("vicino", "near") : T("vicino al pitch", "near the pitch");
}
static bool wpmValid() { return lastRxCharMs && millis() - lastRxCharMs < 20000; }

static void drawLevelBar(LovyanGFX& g, int x, int y, int w, int h) {
    float lo = dec.noiseDb() - 6.0f;
    float hi = dec.peakDb() + 3.0f;
    if (hi < lo + 20.0f) hi = lo + 20.0f;
    auto px = [&](float db) { int v = (int)((db - lo) / (hi - lo) * (w - 2)); return v < 0 ? 0 : (v > w - 2 ? w - 2 : v); };
    g.fillRect(x, y, w, h, C_BG);
    g.drawRect(x, y, w, h, dec.squelched() ? 0x8000 : C_DIM);
    int lv = px(dec.levelDb());
    g.fillRect(x + 1, y + 1, lv, h - 2, dec.keyDown() ? TFT_GREEN : 0x52AA);
    float thrDb = dec.noiseDb() + 20.0f * log10f(1.0f + (powf(10.0f, (dec.peakDb() - dec.noiseDb()) / 20.0f) - 1.0f) * (0.62f - 0.04f * (cwaSens - 1)));
    int tx = px(thrDb);
    g.drawFastVLine(x + 1 + tx, y + 1, h - 2, TFT_YELLOW);
    g.drawFastVLine(x + 1 + px(dec.noiseDb()), y + 1, h - 2, TFT_DARKGREY);
}

// riga di scrittura (anteprima di cio' che si trasmette): giallo se la TX e' armata, grigio se no
static void drawInputLine(LovyanGFX& g, int x, int y, float sz, int cols) {
    int cw = (int)(6 * sz);
    g.setTextSize(sz);
    uint16_t pc = txArmed ? TFT_RED : C_DIM;
    g.setTextColor(pc, C_BG);
    g.setCursor(x, y);
    g.print(">");
    int room = cols - 2;
    String shown = txLine;
    if ((int)shown.length() > room - 1) shown = shown.substring(shown.length() - (room - 1));
    g.setTextColor(txArmed ? TFT_YELLOW : TFT_LIGHTGREY, C_BG);
    g.setCursor(x + 2 * cw, y);
    g.print(shown);
    int used = shown.length();
    g.setCursor(x + (2 + used) * cw, y);
    g.print(((millis() / 400) & 1) ? "_" : " ");                 // il cursore lampeggia sovrascrivendo la cella, senza cancellare
    used++;
    int endCol = 2 + used;                                        // prima colonna libera
    if (!txLine.length() && !txBusy && !txQueue.length() && actMacro() && used < room) {      // macro proposta / scelta
        const char* gs = propText.length() ? propText.c_str() : propErr;
        String q = String(propText.length() ? "" : "(") + gs + (propText.length() ? "" : ")");
        int xs = x + (2 + used) * cw;
        int avail = (g.width() - xs) / 6;                          // in corpo 1 per vedere la macro intera
        if (avail < 4) avail = 4;
        if ((int)q.length() > avail) q = q.substring(0, avail - 2) + "..";
        g.setTextSize(1);
        g.setTextColor(propText.length() ? (manualSel ? C_KW : (uint16_t)0x9CD3) : (uint16_t)0xF800, C_BG);
        g.setCursor(xs, y + ((int)(8 * sz) - 8) / 2);
        g.print(q);
        g.setTextSize(sz);
        endCol += (q.length() * 6 + cw - 1) / cw;
    } else if (!txLine.length() && (txBusy || txQueue.length()) && used < room) {      // in coda / in trasmissione
        String q = txQueue.length() ? txQueue : String("...");
        q.replace("^", "");
        if ((int)q.length() > room - used) q = q.substring(0, room - used);
        g.setTextColor(0x8A00, C_BG);
        g.setCursor(x + (2 + used) * cw, y);
        g.print(q);
        endCol += q.length();
    }
    int ex = x + endCol * cw;                                     // coda rimasta da una scritta piu' lunga
    int gw = g.width();
    if (ex < gw) g.fillRect(ex, y, gw - ex, (int)(8 * sz), C_BG);
    g.setTextSize(1);
}

static void drawMain() {
    char b[48];
    uint16_t col;
    scr.fillScreen(C_BG);
    // riga di stato
    radioStatus(b, sizeof(b), col);
    scr.setTextSize(1);
    scr.setTextColor(col, C_BG);
    scr.setCursor(2, 2);
    b[(recOn || txArmed) ? 22 : 30] = 0;
    scr.print(b);
    if (txArmed) {
        bool blink = txBusy && ((millis() / 250) & 1);
        snprintf(b, sizeof(b), "TX%d", txWpm);
        scr.fillRect(150, 0, 40, 11, blink ? TFT_WHITE : TFT_RED);
        scr.setTextColor(blink ? TFT_RED : TFT_WHITE, blink ? TFT_WHITE : TFT_RED);
        scr.setCursor(152, 2);
        scr.print(b);
        if (recOn) { scr.setTextColor(TFT_RED, C_BG); scr.setCursor(194, 2); scr.print("R"); }
    } else if (recOn) {
        uint32_t s = (millis() - recStartMs) / 1000;
        snprintf(b, sizeof(b), "REC%02lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60));
        scr.setTextColor((millis() / 500) & 1 ? TFT_RED : 0x8000, C_BG);
        scr.setCursor(144, 2);
        scr.print(b);
    }
    if (demoOn && !recOn) { scr.setTextColor(TFT_MAGENTA, C_BG); scr.setCursor(168, 2); scr.print("DEMO"); }
    if (battLevel >= 0) {
        snprintf(b, sizeof(b), "%d%%", battLevel);
        scr.setTextColor(battCol(), C_BG);
        scr.setCursor(238 - strlen(b) * 6, 2);
        scr.print(b);
    }
    // velocita', tono, sensibilita', livello
    bool ok = wpmValid();
    snprintf(b, sizeof(b), ok ? "%2d" : "--", (int)(dec.wpm() + 0.5f));
    scr.setTextSize(2);
    scr.setTextColor(ok ? TFT_CYAN : C_DIM, C_BG);
    scr.setCursor(2, 13);
    scr.print(b);
    scr.setTextSize(1);
    scr.setTextColor(TFT_LIGHTGREY, C_BG);
    scr.setCursor(28, 13); scr.print("wpm");
    snprintf(b, sizeof(b), "S%d", cwaSens);
    scr.setTextColor(TFT_YELLOW, C_BG);
    scr.setCursor(28, 22); scr.print(b);
    snprintf(b, sizeof(b), "%dHz", (int)(dec.toneHz() + 0.5f));
    scr.setTextColor(TFT_WHITE, C_BG);
    scr.setCursor(50, 13); scr.print(b);
    scr.setTextColor(TFT_LIGHTGREY, C_BG);
    scr.setCursor(50, 22); scr.print(toneModeName(dec.toneMode(), true));
    snprintf(b, sizeof(b), "%ddB", (int)dec.snrDb());
    scr.setTextColor(dec.squelched() ? C_DIM : TFT_GREEN, C_BG);
    scr.setCursor(92, 13); scr.print(b);
    snprintf(b, sizeof(b), "%.6s", dec.partial());
    scr.setTextColor(TFT_ORANGE, C_BG);
    scr.setCursor(92, 22); scr.print(b);
    drawLevelBar(scr, 132, 13, 106, 15);
    scr.drawFastHLine(0, 30, 240, 0x2104);
    // testo
    float sz = cwaText == 0 ? 2.0f : 1.5f;
    int cols = cwaText == 0 ? 20 : 26, rows = cwaText == 0 ? 5 : 7, lh = cwaText == 0 ? 18 : 13;
    WLine L[12];
    int nl = wrapText(cols, rows - 1, L);
    for (int i = 0; i < nl; i++) drawLine(scr, 2, 33 + i * lh, sz, L[i]);
    drawInputLine(scr, 2, 33 + (rows - 1) * lh, sz, cols);
    // riga dei tasti o messaggio
    if (notifyMsg[0] && millis() - notifyMs < 2500) {
        scr.setTextColor(notifyCol, C_BG);
        scr.setCursor(3, 125);
        scr.print(notifyMsg);
    } else {
        // riga dei tasti ridotta all'essenziale: il resto e' nella pagina di aiuto (?)
        char hb[40];
        int am = actMacro();
        if (txBusy || txQueue.length()) drawHint(T("ESC ferma la TX", "ESC stops TX"));
        else if (am && !txLine.length()) {
            if (txArmed) snprintf(hb, sizeof(hb), T("INVIO=macro %d  Fn+Spazio", "ENTER=macro %d  Fn+Space"), am);
            else snprintf(hb, sizeof(hb), T("TAB=TX poi INVIO: macro %d", "TAB=TX then ENTER: macro %d"), am);
            drawHint(hb);
        }
        else if (qc.qSent73) drawHint(T("Fn+L registra il QSO", "Fn+L logs the QSO"));
        else if (txArmed) drawHint(T("INVIO trasmette  TAB spegne TX", "ENTER sends  TAB turns TX off"));
        else if (recOn) drawHint(T("Fn+R ferma la registrazione", "Fn+R stops recording"));
        else if (demoOn) drawHint(T("ESC ferma la demo  Fn+H aiuto", "ESC stops the demo  Fn+H help"));
        else drawHint(T("TAB TX  Fn+H aiuto  ESC menu", "TAB TX  Fn+H help  ESC menu"));
        if (dxCall[0]) {
            scr.setTextColor(C_CALL, C_BG);
            snprintf(b, sizeof(b), "DX %s", dxCall);
            scr.setCursor(238 - strlen(b) * 6, 125);
            scr.print(b);
        }
    }
}

// ---------------- schermata principale: display esterno 320x240 ----------------
static char exStatus[48], exRight[16], exWpm[8], exTone[24], exMode[24], exSnr[16], exPart[12];
static uint32_t exLineHash[10];
static uint32_t exGraphMs = 0;
static int exTextMode = -1;
static void extCacheReset() {
    exStatus[0] = exRight[0] = exWpm[0] = exTone[0] = exMode[0] = exSnr[0] = exPart[0] = 1;   // valori impossibili
    exStatus[1] = exRight[1] = exWpm[1] = exTone[1] = exMode[1] = exSnr[1] = exPart[1] = 0;
    for (int i = 0; i < 10; i++) exLineHash[i] = 0xFFFFFFFF;
    exTextMode = -1;
}
// scrive un campo solo se e' cambiato
static void exField(char* cache, size_t cn, const char* s, int x, int y, int w, int h, float sz, uint16_t col, uint16_t bg, uint16_t* lastCol) {
    if (strcmp(cache, s) == 0 && (!lastCol || *lastCol == col)) return;
    bool first = (cache[0] == 1 && cache[1] == 0);       // primo disegno dopo extCacheReset(): si pulisce il riquadro una volta
    copyStr(cache, cn, s);
    if (lastCol) *lastCol = col;
    if (first) extLcd.fillRect(x, y, w, h, bg);
    extLcd.setTextSize(sz);
    extLcd.setTextColor(col, bg);
    extLcd.setCursor(x, y + 1);
    extLcd.print(s);
    int used = extLcd.textWidth(s);
    if (used < w) extLcd.fillRect(x + used, y, w - used, h, bg);      // solo la coda del testo piu' lungo di prima
    extLcd.setTextSize(1);
}

static void drawGraphExt() {
    const int W = 320, H = 60;
    gSpr.fillSprite(C_BG);
    uint32_t hc = dec.histCount;
    const int STEP = 3;                                       // 3 passi (9 ms) per pixel: circa 2,9 s
    int minV = 255, maxV = 0;
    for (int x = 0; x < W; x++) {
        long i0 = (long)hc - 1 - (long)(W - 1 - x) * STEP;
        if (i0 < 0 || hc - i0 > (uint32_t)cwdec::Decoder::HIST - STEP) continue;
        for (int s = 0; s < STEP; s++) {
            const auto& p = dec.hist[(i0 - s) % cwdec::Decoder::HIST];
            if (p.noise < minV) minV = p.noise;
            if (p.env > maxV) maxV = p.env;
        }
    }
    if (maxV <= minV) { gSpr.pushSprite(&extLcd, 0, 64); return; }
    minV -= 12;
    if (maxV < minV + 40) maxV = minV + 40;
    maxV += 6;
    auto yOf = [&](int v) { int y = H - 6 - (v - minV) * (H - 8) / (maxV - minV); return y < 0 ? 0 : (y > H - 6 ? H - 6 : y); };
    int py = -1;
    for (int x = 0; x < W; x++) {
        long i0 = (long)hc - 1 - (long)(W - 1 - x) * STEP;
        if (i0 < 0 || hc - i0 > (uint32_t)cwdec::Decoder::HIST - STEP) continue;
        int e = 0, thr = 0, nz = 0, key = 0;
        for (int s = 0; s < STEP; s++) {
            const auto& p = dec.hist[(i0 - s) % cwdec::Decoder::HIST];
            if (p.env > e) e = p.env;
            thr = p.thr; nz = p.noise;
            key |= p.key;
        }
        if (key) gSpr.fillRect(x, H - 4, 1, 4, TFT_GREEN);
        gSpr.drawPixel(x, yOf(nz), TFT_DARKGREY);
        gSpr.drawPixel(x, yOf(thr), TFT_YELLOW);
        int y = yOf(e);
        if (py < 0) py = y;
        gSpr.drawFastVLine(x, y < py ? y : py, abs(y - py) + 1, 0x07FF);
        py = y;
    }
    gSpr.pushSprite(&extLcd, 0, 64);
}

static void drawMainExt() {
    if (!extUp || !extEnabled) return;
    static uint16_t stCol = 0, wpmCol = 0, snrCol = 0;
    char b[48];
    uint16_t col;
    radioStatus(b, sizeof(b), col);
    b[22] = 0;
    exField(exStatus, sizeof(exStatus), b, 0, 0, 266, 20, 2, col, C_BAR, &stCol);
    char r[16] = "";
    uint16_t rc = TFT_WHITE;
    if (txArmed) { snprintf(r, sizeof(r), "TX%d", txWpm); rc = (txBusy && ((millis() / 250) & 1)) ? TFT_WHITE : TFT_RED; }
    else if (recOn) { uint32_t s = (millis() - recStartMs) / 1000; snprintf(r, sizeof(r), "R%02lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60)); rc = TFT_RED; }
    else if (demoOn) { strcpy(r, "DEMO"); rc = TFT_MAGENTA; }
    else if (battLevel >= 0) { snprintf(r, sizeof(r), "%3d%%", battLevel); rc = battCol(); }
    static uint16_t rCol = 0;
    exField(exRight, sizeof(exRight), r, 266, 0, 54, 20, 1.5f, rc, C_BAR, &rCol);

    bool ok = wpmValid();
    snprintf(b, sizeof(b), ok ? "%2d" : "--", (int)(dec.wpm() + 0.5f));
    exField(exWpm, sizeof(exWpm), b, 6, 24, 52, 34, 4, ok ? TFT_CYAN : C_DIM, C_BG, &wpmCol);
    static bool lbl = false;
    if (!lbl || exTextMode < 0) { extLcd.setTextSize(1.5f); extLcd.setTextColor(TFT_LIGHTGREY, C_BG); extLcd.setCursor(60, 44); extLcd.print("WPM"); extLcd.setTextSize(1); lbl = true; }
    snprintf(b, sizeof(b), "%dHz S%d", (int)(dec.toneHz() + 0.5f), cwaSens);
    exField(exTone, sizeof(exTone), b, 100, 24, 122, 18, 2, TFT_WHITE, C_BG);
    if (dxCall[0]) snprintf(b, sizeof(b), "DX %.9s", dxCall);
    else snprintf(b, sizeof(b), "%s", toneModeName(dec.toneMode(), true));
    static uint16_t mCol = 0;
    exField(exMode, sizeof(exMode), b, 100, 44, 124, 18, 2, dxCall[0] ? C_CALL : TFT_YELLOW, C_BG, &mCol);
    snprintf(b, sizeof(b), "%d dB", (int)dec.snrDb());
    exField(exSnr, sizeof(exSnr), b, 226, 24, 94, 18, 2, dec.squelched() ? C_DIM : TFT_GREEN, C_BG, &snrCol);
    snprintf(b, sizeof(b), "%.7s", dec.partial());
    exField(exPart, sizeof(exPart), b, 226, 44, 94, 18, 2, TFT_ORANGE, C_BG);

    // Barra di livello (al posto del grafico: libera spazio per piu' righe di testo)
    drawLevelBar(extLcd, 10, 66, 300, 16);

    // testo
    const int TXT_Y0 = 88;
    int cols = cwaText == 0 ? 26 : 35, rows = cwaText == 0 ? 5 : 7, lh = cwaText == 0 ? 18 : 13;
    float sz = cwaText == 0 ? 2.0f : 1.5f;
    if (exTextMode != cwaText) {
        exTextMode = cwaText;
        extLcd.fillRect(0, 84, 320, 196 - 84, C_BG);
        extLcd.drawFastHLine(0, 85, 320, 0x2104);
        for (int i = 0; i < 10; i++) exLineHash[i] = 0xFFFFFFFF;
    }
    WLine L[12];
    int nl = wrapText(cols, rows, L);
    for (int i = 0; i < rows; i++) {
        uint32_t h = 2166136261u;
        if (i < nl) for (int k = 0; k < L[i].n; k++) h = ((h ^ (uint8_t)L[i].c[k]) * 16777619u ^ L[i].a[k]) * 16777619u;
        else h = 1;
        if (h == exLineHash[i]) continue;
        exLineHash[i] = h;
        int y = TXT_Y0 + i * lh;
        if (i < nl) {
            drawLine(extLcd, 4, y, sz, L[i]);
            int ex = 4 + L[i].n * (int)(6 * sz);
            if (ex < 320) extLcd.fillRect(ex, y, 320 - ex, lh, C_BG);
        } else extLcd.fillRect(0, y, 320, lh, C_BG);
    }
    // riga di scrittura
    static uint32_t inHash = 0;
    uint32_t h = 2166136261u;
    String key = txLine + "|" + txQueue + "|" + propText + "|" + String(actMacro()) + (manualSel ? "m" : "p") + (txArmed ? "A" : "a") + (txBusy ? "B" : "b") + (((millis() / 400) & 1) ? "1" : "0");
    for (int k = 0; k < (int)key.length(); k++) h = (h ^ (uint8_t)key[k]) * 16777619u;
    int inY = TXT_Y0 + rows * lh + 2;
    if (h != inHash || exTextMode < 0) {
        inHash = h;
        extLcd.drawFastHLine(0, inY - 2, 320, txArmed ? 0x8000 : 0x2104);
        drawInputLine(extLcd, 4, inY, sz, cols);
    }
    // riga fissa con le funzioni utili durante il QSO (sopra alla fascia dei suggerimenti contestuali)
    if (exTextMode < 0 || exLineHash[9] != 0xC0FFEEu) {
        exLineHash[9] = 0xC0FFEEu;
        extLcd.fillRect(0, 214, 320, 11, C_BG);
        extLcd.setTextSize(1);
        extLcd.setTextColor(TFT_LIGHTGREY, C_BG);
        extLcd.setCursor(6, 215);
        extLcd.print(T("Fn+N correggi DX   Fn+L registra QSO   Fn+1..5 macro", "Fn+N fix DX   Fn+L log QSO   Fn+1..5 macro"));
    }
}

// ---------------- impostazioni ----------------
enum { S_SRC, S_SENS, S_TONE, S_WPM, S_TXWPM, S_MICG, S_TEXT, S_AUTOCON, S_CONTEST, S_RST, S_POTAREF, S_SOTAREF, S_NAME, S_QTH, S_RIG, S_ANT, S_PWR, S_CONNECT, S_N };
static int setPos = 0, setTop = 0;

static void settingRow(int id, char* name, char* val) {
    name[0] = val[0] = 0;
    switch (id) {
    case S_SRC: strcpy(name, T("Sorgente audio", "Audio source")); strcpy(val, cwaSrc == 0 ? "IC-705 WiFi" : T("Microfono", "Microphone")); break;
    case S_SENS: strcpy(name, T("Sensibilita'", "Sensitivity")); sprintf(val, "%d", cwaSens); break;
    case S_TONE: strcpy(name, T("Ricerca tono", "Tone search")); strcpy(val, toneModeName(cwaToneMode, false)); break;
    case S_WPM: strcpy(name, T("Velocita' iniziale", "Initial speed")); sprintf(val, "%d wpm", cwaWpm); break;
    case S_TXWPM: strcpy(name, T("Velocita' TX", "TX speed")); sprintf(val, "%d wpm", txWpm); break;
    case S_MICG: strcpy(name, T("Guadagno microfono", "Mic gain")); sprintf(val, "+%d dB", micPga * 3); break;
    case S_TEXT: strcpy(name, T("Testo", "Text")); strcpy(val, cwaText == 0 ? T("grande", "large") : T("piccolo", "small")); break;
    case S_AUTOCON: strcpy(name, T("Collega all'ingresso", "Connect on entry")); strcpy(val, cwaAutoConn ? T("SI", "YES") : "NO"); break;
    case S_CONTEST: strcpy(name, "Contest"); strcpy(val, cqContest ? T("SI", "YES") : "NO"); break;
    case S_RST: strcpy(name, T("RST da inviare", "RST to send")); snprintf(val, 18, "%s", cqRst); break;
    case S_POTAREF: strcpy(name, T("Rif. POTA", "POTA ref.")); snprintf(val, 18, "%s", cqPotaRef[0] ? cqPotaRef : T("(da inserire)", "(not set)")); break;
    case S_SOTAREF: strcpy(name, T("Rif. SOTA", "SOTA ref.")); snprintf(val, 18, "%s", cqSotaRef[0] ? cqSotaRef : T("(da inserire)", "(not set)")); break;
    case S_NAME: strcpy(name, T("Nome (OP)", "Name (OP)")); snprintf(val, 18, "%s", cqName[0] ? cqName : T("(da inserire)", "(not set)")); break;
    case S_QTH: strcpy(name, T("QTH (citta')", "QTH (city)")); snprintf(val, 18, "%s", cqQth[0] ? cqQth : T("(da inserire)", "(not set)")); break;
    case S_RIG: strcpy(name, "Rig"); snprintf(val, 18, "%s", cqRig[0] ? cqRig : T("(da inserire)", "(not set)")); break;
    case S_ANT: strcpy(name, "Antenna"); snprintf(val, 18, "%s", cqAnt[0] ? cqAnt : T("(da inserire)", "(not set)")); break;
    case S_PWR: strcpy(name, T("Potenza", "Power")); snprintf(val, 18, "%s", cqPwr[0] ? cqPwr : T("(da inserire)", "(not set)")); break;
    default: strcpy(name, icom705::busy() ? T("[ SCOLLEGA RADIO ]", "[ DISCONNECT RADIO ]") : T("[ COLLEGA RADIO ]", "[ CONNECT RADIO ]")); break;
    }
}
static bool settingUnused(int id) {
    (void)id;
    return false;                                 // POTA/SOTA/Contest sono sempre visibili e indipendenti
}

static uint32_t settingsStatusSig() {
    char b[48];
    uint16_t col;
    radioStatus(b, sizeof(b), col);
    uint32_t h = 2166136261u;
    for (const char* p = b; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
    h = (h ^ col) * 16777619u;
    h = (h ^ (icom705::busy() ? 1u : 0u)) * 16777619u;
    return h;
}
// Prima era solo uno specchio (piccola copia) del pannello interno: sul display esterno
// 320x240 restava minuscola. Ora e' disegnata nativamente, a tutto schermo come Main/Help.
static void drawSettingsExt() {
    if (!extUp || !extEnabled) return;
    extLcd.fillScreen(C_BG);
    extLcd.fillRect(0, 0, 320, 26, C_BAR);
    extLcd.setTextSize(2);
    extLcd.setTextColor(C_TITLE, C_BAR);
    extLcd.setCursor(6, 4);
    extLcd.print(T("CW Assist - impostazioni", "CW Assist - settings"));
    extLcd.setTextSize(1);
    extLcd.setTextColor(C_DIM, C_BAR);
    extLcd.setCursor(280, 9);
    extLcd.print("v" CWA_VERSION);

    const int ROWS = 8, ROWH = 24;
    char name[32], val[24];
    for (int k = 0; k < ROWS; k++) {
        int i = setTop + k;
        if (i >= S_N) break;
        settingRow(i, name, val);
        int y = 32 + k * ROWH;
        bool sel = setPos == i;
        if (sel) extLcd.fillRect(0, y - 3, 320, ROWH, TFT_GREEN);
        uint16_t bg = sel ? TFT_GREEN : C_BG;
        extLcd.setTextSize(1.7f);
        extLcd.setTextColor(sel ? TFT_BLACK : (settingUnused(i) ? C_DIM : TFT_WHITE), bg);
        extLcd.setCursor(8, y);
        extLcd.print(name);
        extLcd.setTextColor(sel ? TFT_BLACK : TFT_CYAN, bg);
        int vw = extLcd.textWidth(val);
        extLcd.setCursor(312 - vw, y);
        extLcd.print(val);
    }
    extLcd.setTextSize(1);
    extLcd.setTextColor(TFT_DARKGREY, C_BG);
    if (setTop > 0) { extLcd.setCursor(304, 28); extLcd.print("^"); }
    if (setTop + ROWS < S_N) { extLcd.setCursor(304, 224); extLcd.print("v"); }
}

static void drawSettings() {
    extBeginNative(SCR_SET);
    drawSettingsExt();
    scr.fillScreen(C_BG);
    scr.setTextSize(1);
    scr.setTextColor(C_TITLE, C_BG);
    scr.setCursor(4, 3);
    scr.print(T("CW Assist - impostazioni", "CW Assist - settings"));
    scr.setTextColor(C_DIM, C_BG);
    scr.setCursor(196, 3);
    scr.print("v" CWA_VERSION);
    const int ROWS = 6, ROWH = 15;
    char name[32], val[24];
    for (int k = 0; k < ROWS; k++) {
        int i = setTop + k;
        if (i >= S_N) break;
        settingRow(i, name, val);
        int y = 16 + k * ROWH;
        bool sel = setPos == i;
        if (sel) scr.fillRect(2, y - 1, 222, ROWH, TFT_GREEN);
        uint16_t bg = sel ? TFT_GREEN : C_BG;
        scr.setTextSize(1.25f);
        scr.setTextColor(sel ? TFT_BLACK : (settingUnused(i) ? C_DIM : TFT_WHITE), bg);
        scr.setCursor(6, y + 1);
        scr.print(name);
        scr.setTextColor(sel ? TFT_BLACK : TFT_CYAN, bg);
        int vw = scr.textWidth(val);
        scr.setCursor(222 - vw, y + 1);
        scr.print(val);
    }
    scr.setTextSize(1);
    scr.setTextColor(TFT_DARKGREY, C_BG);
    if (setTop > 0) { scr.setCursor(230, 16); scr.print("^"); }
    if (setTop + ROWS < S_N) { scr.setCursor(230, 92); scr.print("v"); }
    char b[48];
    uint16_t col;
    radioStatus(b, sizeof(b), col);
    b[38] = 0;
    scr.setTextColor(col, C_BG);
    scr.setCursor(4, 108);
    scr.print(b);
    if (!sdOk) { scr.setTextColor(TFT_RED, C_BG); scr.setCursor(4, 116); scr.print(T("SD assente: nulla verra' salvato", "No SD card: nothing will be saved")); }
    int id = setPos;
    if (id == S_RST || id == S_POTAREF || id == S_SOTAREF || (id >= S_NAME && id <= S_PWR)) drawHint(T(K_UP K_DN " voce  INVIO modifica  ESC esce", K_UP K_DN " item  ENTER edit  ESC exit"));
    else if (id == S_CONNECT) drawHint(T(K_UP K_DN " voce  INVIO collega/scollega  ESC", K_UP K_DN " item  ENTER connect/disconnect  ESC"));
    else drawHint(T(K_UP K_DN " voce  " K_LF K_RT " valore  ESC esce", K_UP K_DN " item  " K_LF K_RT " value  ESC exit"));
}

// ---------------- modifica di un testo ----------------
static char editBuf[64];
static char* editDst = nullptr;
static size_t editMax = 0;
static bool editUpper = false;
static const char* editTitle = "";

static bool editIsDx = false;
static Screen editReturn = SCR_SET;
static void startEdit(const char* title, char* dst, size_t sz, bool upper) {
    editTitle = title; editDst = dst; editMax = sz - 1; editUpper = upper;
    editIsDx = false; editReturn = SCR_SET;
    copyStr(editBuf, sizeof(editBuf), dst);
    screen = SCR_EDIT;
    needsRedraw = true;
}
static void startEditDx() {
    startEdit(T("Correggi nominativo DX", "Fix DX callsign"), dxCall, sizeof(dxCall), true);
    editIsDx = true;
    editReturn = SCR_MAIN;
}
static void drawEdit() {
    extBeginMirror();
    scr.fillScreen(C_BG);
    scr.setTextSize(1.5f);
    scr.setTextColor(C_TITLE, C_BG);
    scr.setCursor(6, 8);
    scr.print(editTitle);
    scr.drawRect(4, 40, 232, 26, TFT_DARKGREY);
    scr.setTextColor(TFT_WHITE, C_BG);
    int len = strlen(editBuf);
    const char* s = editBuf;
    if (len > 24) s = editBuf + len - 24;              // mostra la parte finale
    scr.setCursor(8, 46);
    scr.print(s);
    if ((millis() / 400) & 1) scr.print("_");
    scr.setTextSize(1);
    scr.setTextColor(TFT_DARKGREY, C_BG);
    scr.setCursor(8, 74);
    scr.printf(T("%d/%d caratteri", "%d/%d characters"), len, (int)editMax);
    drawHint(T("INVIO conferma  DEL cancella  ESC annulla", "ENTER confirm  DEL delete  ESC cancel"));
}

// ---------------- schermata iniziale ----------------
static const uint32_t START_TIMEOUT_MS = 6000;
static int startSel = 0;
static uint32_t startMs = 0;
static int startLastLeft = -1;          // ultimo conto alla rovescia disegnato (si ridisegna solo quando cambia il secondo)
static void drawStartExt() {
    if (!extUp || !extEnabled) return;
    extLcd.fillScreen(C_BG);
    extLcd.fillRect(0, 0, 320, 30, C_BAR);
    extLcd.setTextSize(2.5f);
    extLcd.setTextColor(C_TITLE, C_BAR);
    extLcd.setCursor(8, 5);
    extLcd.print("CW Assist v" CWA_VERSION);
    extLcd.setTextSize(1.5f);
    extLcd.setTextColor(C_DIM, C_BG);
    extLcd.setCursor(8, 40);
    extLcd.print("IU1OLR");
    const char* items[2] = {T("Ricezione CW", "CW receive"), T("Impostazioni", "Settings")};
    for (int i = 0; i < 2; i++) {
        int y = 86 + i * 40;
        bool sel = startSel == i;
        if (sel) extLcd.fillRect(16, y - 4, 288, 32, TFT_GREEN);
        extLcd.setTextSize(2.5f);
        extLcd.setTextColor(sel ? TFT_BLACK : TFT_WHITE, sel ? TFT_GREEN : C_BG);
        extLcd.setCursor(32, y);
        extLcd.print(items[i]);
    }
    uint32_t el = millis() - startMs;
    uint32_t left = el < START_TIMEOUT_MS ? (START_TIMEOUT_MS - el + 999) / 1000 : 0;
    extLcd.fillRect(0, 180, 320, 16, C_BG);
    extLcd.setTextSize(1.5f);
    extLcd.setTextColor(TFT_DARKGREY, C_BG);
    extLcd.setCursor(8, 180);
    extLcd.printf(T("Ricezione automatica in %lus", "Auto receive in %lus"), (unsigned long)left);
}
static void drawStart() {
    extBeginNative(SCR_START);
    drawStartExt();
    scr.setTextWrap(false);
    scr.fillScreen(C_BG);
    scr.setTextSize(1.5f);
    scr.setTextColor(C_TITLE, C_BG);
    scr.setCursor(6, 6);
    scr.print("CW Assist v" CWA_VERSION);
    scr.setTextSize(1);
    scr.setTextColor(C_DIM, C_BG);
    scr.setCursor(6, 24);
    scr.print("IU1OLR");
    const char* items[2] = {T("Ricezione CW", "CW receive"), T("Impostazioni", "Settings")};
    for (int i = 0; i < 2; i++) {
        int y = 52 + i * 20;
        bool sel = startSel == i;
        if (sel) scr.fillRect(16, y - 2, 208, 16, TFT_GREEN);
        scr.setTextColor(sel ? TFT_BLACK : TFT_WHITE, sel ? TFT_GREEN : C_BG);
        scr.setCursor(26, y + 1);
        scr.print(items[i]);
    }
    uint32_t el = millis() - startMs;
    uint32_t left = el < START_TIMEOUT_MS ? (START_TIMEOUT_MS - el + 999) / 1000 : 0;
    scr.setTextColor(TFT_DARKGREY, C_BG);
    scr.setCursor(6, 112);
    scr.printf(T("Ricezione automatica in %lus", "Auto receive in %lus"), (unsigned long)left);
    drawHint(T(K_UP K_DN " scegli  INVIO conferma", K_UP K_DN " choose  ENTER confirm"));
}
static void handleStartInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (millis() - startMs >= START_TIMEOUT_MS) { screen = SCR_MAIN; needsRedraw = true; return; }
    if (!(kb.isChange() && kb.isPressed())) return;
    auto st = kb.keysState();
    if (st.fn) { screen = SCR_MAIN; needsRedraw = true; handleMainInput(); return; }   // Fn: scorciatoia diretta
    if (escPressed()) { wantExit = true; needsRedraw = true; return; }
    if (kb.isKeyPressed(';') || kb.isKeyPressed('.')) { startSel = 1 - startSel; needsRedraw = true; return; }
    if (kb.isKeyPressed(KEY_ENTER)) {
        if (startSel == 0) screen = SCR_MAIN;
        else { setPos = 0; setTop = 0; screen = SCR_SET; }
        needsRedraw = true;
    }
}

// ---------------- pagina di aiuto: tutti i tasti ----------------
static void drawHelpExt() {
    if (!extUp || !extEnabled) return;
    extLcd.fillScreen(C_BG);
    extLcd.fillRect(0, 0, 320, 26, C_BAR);
    extLcd.setTextSize(2);
    extLcd.setTextColor(C_TITLE, C_BAR);
    extLcd.setCursor(6, 4);
    extLcd.print(T("Tasti CW Assist v" CWA_VERSION, "CW Assist keys v" CWA_VERSION));
    struct K { const char* k; const char* d; };
    static const K keys[] = {
        {"TAB", "TX on/off"}, {T("INVIO", "ENTER"), T("trasm./prop.", "send/sugg.")}, {"ESC", T("ferma/esce", "stop/exit")}, {K_UP K_DN, T("vel. TX", "TX speed")},
        {K_LF K_RT, T("sensib. RX", "RX sens.")}, {"Q", "QRS PSE"}, {"N", T("correggi DX", "fix DX")}, {"1..5", "macro QSO"},
        {"L", "log QSO"}, {"C", T("collega 705", "connect 705")}, {"T", T("ricerca tono", "tone search")},
        {"W", T("azzera vel. RX", "reset RX speed")}, {"M", T("705/microfono", "705/microphone")}, {"R", T("registra WAV", "record WAV")}, {"D", "demo CW"},
        {"Z/X", T("testo/cancella", "text/clear")}, {"S", T("impostazioni", "settings")}, {T("Spazio", "Space"), T("cambia macro", "change macro")},
    };
    const int N = sizeof(keys) / sizeof(keys[0]);
    const int ROWS = (N + 1) / 2;
    for (int i = 0; i < N; i++) {
        int col = i / ROWS, row = i % ROWS;
        int x = 8 + col * 156, y = 36 + row * 16;
        drawHintAt(extLcd, x, y, 1.25f, keys[i].k, TFT_YELLOW);
        extLcd.setTextSize(1.25f);
        extLcd.setTextColor(TFT_WHITE, C_BG);
        extLcd.setCursor(x + 50, y);
        extLcd.print(keys[i].d);
    }
    extLcd.setTextSize(1);
    extLcd.setTextColor(C_CALL, C_BG);
    extLcd.setCursor(8, 36 + ROWS * 16 + 6);
    extLcd.print(T("<AR> prosegno  Fn+tasto (tranne TAB/INVIO/ESC)", "<AR> prosign  Fn+key (except TAB/ENTER/ESC)"));
}
static void drawHelp() {
    extBeginNative(SCR_HELP);
    drawHelpExt();
    scr.setTextWrap(false);
    scr.fillScreen(C_BG);
    scr.setTextSize(1);
    scr.setTextColor(C_TITLE, C_BG);
    scr.setCursor(2, 1);
    scr.print(T("Tasti CW Assist v" CWA_VERSION, "CW Assist keys v" CWA_VERSION));
    struct K { const char* k; const char* d; };
    static const K keys[] = {
        {"TAB", "TX on/off"}, {T("INVIO", "ENTER"), T("trasm./prop.", "send/sugg.")}, {"ESC", T("ferma/esce", "stop/exit")}, {K_UP K_DN, T("vel. TX", "TX speed")},
        {K_LF K_RT, T("sensib. RX", "RX sens.")}, {"Q", "QRS PSE"}, {"N", T("correggi DX", "fix DX")}, {"1..5", "macro QSO"},
        {"L", "log QSO"}, {"C", T("collega 705", "connect 705")}, {"T", T("ricerca tono", "tone search")},
        {"W", T("azzera vel. RX", "reset RX speed")}, {"M", T("705/microfono", "705/microphone")}, {"R", T("registra WAV", "record WAV")}, {"D", "demo CW"},
        {"Z/X", T("testo/cancella", "text/clear")}, {"S", T("impostazioni", "settings")}, {T("Spazio", "Space"), T("cambia macro", "change macro")},
    };
    const int N = sizeof(keys) / sizeof(keys[0]);
    const int ROWS = (N + 1) / 2;
    for (int i = 0; i < N; i++) {
        int col = i / ROWS, row = i % ROWS;
        int x = 2 + col * 122, y = 11 + row * 10;
        drawHintAt(scr, x, y, 1, keys[i].k, TFT_YELLOW);
        scr.setTextColor(TFT_WHITE, C_BG);
        scr.setCursor(x + 38, y);
        scr.print(keys[i].d);
    }
    scr.setTextColor(C_CALL, C_BG);
    scr.setCursor(2, 11 + ROWS * 10 + 2);
    scr.print(T("<AR> prosegno  Fn+tasto (tranne TAB/INVIO/ESC)", "<AR> prosign  Fn+key (except TAB/ENTER/ESC)"));
    drawHint(T("Un tasto: chiude", "Any key: close"));
    char d[24];
    snprintf(d, sizeof(d), "%s %uk/%uk", scrp == &scrCan ? (scrCan.getColorDepth() == 8 ? "CN8" : "CNV") : "DIR", (unsigned)(ESP.getFreeHeap() / 1024), (unsigned)(ESP.getMaxAllocHeap() / 1024));
    scr.setTextColor(C_DIM, C_BG);
    scr.setCursor(238 - (int)strlen(d) * 6, 125);
    scr.print(d);
}
static bool helpArmed = false;        // true quando tutti i tasti sono stati rilasciati almeno una volta
static void handleHelpInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!kb.isPressed()) { helpArmed = true; return; }     // tutti i tasti rilasciati: pronto a richiudersi
    if (helpArmed && kb.isChange()) { helpArmed = false; screen = SCR_MAIN; needsRedraw = true; }
}

// =====================================================================
//  INPUT
// =====================================================================
// Tasti: le lettere scrivono il testo da trasmettere; i comandi sono Fn + tasto.
static void handleMainInput() {
    auto& kb = M5Cardputer.Keyboard;
    static std::string prevWord;
    if (!kb.isChange()) return;
    auto st = kb.keysState();
    std::string w(st.word.begin(), st.word.end());
    std::string newc;
    for (char c : w) if (prevWord.find(c) == std::string::npos) newc += c;   // solo i tasti appena premuti
    prevWord = w;
    if (!kb.isPressed()) return;

    if (escPressed()) {
        if (txBusy || txQueue.length()) txAbort(false);
        else if (txLine.length()) txLine = "";
        else if (manualSel) manualSel = 0;
        else if (recOn) recStop();
        else if (demoOn) { demoSet(false); notify(T("Demo finita", "Demo finished"), TFT_LIGHTGREY); }
        else wantExit = true;                                  // niente da fermare: si torna al menu
        needsRedraw = true;
        return;
    }
    if (st.fn) {
        // ---- comandi
        if (kb.isKeyPressed(',')) { cwaSens = constrain(cwaSens - 1, 1, 9); dec.setSens(cwaSens); }
        else if (kb.isKeyPressed('/')) { cwaSens = constrain(cwaSens + 1, 1, 9); dec.setSens(cwaSens); }
        else if (kb.isKeyPressed(';') || kb.isKeyPressed('.')) {
            txWpm = constrain(txWpm + (kb.isKeyPressed(';') ? 1 : -1), 6, 48);
            if (txArmed) txSetSpeed();
            ::saveConfigToSD();
            char m[32]; snprintf(m, sizeof(m), T("Velocita' TX %d wpm", "TX speed %d wpm"), txWpm); notify(m, TFT_YELLOW);
        }
        else if (kb.isKeyPressed(KEY_BACKSPACE) || kb.isKeyPressed('x')) { textClear(); notify(T("Testo cancellato", "Text cleared"), TFT_LIGHTGREY); }
        else if (kb.isKeyPressed('t')) {
            cwaToneMode = (cwaToneMode + 1) % 3;
            applyDecoderSettings();
            char m[40]; snprintf(m, sizeof(m), T("Ricerca tono: %s", "Tone search: %s"), toneModeName(cwaToneMode, false)); notify(m, TFT_YELLOW);
        }
        else if (kb.isKeyPressed('c')) {
            if (cwaSrc == 1 && !icom705::busy()) { ::saveConfigToSD(); radioConnect(); }
            else if (icom705::busy()) { radioDisconnect(); notify(T("Radio scollegata", "Radio disconnected"), TFT_LIGHTGREY); }
            else { ::saveConfigToSD(); radioConnect(); }
        }
        else if (kb.isKeyPressed('m')) {
            cwaSrc = 1 - cwaSrc;
            applySource();
            notify(cwaSrc == 0 ? T("Sorgente: IC-705 WiFi", "Source: IC-705 WiFi") : T("Sorgente: microfono", "Source: microphone"), TFT_YELLOW);
        }
        else if (kb.isKeyPressed('d')) { demoSet(!demoOn); notify(demoOn ? T("Demo: CW sintetico 22 wpm", "Demo: synthetic CW 22 wpm") : T("Demo finita", "Demo finished"), TFT_MAGENTA); }
        else if (kb.isKeyPressed('r')) { if (recOn) recStop(); else recStart(); }
        else if (kb.isKeyPressed('z')) cwaText = 1 - cwaText;
        else if (kb.isKeyPressed('i')) {
            if (cwaSrc == 1) {
                micInput = 1 - micInput;
                micGainDirty = true;
                notify(micInput ? T("Ingresso: microfono digitale", "Input: digital microphone") : T("Ingresso: microfono analogico", "Input: analog microphone"), TFT_YELLOW);
            }
        }
        else if (kb.isKeyPressed('w')) { dec.setWpm(cwaWpm); notify(T("Velocita' RX azzerata", "RX speed reset"), TFT_LIGHTGREY); }
        else if (kb.isKeyPressed('q')) {                         // macro: chiede di rallentare
            if (txArmed) txSubmit("QRS PSE"); else notify(T("TX disabilitata: TAB per abilitare", "TX disabled: TAB to enable"), TFT_RED);
        }
        else if (kb.isKeyPressed('s')) { setPos = 0; setTop = 0; screen = SCR_SET; }
        else if (kb.isKeyPressed('h')) { screen = SCR_HELP; helpArmed = false; }
        else if (kb.isKeyPressed('n')) startEditDx();
        else if (kb.isKeyPressed('l')) logQso();
        else if (kb.isKeyPressed(' ')) cycleMacro();
        else if (kb.isKeyPressed('1')) sendMacro(1);
        else if (kb.isKeyPressed('2')) sendMacro(2);
        else if (kb.isKeyPressed('3')) sendMacro(3);
        else if (kb.isKeyPressed('4')) sendMacro(4);
        else if (kb.isKeyPressed('5')) sendMacro(5);
        needsRedraw = true;
        return;
    }
    // ---- scrittura
    if (st.tab) { txArm(!txArmed); needsRedraw = true; return; }
    if (st.enter) {
        if (!txLine.length()) { sendActiveMacro(); needsRedraw = true; return; }
        if (!txArmed) { notify(T("TX disabilitata: TAB per abilitare", "TX disabled: TAB to enable"), TFT_RED); return; }
        txSubmit(txLine);
        txLine = "";
        needsRedraw = true;
        return;
    }
    if (kb.isKeyPressed(KEY_BACKSPACE)) { if (txLine.length()) txLine.remove(txLine.length() - 1); needsRedraw = true; return; }
    for (char c : newc) {
        if (c == '`' || c == '~') continue;
        c = toupper(c);
        bool ok = c == ' ' || c == '<' || c == '>' || (c != '!' && txMorse(c));
        if (ok && txLine.length() < 60) txLine += c;
    }
    needsRedraw = true;
}

static void handleSettingsInput() {
    auto& kb = M5Cardputer.Keyboard;
    int d = keyRepeatDir();
    if (d != 0) {
        bool first = lastRepeatWasFirst;
        switch (setPos) {
        case S_SRC: if (first) { cwaSrc = 1 - cwaSrc; applySource(); } break;
        case S_SENS: cwaSens = constrain(cwaSens + d, 1, 9); break;
        case S_TONE: if (first) cwaToneMode = (cwaToneMode + (d > 0 ? 1 : 2)) % 3; break;
        case S_WPM: cwaWpm = constrain(cwaWpm + d, 5, 50); break;
        case S_TXWPM: txWpm = constrain(txWpm + d, 6, 48); if (txArmed) txSetSpeed(); break;
        case S_MICG: micPga = constrain(micPga + d, 0, 10); micGainDirty = true; break;
        case S_TEXT: if (first) cwaText = 1 - cwaText; break;
        case S_AUTOCON: if (first) cwaAutoConn = !cwaAutoConn; break;
        case S_CONTEST: if (first) cqContest = !cqContest; break;
        default: break;
        }
        applyDecoderSettings();
        needsRedraw = true;
    }
    if (!(kb.isChange() && kb.isPressed())) return;
    if (escPressed()) {
        ::saveConfigToSD();
        applyDecoderSettings();
        screen = SCR_MAIN;
        needsRedraw = true;
        return;
    }
    bool moved = false;
    if (kb.isKeyPressed(';')) { setPos = (setPos + S_N - 1) % S_N; moved = true; }
    else if (kb.isKeyPressed('.')) { setPos = (setPos + 1) % S_N; moved = true; }
    if (moved) {
        if (setPos < setTop) setTop = setPos;
        if (setPos > setTop + 5) setTop = setPos - 5;
        needsRedraw = true;
        return;
    }
    if (kb.isKeyPressed(KEY_ENTER)) {
        switch (setPos) {
        case S_RST: startEdit(T("RST da inviare", "RST to send"), cqRst, sizeof(cqRst), true); break;
        case S_POTAREF: startEdit(T("Rif. POTA", "POTA ref."), cqPotaRef, sizeof(cqPotaRef), true); break;
        case S_SOTAREF: startEdit(T("Rif. SOTA", "SOTA ref."), cqSotaRef, sizeof(cqSotaRef), true); break;
        case S_NAME: startEdit(T("Nome (OP)", "Name (OP)"), cqName, sizeof(cqName), true); break;
        case S_QTH: startEdit(T("QTH (citta')", "QTH (city)"), cqQth, sizeof(cqQth), true); break;
        case S_RIG: startEdit("Rig", cqRig, sizeof(cqRig), true); break;
        case S_ANT: startEdit("Antenna", cqAnt, sizeof(cqAnt), true); break;
        case S_PWR: startEdit(T("Potenza (es. 5W)", "Power (e.g. 5W)"), cqPwr, sizeof(cqPwr), true); break;
        case S_CONNECT:
            if (icom705::busy()) radioDisconnect();
            else { ::saveConfigToSD(); if (cwaSrc != 0) { cwaSrc = 0; applySource(); } radioConnect(); }
            break;
        default: break;
        }
        needsRedraw = true;
    }
}

static void handleEditInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;
    if (escPressed()) { screen = editReturn; needsRedraw = true; return; }
    if (kb.isKeyPressed(KEY_ENTER)) {
        String s = editBuf;
        s.trim();
        if (editIsDx) reinforceDx(s);
        else { copyStr(editDst, editMax + 1, s); ::saveConfigToSD(); }
        screen = editReturn;
        needsRedraw = true;
        return;
    }
    if (kb.isKeyPressed(KEY_BACKSPACE)) {
        size_t l = strlen(editBuf);
        if (l) editBuf[l - 1] = 0;
        needsRedraw = true;
        return;
    }
    char c = typedChar();
    if (c >= 32 && c < 127) {
        if (editUpper) c = toupper(c);
        size_t l = strlen(editBuf);
        if (l < editMax && l < sizeof(editBuf) - 1) { editBuf[l] = c; editBuf[l + 1] = 0; }
        needsRedraw = true;
    }
}

// =====================================================================
//  INGRESSO, CICLO E USCITA (chiamati dalla suite)
// =====================================================================
static void leave();

void enter() {
    wantExit = false;
    cwactx::reset(qc); manualSel = 0; propId = 0; expectVal = 0; lastTxText = "";
    loadMacros();
    // tutta l'interfaccia di CW Assist si disegna su una tela 240x135 (niente sfarfallio)
    if (scrCan.getBuffer() == nullptr) {
        scrCan.setColorDepth(16);
        scrCan.setPsram(false);
        scrCan.createSprite(240, 135);
        if (scrCan.getBuffer() == nullptr) {             // 64 KB di blocco unico non disponibili: ne bastano 32 a 8 bit
            scrCan.setColorDepth(8);
            scrCan.createSprite(240, 135);
        }
        canvasMadeHere = scrCan.getBuffer() != nullptr;
    }
    if (scrCan.getBuffer() != nullptr) scrp = &scrCan;
    else { scrp = &M5.Display; startLastLeft = -2; }                 // nessuna tela: si disegna direttamente (si vedra' lo sfarfallio)
    if (extEnabled && extUp && !gSpr.getBuffer()) { gSpr.setColorDepth(8); gSpr.setPsram(false); gSpr.createSprite(320, 60); }   // 8 bit: meta' della RAM
    extNative = false;
    if (extEnabled && extUp) extFrame();
    extCacheReset();
    uiForce = true;

    M5.Speaker.end();                       // il microfono usa lo stesso I2S dell'altoparlante
    if (!decInit) { dec.begin(8000, 600, cwaWpm); decInit = true; }
    screen = SCR_START;
    startSel = 0;
    startMs = millis();
    needsRedraw = true;
    applySource();
    icom705::setAudioSink(audioSink);

    // radio: serve l'IC-705 con la sessione audio aperta
    if (cwaSrc == 0 && ::radioType == RT_IC705 && ::engState == ENG_OFF) {
        if (icom705::busy() && !icom705::g_cfg.audio) {
            // collegata dalla suite senza audio: si riapre con l'audio (all'uscita resta collegata)
            busyMsg(T("Riapro la 705 con l'audio...", "Reopening the 705 with audio..."), TFT_YELLOW);
            icom705::stop();
            uint32_t t0 = millis();
            while (icom705::busy() && millis() - t0 < 5000) delay(20);
            if (!icom705::busy()) { radioConnect(); openedHere = false; }
        } else if (icom705::busy()) {
            openedHere = false;                // gia' collegata con l'audio
        } else if (cwaAutoConn && radioCfg.user[0]) {
            busyMsg(T("Collegamento alla radio...", "Connecting to the radio..."), TFT_YELLOW);
            radioConnect();
        }
        lastPollMs = lastPitchMs = millis();
    }
    needsRedraw = true;
}

static void leave() {
    if (txArmed) txArm(false);
    txAbort(true);
    if (recOn) recStop();
    if (demoOn) demoSet(false);
    micStop();
    sinkOn = false;
    icom705::setAudioSink(nullptr);
    radioCfg.audio = 0;                      // la suite si ricollega senza audio
    if (openedHere && icom705::busy()) { delay(150); icom705::stop(); }
    openedHere = false;
    icom705::setAppName("705-Sat");
    ::radioReadyMillis = 0;                  // la suite riprende la radio da capo (se e' ancora collegata)
    gSpr.deleteSprite();
    extNative = false;
    if (!extEnabled) scrp = &M5.Display;                      // senza display esterno le altre schermate disegnano direttamente
    if (canvasMadeHere && !extEnabled) scrCan.deleteSprite();
    canvasMadeHere = false;
    M5.Speaker.begin();
    M5.Speaker.setVolume(volumeLevel);
    ::lastActivityMillis = millis();
    ::currentAppState = LAUNCHER;
    ::needsRedraw = true;
    uiForce = true;
}

void tick() {
    batteryTick();
    if (::engState == ENG_OFF) radioService();
    demoPump();
    micGainTick();

    // ---- audio -> decoder (e registrazione)
    int16_t blk[512];
    int n, guard = 0;
    while (guard++ < 12 && (n = ringPop(blk, 512)) > 0) {
        dec.process(blk, n);
        inMeter(blk, n);
        srcSamples += n;
        if (recOn) recWrite(blk, n);
    }
    char t[64];
    int k = dec.read(t, sizeof(t));
    if (k > 0 && !txMuted()) addRx(t, k);
    txPump();
    ctxUpdate();
    if (txArmed && !icom705::ready()) { txArmed = false; bkinSaved = -1; txAbort(true); notify(T("TX disabilitata: radio scollegata", "TX disabled: radio disconnected"), TFT_RED); }

    // ---- schermate
    static uint32_t lastDraw = 0;
    switch (screen) {
    case SCR_START: {
        handleStartInput();
        if (wantExit) break;
        uint32_t el = millis() - startMs;
        int left = el < START_TIMEOUT_MS ? (int)((START_TIMEOUT_MS - el + 999) / 1000) : 0;
        if (screen == SCR_START && (needsRedraw || left != startLastLeft)) { startLastLeft = left; drawStart(); needsRedraw = false; }
        break;
    }
    case SCR_MAIN:
        handleMainInput();
        if (wantExit) break;
        if (screen == SCR_MAIN && (needsRedraw || millis() - lastDraw >= 100)) {
            extBeginNative(SCR_MAIN);
            drawMain();
            drawMainExt();
            needsRedraw = false;
            lastDraw = millis();
        }
        break;
    case SCR_SET: {
        handleSettingsInput();
        // la pagina cambia solo se cambia la riga di stato della radio (o si tocca un valore)
        static uint32_t lastSetSig = 0;
        uint32_t sg = settingsStatusSig();
        if (screen == SCR_SET && (needsRedraw || sg != lastSetSig)) { lastSetSig = sg; drawSettings(); needsRedraw = false; lastDraw = millis(); }
        break;
    }
    case SCR_EDIT: {
        handleEditInput();
        static int lastEditPh = -1;                        // il cursore lampeggia: si ridisegna a ogni cambio di fase
        int ph = (millis() / 400) & 1;
        if (screen == SCR_EDIT && (needsRedraw || ph != lastEditPh)) { lastEditPh = ph; drawEdit(); needsRedraw = false; lastDraw = millis(); }
        break;
    }
    case SCR_HELP:
        handleHelpInput();
        if (screen == SCR_HELP && needsRedraw) { drawHelp(); needsRedraw = false; lastDraw = millis(); }
        break;
    }
    if (wantExit) { wantExit = false; leave(); return; }
    ::uiPresentTick();
}

#undef scr
}  // namespace cwa
