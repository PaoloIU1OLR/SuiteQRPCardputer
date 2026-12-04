// =====================================================================
//  OLR SUITE QRP  -  M5Stack Cardputer / Cardputer ADV
//  Light QRP Log (ADIF) | CW Trainer | Loop Magnetica | CW Assist
// =====================================================================
//  SCELTA DEL FIRMWARE DA COMPILARE
//  Togli le due barre davanti a UNA sola riga per ottenere un firmware
//  dedicato. Con tutte le righe commentate si ottiene la suite completa.
// =====================================================================
//#define BUILD_LOG      // solo Log QSO + DX Cluster + POTA/SOTA (con WiFi)
//#define BUILD_CW       // solo CW Trainer (senza WiFi)
//#define BUILD_LOOP     // solo comando Loop Magnetica (senza WiFi)
//#define BUILD_SAT      // solo satelliti + radio IC-705 (con WiFi)
//#define BUILD_NOCW     // tutto tranne il CW Trainer (per convivere con altri FW)

#if defined(BUILD_NOCW)
  #define FEAT_LOG 1
  #define FEAT_CW 0
  #define FEAT_LOOP 1
  #define FEAT_SAT 1
  #define APP_NAME "OLR SUITE NOCW"
#elif defined(BUILD_LOG)
  #define FEAT_LOG 1
  #define FEAT_CW 0
  #define FEAT_LOOP 0
  #define FEAT_SAT 0
  #define APP_NAME "OLR LOG"
#elif defined(BUILD_CW)
  #define FEAT_LOG 0
  #define FEAT_CW 1
  #define FEAT_LOOP 0
  #define FEAT_SAT 0
  #define APP_NAME "OLR CW TRAINER"
#elif defined(BUILD_LOOP)
  #define FEAT_LOG 0
  #define FEAT_CW 0
  #define FEAT_LOOP 1
  #define FEAT_SAT 0
  #define APP_NAME "OLR LOOP"
#elif defined(BUILD_SAT)
  #define FEAT_LOG 0
  #define FEAT_CW 0
  #define FEAT_LOOP 0
  #define FEAT_SAT 1
  #define APP_NAME "OLR SAT"
#else
  #define FEAT_LOG 1
  #define FEAT_CW 1
  #define FEAT_LOOP 1
  #define FEAT_SAT 1
  #define FEAT_CWA 1          // CW Assist (decoder CW + TX via CAT), solo nella suite completa
  #define APP_NAME "OLR SUITE QRP"
#endif
#ifndef FEAT_CWA
  #define FEAT_CWA 0
#endif
#if FEAT_CWA && !FEAT_SAT
  #error "CW Assist richiede la parte radio (FEAT_SAT)"
#endif

// Parti comuni, dedotte dalle precedenti:
#define FEAT_NET   (FEAT_LOG || FEAT_SAT)     // WiFi, reti salvate, ora via internet, aggiornamento in background
#define FEAT_RADIO FEAT_SAT                    // collegamento all'IC-705 (servizio comune: in futuro usabile anche dal Log)

#include <M5Cardputer.h>
#include "i18n.h"           // v2.9: lingua italiano/inglese, T("it","en")
#include <SD.h>
#include <SPI.h>
#if FEAT_SAT
#include "sgp4lite.h"       // calcolo delle orbite (stessa cartella)
#include "icom705.h"        // collegamento all'IC-705 (stessa cartella)
#include "qmx.h"            // collegamento alla QRP Labs QMX (CAT Kenwood via USB)
#endif

// =====================================================================
//  DISPLAY ESTERNO ILI9341 2.8" (320x240) - specchio dello schermo principale
//  Cablaggio: CS=G5 DC=G6 RST=G3 MOSI=G14 SCK=G40 (condiviso con la SD), VCC/LED=5V OUT
//  Tutta l'interfaccia disegna su SCR: il display del Cardputer, oppure (con il display
//  esterno attivo) una tela 240x135 che uiPresentTick() copia su entrambi gli schermi,
//  solo nelle fasce che sono cambiate.
// =====================================================================
#include <lgfx/v1/panel/Panel_LCD.hpp>

struct Panel_ILI9341 : public lgfx::Panel_LCD {
    Panel_ILI9341(void) { _cfg.memory_width = _cfg.panel_width = 240; _cfg.memory_height = _cfg.panel_height = 320; }
protected:
    const uint8_t* getInitCommands(uint8_t listno) const override {
        static constexpr uint8_t list0[] = {
            0xCF, 3, 0x00,0xC1,0x30,
            0xED, 4, 0x64,0x03,0x12,0x81,
            0xE8, 3, 0x85,0x00,0x78,
            0xCB, 5, 0x39,0x2C,0x00,0x34,0x02,
            0xF7, 1, 0x20,
            0xEA, 2, 0x00,0x00,
            0xC0, 1, 0x23,
            0xC1, 1, 0x10,
            0xC5, 2, 0x3E,0x28,
            0xC7, 1, 0x86,
            0xB1, 2, 0x00,0x18,
            0xB6, 3, 0x08,0x82,0x27,
            0xF2, 1, 0x00,
            0x26, 1, 0x01,
            0xE0,15, 0x0F,0x31,0x2B,0x0C,0x0E,0x08,0x4E,0xF1,0x37,0x07,0x10,0x03,0x0E,0x09,0x00,
            0xE1,15, 0x00,0x0E,0x14,0x03,0x11,0x07,0x31,0xC1,0x48,0x08,0x0F,0x0C,0x31,0x36,0x0F,
            0x20, 0,
            0x13, 0,
            0x29, 0,
            0x11, 0 + CMD_INIT_DELAY, 120,
            0xFF,0xFF,
        };
        return listno == 0 ? list0 : nullptr;
    }
};

class ExtTFT : public lgfx::LGFX_Device {
    Panel_ILI9341 _panel;
    lgfx::Bus_SPI _bus;
public:
    ExtTFT() {
        { auto c = _bus.config();
          c.spi_host = SPI2_HOST; c.spi_mode = 0;
          c.freq_write = 40000000; c.freq_read = 16000000;
          c.spi_3wire = true; c.use_lock = true; c.dma_channel = SPI_DMA_CH_AUTO;
          c.pin_sclk = 40; c.pin_mosi = 14; c.pin_miso = 39; c.pin_dc = 6;     // MISO=39 come la SD: il bus resta identico
          _bus.config(c); _panel.setBus(&_bus); }
        { auto p = _panel.config();
          p.pin_cs = 5; p.pin_rst = 3; p.pin_busy = -1;
          p.panel_width = 240; p.panel_height = 320;
          p.offset_x = 0; p.offset_y = 0; p.offset_rotation = 0;
          p.readable = false; p.invert = false; p.rgb_order = false;
          p.dlen_16bit = false; p.bus_shared = true;
          _panel.config(p); }
        setPanel(&_panel);
    }
    // Applica i parametri del pannello in funzione del modello scelto nei Settaggi
    // (extModel). Il modello 0 e' quello originale, gia' testato e funzionante:
    // i suoi valori restano identici a prima, cosi' chi non tocca l'impostazione
    // non nota alcuna differenza. Il modello 1 (Area512) va tarato sul campo:
    // i valori qui sotto sono solo un punto di partenza, da correggere provando
    // sul display reale (vedi commento su rotationForModel()).
    void applyModel(int model) {
        auto p = _panel.config();
        if (model == 1) {              // Area512: rgb_order confermato dall'utente
                                        // (risolveva il rosso/blu scambiato); invert
                                        // confermato SBAGLIATO (sfondo bianco invece
                                        // che nero con invert=true: va lasciato false).
                                        // Dimensioni native scambiate rispetto al
                                        // display originale: su questo clone riga/
                                        // colonna sono invertite, confermato con la
                                        // schermata di test (tasto 'b'), altrimenti
                                        // nessuna rotazione/offset copre tutto il vetro.
            p.invert = false;
            p.rgb_order = true;
            p.memory_width  = p.panel_width  = 320;
            p.memory_height = p.panel_height = 240;
        } else {                       // modello 0: display attuale, invariato
            p.invert = false;
            p.rgb_order = false;
            p.memory_width  = p.panel_width  = 240;
            p.memory_height = p.panel_height = 320;
        }
        _panel.config(p);
    }
    // Come applyModel(), ma con i due parametri passati a mano: usata dalla
    // schermata di test APP_EXTTEST per provare live tutte le combinazioni
    // senza dover ricompilare e reinstallare il firmware ogni volta.
    void applyRaw(bool inv, bool rgb) {
        auto p = _panel.config();
        p.invert = inv;
        p.rgb_order = rgb;
        _panel.config(p);
    }
    // Come applyRaw(), ma permette anche di spostare la finestra GRAM
    // (offset_x/offset_y) per i pannelli clone con mapping non allineato.
    void applyRawOff(bool inv, bool rgb, int offX, int offY) {
        auto p = _panel.config();
        p.invert = inv;
        p.rgb_order = rgb;
        p.offset_x = offX;
        p.offset_y = offY;
        _panel.config(p);
    }
    // Come applyRawOff(), ma in piu' permette di scambiare le dimensioni
    // "native" del pannello (240x320 <-> 320x240): serve per i cloni dove
    // riga/colonna sono scambiate rispetto al chip originale, nel qual caso
    // nessuna rotazione ne' offset da sola risolve il problema.
    void applyRawSwap(bool inv, bool rgb, int offX, int offY, bool swapWH) {
        auto p = _panel.config();
        p.invert = inv;
        p.rgb_order = rgb;
        p.offset_x = offX;
        p.offset_y = offY;
        p.memory_width  = p.panel_width  = swapWH ? 320 : 240;
        p.memory_height = p.panel_height = swapWH ? 240 : 320;
        _panel.config(p);
    }
    // Rotazione da usare per il modello scelto. Il valore 7 e' quello gia' in uso e
    // funzionante per il display originale (modello 0). Per l'Area512 (modello 1):
    // rotazione 4, CON le dimensioni native scambiate (vedi applyModel) e nessun
    // offset: confermato dall'utente con la schermata di test (bordo su tutti e 4
    // i lati, testo dritto, quadratini colorati negli angoli giusti).
    // (Definita qui come metodo, non come funzione libera: una nuova funzione
    // libera in questo punto del file anticipa il punto in cui Arduino genera i
    // prototipi automatici, prima che tipi come RleImg/Spot/Pass/Xpdr/gps::Fix
    // siano definiti piu' sotto, e manda in errore la compilazione.)
    static int rotationForModel(int model) { return model == 1 ? 4 : 7; }
};

ExtTFT extLcd;
M5Canvas scrCan(&M5.Display);
LovyanGFX* scrp = &M5.Display;
#define SCR (*scrp)
bool extEnabled = true;              // impostazione "Display esterno" (EXTDISP nel config)
int extModel = 0;                    // modello del display esterno: 0 = attuale (funzionante), 1 = Area512 (EXTMODEL nel config)
bool extUp = false;                  // driver inizializzato
bool uiBlank = false;                // schermo in standby
bool uiForce = true;                 // ridisegna tutto al prossimo giro
static uint32_t uiBandHash[9];
static unsigned long uiLastPresent = 0;
static const int EXT_OX = 40, EXT_OY = 52;     // schermo 240x135 centrato in 320x240

#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#if FEAT_NET
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#endif
#include <time.h>
#include <sys/time.h>
#include "icons.h"          // immagini del launcher (file nella stessa cartella)
#include "gps.h"            // lettura NMEA del modulo GPS + locatore (provato al PC)
#include "contestcal.h"      // calendario contest WA7BNM: lettura del feed e delle date (provato al PC)

// Tipo dello spot cluster: deve stare prima della prima funzione (prototipi automatici Arduino)
// Rete WiFi trovata dalla ricerca
struct ScanNet { char ssid[33]; int8_t rssi; bool open; };
struct PSpot { char call[12]; char ref[12]; char mode[6]; char name[30]; uint16_t hhmm; uint8_t band; uint8_t mcat; uint8_t src; uint32_t khz10; uint32_t ts; };
struct LastQso { bool valid; char path[64]; char call[16]; char freq[12]; char mode[8]; char rstS[8]; char rstR[8]; int Y, M, D, hh, mm, ss; };
struct Spot { char call[12]; char mode[6]; uint16_t hhmm; uint8_t band; uint8_t mcat; uint32_t khz10; };

#define KEY_ESC 27

// Pin SD del Cardputer / Cardputer ADV  (CS = GPIO 12, NON 4!)
#define SD_SCK  40
#define SD_MISO 39
#define SD_MOSI 14
#define SD_CS   12

#if FEAT_SAT
// Un transponder (una riga di /705SAT/sats.txt). Un satellite puo' averne piu' di uno (AO-7 modo A e B).
enum { XP_FM = 0, XP_LIN = 1, XP_LINN = 2 };          // FM, lineare invertente, lineare non invertente
struct Xpdr {
    char label[12];
    uint32_t norad;
    uint8_t type;
    uint32_t upLo, upHi, dnLo, dnHi;                   // Hz
    uint16_t tone10;                                   // tono CTCSS x10 (670 = 67.0 Hz), 0 = nessuno
    char note[40];
    uint8_t sat;                                       // indice in sats[]
};

struct Sat {
    char name[10];
    uint32_t norad;
    bool hasTle;
    bool fav;
    sgp4lite::Model m;
};

struct Pass {
    uint8_t sat;
    uint32_t aos, tca, los;                            // secondi dal 2000 (UTC)
    float maxEl, aosAz, losAz;
};
struct VfoSnap { uint32_t f; uint8_t mode, data, fil, toneOn, tsqlOn; uint16_t tone, tsql; uint8_t have; };
enum { H_F = 1, H_M = 2, H_TON = 4, H_TSQ = 8, H_TF = 16, H_SF = 32 };
struct RadioSnap { VfoSnap v[2]; uint8_t split; bool haveSplit; uint32_t time; bool valid; bool dirty; };
typedef void (*ShowFn)(const String&, uint16_t);
#define DIR_705 "/705SAT"
#define SATS_FILE "/705SAT/sats.txt"
#define TLE_FILE "/705SAT/tle.txt"
#define TLE_TMP "/705SAT/tle.new"
#endif

enum AppState {
    SPLASH,
    LAUNCHER,
    APP_LOG_CONFIG, APP_LOG_ENTRY, APP_LOG_STATS,
    APP_CW_SEL, APP_CW_SPLASH, APP_TX_MENU, APP_CW_TX, APP_CW_MENU, APP_CW_SETTINGS, APP_CW_CHAR_SELECT, APP_CW_CUSTOM_INPUT, APP_CW_TRAINING, APP_CW_REPORT,
    APP_LOOP_MENU, APP_LOOP_MEMORIES, APP_LOOP_LIMITS, APP_LOOP_CALIB,
    APP_SETTINGS, APP_WIFI_EDIT, APP_EXTTEST,
    APP_CLUSTER_MENU, APP_CLUSTER, APP_CLUSTER_EDIT, APP_PROPAGATION, APP_WIFI_SCAN, APP_WIFI_LIST,
    APP_POTA, APP_INFO,
    APP_SAT_MENU, APP_PASSES, APP_SATLIST, APP_TRACK, APP_TRACK_ROT, APP_LOC_EDIT, APP_TIME_EDIT, APP_RADIO, APP_RADIO_EDIT,
    APP_CONTEST_LIST, APP_CONTEST_DETAIL,
    APP_CWA
};

// Disegna un'immagine compressa (tavolozza + RLE). Il nero (sfondo) non viene ridisegnato.
static void drawRle(int x0, int y0, const RleImg& im) {
    SCR.startWrite();
    int x = 0, y = 0;
    for (uint32_t i = 0; i + 1 < im.len; i += 2) {
        int cnt = pgm_read_byte(im.data + i);
        uint16_t col = pgm_read_word(im.pal + pgm_read_byte(im.data + i + 1));
        while (cnt > 0 && y < im.h) {
            int seg = cnt < (int)im.w - x ? cnt : (int)im.w - x;
            if (col != 0) SCR.drawFastHLine(x0 + x, y0 + y, seg, col);
            x += seg; cnt -= seg;
            if (x >= (int)im.w) { x = 0; y++; }
        }
    }
    SCR.endWrite();
}

static void extFrame() {
    extLcd.fillScreen(TFT_BLACK);
    extLcd.drawRect(EXT_OX - 1, EXT_OY - 1, 242, 137, 0x4208);
    extLcd.setTextColor(0x4208, TFT_BLACK);
    extLcd.setTextSize(1);
    extLcd.drawCentreString("IU1OLR - OLR Suite QRP", 160, 28);
}

void extApply() {
    if (extEnabled) {
        // Si re-inizializza sempre, non solo la prima volta: extApply() si richiama solo
        // all'avvio e quando l'utente tocca a mano "Display esterno" nei Settaggi, quindi non
        // costa nulla; serve pero' per il caso in cui il display venga collegato DOPO l'avvio
        // (con extUp gia' true, un init() saltato lascerebbe lo schermo spento/non pilotato).
        extLcd.applyModel(extModel);
        extLcd.init();
        extUp = true;
        extLcd.setRotation(extLcd.rotationForModel(extModel));
        extFrame();
        if (scrCan.getBuffer() == nullptr) {
            scrCan.setColorDepth(16);
            scrCan.setPsram(false);
            scrCan.createSprite(240, 135);
            if (scrCan.getBuffer() == nullptr) {         // 64 KB contigui non disponibili: come CW Assist, 32 KB a 8 bit
                scrCan.setColorDepth(8);
                scrCan.createSprite(240, 135);
            }
        }
        if (scrCan.getBuffer() != nullptr) {
            scrp = &scrCan;
            scrCan.setTextSize(1);
            scrCan.setTextColor(TFT_WHITE, TFT_BLACK);
            scrCan.fillScreen(TFT_BLACK);
        } else {
            scrp = &M5.Display;
            extEnabled = false;
        }
    } else {
        scrp = &M5.Display;
        scrCan.deleteSprite();
        if (extUp) extLcd.fillScreen(TFT_BLACK);
    }
    uiForce = true;
}

// Il display esterno puo' essere "specchio" (copia del piccolo centrata)
// oppure "nativo" (una funzione draw*Ext() disegna direttamente su extLcd
// a 320x240). extNative, impostato dalla schermata attiva, decide se
// uiPresentTick ricopia il canvas anche sull'esterno.
bool extNative = false;
void extBeginMirror() { if (extNative) { extNative = false; if (extUp) extFrame(); uiForce = true; } }
void extBeginNative() { if (!extNative) { extNative = true; if (extUp) extLcd.fillScreen(TFT_BLACK); uiForce = true; } }

void uiPresentTick() {
    if (scrp == &M5.Display || uiBlank) return;
    unsigned long now = millis();
    if (!uiForce && now - uiLastPresent < 30) return;
    uiLastPresent = now;
    if (scrCan.getColorDepth() == 8) {               // tela a 8 bit (solo CW Assist, solo schermo interno)
        const uint8_t* b8 = (const uint8_t*)scrCan.getBuffer();
        if (!b8) return;
        const int BH8 = 15;
        for (int b = 0; b < 9; b++) {
            const uint32_t* w = (const uint32_t*)(b8 + b * BH8 * 240);
            uint32_t h = 2166136261u;
            for (int i = 0; i < BH8 * 240 / 4; i++) h = (h ^ w[i]) * 16777619u;
            if (!uiForce && h == uiBandHash[b]) continue;
            uiBandHash[b] = h;
            M5.Display.pushImage(0, b * BH8, 240, BH8, (const lgfx::rgb332_t*)(b8 + b * BH8 * 240));
            if (extUp && extEnabled && !extNative) extLcd.pushImage(EXT_OX, EXT_OY + b * BH8, 240, BH8, (const lgfx::rgb332_t*)(b8 + b * BH8 * 240));
        }
        uiForce = false;
        return;
    }
    const uint16_t* buf = (const uint16_t*)scrCan.getBuffer();
    if (!buf) return;
    const int BH = 15;
    for (int b = 0; b < 9; b++) {
        const uint32_t* w = (const uint32_t*)(buf + b * BH * 240);
        uint32_t h = 2166136261u;
        for (int i = 0; i < BH * 240 / 2; i++) h = (h ^ w[i]) * 16777619u;
        if (!uiForce && h == uiBandHash[b]) continue;
        uiBandHash[b] = h;
        const lgfx::swap565_t* src = (const lgfx::swap565_t*)(buf + b * BH * 240);
        M5.Display.pushImage(0, b * BH, 240, BH, src);
        if (extUp && extEnabled && !extNative) extLcd.pushImage(EXT_OX, EXT_OY + b * BH, 240, BH, src);
    }
    uiForce = false;
}



AppState currentAppState = SPLASH;

bool needsRedraw = true;
bool sdOk = false;

// =====================================================================
//  TEST LIVE DISPLAY ESTERNO (schermata di servizio, non persistente)
//  Raggiungibile da Settaggi > "Modello display est." premendo INVIO.
//  Permette di provare invert/ordine colore/rotazione direttamente sul
//  pannello collegato, senza dover ricompilare e reinstallare il firmware
//  a ogni tentativo: si cambia un parametro, si vede subito l'effetto sul
//  display esterno, e una volta trovata la combinazione giusta la si
//  comunica per fissarla nel codice (applyModel/rotationForModel).
//  (Messa qui, dopo currentAppState/needsRedraw, perche' li usa: prima
//  nel file dava "was not declared in this scope".)
// =====================================================================
bool etInvert = false;      // valore di partenza: ultimo tentativo fatto per Area512
bool etRgb = true;
int etRot = 4;
int etOffX = 0;             // spostamento finestra GRAM: serve se il pannello clone
int etOffY = 0;             // non ha il GRAM allineato al vetro (fascia tagliata su TUTTE le rotazioni)
bool etSwapWH = false;      // scambia le dimensioni native 240x320 <-> 320x240 (tasto b)

static void etDraw() {
    extLcd.applyRawSwap(etInvert, etRgb, etOffX, etOffY, etSwapWH);
    extLcd.init();
    extLcd.setRotation(etRot);
    int w = extLcd.width(), h = extLcd.height();
    extLcd.fillScreen(TFT_BLACK);
    // Bordo giallo esattamente sui bordi che LovyanGFX crede essere lo schermo:
    // se sul pannello reale non arriva fino a tutti e 4 i lati, il problema e'
    // panel_width/panel_height (dimensioni dichiarate), non invert/rgb/rotazione.
    extLcd.drawRect(0, 0, w, h, TFT_YELLOW);
    extLcd.drawRect(1, 1, w - 2, h - 2, TFT_YELLOW);
    // Angoli marcati con quadratini colorati diversi, cosi' si vede subito
    // quale angolo/lato manca o e' tagliato
    extLcd.fillRect(0, 0, 12, 12, TFT_RED);            // alto-sinistra
    extLcd.fillRect(w - 12, 0, 12, 12, TFT_GREEN);     // alto-destra
    extLcd.fillRect(0, h - 12, 12, 12, TFT_BLUE);      // basso-sinistra
    extLcd.fillRect(w - 12, h - 12, 12, 12, TFT_ORANGE);// basso-destra
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_GREEN, TFT_BLACK);
    extLcd.setCursor(16, 16);
    extLcd.print("AREA512 TEST");
    extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
    extLcd.setCursor(16, 40);
    extLcd.printf("invert=%s  rgb=%s", etInvert ? "ON" : "OFF", etRgb ? "RGB" : "BGR");
    extLcd.setCursor(16, 58);
    extLcd.printf(T("rotazione=%d  w=%d h=%d", "rotation=%d  w=%d h=%d"), etRot, w, h);
    extLcd.setCursor(16, 76);
    extLcd.printf("offX=%d offY=%d nat=%s", etOffX, etOffY, etSwapWH ? "320x240" : "240x320");
    int barW = (w - 20) / 3;
    extLcd.fillRect(10, 100, barW, 36, TFT_RED);
    extLcd.fillRect(10 + barW, 100, barW, 36, TFT_GREEN);
    extLcd.fillRect(10 + 2 * barW, 100, barW, 36, TFT_BLUE);
    extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
    extLcd.setCursor(16, 140);
    extLcd.print(T("rosso   verde   blu", "red     green   blue"));
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setTextColor(TFT_WHITE, TFT_BLACK);
    SCR.setCursor(4, 4);
    SCR.println(T("Test display esterno", "External display test"));
    SCR.printf(T("tasti ; .  invert   (%s)\n", "keys ; .  invert   (%s)\n"), etInvert ? "ON" : "OFF");
    SCR.printf(T("tasti , /  colore   (%s)\n", "keys , /  colour   (%s)\n"), etRgb ? "RGB" : "BGR");
    SCR.printf(T("tasti - =  rotazione (%d)\n", "keys - =  rotation (%d)\n"), etRot);
    SCR.printf(T("tasti [ ]  offsetX (%d)\n", "keys [ ]  offsetX (%d)\n"), etOffX);
    SCR.printf(T("tasti n m  offsetY (%d)\n", "keys n m  offsetY (%d)\n"), etOffY);
    SCR.printf(T("tasto  b   dim.native\n  (%s)\n", "key    b   native size\n  (%s)\n"), etSwapWH ? "320x240" : "240x320");
    SCR.printf("w=%d h=%d\n", w, h);
    SCR.println(T("ESC = esci (non salva)", "ESC = exit (not saved)"));
    SCR.println();
    SCR.println(T("Guarda il display esterno:", "Look at the external display:"));
    SCR.println(T("bordo giallo su TUTTI", "yellow border on ALL"));
    SCR.println(T("e 4 i lati, 4 quadratini", "4 sides, 4 small squares"));
    SCR.println(T("rosso/verde/blu/arancio", "red/green/blue/orange"));
    SCR.println(T("negli angoli, 3 barre", "in the corners, 3 colour"));
    SCR.println(T("colorate senza spazi.", "bars without gaps."));
    SCR.println(T("Se manca una fascia su", "If a strip is missing on"));
    SCR.println(T("un lato con TUTTE le", "one side with ALL the"));
    SCR.println(T("rotazioni, prova [ ]", "rotations, try [ ]"));
    SCR.println(T("(o n/m) per spostarla.", "(or n/m) to move it."));
}

// Tasti scelti senza sovrapposizioni con navPrev/navNext/keyRepeatDir:
// ogni tasto imposta direttamente un valore (non un toggle), cosi' la
// pressione ripetuta durante l'autorepeat della tastiera resta innocua.
static void etInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;
    if (escPressed()) { currentAppState = APP_SETTINGS; needsRedraw = true; extApply(); return; }
    bool changed = false;
    if (kb.isKeyPressed(';')) { etInvert = true; changed = true; }
    else if (kb.isKeyPressed('.')) { etInvert = false; changed = true; }
    if (kb.isKeyPressed(',')) { etRgb = true; changed = true; }
    else if (kb.isKeyPressed('/')) { etRgb = false; changed = true; }
    if (kb.isKeyPressed('-')) { etRot = (etRot + 7) % 8; changed = true; }
    else if (kb.isKeyPressed('=')) { etRot = (etRot + 1) % 8; changed = true; }
    if (kb.isKeyPressed('[')) { etOffX -= 4; changed = true; }
    else if (kb.isKeyPressed(']')) { etOffX += 4; changed = true; }
    if (kb.isKeyPressed('n')) { etOffY -= 4; changed = true; }
    else if (kb.isKeyPressed('m')) { etOffY += 4; changed = true; }
    if (kb.isKeyPressed('b')) { etSwapWH = !etSwapWH; etOffX = 0; etOffY = 0; changed = true; }
    if (changed) needsRedraw = true;
}

// Standby schermo (risparmio batteria)
int sleepSecs = 60;                    // 0 = mai
bool screenAsleep = false;
bool swallowKeys = false;              // il tasto che risveglia non esegue azioni
unsigned long lastActivityMillis = 0;
int displayBrightness = 128;
int battLevel = -1;                    // % batteria (-1 = non disponibile)
unsigned long battReadMillis = 0, battDrawMillis = 0;

// ==================== VARIABILI LOG ====================
char opCallsign[16] = "";         // vuoto: lo compila ogni utente al primo avvio
char potaRef[16]    = "";         // vuoto (facoltativo)
char dateStr[8]     = "";         // GGMMAA (UTC), da inserire
char timeStr[8]     = "";         // HHMM (UTC), da inserire
int  logConfigPos   = 0;
bool logContest      = false;     // SI = modo Contest nel Light QRP Log (scambio extra + progressivo)
int  logExchType     = 0;         // scambio ricevuto: 0 Progressivo, 1 Provincia, 2 Zona CQ, 3 Regione
char logExchR[12]    = "";        // valore ricevuto dall'altra stazione (solo se logContest)
// progressivo da inviare in contest: condiviso con CW Assist, cosi' un solo numero vale per
// i QSO loggati qui a mano e per quelli fatti con le macro di CW Assist. Si incrementa ad ogni QSO.
int  contestSerial   = 1;

char logCallsign[16] = "";
char logRstS[8]      = "59";
char logRstR[8]      = "59";
char logFreq[12]     = "07128";   // cifre = kHz (07128 -> 7.128 MHz)
char logMode[8]      = "SSB";
int  logInputPos     = 0;

bool showSaveNotification = false;
unsigned long saveNotificationMillis = 0;
String notifyMsg = "";
uint16_t notifyColor = TFT_GREEN;
unsigned long lastHeaderMillis = 0;

// ==================== VARIABILI CW TRAINER ====================
enum CWTrainingMode { MODE_STANDARD, MODE_GROUPS_5, MODE_CALLSIGNS, MODE_KOCH };
// Metodo Koch: si parte da 2 caratteri e se ne aggiunge uno quando la precisione e' >= 90% su 10 gruppi
static const char kochOrder[] = "KMURESNAPTLWI.JZFOYVG5Q92H38B?47C1D60X";
#define KOCH_MAX 38
int kochLevel = 2, kochWin = 0, kochWinOk = 0;
#define APP_VERSION "2.9"
CWTrainingMode currentTrainingMode = MODE_STANDARD;
enum TrainPhase { PH_LISTEN, PH_INPUT };
TrainPhase trainPhase = PH_LISTEN;
int cwSplashDest = 0;              // 0=RX, 1=TX, 2=Setting (per splash CW)
unsigned long cwSplashStart = 0;

int  charWpm = 20;          // velocita' dei caratteri
int  effWpm  = 10;          // velocita' effettiva (Farnsworth)
int  toneHz  = 600;
int  volumeLevel = 200;     // 20..255
int  startDelaySec = 2;
int  durationSec = 60;
// Impostazioni dedicate alla trasmissione (TX)
int  txWpm = 18, txToneHz = 700, txVolume = 200, txDurSec = 60;
bool txAutoSpeed = false;
bool txActive = false;                 // true mentre si e' nella parte TX: velocita', tono e volume sono quelli del TX

bool autoSpeed = false;     // parte dalla velocita' impostata: +2 WPM ogni 10 esatte, -1 WPM ogni 2 errate di fila
bool autoEnter = true;      // modo standard: la risposta parte da sola appena scritta
int sessChar = 0, sessEff = 0;          // velocita' della sessione in corso (0 = fuori allenamento)
int sessBaseChar = 0, sessBaseEff = 0, sessPeak = 0, wrongStreak = 0;
String speedMsg = "";
bool vvvPrefixEnabled = false;

struct CWItem {
    const char* text;
    const char* morse;
    bool enabled;
    int category;   // 0 lettere, 1 numeri, 2 punteggiatura, 3 abbreviazioni
    bool isWord;
};

CWItem trainingItems[] = {
    {"A", ".-", true, 0, false}, {"B", "-...", true, 0, false}, {"C", "-.-.", true, 0, false},
    {"D", "-..", true, 0, false}, {"E", ".", true, 0, false}, {"F", "..-.", true, 0, false},
    {"G", "--.", true, 0, false}, {"H", "....", true, 0, false}, {"I", "..", true, 0, false},
    {"J", ".---", true, 0, false}, {"K", "-.-", true, 0, false}, {"L", ".-..", true, 0, false},
    {"M", "--", true, 0, false}, {"N", "-.", true, 0, false}, {"O", "---", true, 0, false},
    {"P", ".--.", true, 0, false}, {"Q", "--.-", true, 0, false}, {"R", ".-.", true, 0, false},
    {"S", "...", true, 0, false}, {"T", "-", true, 0, false}, {"U", "..-", true, 0, false},
    {"V", "...-", true, 0, false}, {"W", ".--", true, 0, false}, {"X", "-..-", true, 0, false},
    {"Y", "-.--", true, 0, false}, {"Z", "--..", true, 0, false},

    {"0", "-----", true, 1, false}, {"1", ".----", true, 1, false}, {"2", "..---", true, 1, false},
    {"3", "...--", true, 1, false}, {"4", "....-", true, 1, false}, {"5", ".....", true, 1, false},
    {"6", "-....", true, 1, false}, {"7", "--...", true, 1, false}, {"8", "---..", true, 1, false},
    {"9", "----.", true, 1, false},

    {".", ".-.-.-", true, 2, false}, {"?", "..--..", true, 2, false},

    {"GM", "--. --", true, 3, true}, {"GA", "--. .-", true, 3, true}, {"TU", "- ..-", true, 3, true},
    {"DE", "-.. .", true, 3, true}, {"QSO", "--.- ... ---", true, 3, true}, {"QRP", "--.- .-. .--.", true, 3, true}
};
const int totalItemsCount = sizeof(trainingItems) / sizeof(trainingItems[0]);

String customCharsString = "KM";
bool useCustomChars = false;

// Prefissi raggruppati per continente / regione (per mix bilanciato nel QSO simulato)
const char* prefIT[]   = {"IU", "IK", "IZ", "IN", "IW", "IK1", "I0"};              // Italia
const char* prefEU[]   = {"DL", "F", "EA", "G", "ON", "SP", "OH", "OZ", "SM",
                          "HB9", "OE", "PA", "LA", "YU", "OK", "HA", "SV", "9A",
                          "LZ", "LY", "YL", "ES", "YO", "EI"};                      // Europa altri paesi
const char* prefNA[]   = {"K", "W", "N", "AA", "AB", "VE", "VA", "VY"};             // USA + Canada
const char* prefAS[]   = {"JA", "JE", "JF", "BY", "BG", "BH", "HL", "DS", "VU",
                          "9V", "9M", "HS", "XV", "YB"};                            // Asia (JP/CN/KR/India/SEA)
const char* prefOC[]   = {"VK", "ZL"};                                              // Oceania (Aus / NZ)
const char* prefSA_AF[] = {"PY", "LU", "CE", "CX", "CP", "ZS", "5Z", "CN"};         // Sudamerica + Africa

const int nIT = sizeof(prefIT)/sizeof(*prefIT);
const int nEU = sizeof(prefEU)/sizeof(*prefEU);
const int nNA = sizeof(prefNA)/sizeof(*prefNA);
const int nAS = sizeof(prefAS)/sizeof(*prefAS);
const int nOC = sizeof(prefOC)/sizeof(*prefOC);
const int nSA = sizeof(prefSA_AF)/sizeof(*prefSA_AF);

// Scelta pesata del prefisso: 20% IT, 30% EU, 20% US/CAN, 15% AS, 10% OC, 5% SA/AF
static const char* pickCallPrefix() {
    int r = random(0, 100);          // 0..99
    if (r <  20) return prefIT[random(0, nIT)];
    if (r <  50) return prefEU[random(0, nEU)];
    if (r <  70) return prefNA[random(0, nNA)];
    if (r <  85) return prefAS[random(0, nAS)];
    if (r <  95) return prefOC[random(0, nOC)];
    return prefSA_AF[random(0, nSA)];
}

// Lista piatta per retro-compatibilita' con il modo "echo nominativi" (3)
const char* callsignPrefixes[] = {"IU", "IK", "IZ", "DL", "F", "EA", "G", "ON", "OH", "K", "W", "VK", "JA", "PY", "ZS"};
const int callsignPrefixCount = sizeof(callsignPrefixes) / sizeof(callsignPrefixes[0]);

unsigned long sessionStartTime = 0;
unsigned long lastTrainSec = 9999;
int totalProposed = 0;
int correctAnswers = 0;
int wrongAnswers = 0;
int streakCorrect = 0;
String currentStringTarget = "";
String userInputStr = "";
int errByChar[128];

int cwMenuIndex = 0;
int settingsIndex = 0;
int charSelectIndex = 0;
const int SETTINGS_COUNT = 18;
int txMenuIndex = 0, txMode = 0;   // modi TX: 0 libero 1 eco lettere 2 eco gruppi 3 eco nominativi 4 testo 5 QSO
bool reportTx = false;
static const char* const txModeNamesIt[6] = {"Libero (decodifica)", "Eco lettere", "Eco gruppi (4)", "Eco nominativi", "Testo da copiare", "QSO simulato"};
static const char* const txModeNamesEn[6] = {"Free (decode)", "Echo letters", "Echo groups (4)", "Echo callsigns", "Text to copy", "Simulated QSO"};
static const char* const txModeShortIt[6] = {"libero", "lettere", "gruppi", "nominativi", "testo", "QSO"};
static const char* const txModeShortEn[6] = {"free", "letters", "groups", "callsigns", "text", "QSO"};
#define txModeNames I18N_ARR(txModeNames)   // v2.9
#define txModeShort I18N_ARR(txModeShort)
float txRhythmSum = 0;
int txRhythmN = 0;
int cwSelIndex = 0;            // schermata di scelta: 0 RX, 1 TX, 2 Settaggi CW
int cwSetTop = 0;              // prima riga visibile nei Settaggi CW
// Paddle / tasto (TX)
int  keyMode = 0;              // 0 iambic B, 1 iambic A, 2 tasto verticale
bool keySwap = false;          // inverte punto/linea (per mancini)
int  keyDitPin = 1;            // G1 = Grove giallo
int  keyDahPin = 2;            // G2 = Grove bianco

bool cwAbort = false;
bool lastRepeatWasFirst = false;

// ==================== VARIABILI LOOP MAGNETICA ====================
int loopMenuIndex = 0;
int motorPosition = 1250;
int minLimit = 0;
int maxLimit = 5000;

// =====================================================================
//  ESP-NOW per Loop Magnetica (sempre compilato, Loop lo usa)
// =====================================================================
// Protocollo v2 (compatibile con OLR_LoopRX v2.0 sulla ESP32)
constexpr uint8_t LOOP_MAGIC    = 0xBC;
constexpr uint8_t LOOP_PROTO    = 2;
constexpr int     LOOP_MEM_N    = 8;
constexpr int     LOOP_NAME_LEN = 12;
constexpr int32_t LOOP_POS_CURRENT = (int32_t)0x7FFFFFFF;
enum : uint8_t {
    LCMD_MOVE         = 1,
    LCMD_GOTO         = 2,
    LCMD_SET_ZERO     = 3,
    LCMD_STOP         = 4,
    LCMD_GET          = 5,
    LCMD_SET_MIN      = 6,
    LCMD_SET_MAX      = 7,
    LCMD_SET_POS      = 8,
    LCMD_PAIR         = 9,
    LCMD_MEM_GO       = 10,
    LCMD_MEM_SET      = 11,
    LCMD_MEM_LIST     = 12,
    LCMD_SET_BACKLASH = 13
};
enum : uint8_t { LRSP_STATUS = 0xA0, LRSP_MEMLIST = 0xA1 };
#define LFLAG_MOVING     0x01
#define LFLAG_UNCERTAIN  0x02
#define LFLAG_PAIRED     0x04
struct __attribute__((packed)) LoopCmd {
    uint8_t  magic;
    uint8_t  type;
    uint8_t  proto;
    uint8_t  idx;
    int32_t  value;
    uint32_t seq;
    char     name[LOOP_NAME_LEN];
};  // 24 byte
struct __attribute__((packed)) LoopStatus {
    uint8_t  magic;
    uint8_t  type;
    uint8_t  proto;
    uint8_t  flags;
    int32_t  position;
    int32_t  target;
    int32_t  minLimit;
    int32_t  maxLimit;
    int16_t  backlash;
    uint16_t fwVersion;
    uint32_t lastSeq;
};  // 30 byte
typedef LoopCmd LoopPkt;  // alias retrocompatibile
struct __attribute__((packed)) LoopMemEntry {
    char    name[LOOP_NAME_LEN];
    int32_t position;
};
struct __attribute__((packed)) LoopMemList {
    uint8_t magic;
    uint8_t type;        // LRSP_MEMLIST
    uint8_t proto;
    uint8_t count;
    LoopMemEntry mem[LOOP_MEM_N];
};  // 132 byte

uint8_t loopMac[6] = {0,0,0,0,0,0};
bool loopPaired = false;
bool loopPairing = false;
bool loopEspNowInited = false;
bool loopCfgDirty = false;
int32_t loopPrevPos = 0;              // posizione precedente, per detect arrivo
bool loopPrevMoving = false;
int32_t loopMemTarget = -1;           // -1 = nessuna memoria pendente; altrimenti posizione target della memoria
unsigned long loopBeepLastMs = 0;     // anti-rimbalzo beep
int loopInitErr = 0;
int loopPairFail = 0;
int loopPairLastErr = 0;
bool loopPairDidInit = false;
int32_t loopRemotePos = 0, loopRemoteMin = 0, loopRemoteMax = 10000;
bool loopRemoteMoving = false;
unsigned long loopLastRecv = 0, loopPairStart = 0;
uint32_t loopSeq = 0;
constexpr int LOOP_CHANNEL = 1;

static String macToStr(const uint8_t* m) {
    char b[20]; snprintf(b, sizeof(b), "%02X:%02X:%02X:%02X:%02X:%02X", m[0],m[1],m[2],m[3],m[4],m[5]);
    return String(b);
}
static bool strToMac(const char* s, uint8_t* m) {
    int v[6];
    if (sscanf(s, "%x:%x:%x:%x:%x:%x", v, v+1, v+2, v+3, v+4, v+5) != 6) return false;
    for (int i=0;i<6;i++) m[i] = (uint8_t)v[i];
    return true;
}

// Forward declarations necessarie perche' l'auto-prototype di Arduino
// non sempre rigenera queste quando il file contiene struct __attribute__((packed)).
// Spostare qui la struct LoopMemory + extern dell'array permette a loopOnRecv
// di accedere a loopMemories[] definito piu' sotto nel file.
struct LoopMemory {
    char name[8];
    int steps;
};
extern LoopMemory loopMemories[8];
extern int selectedMemoryIndex;
void saveConfigToSD();
void loadConfigFromSD();
static void radioSetMsg(const String& m, uint16_t col);

static void loopAddPeer(const uint8_t* mac) {
    esp_now_peer_info_t p = {};
    memcpy(p.peer_addr, mac, 6);
    p.channel = LOOP_CHANNEL; p.encrypt = false;
    esp_now_del_peer(mac);
    esp_now_add_peer(&p);
}

void loopOnRecv(const esp_now_recv_info* info, const uint8_t* data, int len) {
    if (len < 4) return;
    if (data[0] != LOOP_MAGIC) return;
    uint8_t type = data[1];
    const uint8_t* mac = info->src_addr;
    // In fase di pairing, qualunque risposta valida ci conferma l'abbinamento
    if (loopPairing && (type == LRSP_STATUS || type == LRSP_MEMLIST)) {
        memcpy(loopMac, mac, 6);
        loopPaired = true;
        loopPairing = false;
        loopAddPeer(loopMac);
        saveConfigToSD();
    }
    if (type == LRSP_MEMLIST) {
        if (len != (int)sizeof(LoopMemList)) return;
        if (!loopPaired || memcmp(mac, loopMac, 6) != 0) return;
        const LoopMemList* ml = (const LoopMemList*)data;
        int n = ml->count; if (n > 8) n = 8;
        for (int i = 0; i < n; i++) {
            size_t ns = sizeof(loopMemories[i].name);
            strncpy(loopMemories[i].name, ml->mem[i].name, ns - 1);
            loopMemories[i].name[ns - 1] = '\0';
            loopMemories[i].steps = (int)ml->mem[i].position;
        }
        loopLastRecv = millis();  // la memlist conta come heartbeat
        loopCfgDirty = true;      // sincronizza anche su SD locale
        needsRedraw = true;
        return;
    }
    if (type != LRSP_STATUS) return;
    if (len != (int)sizeof(LoopStatus)) return;
    const LoopStatus* st = (const LoopStatus*)data;
    if (loopPaired && memcmp(mac, loopMac, 6) == 0) {
        bool changed = (loopRemoteMin != st->minLimit) || (loopRemoteMax != st->maxLimit);
        loopRemotePos = st->position;
        loopRemoteMin = st->minLimit;
        loopRemoteMax = st->maxLimit;
        loopRemoteMoving = (st->flags & LFLAG_MOVING) != 0;
        loopLastRecv = millis();
        if (changed) {
            minLimit = (int)loopRemoteMin;
            maxLimit = (int)loopRemoteMax;
            loopCfgDirty = true;
        }
    }
}

// =====================================================================
//  ESP-NOW per Rotore az/el (magic 0xBD) - v2.78
//  Condivide la stessa radio/canale della Loop (il callback e' unico,
//  espNowDispatchRecv() smista in base al primo byte) ma MAC, pairing e
//  stato sono separati: si aggancia/sgancia il rotore senza toccare la Loop.
//  Filosofia "rotore muto": qui si manda solo l'angolo SERVO gia' pronto
//  (0..2700 decimi di grado, centro 1350); tutta l'astronomia e la
//  calibrazione restano sul Cardputer (vedi rotorTick() piu' avanti).
// =====================================================================
#define ROTOR_MAGIC   0xBD
#define ROTOR_PROTO   1
enum : uint8_t { RCMD_PAIR = 1, RCMD_GOTO = 2, RCMD_PARK = 3, RCMD_GET = 4, RCMD_STOP = 5, RCMD_PASS_LOAD = 6 };
#define RRSP_STATUS   0xA2
#define RFLAG_PAIRED  0x01
#define RFLAG_PARKED  0x02
#define RFLAG_PASS    0x04
struct __attribute__((packed)) RotorCmd {
    uint8_t  magic, type, proto, _pad;
    int16_t  az, el;
    uint32_t seq;
};  // 12 byte
struct __attribute__((packed)) RotorStatus {
    uint8_t  magic, type, proto, flags;
    int16_t  az, el;
    uint16_t fwVersion;
    uint32_t lastSeq;
};  // 16 byte
// Passaggio autonomo (RCMD_PASS_LOAD): manda al rotore l'intera traiettoria in un colpo solo,
// cosi' lui la segue da se' senza bisogno di comandi continui (vedi rotorSendPass() piu' avanti).
// NB: 48 e' hardcoded (non TRK_PTS, dichiarato piu' avanti nel file) - deve combaciare con TRK_PTS
// e con ROTOR_PASS_MAX_PTS nel firmware del rotore; c'e' una static_assert piu' avanti che lo verifica.
constexpr uint8_t ROTOR_PASS_MAX_PTS = 48;
struct __attribute__((packed)) RotorPassPoint { int16_t az, el; };  // 4 byte
struct __attribute__((packed)) RotorPassCmd {
    uint8_t  magic, type, proto, count;
    uint32_t seq;
    uint32_t startDelayMs, durationMs;
    RotorPassPoint pts[ROTOR_PASS_MAX_PTS];
};  // 16 + 4*TRK_PTS byte

constexpr int16_t ROTOR_SERVO_CENTER = 1350;   // 135.0 gradi, centro dei 270 di corsa
constexpr int16_t ROTOR_SERVO_MIN    = 0;
constexpr int16_t ROTOR_SERVO_MAX    = 2700;
// Limite di sicurezza MECCANICO sull'elevazione (gradi sopra l'orizzonte): con boom lungo ~1m
// oltre questo punto il boom impatta sulla forcella del rotore. 90.0 = mai oltre lo zenit.
// Da RESTRINGERE (es. 80-85) una volta misurato il vero angolo libero sul disegno Fusion360.
constexpr float ROTOR_EL_MAX_DEG = 90.0f;

uint8_t  rotorMac[6] = {0,0,0,0,0,0};
bool     rotorPaired = false;
bool     rotorPairing = false;
unsigned long rotorLastRecv = 0, rotorPairStart = 0, rotorPairLast = 0;
int      rotorPairSent = 0, rotorPairFail = 0;
uint32_t rotorSeq = 0;
int16_t  rotorRemoteAz = 0, rotorRemoteEl = 0;     // ultimo stato servo ricevuto (decideg)
bool     rotorRemoteParked = false;

int16_t  rotorTrimDeciDeg = 0;         // correzione meccanica fissa (bussola/montaggio), persiste tra calibrazioni
int16_t  rotorElTrimDeciDeg = 0;       // correzione meccanica fissa dello zero elevazione (corno del servo), persiste sempre
bool     rotorAzReverse = true;        // true se il corno del servo azimut è montato al contrario (senso di rotazione invertito) - confermato invertito sul tuo rotore
bool     rotorCalibrated = false;      // true se orientato per il passaggio CORRENTE
float    rotorCalibCenterAz = 0;       // bearing bussola a cui e' orientata la base (centro corsa AZ)
unsigned long rotorLastSendMs = 0;
int      rotorTrackedSat = -1;         // trkSat per cui vale la calibrazione attuale (-1 = nessuna)
bool     rotorPassSent = false;        // true se il passaggio CORRENTE e' gia' stato inviato in blocco al rotore
                                        // (rotorTick() smette di mandare GOTO continui: il rotore e' autonomo)

enum RotorUiState : uint8_t { ROTOR_UI_CALIB, ROTOR_UI_READY };
RotorUiState rotorUiState = ROTOR_UI_READY;
float    rotorCalibTargetAz = 0;       // bearing proposto per la calibrazione in corso
float    rotorCalibHalfSpan = 0;       // ampiezza richiesta dal passaggio (solo informativo)
int16_t  rotorCalibNudgeDeciDeg = 0;   // aggiustamento fine con le freccette durante QUESTA calibrazione
AppState rotorPendingAfterCalib = APP_TRACK;

static float rotorAngDiff(float a, float b) {         // differenza angolare con segno, in -180..180
    float d = fmod(a - b + 540.0, 360.0) - 180.0;
    return (float)d;
}

static void rotorAddPeer(const uint8_t* mac) {
    esp_now_peer_info_t p = {};
    memcpy(p.peer_addr, mac, 6);
    p.channel = LOOP_CHANNEL; p.encrypt = false;
    esp_now_del_peer(mac);
    esp_now_add_peer(&p);
}

void rotorOnRecv(const esp_now_recv_info* info, const uint8_t* data, int len) {
    Serial.printf("[ROTOR-RECV] len=%d magic=%02X type=%02X from=%02X:%02X:%02X:%02X:%02X:%02X\n",
                  len, len > 0 ? data[0] : 0, len > 1 ? data[1] : 0,
                  info->src_addr[0], info->src_addr[1], info->src_addr[2],
                  info->src_addr[3], info->src_addr[4], info->src_addr[5]);
    if (len < 4) return;
    if (data[0] != ROTOR_MAGIC) return;
    uint8_t type = data[1];
    const uint8_t* mac = info->src_addr;
    if (rotorPairing && type == RRSP_STATUS) {
        memcpy(rotorMac, mac, 6);
        rotorPaired = true;
        rotorPairing = false;
        rotorAddPeer(rotorMac);
        loopCfgDirty = true;    // riusa il flush-su-SD gia' esistente della Loop
    }
    if (type != RRSP_STATUS) return;
    if (len != (int)sizeof(RotorStatus)) return;
    if (!rotorPaired || memcmp(mac, rotorMac, 6) != 0) return;
    const RotorStatus* st = (const RotorStatus*)data;
    rotorRemoteAz = st->az;
    rotorRemoteEl = st->el;
    rotorRemoteParked = (st->flags & RFLAG_PARKED) != 0;
    rotorLastRecv = millis();
}

static void rotorEspNowInit() {
    loopEspNowInit();   // init condivisa della radio ESP-NOW (idempotente)
}

static void rotorSendRaw(uint8_t type, int16_t azDeci, int16_t elDeci) {
    rotorEspNowInit();
    if (!rotorPaired && type != RCMD_PAIR) return;
    RotorCmd p = {};
    p.magic = ROTOR_MAGIC; p.type = type; p.proto = ROTOR_PROTO;
    p.az = azDeci; p.el = elDeci; p.seq = ++rotorSeq;
    uint8_t bcast[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
    const uint8_t* dst = rotorPaired ? rotorMac : bcast;
    esp_now_send(dst, (uint8_t*)&p, sizeof(p));
}

static void rotorPairTick() {
    if (!rotorPairing) return;
    unsigned long now = millis();
    if (now - rotorPairStart > 10000) { rotorPairing = false; return; }
    if (now - rotorPairLast >= 500) {
        rotorPairLast = now;
        // Se nel frattempo qualcosa (es. un retry del bootUpdate) ci ha
        // riassociati a una rete, esp_wifi_set_channel() da solo non basta:
        // mentre si e' connessi/associati il canale resta bloccato da quell'AP.
        if (WiFi.status() == WL_CONNECTED) loopWifiBringUp();
        esp_wifi_set_channel(LOOP_CHANNEL, WIFI_SECOND_CHAN_NONE);
        uint8_t bcast[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
        rotorAddPeer(bcast);
        RotorCmd p = {};
        p.magic = ROTOR_MAGIC; p.type = RCMD_PAIR; p.proto = ROTOR_PROTO;
        p.seq = ++rotorSeq;
        esp_err_t r = esp_now_send(bcast, (uint8_t*)&p, sizeof(p));
        if (r == ESP_OK) rotorPairSent++; else rotorPairFail++;
        wifi_mode_t dbgMode = WIFI_MODE_NULL; uint8_t dbgCh = 0; wifi_second_chan_t dbgCh2;
        esp_wifi_get_mode(&dbgMode);
        esp_wifi_get_channel(&dbgCh, &dbgCh2);
        Serial.printf("[ROTOR-PAIR] send r=%d sent=%d fail=%d mode=%d ch=%d wifiStatus=%d\n",
                      (int)r, rotorPairSent, rotorPairFail, (int)dbgMode, (int)dbgCh, (int)WiFi.status());
    }
}

static void rotorStartPairing() {
    // Reset completo e INCONDIZIONATO, come loopStartPairing(): se il Cardputer
    // e' connesso a una rete di casa (es. bootUpdate all'avvio), restare "in
    // modalita' STA" non basta a liberare il canale - bisogna staccarsi
    // davvero, altrimenti esp_wifi_set_channel() in rotorPairTick() non ha
    // alcun effetto finche' si e' ancora associati a quell'AP.
    if (loopEspNowInited) {
        esp_now_deinit();
        loopEspNowInited = false;
    }
    loopWifiBringUp();
    rotorEspNowInit();
    uint8_t bcast[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
    rotorAddPeer(bcast);
    if (loopPaired) loopAddPeer(loopMac);   // il deinit sopra ha cancellato anche questo peer
    rotorPairing = true;
    rotorPairStart = millis();
    rotorPairLast = 0;
    rotorPairSent = 0;
    rotorPairFail = 0;
    rotorCalibrated = false;
    rotorTrackedSat = -1;
}

static void rotorUnpair() {
    rotorPaired = false;
    memset(rotorMac, 0, 6);
    rotorCalibrated = false;
    rotorTrackedSat = -1;
    loopCfgDirty = true;
}

static bool rotorIsLinked() { return rotorPaired && (millis() - rotorLastRecv < 3000); }

// Heartbeat periodico: il rotore risponde con lo stato SOLO quando riceve un comando
// (non manda nulla di spontaneo). Senza polling, appena non c'e' un passaggio attivo che
// fa scorrere i GOTO (rotorTick()), rotorIsLinked() scade dopo 3s e lo schermo mostra
// "LINK PERSO" anche se il rotore sta benissimo. Niente a che fare con rotorSendPass():
// qui NON si manda nulla mentre un passaggio autonomo e' caricato, apposta, per lasciare
// il radio libero (es. Doppler 705) com'era nell'idea originale.
static unsigned long rotorHeartbeatMs = 0;
static bool onRotorScreen() {
    switch (currentAppState) {
        case APP_TRACK: case APP_TRACK_ROT:
            return true;
        default: return false;
    }
}
static void rotorHeartbeatTick() {
    if (!rotorPaired || rotorPassSent || !onRotorScreen()) return;
    unsigned long now = millis();
    if (now - rotorHeartbeatMs >= 1500) {
        rotorHeartbeatMs = now;
        rotorSendRaw(RCMD_GET, 0, 0);
    }
}

// Dispatcher unico per il callback ESP-NOW: lo smistiamo in base al magic byte
// (0xBC = Loop, 0xBD = Rotore). ESP-NOW permette un solo callback registrato.
static void espNowDispatchRecv(const esp_now_recv_info* info, const uint8_t* data, int len) {
    if (len < 1) return;
    if (data[0] == LOOP_MAGIC) { loopOnRecv(info, data, len); return; }
    if (data[0] == ROTOR_MAGIC) { rotorOnRecv(info, data, len); return; }
}

static bool loopWifiBringUp() {
    // Avvia esplicitamente il driver WiFi in modalita' STA, senza connettersi
    WiFi.persistent(false);
    WiFi.disconnect(true, true);
    delay(50);
    WiFi.mode(WIFI_STA);
    delay(50);
    // Avvio esplicito del driver WiFi (WiFi.mode da solo non basta sempre)
    esp_err_t rs = esp_wifi_start();
    Serial.printf("[WiFi] esp_wifi_start r=%d\n", (int)rs);
    delay(50);
    wifi_mode_t actual = WIFI_MODE_NULL;
    esp_wifi_get_mode(&actual);
    Serial.printf("[WiFi] get_mode=%d\n", (int)actual);
    esp_wifi_set_channel(LOOP_CHANNEL, WIFI_SECOND_CHAN_NONE);
    return (actual == WIFI_MODE_STA || actual == WIFI_MODE_APSTA);
}

static void loopEspNowInit() {
    if (loopEspNowInited) return;
    // 1) Assicuriamoci che il driver WiFi sia su
    loopWifiBringUp();
    // 2) Init ESP-NOW
    esp_err_t r = esp_now_init();
    loopInitErr = (int)r;
    Serial.printf("[ESP-NOW] init r=%d\n", (int)r);
    if (r != ESP_OK) return;
    esp_now_register_recv_cb(espNowDispatchRecv);   // dispatcher condiviso Loop+Rotore
    uint8_t bcast[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
    loopAddPeer(bcast);
    if (loopPaired) loopAddPeer(loopMac);
    if (rotorPaired) rotorAddPeer(rotorMac);
    loopEspNowInited = true;
    Serial.printf("[ESP-NOW] inited ok, canale %d\n", LOOP_CHANNEL);
}

static void loopSendCmd(uint8_t type, int32_t value) {
    if (!loopEspNowInited) loopEspNowInit();
    if (!loopPaired && type != LCMD_PAIR) return;
    LoopCmd p = {};
    p.magic = LOOP_MAGIC; p.type = type; p.proto = LOOP_PROTO; p.idx = 0;
    p.value = value; p.seq = ++loopSeq;
    uint8_t bcast[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
    const uint8_t* dst = loopPaired ? loopMac : bcast;
    esp_now_send(dst, (uint8_t*)&p, sizeof(p));
}

// Variante per MEM_GO: l'indice memoria va nel campo idx, non in value
// (loopSendCmd mette sempre idx=0, quindi richiamava sempre la memoria 0)
static void loopSendMemGo(uint8_t idx) {
    if (!loopEspNowInited) loopEspNowInit();
    if (!loopPaired) return;
    LoopCmd p = {};
    p.magic = LOOP_MAGIC; p.type = LCMD_MEM_GO; p.proto = LOOP_PROTO; p.idx = idx;
    p.value = 0; p.seq = ++loopSeq;
    esp_now_send(loopMac, (uint8_t*)&p, sizeof(p));
}

// Variante per MEM_SET: trasporta idx + nome + value (LOOP_POS_CURRENT = posizione attuale)
static void loopSendMemSet(uint8_t idx, const char* name, int32_t value) {
    if (!loopEspNowInited) loopEspNowInit();
    if (!loopPaired) return;
    LoopCmd p = {};
    p.magic = LOOP_MAGIC; p.type = LCMD_MEM_SET; p.proto = LOOP_PROTO; p.idx = idx;
    p.value = value; p.seq = ++loopSeq;
    if (name) { strncpy(p.name, name, LOOP_NAME_LEN - 1); p.name[LOOP_NAME_LEN - 1] = 0; }
    esp_now_send(loopMac, (uint8_t*)&p, sizeof(p));
}

static void loopRequestMemList() {
    loopSendCmd(LCMD_MEM_LIST, 0);
}

// Heartbeat periodico: tiene attivo il flusso di status dalla ESP32 Loop.
// La Loop invia stato spontaneo ogni 1s solo se vede attivita' dal master negli ultimi 30s.
// Senza heartbeat, aprendo una schermata senza comandi, il link scade dopo pochi secondi.
static unsigned long loopHeartbeatMs = 0;
static bool onLoopScreen() {
    switch (currentAppState) {
        case APP_LOOP_MENU: case APP_LOOP_MEMORIES: case APP_LOOP_LIMITS: case APP_LOOP_CALIB:
            return true;
        default: return false;
    }
}
static void loopHeartbeatTick() {
    if (!loopPaired || !onLoopScreen()) return;   // non tocca la radio se non si e' sulla schermata Loop
    unsigned long now = millis();
    if (now - loopHeartbeatMs >= 8000) {
        loopHeartbeatMs = now;
        loopSendCmd(LCMD_GET, 0);
    }
}

int loopPairSent = 0;
unsigned long loopPairLast = 0;

static void loopPairTick() {
    if (!loopPairing) return;
    unsigned long now = millis();
    if (now - loopPairStart > 10000) { loopPairing = false; return; }
    if (now - loopPairLast >= 500) {
        loopPairLast = now;
        // Verifica driver WiFi: se non e' STA, ripartiamo da capo
        wifi_mode_t actual = WIFI_MODE_NULL;
        esp_wifi_get_mode(&actual);
        if (actual != WIFI_MODE_STA && actual != WIFI_MODE_APSTA) {
            // Driver spento o in modo sbagliato: deinit espnow, reinit tutto
            esp_now_deinit();
            loopEspNowInited = false;
            loopWifiBringUp();
            loopEspNowInit();
        }
        esp_wifi_set_channel(LOOP_CHANNEL, WIFI_SECOND_CHAN_NONE);
        // Ri-registra il peer broadcast (idempotente)
        uint8_t bcast[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
        loopAddPeer(bcast);
        if (rotorPaired) rotorAddPeer(rotorMac);   // il deinit qui sopra ha cancellato anche questo peer
        LoopCmd p = {};
        p.magic = LOOP_MAGIC; p.type = LCMD_PAIR; p.proto = LOOP_PROTO; p.idx = 0;
        p.value = 0; p.seq = ++loopSeq;
        esp_err_t r = esp_now_send(bcast, (uint8_t*)&p, sizeof(p));
        loopPairLastErr = (int)r;
        esp_wifi_get_mode(&actual);
        Serial.printf("[ESP-NOW] send r=%d sent=%d fail=%d init=%d ch=%d mode=%d\n",
                      (int)r, loopPairSent, loopPairFail, loopInitErr, LOOP_CHANNEL, (int)actual);
        if (r == ESP_OK) loopPairSent++;
        else loopPairFail++;
    }
}

static void loopStartPairing() {
    // Reset completo: deinit prima, poi reinit pulita
    if (loopEspNowInited) {
        esp_now_deinit();
        loopEspNowInited = false;
    }
    loopWifiBringUp();
    loopEspNowInit();
    uint8_t bcast[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
    loopAddPeer(bcast);
    loopPairing = true;
    loopPairStart = millis();
    loopPairLast = 0;
    loopPairSent = 0;
    loopPairFail = 0;
    loopPairLastErr = 0;
    loopPairDidInit = true;
    wifi_mode_t m = WIFI_MODE_NULL;
    esp_wifi_get_mode(&m);
    Serial.printf("[ESP-NOW] pairing start - init err=%d, mode=%d\n", loopInitErr, (int)m);
}

static void loopUnpair() {
    loopPaired = false;
    memset(loopMac, 0, 6);
    saveConfigToSD();
}

static bool loopIsLinked() { return loopPaired && (millis() - loopLastRecv < 3000); }
int limitsIndex = 0;
int limitsStepIdx = 2;   // indice in [1,5,10,50,100,500] - default 10

// NB: struct LoopMemory e' dichiarata piu' in alto per l'auto-prototype;
// qui c'e' SOLO la definizione dell'array (non si puo' definire due volte).
LoopMemory loopMemories[8] = {
    {"80m", 4200}, {"40m", 2800}, {"30m", 2100}, {"20m", 1400},
    {"17m", 950},  {"15m", 700},  {"12m", 500},  {"10m", 300}
};
int selectedMemoryIndex = 0;

// ==================== STAZIONE ====================
// qthLoc/qthAltM dichiarate qui fuori (non dentro #if FEAT_SAT) perche' le usa anche gpsTick(),
// che e' sempre compilata, anche nelle build "a pezzi" (es. BUILD_CW) senza i satelliti
char qthLoc[8] = "";                   // locatore (vuoto alla prima installazione)
int  qthAltM = 0;                      // altitudine in metri
#if FEAT_SAT
int  minElev = 10;                     // elevazione minima dei passaggi elencati
bool timeLocal = true;                 // orari dei passaggi in ora locale (fuso dei Settaggi) o UTC
bool bootUpdate = true;                // all'accensione: ora, TLE e passaggi in automatico (se c'e' una rete nota)
double qthLat = 0, qthLon = 0;
bool qthOk = false;
sgp4lite::Observer obs;
uint32_t tleDownloaded = 0;            // quando sono stati scaricati i TLE (secondi dal 2000)

// ==================== SATELLITI ====================
const int MAX_XP = 40;   // 36 + margine: le 2 righe DEMO sono aggiunte per ultime e con la lista piena restavano fuori
const int MAX_SATS = 28;   // 26 + margine: il DEMO va aggiunto per ultimo e con la lista piena restava fuori
Xpdr xps[MAX_XP];
int nXp = 0;
Sat sats[MAX_SATS];
int nSats = 0;
char favList[160] = "";                // preferiti salvati (numeri NORAD separati da virgola)
bool favDefault = true;                // nessuna lista salvata: valgono i preferiti predefiniti

// ==================== PASSAGGI ====================
const int MAX_PASSES = 50;            // ridotto da 80: libera ~0,8KB di RAM
Pass passes[MAX_PASSES];
int nPasses = 0;
bool aosAlarmOn = true;              // allarme acustico quando un sat preferito sta per sorgere
unsigned long aosAlarmLastMs = 0;    // ultimo beep (per non ripetere)
uint32_t aosAlarmLastEpoch = 0;      // AOS del passaggio per cui abbiamo gia' allertato
bool predRunning = false, predValid = false, predNeeded = true;
uint32_t predStart = 0;
int passSel = 0, passTop = 0;
bool passFavOnly = false;
String passStatus = "";
uint16_t passStatusColor = TFT_LIGHTGREY;

int satSel = 0, satTop = 0;

// ==================== TRACKING ====================
int trkSat = 0;                        // satellite seguito
int trkXp = 0;                         // transponder scelto
Pass trkPass;
bool trkPassOk = false;
const int TRK_PTS = 48;
static_assert(TRK_PTS == ROTOR_PASS_MAX_PTS, "TRK_PTS deve combaciare con ROTOR_PASS_MAX_PTS (passaggio autonomo rotore)");
float trkAz[TRK_PTS], trkEl[TRK_PTS];
int trkPage = 0;                       // 0 tracking, 1 dettagli passaggio
uint32_t trkDnSat = 0;                 // lineari: punto del transponder scelto (downlink al satellite, Hz)
unsigned long trkLastDraw = 0;
AppState trkBack = APP_PASSES;
M5Canvas polarSpr(&M5.Display);
M5Canvas textSpr(&M5.Display);
bool trkSprites = false;

// ==================== RADIO IC-705 ====================
icom705::Config radioCfg = {icom705::MODE_AP, "", "", "", "", ""};   // tutto vuoto alla prima installazione
qmx::Config qmxCfg = {0};
enum RadioType { RT_IC705 = 0, RT_XIEGU_G90 = 1, RT_XIEGU_X6100 = 2, RT_QMX = 3, RT_TRUSDX = 4 };
static const int RT_COUNT = 5;
static const char* const radioTypeNames[RT_COUNT] = {"IC-705", "Xiegu G90", "Xiegu X6100", "QMX", "(tr)uSDX"};
int radioType = RT_IC705;
static bool typeIsIcom(int t) { return t == RT_IC705 || t == RT_XIEGU_G90 || t == RT_XIEGU_X6100; }
static bool typeIsKenwood(int t) { return t == RT_QMX || t == RT_TRUSDX; }
static bool typeHasWifi(int t) { return t == RT_IC705; }
static uint8_t typeDefaultCivAddr(int t) {
    if (t == RT_IC705) return 0xA4;
    if (t == RT_XIEGU_G90 || t == RT_XIEGU_X6100) return 0x70;
    return 0;
}
uint8_t civAddr = 0xA4;                // indirizzo CI-V predefinito dell'IC-705
int radioSel = 0, radioTop = 0;
const int RADIO_ITEMS = 10;
int radioEditField = 0;                // campo in modifica (1..5)
char radioEditBuf[64] = "";
uint64_t radioFreq = 0;                // ultima frequenza letta dalla radio (Hz)
int radioModeCode = -1;                // ultimo modo letto (codice CI-V)
unsigned long radioReadyMillis = 0, radioLastPoll = 0, radioLastReply = 0;
bool radioNetWifi = false;             // modo "stessa rete": il WiFi l'ha aperto il programma
String radioLocalErr = "";             // errori prima di avviare il collegamento (es. rete di casa non trovata)
int radioShownState = -1;

// ---- controllo della radio durante i satelliti
enum { ENG_OFF = 0, ENG_SETUP, ENG_ON, ENG_RESTORING };
int engState = ENG_OFF;                // radio agganciata al tracking?
bool linLocked = false;                // lineari: false = ricerca dal VFO della radio, true = agganciato (pilota il Cardputer)
bool radioTx = false;                  // la radio sta trasmettendo (letto con 1C 00)
bool scanInBand = false;               // lineari in ricerca: il VFO e' dentro il transponder
double scanDnSat = 0;                  // lineari in ricerca: dove si ascolta sul satellite (Hz)
double trkRxNow = 0, trkTxNow = 0;     // ultime frequenze calcolate/impostate (per lo schermo)
String radioMsg = "";                  // ultimo messaggio sul controllo della radio
uint16_t radioMsgCol = TFT_WHITE;
unsigned long radioMsgMs = 0;
bool restorePrompt = false;            // alla connessione: c'e' un ripristino in sospeso, chiedere
bool radioDiag = false;                // schermata di diagnostica USB (tasto D nella pagina Radio)
#define RESTORE_FILE "/705SAT/radio_restore.txt"
RadioSnap snap = {};                   // punto di ripristino (anche sulla SD)
bool rxReadOk = false, txKnown = false;
uint32_t rxRead = 0;                   // frequenza RX letta dal VFO (lineari in ricerca)
double lastSetRx = 0, lastSetTx = 0;   // ultime frequenze mandate alla radio
bool linCw = false;                    // lineari: CW invece di SSB
char locEdit[8] = "";
int timeEditPos = 0;
String editError = "";
#endif

// ==================== LAUNCHER ====================
int launcherIndex = 0;
int contestSel = 0;             // indice contest selezionato nella lista (CONTEST)
int contestTop = 0;             // scrolling: primo contest visibile
bool cstAutoStart = false;        // all'apertura della pagina Contest: aggiorna se serve
int totalApps = 6;
int appList[12] = {0, 1, 2, 11, 12, 5, 7, 8, 10}; // voci del launcher (CONTEST id 12, CW ASSIST id 13)

// ==================== SETTAGGI ====================
int settingsPos = 0;           // 0 standby, 1 luminosita', 2 volume, 3 fuso, 4 WiFi1, 5 WiFi2, 6 sincronizza
int SETTINGS_ITEMS = 11;
int setMap[26] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17};   // voci dei Settaggi presenti in questa versione
int wifiEditSlot = 0;
int wifiListSel = 0;
int wifiEditField = 0;         // 0 SSID, 1 password
int settingsTop = 0;           // prima riga visibile (lista che scorre)
bool logSessionActive = false; // il Log e' stato avviato (serve per saltare dal Cluster al log)

// ==================== DX CLUSTER ====================
char clHost[48] = "dxfun.com";
int  clPort = 8000;
int  clEditField = 0;          // 0 host, 1 porta
const int MAX_SPOTS = 30;             // ridotto da 60: libera ~0,8KB di RAM
Spot spots[MAX_SPOTS];
int spotCount = 0;
#if FEAT_LOG

WiFiClient clClient;
#endif
bool clConnected = false;
bool clAutoStart = false;
bool clDirty = false;
unsigned long clLastDraw = 0;
String clLine = "";
String clStatus = "";
uint16_t clStatusColor = TFT_LIGHTGREY;
int clStage = 0;               // 0 attesa banner, 1 login inviato, 2 pronto
unsigned long clConnectMillis = 0, clStageMillis = 0, clBackfillUntil = 0;
unsigned long clLastRxMs = 0;  // ultimo byte ricevuto dal cluster (serve per capire quando il server ha finito di scrivere)
unsigned long clShMs = 0;      // quando e' stato mandato sh/dx
int  clShTries = 0;            // tentativi di sh/dx 30 (massimo 2)
bool clShGot = false;          // e' arrivato almeno uno spot dell'elenco richiesto
static const unsigned long CL_LOGIN_MIN_MS = 5000;     // attesa minima dopo il login prima di sh/dx 30
static const unsigned long CL_LOGIN_MAX_MS = 12000;    // oltre questo tempo si manda comunque
static const unsigned long CL_QUIET_MS = 900;          // il server e' "zitto" da almeno tanto
bool clBackfill = false;
bool clReplaceOnFirst = false;   // alla riconnessione gli spot vecchi restano visibili finche' non arriva l'elenco nuovo
unsigned long spotOkMillis = 0;  // ultimo aggiornamento spot andato a buon fine (0 = mai)
int clSize = 0;                // dimensione testo cluster: 0 grande (+50%), 1 medio (+25%), 2 normale
const int MAX_SCAN = 20;
ScanNet scanList[MAX_SCAN];
int scanCount = 0, scanSel = 0, scanTop = 0;
int clBandFilter = 0, clModeFilter = 0, clSel = 0, clTop = 0;
// ==================== POTA / SOTA ====================
const int MAX_PSPOTS = 40;           // ridotto da 100 (fino a 24 POTA + 16 SOTA circa): libera ~4,5KB di RAM
PSpot pspots[MAX_PSPOTS];
int pspotCount = 0, pSel = 0, pTop = 0;
int pSrc = 0, pBand = 0, pMode = 0;     // pSrc: 0 tutte, 1 POTA, 2 SOTA
bool pAutoStart = false;
int pInfoPage = 0;
int autoSpotMin = 10;                   // aggiornamento automatico spot: 0 = no, 1 / 5 / 10 / 15 minuti (predefinito 10)
unsigned long spotLastFetch = 0;        // 0 = mai
PSpot* pDst = pspots;                   // dove pAdd inserisce gli spot (archivio principale o buffer del download in background)
int*   pDstN = &pspotCount;
PSpot* spotTmp = nullptr;
Spot*  clSnapTmp = nullptr;             // istantanea del DX Cluster scaricata in background
int clSnapN = -1;
int spotTmpN = 0, spotTaskA = -1, spotTaskB = -1;
volatile bool spotTaskDone = false, spotTaskAbort = false;
bool pBgFetch = false;                  // download in background mentre la schermata POTA e' aperta
LastQso lastQso = {};                   // ultimo QSO salvato (per annulla/correggi)
bool logEditing = false;                // il modulo del log sta correggendo l'ultimo QSO
const LastQso* gKeepTime = nullptr;     // se impostato, saveQsoToSD() riusa data/ora originali
int statsMode = 0;                      // schermata statistiche: 0 normale, 1 conferma annullamento
String statsMsg = "";
uint16_t statsMsgColor = TFT_YELLOW;
String pStatus = "";
uint16_t pStatusColor = TFT_LIGHTGREY;
static const char* const clBandNamesIt[12] = {"TUTTE", "160m", "80m", "60m", "40m", "30m", "20m", "17m", "15m", "12m", "10m", "6m"};
static const char* const clBandNamesEn[12] = {"ALL", "160m", "80m", "60m", "40m", "30m", "20m", "17m", "15m", "12m", "10m", "6m"};
static const char* const clModeNamesIt[4] = {"TUTTI", "CW", "SSB", "DIGI"};
static const char* const clModeNamesEn[4] = {"ALL", "CW", "SSB", "DIGI"};
#define clBandNames I18N_ARR(clBandNames)   // v2.9
#define clModeNames I18N_ARR(clModeNames)


// ==================== PROTOTIPI ====================
#if FEAT_CWA
namespace cwa {                         // CW Assist (cwassist.h, incluso in fondo al file)
    void enter();
    void tick();
    void parseKey(const String& k, const String& v);
    void writeKeys(File& f);
    bool importLegacy();
}
#endif
bool initSD();
void loadConfigFromSD();
void saveConfigToSD();
void drawSplashScreen();
const char* splashStatus(uint16_t* col, bool* busy);
void drawSplashStatus(const char* t, uint16_t col);
void drawLauncherMenu();
void drawRleOn(LovyanGFX& g, int x0, int y0, const RleImg& im);
void handleLauncherInput();
void drawLogConfigScreen();
void drawLogConfigExt();
void handleLogConfigInput();
void drawLogScreen();
void drawLogExt(bool full);
void drawLogHeader();
void drawLogHeaderExt();
void handleLogInput();
static const char* logExchTypeName(int t);
static int logConfigTotal();
static int logConfigSavePos();
static int logEntryTotal();
static int logEntrySavePos();
void startLogSession();
void drawLogStats();
void drawLogStatsExt();
void handleLogStatsInput();
bool saveQsoToSD();
bool undoLastQso();
bool beginEditLastQso();
bool workedToday(const char* call);
void potaAutoTick();
void netIndicatorTick();
void getCurrentQsoTime(char* timeBuffer);
String getBandFromFreq(float freqMhz);
void drawCwSel();
void handleCwSelInput();
void runTxSession();
void drawTxMenu();
void handleTxMenuInput();
void saveTxSessionToSD();
void drawPota();
void drawPotaExt();
void handlePotaInput();
void potaRefresh();
void drawInfo();
void handleInfoInput();
void drawCwMenu();
void handleCwMenuInput();
void drawSettingsMenu();
void handleSettingsInput();
void drawCharSelectMenu();
void handleCharSelectInput();
void drawCustomInputScreen();
void handleCustomInput();
void startTraining();
void selectNewTarget();
void runTraining();
void drawTrainingScreen();
void drawListeningScreen();
void handleTrainingInput();
void finishTraining();
bool playMorse(const String& morse);
void drawReportScreen();
void drawCwExt(bool full);
void drawReportExt();
void drawLoopMenuExt();
void drawLoopMemoriesExt();
void drawLoopLimitsExt();
void drawCwSelExt();
void drawTxMenuExt();
void drawCwMenuExt();
void drawCwSettingsExt();
void drawCharSelectExt();
void drawCustomInputExt();
void drawSplashScreenExt();
void drawSplashStatusExt(const char* t, uint16_t col);
void saveCwSessionToSD();
void drawLoopMenu();
void drawLoopCalib();
void drawLoopCalibExt();
void handleLoopCalibInput();
void loopCalibEnter();
void handleLoopInput();
void drawLoopMemoriesMenu();
void handleLoopMemoriesInput();
void drawLoopLimitsMenu();
void handleLoopLimitsInput();
void drawGlobalSettings();
void drawGlobalSettingsExt();
void handleGlobalSettingsInput();
void drawWifiEdit();
void drawWifiList();
void handleWifiListInput();
void ntpPoll();
void bgSyncBegin();
bool spotFetchStart();
bool spotFetchDone();
void spotFetchEnd(bool keep);
void spotAutoTick();
void bgSyncStep();
void bgSyncCancel();
void bgSyncRetry();
bool bgSyncBusy();
void handleWifiEditInput();
void syncClockViaWifi();
void clusterPump();
void clusterStart();
void wifiScanRun();
void drawWifiScan();
void handleWifiScanInput();
static void setDefaultRst();
void drawCluster();
void drawClusterExt();
void handleClusterInput();
void drawClusterEdit();
void handleClusterEditInput();
#if FEAT_SAT
void loadSats();
void loadTle();
void updateSatData();
void satBootUpdate();
void predStartAll();
void predStep();
void drawSatMenu();
void drawSatMenuExt();
void handleSatMenuInput();
void drawClusterMenu();
void drawClusterMenuExt();
void handleClusterMenuInput();
void drawPropagation();
void drawPropagationExt();
void handlePropagationInput();
void drawTrackRot();
void drawTrackRotExt();
void handleTrackRotInput();
void drawCwSplash();
void drawCwSplashExt();
void handleCwSplashInput();
void drawPasses();
void drawPassesExt();
void handlePassesInput();
void drawSatList();
void drawSatListExt();
void handleSatListInput();
void enterTracking(int satIdx, AppState back);
void drawTracking(bool full);
void drawTrackingExt(bool full);
void handleTrackingInput();
void leaveTracking();
void drawRadio();
void drawRadioExt();
uint32_t radioExtSig();
void handleRadioInput();
void drawRadioEdit();
void handleRadioEditInput();
void radioService();
void drawLocEdit();
void handleLocEditInput();
void drawTimeEdit();
void handleTimeEditInput();
static bool radioUsesWifi();
static bool radioOn();
static void loadSnap();
static void applyQth();
static void buildFavList();
#endif

// =====================================================================
//  HELPER INPUT
//  Sulle schermate di testo (callsign, freq...) i tasti ; , . /
//  servono per scrivere: la navigazione richiede Fn premuto.
//  Nei menu (senza testo libero) funzionano anche senza Fn.
// =====================================================================
static bool escPressed() {
    auto& kb = M5Cardputer.Keyboard;
    return kb.isKeyPressed(KEY_ESC) || kb.isKeyPressed('`') || kb.isKeyPressed('~');
}

// Schermate di testo: prec = ; ,   succ = .   ('/' resta un carattere: IU1OLR/P)
static bool navPrev(bool textScreen) {
    auto& kb = M5Cardputer.Keyboard;
    if (textScreen) return kb.isKeyPressed(';') || kb.isKeyPressed(',');
    return kb.isKeyPressed(';');                      // menu: freccia SU
}

static bool navNext(bool textScreen) {
    auto& kb = M5Cardputer.Keyboard;
    return kb.isKeyPressed('.');                      // freccia GIU' (nei menu e nelle schermate di testo)
}

static char typedChar() {
    auto st = M5Cardputer.Keyboard.keysState();
    if (st.fn) return 0;
    if (!st.word.empty()) return st.word[0];
    return 0;
}

static bool appendChar(char* buf, size_t maxLen, char c) {
    size_t l = strlen(buf);
    if (l >= maxLen) return false;
    buf[l] = c;
    buf[l + 1] = '\0';
    return true;
}

static bool backspaceChar(char* buf) {
    size_t l = strlen(buf);
    if (l == 0) return false;
    buf[l - 1] = '\0';
    return true;
}

// freccia sinistra (,) o '-' = -1, freccia destra (/) o '=' = +1, con auto-repeat se tenuti premuti.
static int keyRepeatDir() {
    static unsigned long holdT = 0, lastT = 0;
    static int lastDir = 0;
    auto& kb = M5Cardputer.Keyboard;
    int dir = (kb.isKeyPressed('-') || kb.isKeyPressed(',')) ? -1 : ((kb.isKeyPressed('=') || kb.isKeyPressed('/')) ? 1 : 0);   // frecce SINISTRA / DESTRA
    lastRepeatWasFirst = false;
    if (dir == 0) { lastDir = 0; return 0; }
    unsigned long now = millis();
    if (dir != lastDir) {
        lastDir = dir; holdT = lastT = now;
        lastRepeatWasFirst = true;
        return dir;
    }
    if (now - holdT > 400 && now - lastT > 80) { lastT = now; return dir; }
    return 0;
}

// Nei testi di aiuto i codici \001..\004 diventano triangolini come le frecce della tastiera
#define K_UP "\001"
#define K_DN "\002"
#define K_LF "\003"
#define K_RT "\004"
// Disegna il testo di aiuto (con i triangolini \001..\004) su una tela generica,
// partendo da (x,y). Usata sia per lo schermo piccolo che per l'esterno.
static void drawHintOn(LovyanGFX& g, int x, int y, const char* s) {
    g.setTextSize(1);
    g.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    g.setCursor(x, y);
    for (const char* p = s; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c >= 1 && c <= 4) {
            uint16_t col = TFT_LIGHTGREY;
            if (c == 1)      g.fillTriangle(x + 3, y, x, y + 6, x + 6, y + 6, col);      // su
            else if (c == 2) g.fillTriangle(x, y, x + 6, y, x + 3, y + 6, col);          // giu'
            else if (c == 3) g.fillTriangle(x, y + 3, x + 6, y, x + 6, y + 6, col);      // sinistra
            else             g.fillTriangle(x + 6, y + 3, x, y, x, y + 6, col);          // destra
            x += 8;
            g.setCursor(x, y);
        } else {
            g.print((char)c);
            x += 6;
        }
    }
}
static void drawHint(const char* s) {
    drawHintOn(SCR, 3, 125, s);
    // Specchio sul display esterno: solo nelle schermate native a schermo intero
    // (quelle in modalita' "specchio" ricevono gia' questa riga insieme al resto).
    if (extEnabled && extUp && extNative) {
        extLcd.fillRect(0, 231, 320, 9, TFT_BLACK);
        drawHintOn(extLcd, 6, 232, s);
    }
}

// Stampa il testo alla dimensione massima richiesta, riducendola da sola se non entra in maxW pixel.
// x < 0 = centrato. Usa i colori gia' impostati. Alla fine ripristina la dimensione 1.
static void printFit(int x, int y, float maxScale, int maxW, const char* text) {
    int len = strlen(text);
    if (len == 0) return;
    float sc = maxScale;
    if (len * 6.0f * sc > maxW) sc = maxW / (len * 6.0f);
    if (sc < 1.0f) sc = 1.0f;
    if (x < 0) x = (240 - (int)(len * 6.0f * sc)) / 2;
    SCR.setTextSize(sc);
    SCR.setCursor(x, y);
    SCR.print(text);
    SCR.setTextSize(1);
}

// Batteria: percentuale in alto a destra, verde > 50%, gialla 20-50%, rossa < 20%
static int battShown = -2;                 // valore gia' scritto sullo schermo
static void batteryDraw() {
    battShown = battLevel;
    if (battLevel < 0) return;
    char b[8];
    snprintf(b, sizeof(b), "%d%%", battLevel);
    uint16_t col = battLevel > 50 ? TFT_GREEN : (battLevel >= 20 ? TFT_YELLOW : TFT_RED);
    SCR.fillRect(204, 0, 36, 11, TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setTextColor(col, TFT_BLACK);
    int tx = 238 - (int)strlen(b) * 6;
    SCR.setCursor(tx, 2);
    SCR.print(b);
}

static void batteryRead() {
    int lv = M5.Power.getBatteryLevel();
    battLevel = (lv < 0 || lv > 100) ? -1 : lv;
    battReadMillis = millis();
}

static void batteryTick() {
    unsigned long now = millis();
    if (battLevel < 0 || now - battReadMillis > 20000) batteryRead();
    if (battLevel != battShown) { battDrawMillis = now; batteryDraw(); }      // si riscrive solo se la percentuale cambia
}

static int curChar() { return sessChar > 0 ? sessChar : (txActive ? txWpm : charWpm); }
static int curEff()  { return sessChar > 0 ? sessEff : (txActive ? txWpm : effWpm); }
static int curTone() { return txActive ? txToneHz : toneHz; }
static int curVol()  { return txActive ? txVolume : volumeLevel; }

static void copyStr(char* dst, size_t n, const String& s) {
    strncpy(dst, s.c_str(), n - 1);
    dst[n - 1] = '\0';
}

// ---------------------------------------------------------------------
//  OROLOGIO UTC
//  Data e ora si inseriscono a mano nel Log Setup; da li' in poi il
//  firmware le mantiene aggiornate (cambio giorno e anni bisestili
//  compresi). Lo standby dello schermo non lo ferma. Se spegni il
//  dispositivo va reinserito.
// ---------------------------------------------------------------------
uint32_t clockBaseEpoch = 0;     // secondi dal 2000-01-01 00:00:00 UTC a clockRefMillis
unsigned long clockRefMillis = 0;
bool clockSet = false;           // l'orologio ha un valore valido (manuale o sincronizzato)
bool clockSynced = false;        // impostato via WiFi/NTP in questa accensione
int lastClockMinute = -1;
String setupError = "";

// Reti WiFi memorizzate (max 5): all'avvio del collegamento si cerca la piu' forte tra quelle presenti.
// Salvate in config.txt in chiaro.
#define MAX_WIFI 5
char wifiSsid[MAX_WIFI][33] = {"", "", "", "", ""};
char wifiPass[MAX_WIFI][64] = {"", "", "", "", ""};
int langCfg = 0;                 // v2.9: 0 = italiano, 1 = inglese (LANG nel config; vale dal riavvio)
bool autoSyncTime = true;        // sincronizza l'ora da sola quando si collega al WiFi (cluster)
bool ntpPending = false;
unsigned long ntpStartMillis = 0;
static int wifiSavedCount() {
    int c = 0;
    for (int i = 0; i < MAX_WIFI; i++) if (strlen(wifiSsid[i]) > 0) c++;
    return c;
}
String syncStatus = "";
uint16_t syncStatusColor = TFT_LIGHTGREY;
bool syncCancelled = false;
int utcOffsetMin = 0;            // differenza ora locale - UTC, in minuti (solo per l'inserimento manuale)

static bool isLeapYear(int y) { return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0); }

static int daysInMonth(int y, int m) {
    static const uint8_t dm[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return (m == 2 && isLeapYear(y)) ? 29 : dm[m - 1];
}

static uint32_t toEpoch(int Y, int M, int D, int h, int mi, int s) {
    uint32_t days = 0;
    for (int y = 2000; y < Y; y++) days += isLeapYear(y) ? 366 : 365;
    for (int m = 1; m < M; m++) days += daysInMonth(Y, m);
    days += D - 1;
    return days * 86400UL + h * 3600UL + mi * 60UL + s;
}

static void fromEpoch(uint32_t e, int& Y, int& M, int& D, int& h, int& mi, int& s) {
    uint32_t days = e / 86400UL;
    uint32_t rem = e % 86400UL;
    h = rem / 3600;
    mi = (rem % 3600) / 60;
    s = rem % 60;
    Y = 2000;
    while (true) {
        uint32_t yd = isLeapYear(Y) ? 366 : 365;
        if (days >= yd) { days -= yd; Y++; } else break;
    }
    M = 1;
    while (days >= (uint32_t)daysInMonth(Y, M)) { days -= daysInMonth(Y, M); M++; }
    D = days + 1;
}

static void clockNow(int& Y, int& M, int& D, int& h, int& mi, int& s) {
    uint32_t e = clockBaseEpoch + (millis() - clockRefMillis) / 1000UL;
    fromEpoch(e, Y, M, D, h, mi, s);
}

static bool validDateTime() {
    if (strlen(dateStr) != 6 || strlen(timeStr) != 4) return false;
    for (int i = 0; i < 6; i++) if (!isdigit(dateStr[i])) return false;
    for (int i = 0; i < 4; i++) if (!isdigit(timeStr[i])) return false;
    int D = (dateStr[0] - '0') * 10 + (dateStr[1] - '0');
    int M = (dateStr[2] - '0') * 10 + (dateStr[3] - '0');
    int Y = 2000 + (dateStr[4] - '0') * 10 + (dateStr[5] - '0');
    int h = (timeStr[0] - '0') * 10 + (timeStr[1] - '0');
    int mi = (timeStr[2] - '0') * 10 + (timeStr[3] - '0');
    if (M < 1 || M > 12) return false;
    if (D < 1 || D > daysInMonth(Y, M)) return false;
    return h < 24 && mi < 60;
}

// Tornando al Log Setup mostra data/ora correnti (non quelle inserite all'inizio)
static void syncSetupFieldsFromClock() {
    if (!clockSet) return;
    int Y, M, D, h, mi, s;
    if (clockSynced) clockNow(Y, M, D, h, mi, s);                 // sincronizzato: mostra UTC
    else {                                                        // manuale: mostra ora locale
        int64_t e = (int64_t)clockBaseEpoch + (millis() - clockRefMillis) / 1000UL + (int64_t)utcOffsetMin * 60;
        if (e < 0) e = 0;
        fromEpoch((uint32_t)e, Y, M, D, h, mi, s);
    }
    snprintf(dateStr, sizeof(dateStr), "%02d%02d%02d", D, M, Y % 100);
    snprintf(timeStr, sizeof(timeStr), "%02d%02d", h, mi);
}

static void offsetStr(char* b, size_t n) {
    int a = abs(utcOffsetMin);
    snprintf(b, n, "UTC%c%d:%02d", utcOffsetMin < 0 ? '-' : '+', a / 60, a % 60);
}

static const int sleepOptions[] = {15, 30, 60, 120, 300, 0};
static void cycleSleep(int dir) {
    int n = sizeof(sleepOptions) / sizeof(sleepOptions[0]);
    int idx = 2;
    for (int i = 0; i < n; i++) if (sleepOptions[i] == sleepSecs) idx = i;
    idx = (idx + dir + n) % n;
    sleepSecs = sleepOptions[idx];
}

#if FEAT_SAT
static uint32_t nowEpoch() { return clockBaseEpoch + (millis() - clockRefMillis) / 1000UL; }
static double nowT() { return (double)clockBaseEpoch + (double)(millis() - clockRefMillis) / 1000.0; }
// ora da mostrare (UTC o locale secondo i Settaggi): "HH:MM"
static void fmtHM(uint32_t t, char* b, size_t n) {
    int64_t e = (int64_t)t + (timeLocal ? (int64_t)utcOffsetMin * 60 : 0);
    if (e < 0) e = 0;
    int Y, M, D, h, mi, s;
    fromEpoch((uint32_t)e, Y, M, D, h, mi, s);
    snprintf(b, n, "%02d:%02d", h, mi);
}

static void fmtHMS(uint32_t t, char* b, size_t n) {
    int64_t e = (int64_t)t + (timeLocal ? (int64_t)utcOffsetMin * 60 : 0);
    if (e < 0) e = 0;
    int Y, M, D, h, mi, s;
    fromEpoch((uint32_t)e, Y, M, D, h, mi, s);
    snprintf(b, n, "%02d:%02d:%02d", h, mi, s);
}

// durata: "mm:ss" sotto l'ora, altrimenti "h:mm h"
static void fmtDur(long sec, char* b, size_t n) {
    if (sec < 0) sec = 0;
    if (sec < 3600) snprintf(b, n, "%02ld:%02ld", sec / 60, sec % 60);
    else snprintf(b, n, "%ldh%02ld", sec / 3600, (sec % 3600) / 60);
}

// ---------------------------------------------------------------------
//  LOCATORE -> latitudine / longitudine (centro del quadrato)
// ---------------------------------------------------------------------
static bool locToLatLon(const char* loc, double& lat, double& lon) {
    int n = strlen(loc);
    if (n != 4 && n != 6) return false;
    char a = toupper(loc[0]), b = toupper(loc[1]);
    if (a < 'A' || a > 'R' || b < 'A' || b > 'R') return false;
    if (!isdigit(loc[2]) || !isdigit(loc[3])) return false;
    lon = (a - 'A') * 20.0 - 180.0 + (loc[2] - '0') * 2.0;
    lat = (b - 'A') * 10.0 - 90.0 + (loc[3] - '0') * 1.0;
    if (n == 6) {
        char c = toupper(loc[4]), d = toupper(loc[5]);
        if (c < 'A' || c > 'X' || d < 'A' || d > 'X') return false;
        lon += (c - 'A' + 0.5) * (2.0 / 24.0);
        lat += (d - 'A' + 0.5) * (1.0 / 24.0);
    } else {
        lon += 1.0;
        lat += 0.5;
    }
    return true;
}

static void applyQth() {
    qthOk = locToLatLon(qthLoc, qthLat, qthLon);
    if (qthOk) sgp4lite::setObserver(obs, qthLat, qthLon, qthAltM);
    predNeeded = true;
    predValid = false;
}

static const char* compass(float az) {
    static const char* const n[8] = {"N", "NE", "E", "SE", "S", T("SO", "SW"), T("O", "W"), T("NO", "NW")};
    int i = (int)((az + 22.5f) / 45.0f) & 7;
    return n[i];
}

#endif


// =====================================================================
//  GPS (modulo NMEA su UART): aggiorna data/ora UTC, locatore e quota
// =====================================================================
bool gpsOn = false;                   // lettura GPS attiva
int  gpsRxPin = 1;                    // pin ESP32 collegato al TX del modulo GPS (Unit GPS sulla Grove: G1; Cap LoRa-1262: G15)
int  gpsBaud = 115200;                // Cap LoRa-1262: 115200; moduli u-blox classici: 9600
static gps::Parser gpsP;
static bool gpsStarted = false;
static int  gpsStartedRx = -1, gpsStartedBaud = 0;
static unsigned long gpsLastByte = 0, gpsLastClockApply = 0;
static bool gpsHadFix = false;
static char gpsLocApplied[8] = "";
static bool gpsCfgDirty = false;

static void gpsStop() {
    if (gpsStarted) { Serial1.end(); gpsStarted = false; }
    gpsHadFix = false;
}
static void gpsClockApply(const gps::Fix& f) {
    // giorni dal 2000-01-01 (algoritmo civile)
    int y = f.Y - (f.M <= 2), era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400;
    int doy = (153 * (f.M + (f.M > 2 ? -3 : 9)) + 2) / 5 + f.D - 1;
    long doe = yoe * 365L + yoe / 4 - yoe / 100 + doy;
    long days = era * 146097L + doe - 719468L;                 // dal 1970
    long e1970 = days * 86400L + f.h * 3600L + f.mi * 60L + f.s;
    clockBaseEpoch = (uint32_t)(e1970 - 946684800L);
    clockRefMillis = millis();
    clockSet = true;
    clockSynced = true;
    syncSetupFieldsFromClock();
    lastClockMinute = -1;
    gpsLastClockApply = millis();
}
static void gpsTick() {
    if (!gpsOn) { if (gpsStarted) gpsStop(); return; }
    if (!gpsStarted || gpsStartedRx != gpsRxPin || gpsStartedBaud != gpsBaud) {
        if (gpsStarted) Serial1.end();
        Serial1.setRxBufferSize(512);
        Serial1.begin(gpsBaud, SERIAL_8N1, gpsRxPin, -1);
        gpsStarted = true; gpsStartedRx = gpsRxPin; gpsStartedBaud = gpsBaud;
        gpsHadFix = false; gpsLastClockApply = 0;
    }
    int guard = 0;
    while (Serial1.available() && guard++ < 300) {
        gpsLastByte = millis();
        uint32_t st = gpsP.fix.stamp;
        gpsP.feed((char)Serial1.read());
        if (gpsP.fix.stamp == st) continue;                   // nessun nuovo RMC valido
        const gps::Fix& f = gpsP.fix;
        if (f.timeOk && (gpsLastClockApply == 0 || millis() - gpsLastClockApply > 600000UL)) {
            gpsClockApply(f);
            needsRedraw = true;
        }
        if (f.posOk) {
            char loc[8];
            gps::toLocator(f.lat, f.lon, loc);
            if (!gpsHadFix) { gpsHadFix = true; needsRedraw = true; }
            if (strcmp(loc, gpsLocApplied) != 0 && strcmp(loc, qthLoc) != 0) {
                strcpy(gpsLocApplied, loc);
                strcpy(qthLoc, loc);
                if (f.altOk) qthAltM = (int)lroundf(f.altM);
#if FEAT_SAT
                applyQth();
#endif
                gpsCfgDirty = true; needsRedraw = true;
            } else if (f.altOk && abs((int)lroundf(f.altM) - qthAltM) >= 20 && strcmp(loc, qthLoc) == 0) {
                qthAltM = (int)lroundf(f.altM);
#if FEAT_SAT
                applyQth();
#endif
                gpsCfgDirty = true;
            }
        }
    }
    static unsigned long lastSave = 0;
    if (gpsCfgDirty && millis() - lastSave > 30000UL) { gpsCfgDirty = false; lastSave = millis(); saveConfigToSD(); }   // al massimo ogni 30 s
}
static const char* gpsStatus(uint16_t* col) {
    if (!gpsOn) { *col = TFT_DARKGREY; return T("GPS spento", "GPS off"); }
    if (gpsLastByte == 0 || millis() - gpsLastByte > 3000) { *col = TFT_RED; return T("Nessun dato dal GPS (pin/baud?)", "No data from GPS (pin/baud?)"); }
    if (gpsHadFix) { *col = TFT_GREEN; return T("Fix OK: ora e locatore da GPS", "Fix OK: time and locator from GPS"); }
    *col = TFT_YELLOW; return T("Dati ricevuti, attendo il fix...", "Data received, waiting for fix...");
}

// =====================================================================
//  SETUP / LOOP
// =====================================================================
String sdInfo = "";

// Prova velocita' SPI decrescenti: alcune schede non reggono 25 MHz
bool initSD() {
    const uint32_t freqs[] = {25000000, 20000000, 10000000, 4000000};
    for (int i = 0; i < 4; i++) {
        SD.end();
        if (!extUp) {                // con il display esterno attivo il bus e' gia' avviato: non va richiuso
            SPI.end();
            SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
        }
        if (SD.begin(SD_CS, SPI, freqs[i]) && SD.cardType() != CARD_NONE) {
            sdInfo = String((unsigned long)(SD.cardSize() / (1024ULL * 1024ULL))) + " MB, " + String(freqs[i] / 1000000) + " MHz";
            return true;
        }
        delay(100);
    }
    sdInfo = "";
    return false;
}

static void buildMenus() {
    totalApps = 0;
#if FEAT_LOG
    appList[totalApps++] = 0;
#endif
#if FEAT_CW
    appList[totalApps++] = 1;
#endif
#if FEAT_CWA
    appList[totalApps++] = 13;    // CW ASSIST (decoder CW e QSO con la 705)
#endif
#if FEAT_LOOP
    appList[totalApps++] = 2;
#endif
#if FEAT_LOG
    appList[totalApps++] = 11;    // CLUSTER (sotto-menu DX+POTA+Propagazione)
    appList[totalApps++] = 12;    // CONTEST (lista contest radioamatoriali)
#endif
#if FEAT_SAT
    appList[totalApps++] = 7;
    appList[totalApps++] = 8;
#endif
    appList[totalApps++] = 5;
    appList[totalApps++] = 10;    // INFO

    int n = 0;
    setMap[n++] = 24;                                 // v2.9: lingua / language
    setMap[n++] = 0;                                  // standby
    setMap[n++] = 1;                                  // luminosita'
#if FEAT_CW
    setMap[n++] = 2;                                  // volume CW
#endif
#if FEAT_NET
    setMap[n++] = 3;                                  // fuso
#endif
#if FEAT_SAT
    setMap[n++] = 11;                                 // data/ora a mano
#endif
#if FEAT_NET
    setMap[n++] = 4;                                  // reti WiFi
    setMap[n++] = 5;                                  // sincronizza ora
    setMap[n++] = 6;                                  // sync automatica
#endif
#if FEAT_LOG
    setMap[n++] = 7;                                  // server cluster
    setMap[n++] = 8;                                  // dimensione testo cluster
    setMap[n++] = 9;                                  // spot automatici
#endif
#if FEAT_SAT
    for (int k = 12; k <= 17; k++) setMap[n++] = k;   // locatore, altitudine, elevazione, orari, TLE
    setMap[n++] = 19;                                 // AOS alarm
#endif
    setMap[n++] = 20;                                 // GPS acceso/spento
    setMap[n++] = 21;                                 // GPS pin RX
    setMap[n++] = 22;                                 // GPS baud
    setMap[n++] = 18;                                 // display esterno
    setMap[n++] = 23;                                 // modello display esterno
    // Suite v1.0: stile launcher scelto dal #define LAUNCHER_* in testa al file
    SETTINGS_ITEMS = n;
}

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println("OLR Suite avvio");

    auto cfg = M5.config();
    M5Cardputer.begin(cfg, true);

    M5.Display.setRotation(0);   // M5GFX/M5Unified 0.3.0: su Cardputer/ADV la rotazione assoluta si e' spostata di 1 (era setRotation(1))
    SCR.setTextSize(1);
    SCR.setTextColor(TFT_WHITE, TFT_BLACK);

    randomSeed(micros());
    for (int i = 0; i < 128; i++) errByChar[i] = 0;

    sdOk = initSD();
    loadConfigFromSD();
    M5.Speaker.setVolume(volumeLevel);
    if (extEnabled) extApply();

    if (displayBrightness < 20 || displayBrightness > 255) displayBrightness = 128;
    M5.Display.setBrightness(displayBrightness);
    lastActivityMillis = millis();
    buildMenus();
#if FEAT_SAT
    applyQth();
    loadSats();
    loadTle();
    loadSnap();                  // punto di ripristino della radio (se c'e')
#endif
#if FEAT_LOG
    bgSyncBegin();               // se attiva, sincronizza l'ora in background fin dall'accensione
#endif

    currentAppState = SPLASH;
    needsRedraw = true;
}

// Durante un passaggio seguito (o con la radio agganciata) lo schermo resta acceso
static bool satKeepAwake() {
#if FEAT_SAT
    if (engState != ENG_OFF) return true;
    if (currentAppState != APP_TRACK || !trkPassOk) return false;
    uint32_t t = nowEpoch();
    return t + 120 >= trkPass.aos && t <= trkPass.los + 30;
#else
    return false;
#endif
}

// Allarme AOS: beep breve 60/30/10 secondi prima del prossimo passaggio preferito
#if FEAT_SAT
static void aosAlarmTick() {
    if (!aosAlarmOn || !clockSet || !qthOk || nPasses == 0) return;
    uint32_t now = nowEpoch();
    // trova il prossimo passaggio futuro
    const Pass* nxt = nullptr;
    for (int i = 0; i < nPasses; i++) {
        if (passes[i].aos <= now) continue;
        if (passFavOnly || sats[passes[i].sat].fav) {
            if (!nxt || passes[i].aos < nxt->aos) nxt = &passes[i];
        }
    }
    if (!nxt) return;
    // Preferiti: se nessun preferito, considera anche i non-preferiti
    if (!nxt) {
        for (int i = 0; i < nPasses; i++) {
            if (passes[i].aos <= now) continue;
            if (!nxt || passes[i].aos < nxt->aos) nxt = &passes[i];
        }
    }
    if (!nxt) return;
    long dt = (long)nxt->aos - (long)now;
    // Beep una sola volta per ciascun istante soglia 60/30/10 di ogni passaggio
    if (nxt->aos != aosAlarmLastEpoch) aosAlarmLastMs = 0;
    bool hit = false;
    static long lastDt = 9999;
    if ((dt == 60 || dt == 30 || dt == 10) && lastDt != dt) { hit = true; lastDt = dt; }
    if (dt > 65) lastDt = 9999;
    if (hit) {
        M5.Speaker.tone(1800, 120);
        delay(140);
        M5.Speaker.tone(1800, 120);
        M5.Speaker.stop();
        aosAlarmLastEpoch = nxt->aos;
        aosAlarmLastMs = millis();
    }
}
#endif

// Diagnostica: stampa il canale WiFi reale ogni volta che ci si connette a una rete
// (utile per verificare se coincide col canale fisso usato da ESP-NOW per rotore/loop)
static void wifiChannelDiagTick() {
    static bool wasConnected = false;
    bool nowConnected = (WiFi.status() == WL_CONNECTED);
    if (nowConnected && !wasConnected) {
        Serial.printf("[WIFI] connesso a '%s' canale %d\n", WiFi.SSID().c_str(), WiFi.channel());
    }
    wasConnected = nowConnected;
}

void loop() {
    M5Cardputer.update(); uiPresentTick();
    wifiChannelDiagTick();
#if FEAT_SAT
    aosAlarmTick();
#endif
    if (loopCfgDirty) { loopCfgDirty = false; saveConfigToSD(); }
    gpsTick();
    loopArrivalTick();
    loopHeartbeatTick();
#if FEAT_SAT
    rotorTick();
    rotorHeartbeatTick();
#endif
#if FEAT_LOG
    clusterPump();               // il cluster continua a ricevere anche a schermo spento
    spotAutoTick();              // aggiornamento automatico degli spot POTA/SOTA
#endif
#if FEAT_NET
    bgSyncStep();                // sincronizzazione ora automatica in background
    netIndicatorTick();          // frecce: sta lavorando in rete
    ntpPoll();
#endif
#if FEAT_SAT
    predStep();                  // calcolo dei passaggi a piccoli passi, anche a schermo spento
#if FEAT_CWA
    if (!(currentAppState == APP_CWA && engState == ENG_OFF))   // in CW Assist la radio la serve CW Assist
#endif
    radioService();              // messaggi CI-V dalla radio
#endif

    // ---- standby schermo: si spegne senza tasti, si riaccende con qualsiasi tasto ----
    bool anyKey = M5Cardputer.Keyboard.isPressed() != 0;
    if (anyKey) lastActivityMillis = millis();

    if (screenAsleep) {
        if (!anyKey && !satKeepAwake()) { delay(30); return; }
        M5.Display.wakeup();
        M5.Display.setBrightness(displayBrightness);
        screenAsleep = false;
        uiBlank = false; uiForce = true;
        swallowKeys = anyKey;        // il tasto di risveglio non fa nulla
        needsRedraw = true;
    }
    if (swallowKeys) {
        if (anyKey) { delay(10); return; }
        swallowKeys = false;
    }
    // durante splash e allenamento CW lo schermo resta acceso
    if (currentAppState == SPLASH || currentAppState == APP_CW_TRAINING || currentAppState == APP_CW_TX || currentAppState == APP_CWA || satKeepAwake()) lastActivityMillis = millis();
    if (sleepSecs > 0 && millis() - lastActivityMillis > (unsigned long)sleepSecs * 1000UL) {
        M5.Display.setBrightness(0);
        M5.Display.sleep();
        screenAsleep = true;
        uiBlank = true;
        if (extUp) extLcd.fillScreen(TFT_BLACK);
        return;
    }

    if (showSaveNotification && millis() - saveNotificationMillis > 2000) {
        showSaveNotification = false;
        needsRedraw = true;
    }

    bool wasRedraw = needsRedraw;
    switch (currentAppState) {
    case SPLASH:
        if (splashStep()) {
#if FEAT_SAT
            if (clockSet && qthOk && !predRunning) predStartAll();    // i passaggi si calcolano gia' in background
#endif
            swallowKeys = true;          // un tasto premuto per saltare non deve agire nel menu
            currentAppState = LAUNCHER;
            needsRedraw = true;
        }
        break;
    case LAUNCHER:
        if (needsRedraw) { drawLauncherMenu(); needsRedraw = false; }
        handleLauncherInput();
        break;
#if FEAT_LOG
    case APP_LOG_CONFIG:
        if (clockSynced) {
            int Y, M, D, h, mi, s;
            clockNow(Y, M, D, h, mi, s);
            if (mi != lastClockMinute) {
                lastClockMinute = mi;
                syncSetupFieldsFromClock();
                needsRedraw = true;
            }
        }
        if (needsRedraw) { drawLogConfigScreen(); needsRedraw = false; }
        handleLogConfigInput();
        break;
    case APP_LOG_ENTRY:
        if (!logEditing && logFreqFromRadio()) {        // segue il VFO della radio, non in correzione di un QSO passato
            uint32_t hz = logRadioFreqHz();
            if (hz > 0) {
                char nf[12];
                snprintf(nf, sizeof(nf), "%05lu", (unsigned long)((hz + 500) / 1000));
                if (strcmp(nf, logFreq) != 0) { strncpy(logFreq, nf, sizeof(logFreq) - 1); needsRedraw = true; }
            }
        }
        if (needsRedraw) { drawLogScreen(); needsRedraw = false; }
        if (millis() - lastHeaderMillis > 1000) { lastHeaderMillis = millis(); drawLogHeader(); }
        handleLogInput();
        break;
    case APP_LOG_STATS:
        if (needsRedraw) { drawLogStats(); needsRedraw = false; }
        handleLogStatsInput();
        break;
#endif
#if FEAT_CW
    case APP_CW_SEL:
        if (needsRedraw) { drawCwSel(); needsRedraw = false; }
        handleCwSelInput();
        break;
    case APP_CW_SPLASH:
        if (needsRedraw) { drawCwSplash(); needsRedraw = false; }
        handleCwSplashInput();
        break;
    case APP_TX_MENU:
        if (needsRedraw) { drawTxMenu(); needsRedraw = false; }
        handleTxMenuInput();
        break;
    case APP_CW_TX:
        runTxSession();
        break;
    case APP_CW_MENU:
        if (needsRedraw) { drawCwMenu(); needsRedraw = false; }
        handleCwMenuInput();
        break;
    case APP_CW_SETTINGS:
        if (needsRedraw) { drawSettingsMenu(); needsRedraw = false; }
        handleSettingsInput();
        break;
    case APP_CW_CHAR_SELECT:
        if (needsRedraw) { drawCharSelectMenu(); needsRedraw = false; }
        handleCharSelectInput();
        break;
    case APP_CW_CUSTOM_INPUT:
        if (needsRedraw) { drawCustomInputScreen(); needsRedraw = false; }
        handleCustomInput();
        break;
    case APP_CW_TRAINING:
        runTraining();
        break;
    case APP_CW_REPORT:
        if (needsRedraw) { drawReportScreen(); needsRedraw = false; }
        if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
            if (M5Cardputer.Keyboard.isKeyPressed(KEY_ENTER) || escPressed()) {
                currentAppState = reportTx ? APP_TX_MENU : APP_CW_MENU;
                cwMenuIndex = 0;
                needsRedraw = true;
            }
        }
        break;
#endif
#if FEAT_LOOP
    case APP_LOOP_MENU: {
        loopPairTick();
        if (needsRedraw) { drawLoopMenu(); needsRedraw = false; }
        static int32_t lastRemotePos = -999999; static bool lastMoving = false; static bool lastLinked = false; static bool lastPair = false; static int lastSent = -1;
        bool link = loopIsLinked();
        if (loopRemotePos != lastRemotePos || loopRemoteMoving != lastMoving || link != lastLinked || loopPairing != lastPair || (loopPairing && loopPairSent != lastSent)) {
            lastRemotePos = loopRemotePos; lastMoving = loopRemoteMoving; lastLinked = link; lastPair = loopPairing; lastSent = loopPairSent;
            drawLoopMenu();
        }
        handleLoopInput();
        break;
    }
    case APP_LOOP_MEMORIES:
        if (needsRedraw) { drawLoopMemoriesMenu(); needsRedraw = false; }
        handleLoopMemoriesInput();
        break;
    case APP_LOOP_LIMITS:
        if (needsRedraw) { drawLoopLimitsMenu(); needsRedraw = false; }
        handleLoopLimitsInput();
        break;
    case APP_LOOP_CALIB:
        if (needsRedraw) { drawLoopCalib(); needsRedraw = false; }
        handleLoopCalibInput();
        break;
#endif
#if FEAT_LOG
    case APP_CLUSTER_MENU:
        if (needsRedraw) { drawClusterMenu(); needsRedraw = false; }
        handleClusterMenuInput();
        break;
    case APP_PROPAGATION:
        if (needsRedraw) { drawPropagation(); needsRedraw = false; }
        handlePropagationInput();
        break;
#endif
#if FEAT_SAT
    case APP_SAT_MENU:
        if (needsRedraw) { drawSatMenu(); needsRedraw = false; }
        handleSatMenuInput();
        break;
    case APP_TRACK_ROT: {
#if FEAT_SAT
        rotorPairTick();
        static bool lastLink = false; static bool lastPairing = false; static int lastSent = -1;
        bool link = rotorIsLinked();
        if (link != lastLink || rotorPairing != lastPairing || (rotorPairing && rotorPairSent != lastSent)) {
            lastLink = link; lastPairing = rotorPairing; lastSent = rotorPairSent;
            needsRedraw = true;
        }
#endif
        if (needsRedraw) { drawTrackRot(); needsRedraw = false; }
        handleTrackRotInput();
        break;
    }
    case APP_PASSES: {
        static unsigned long lastP = 0;
        if (predNeeded && !predRunning && clockSet && qthOk) { predStartAll(); needsRedraw = true; }
        if (millis() - lastP > (predRunning ? 400UL : 15000UL)) { lastP = millis(); needsRedraw = true; }
        if (needsRedraw) { drawPasses(); needsRedraw = false; }
        handlePassesInput();
        break;
    }
    case APP_SATLIST:
        if (needsRedraw) { drawSatList(); needsRedraw = false; }
        handleSatListInput();
        break;
    case APP_TRACK:
        if (needsRedraw) { drawTracking(true); needsRedraw = false; trkLastDraw = millis(); }
        else if (millis() - trkLastDraw > 500) { drawTracking(false); trkLastDraw = millis(); }
        handleTrackingInput();
        break;
    case APP_LOC_EDIT:
        if (needsRedraw) { drawLocEdit(); needsRedraw = false; }
        handleLocEditInput();
        break;
    case APP_TIME_EDIT:
        if (needsRedraw) { drawTimeEdit(); needsRedraw = false; }
        handleTimeEditInput();
        break;
    case APP_RADIO: {
        static uint32_t extLastSig = 0;
        static uint32_t lastSig = 0;
        int st = icom705::g_state;
        if (st != radioShownState) { radioShownState = st; needsRedraw = true; }   // cambia anche [COLLEGA]/[SCOLLEGA]
        if (needsRedraw) { drawRadio(); needsRedraw = false; lastSig = radioPanelSig(); extLastSig = radioExtSig(); }
        else if (!radioDiag) {
            uint32_t sg = radioPanelSig(); if (sg != lastSig) { lastSig = sg; drawRadioPanel(); }
            if (extEnabled) { uint32_t eg = radioExtSig(); if (eg != extLastSig) { extLastSig = eg; drawRadioExt(); } }
        }
        handleRadioInput();
        break;
    }
    case APP_RADIO_EDIT:
        if (needsRedraw) { drawRadioEdit(); needsRedraw = false; }
        handleRadioEditInput();
        break;
#endif
    case APP_SETTINGS:
        if (needsRedraw) { drawGlobalSettings(); needsRedraw = false; }
        else if (clockSet) {
            int Y, M, D, h, mi, s;
            clockNow(Y, M, D, h, mi, s);
            if (mi != lastClockMinute) { lastClockMinute = mi; needsRedraw = true; }
        }
        handleGlobalSettingsInput();
        break;
    case APP_EXTTEST:
        if (needsRedraw) { etDraw(); needsRedraw = false; }
        etInput();
        break;
#if FEAT_NET
    case APP_WIFI_EDIT:
        if (needsRedraw) { drawWifiEdit(); needsRedraw = false; }
        handleWifiEditInput();
        break;
#endif
#if FEAT_LOG
    case APP_CLUSTER:
        if (clDirty && millis() - clLastDraw > 400) needsRedraw = true;
        if (needsRedraw) { drawCluster(); needsRedraw = false; uiForce = true; uiPresentTick(); }
        if (clAutoStart) { clAutoStart = false; clusterStart(); needsRedraw = true; }
        handleClusterInput();
        break;
    case APP_CLUSTER_EDIT:
        if (needsRedraw) { drawClusterEdit(); needsRedraw = false; }
        handleClusterEditInput();
        break;
    case APP_POTA:
        if (needsRedraw) { drawPota(); needsRedraw = false; uiForce = true; uiPresentTick(); }
        if (pAutoStart) { pAutoStart = false; potaRefresh(); needsRedraw = true; }
        potaAutoTick();
        handlePotaInput();
        break;
#endif
    case APP_INFO:
        if (needsRedraw) { drawInfo(); needsRedraw = false; }
        handleInfoInput();
        break;
#if FEAT_CWA
    case APP_CWA:
        cwa::tick();                 // CW Assist disegna da se' (anche la batteria)
        break;
#endif
    case APP_CONTEST_LIST:
        if (needsRedraw) { drawContestList(); needsRedraw = false; }
        if (cstAutoStart) { cstAutoStart = false; cstAutoRefresh(); }
        handleContestListInput();
        break;
    case APP_CONTEST_DETAIL:
        if (needsRedraw) { drawContestDetail(); needsRedraw = false; }
        handleContestDetailInput();
        break;
#if FEAT_NET
    case APP_WIFI_LIST:
        if (needsRedraw) { drawWifiList(); needsRedraw = false; }
        handleWifiListInput();
        break;
    case APP_WIFI_SCAN:
        if (needsRedraw) { drawWifiScan(); needsRedraw = false; }
        handleWifiScanInput();
        break;
#endif
    default:
        break;
    }
    if (currentAppState != SPLASH && currentAppState != APP_CWA) {
        if (wasRedraw && !needsRedraw) {          // schermata appena ridisegnata: rimetti subito la batteria
            if (battLevel < 0) batteryRead();
            battDrawMillis = millis();
            batteryDraw();
        } else {
            batteryTick();
        }
    }
    delay(10);
}

// =====================================================================
//  CONFIGURAZIONE (formato CHIAVE=valore, /config.txt in root SD)
// =====================================================================
// GPIO non utilizzabili per il paddle (SD, schermo, audio, I2C, USB, bootstrap...)
static bool pinReserved(int p) {
    if (p < 1 || p > 21) return true;
    if (p == 8 || p == 9 || p == 12 || p == 14 || p == 19 || p == 20) return true;
    return false;
}
static int stepPin(int cur, int d, int other) {
    int p = cur;
    for (int i = 0; i < 25; i++) {
        p += (d >= 0) ? 1 : -1;
        if (p > 21) p = 1;
        if (p < 1) p = 21;
        if (!pinReserved(p) && p != other) return p;
    }
    return cur;
}

// =====================================================================
//  CONFIGURAZIONE UNICA: /config.txt in radice alla SD, usato da tutti i firmware.
//  Ogni firmware aggiorna solo le chiavi che conosce e lascia intatte tutte le altre.
//  (Le impostazioni del vecchio 705-Sat in /705SAT/config.txt vengono importate una volta.)
// =====================================================================
// v2.9: scelta della lingua alla prima installazione (nessun file di configurazione sulla SD).
static void askLanguageFirstBoot() {
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(2);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.drawCentreString("Lingua / Language", 120, 18, 1);
    SCR.setTextColor(TFT_WHITE, TFT_BLACK);
    SCR.drawCentreString("1 = Italiano", 120, 58, 1);
    SCR.drawCentreString("2 = English", 120, 86, 1);
    auto& kb = M5Cardputer.Keyboard;
    for (;;) {
        M5Cardputer.update();
        if (kb.isChange() && kb.isPressed()) {
            if (kb.isKeyPressed('1')) { langCfg = 0; break; }
            if (kb.isKeyPressed('2')) { langCfg = 1; break; }
        }
        delay(10);
    }
    I18n::en() = (langCfg == 1);
    SCR.setTextSize(1);
    SCR.fillScreen(TFT_BLACK);
}

static void parseConfigLine(const String& k, const String& v) {
    if (k == "CALL") { if (v.length() > 0) copyStr(opCallsign, sizeof(opCallsign), v); }
    else if (k == "POTA") copyStr(potaRef, sizeof(potaRef), v);
    else if (k == "CONTEST") logContest = (v.toInt() != 0);
    else if (k == "CTYPE") logExchType = constrain((int)v.toInt(), 0, 3);
    else if (k == "CONTESTSER") contestSerial = constrain((int)v.toInt(), 1, 999);
    else if (k == "MIN") minLimit = v.toInt();
    else if (k == "LANG") { langCfg = (v == "EN") ? 1 : 0; I18n::en() = (langCfg == 1); }   // v2.9
#if FEAT_LOOP
    else if (k == "LOOPMAC") { uint8_t m[6]; if (strToMac(v.c_str(), m)) { memcpy(loopMac, m, 6); loopPaired = true; } }
#endif
    else if (k == "ROTORMAC") { uint8_t m[6]; if (strToMac(v.c_str(), m)) { memcpy(rotorMac, m, 6); rotorPaired = true; } }
    else if (k == "ROTORTRIM") rotorTrimDeciDeg = v.toInt();
    else if (k == "ROTORELTRIM") rotorElTrimDeciDeg = v.toInt();
    else if (k == "ROTORAZREV") rotorAzReverse = v.toInt() != 0;
    else if (k == "MAX") maxLimit = v.toInt();
    else if (k == "CWPM") charWpm = v.toInt();
    else if (k == "EWPM") effWpm = v.toInt();
    else if (k == "TONE") toneHz = v.toInt();
    else if (k == "VOL") volumeLevel = v.toInt();
    else if (k == "DELAY") startDelaySec = v.toInt();
    else if (k == "DUR") durationSec = v.toInt();
    else if (k == "TXWPM") txWpm = v.toInt();
    else if (k == "TXTONE") txToneHz = v.toInt();
    else if (k == "TXVOL") txVolume = v.toInt();
    else if (k == "TXDUR") txDurSec = v.toInt();
    else if (k == "TXAUTO") txAutoSpeed = (v.toInt() != 0);
    else if (k == "EXTDISP") extEnabled = (v.toInt() != 0);
    else if (k == "EXTMODEL") extModel = constrain((int)v.toInt(), 0, 1);
    else if (k == "AUTO") autoSpeed = (v.toInt() != 0);
    else if (k == "AUTOENTER") autoEnter = (v.toInt() != 0);
    else if (k == "KMODE") keyMode = v.toInt();
    else if (k == "SPOTAUTO") { autoSpotMin = v.toInt(); if (autoSpotMin != 1 && autoSpotMin != 5 && autoSpotMin != 10 && autoSpotMin != 15) autoSpotMin = 0; }
#if FEAT_SAT
    else if (k == "AOSAL") aosAlarmOn = (v.toInt() != 0);
#endif
    // NEONLAUNCH: deprecato, non piu' usato
    else if (k == "KOCH") kochLevel = constrain(v.toInt(), 2, KOCH_MAX);
    else if (k == "KSWAP") keySwap = (v.toInt() != 0);
    else if (k == "KDIT") keyDitPin = v.toInt();
    else if (k == "KDAH") keyDahPin = v.toInt();
    else if (k == "VVV") vvvPrefixEnabled = (v.toInt() != 0);
    else if (k == "SLEEP") sleepSecs = v.toInt();
    else if (k == "BRIGHT") displayBrightness = v.toInt();
    else if (k == "UTCOFF") utcOffsetMin = v.toInt();
    else if (k == "CLHOST") { if (v.length() > 0) copyStr(clHost, sizeof(clHost), v); }
    else if (k == "CLPORT") clPort = v.toInt();
    else if (k == "CLSIZE") clSize = v.toInt();
    else if (k == "AUTOSYNC") autoSyncTime = (v.toInt() != 0);
    else if (k.length() == 10 && k.startsWith("WIFI") && k.charAt(4) >= '1' && k.charAt(4) <= '0' + MAX_WIFI && (k.endsWith("_SSID") || k.endsWith("_PASS"))) {
        int wi = k.charAt(4) - '1';
        if (k.endsWith("_SSID")) copyStr(wifiSsid[wi], sizeof(wifiSsid[wi]), v);
        else copyStr(wifiPass[wi], sizeof(wifiPass[wi]), v);
    }
    else if (k == "GPSON") gpsOn = (v.toInt() != 0);
    else if (k == "GPSRX") gpsRxPin = constrain((int)v.toInt(), 0, 48);
    else if (k == "GPSBAUD") gpsBaud = constrain((int)v.toInt(), 1200, 921600);
    else if (k == "CUSTOMON") useCustomChars = (v.toInt() != 0);
    else if (k == "CUSTOM") { if (v.length() > 0) customCharsString = v; }
    else if (k.length() == 4 && k.startsWith("MEM")) {
        int i = k.charAt(3) - '1';
        int c = v.indexOf(',');
        if (i >= 0 && i < 8 && c > 0) {
            copyStr(loopMemories[i].name, sizeof(loopMemories[i].name), v.substring(0, c));
            loopMemories[i].steps = v.substring(c + 1).toInt();
        }
    }

#if FEAT_SAT
    if (k == "LOC") copyStr(qthLoc, sizeof(qthLoc), v);
    else if (k == "ALT") qthAltM = v.toInt();
    else if (k == "MINEL") minElev = v.toInt();
    else if (k == "TLOCAL") timeLocal = (v.toInt() != 0);
    else if (k == "BOOTUPD") bootUpdate = (v.toInt() != 0);
    else if (k == "RMODE") radioCfg.mode = (uint8_t)constrain(v.toInt(), 0, 2);
    else if (k == "RSSID") copyStr(radioCfg.ssid, sizeof(radioCfg.ssid), v);
    else if (k == "RWPASS") copyStr(radioCfg.wpass, sizeof(radioCfg.wpass), v);
    else if (k == "RIP") copyStr(radioCfg.ip, sizeof(radioCfg.ip), v);
    else if (k == "RUSER") copyStr(radioCfg.user, sizeof(radioCfg.user), v);
    else if (k == "RPASS") copyStr(radioCfg.pass, sizeof(radioCfg.pass), v);
    else if (k == "RCIV") { long a = strtol(v.c_str(), nullptr, 16); if (a > 0 && a < 0xE0) civAddr = (uint8_t)a; }
    else if (k == "RTYPE") radioType = constrain((int)v.toInt(), 0, RT_COUNT - 1);
    else if (k == "TLEDL") tleDownloaded = (uint32_t)strtoul(v.c_str(), nullptr, 10);
    else if (k == "FAV") { copyStr(favList, sizeof(favList), v); favDefault = false; }
#endif
#if FEAT_CWA
    if (k.startsWith("CWA_")) cwa::parseKey(k, v);
#endif
}

// chiavi che questo firmware scrive (le altre righe del file si conservano cosi' come sono)
static bool isOwnedKey(const String& k) {
    static const char* const keys[] = {"LANG", "CALL", "POTA", "CONTEST", "CTYPE", "CONTESTSER", "MIN", "MAX", "CWPM", "EWPM", "TONE", "VOL", "DELAY", "DUR", "AUTO",
        "AUTOENTER", "VVV", "KMODE", "KOCH", "SPOTAUTO", "KSWAP", "KDIT", "KDAH", "SLEEP", "BRIGHT", "UTCOFF", "CLHOST",
        "CLPORT", "CLSIZE", "AUTOSYNC", "CUSTOMON", "CUSTOM", "TXWPM", "LOOPMAC", "TXTONE", "TXVOL", "TXDUR", "TXAUTO", "EXTDISP", "EXTMODEL",
        "ROTORMAC", "ROTORTRIM", "ROTORELTRIM", "ROTORAZREV",
        };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) if (k == keys[i]) return true;
    if (k.length() == 4 && k.startsWith("MEM")) return true;
#if FEAT_CWA
    if (k.startsWith("CWA_")) return true;
#endif
    if (k.length() == 10 && k.startsWith("WIFI") && k.charAt(4) >= '1' && k.charAt(4) <= '0' + MAX_WIFI &&
        (k.endsWith("_SSID") || k.endsWith("_PASS"))) return true;
#if FEAT_SAT
    static const char* const skeys[] = {"LOC", "ALT", "MINEL", "TLOCAL", "BOOTUPD", "RMODE", "RSSID", "RWPASS", "RIP", "RUSER",
        "RPASS", "RCIV", "RTYPE", "TLEDL", "FAV", "AOSAL"};
    for (size_t i = 0; i < sizeof(skeys) / sizeof(skeys[0]); i++) if (k == skeys[i]) return true;
#endif
    return false;
}

static bool readConfigFile(const char* path) {
    if (!SD.exists(path)) return false;
    File f = SD.open(path, FILE_READ);
    if (!f) return false;
    while (f.available()) {
        String line = f.readStringUntil('\n');
        line.trim();
        int eq = line.indexOf('=');
        if (eq < 1) continue;
        String k = line.substring(0, eq);
        String v = line.substring(eq + 1);
        v.trim();
        parseConfigLine(k, v);
    }
    f.close();
    return true;
}

void loadConfigFromSD() {
    if (!sdOk) return;
    bool have = readConfigFile("/suite_config.txt");
#if FEAT_SAT
    bool migrated = false;
    if (SD.exists("/705SAT/config.txt")) {               // impostazioni del vecchio 705-Sat: importate una volta
        readConfigFile("/705SAT/config.txt");
        migrated = true;
    }
#endif
#if FEAT_CWA
    if (have && cwa::importLegacy()) saveConfigToSD();   // impostazioni del CW Assist separato: riprese una volta
#endif
    if (!have) { askLanguageFirstBoot(); saveConfigToSD(); }   // v2.9: prima installazione -> prima la lingua
#if FEAT_SAT
    else if (migrated) saveConfigToSD();
    if (migrated && SD.exists("/suite_config.txt")) {
        SD.remove("/705SAT/config.old");
        SD.rename("/705SAT/config.txt", "/705SAT/config.old");
    }
#endif
    charWpm = constrain(charWpm, 5, 50);
    effWpm = constrain(effWpm, 3, charWpm);
    toneHz = constrain(toneHz, 300, 1200);
    volumeLevel = constrain(volumeLevel, 20, 255);
    startDelaySec = constrain(startDelaySec, 0, 10);
    durationSec = constrain(durationSec, 30, 600);
    txWpm = constrain(txWpm, 5, 50);
    txToneHz = constrain(txToneHz, 300, 1200);
    txVolume = constrain(txVolume, 20, 255);
    txDurSec = constrain(txDurSec, 30, 600);
    if (maxLimit <= minLimit) { minLimit = 0; maxLimit = 5000; }
    if (sleepSecs < 0 || sleepSecs > 3600) sleepSecs = 60;
    utcOffsetMin = constrain(utcOffsetMin, -720, 840);
    if (clPort < 1 || clPort > 65535) clPort = 8000;
    clSize = constrain(clSize, 0, 2);
    keyMode = constrain(keyMode, 0, 2);
    if (pinReserved(keyDitPin)) keyDitPin = 1;
    if (pinReserved(keyDahPin) || keyDahPin == keyDitPin) keyDahPin = (keyDitPin == 2) ? 1 : 2;
#if FEAT_SAT
    qthAltM = constrain(qthAltM, -400, 9000);
    minElev = constrain(minElev, 0, 60);
    for (char* c = qthLoc; *c; c++) *c = (c - qthLoc) < 2 ? toupper(*c) : ((c - qthLoc) < 4 ? *c : tolower(*c));
#endif
}

void saveConfigToSD() {
    if (!sdOk) return;
#if FEAT_SAT
    if (nSats > 0) buildFavList();
#endif
    String keep = "";
    if (SD.exists("/suite_config.txt")) {
        File f = SD.open("/suite_config.txt", FILE_READ);
        if (!f) return;                                   // file illeggibile: meglio non toccarlo
        while (f.available()) {
            String line = f.readStringUntil('\n');
            line.trim();
            if (line.length() == 0) continue;
            int eq = line.indexOf('=');
            if (eq > 0 && isOwnedKey(line.substring(0, eq))) continue;
            keep += line;
            keep += '\n';
        }
        f.close();
    }
    const char* tmp = "/config.tmp";
    SD.remove(tmp);
    File f = SD.open(tmp, FILE_WRITE);
    if (!f) return;
    f.printf("LANG=%s\n", langCfg == 1 ? "EN" : "IT");   // v2.9
    f.printf("CALL=%s\n", opCallsign);
    f.printf("POTA=%s\n", potaRef);
    f.printf("CONTEST=%d\n", logContest ? 1 : 0);
    f.printf("CTYPE=%d\n", logExchType);
    f.printf("CONTESTSER=%d\n", contestSerial);
    f.printf("MIN=%d\n", minLimit);
#if FEAT_LOOP
    if (loopPaired) f.printf("LOOPMAC=%s\n", macToStr(loopMac).c_str());
#endif
    if (rotorPaired) f.printf("ROTORMAC=%s\n", macToStr(rotorMac).c_str());
    f.printf("ROTORTRIM=%d\n", rotorTrimDeciDeg);
    f.printf("ROTORELTRIM=%d\n", rotorElTrimDeciDeg);
    f.printf("ROTORAZREV=%d\n", rotorAzReverse ? 1 : 0);
    f.printf("MAX=%d\n", maxLimit);
    for (int i = 0; i < 8; i++) f.printf("MEM%d=%s,%d\n", i + 1, loopMemories[i].name, loopMemories[i].steps);
    f.printf("CWPM=%d\n", charWpm);
    f.printf("EWPM=%d\n", effWpm);
    f.printf("TONE=%d\n", toneHz);
    f.printf("VOL=%d\n", volumeLevel);
    f.printf("DELAY=%d\n", startDelaySec);
    f.printf("DUR=%d\n", durationSec);
    f.printf("TXWPM=%d\n", txWpm);
    f.printf("TXTONE=%d\n", txToneHz);
    f.printf("TXVOL=%d\n", txVolume);
    f.printf("TXDUR=%d\n", txDurSec);
    f.printf("TXAUTO=%d\n", txAutoSpeed ? 1 : 0);
    f.printf("EXTDISP=%d\n", extEnabled ? 1 : 0);
    f.printf("EXTMODEL=%d\n", extModel);
    // NEONLAUNCH rimosso
    f.printf("AUTO=%d\n", autoSpeed ? 1 : 0);
    f.printf("AUTOENTER=%d\n", autoEnter ? 1 : 0);
    f.printf("VVV=%d\n", vvvPrefixEnabled ? 1 : 0);
    f.printf("KMODE=%d\n", keyMode);
    f.printf("KOCH=%d\n", kochLevel);
    f.printf("SPOTAUTO=%d\n", autoSpotMin);
#if FEAT_SAT
    f.printf("AOSAL=%d\n", aosAlarmOn ? 1 : 0);
#endif
    f.printf("KSWAP=%d\n", keySwap ? 1 : 0);
    f.printf("KDIT=%d\n", keyDitPin);
    f.printf("KDAH=%d\n", keyDahPin);
    f.printf("SLEEP=%d\n", sleepSecs);
    f.printf("BRIGHT=%d\n", displayBrightness);
    f.printf("UTCOFF=%d\n", utcOffsetMin);
    f.printf("CLHOST=%s\n", clHost);
    f.printf("CLPORT=%d\n", clPort);
    f.printf("CLSIZE=%d\n", clSize);
    f.printf("AUTOSYNC=%d\n", autoSyncTime ? 1 : 0);
    for (int i = 0; i < MAX_WIFI; i++) {
        f.printf("WIFI%d_SSID=%s\n", i + 1, wifiSsid[i]);
        f.printf("WIFI%d_PASS=%s\n", i + 1, wifiPass[i]);
    }
    f.printf("GPSON=%d\n", gpsOn ? 1 : 0);
    f.printf("GPSRX=%d\n", gpsRxPin);
    f.printf("GPSBAUD=%d\n", gpsBaud);
    f.printf("CUSTOMON=%d\n", useCustomChars ? 1 : 0);
    f.printf("CUSTOM=%s\n", customCharsString.c_str());
#if FEAT_SAT
    f.printf("LOC=%s\n", qthLoc);
    f.printf("ALT=%d\n", qthAltM);
    f.printf("MINEL=%d\n", minElev);
    f.printf("TLOCAL=%d\n", timeLocal ? 1 : 0);
    f.printf("BOOTUPD=%d\n", bootUpdate ? 1 : 0);
    f.printf("RMODE=%d\n", radioCfg.mode);
    f.printf("RSSID=%s\n", radioCfg.ssid);
    f.printf("RWPASS=%s\n", radioCfg.wpass);
    f.printf("RIP=%s\n", radioCfg.ip);
    f.printf("RUSER=%s\n", radioCfg.user);
    f.printf("RPASS=%s\n", radioCfg.pass);
    f.printf("RCIV=%02X\n", civAddr);
    f.printf("RTYPE=%d\n", radioType);
    f.printf("TLEDL=%lu\n", (unsigned long)tleDownloaded);
    if (!favDefault) f.printf("FAV=%s\n", favList);
#endif
#if FEAT_CWA
    cwa::writeKeys(f);
#endif
    f.print(keep);                                        // le righe sconosciute, cosi' come erano
    f.close();
    SD.remove("/suite_config.txt");                             // sostituzione solo a file nuovo completo
    SD.rename(tmp, "/suite_config.txt");
}

// =====================================================================
//  SPLASH
// =====================================================================
void drawSplashScreen() {
    if (extEnabled) { extBeginNative(); drawSplashScreenExt(); }
    SCR.fillScreen(TFT_BLACK);
    drawRle((240 - ICON_SPLASH_W) / 2, 2, IMG_SPLASH);
    char b[40];
    snprintf(b, sizeof(b), "de IU1OLR   v%s", APP_VERSION);
    SCR.setTextSize(1);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.drawCentreString(b, 120, 110, 1);
}

void drawSplashStatus(const char* t, uint16_t col) {
    SCR.fillRect(0, 122, 240, 13, TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setTextColor(col, TFT_BLACK);
    SCR.drawCentreString(t, 120, 124, 1);
    if (extEnabled && extNative) drawSplashStatusExt(t, col);
}

// Avanzamento della schermata iniziale: resta finche' le operazioni in rete all'avvio non sono finite
static bool splashStep() {
    static unsigned long t0 = 0;
    static char last[48] = "";
    if (t0 == 0) { t0 = millis(); last[0] = 0; drawSplashScreen(); }
    uint16_t col = TFT_LIGHTGREY;
    bool busy = false;
    const char* t = splashStatus(&col, &busy);
    if (strcmp(t, last) != 0) {
        strncpy(last, t, sizeof(last) - 1);
        last[sizeof(last) - 1] = 0;
        drawSplashStatus(t, col);
    }
#if FEAT_SAT
    static bool tleDone = false;
    if (!busy && !tleDone && millis() - t0 > 1000 && bootUpdate && sdOk && wifiSavedCount() > 0) {
        tleDone = true;
        satBootUpdate();                 // TLE dei satelliti (blocca qualche secondo, ESC salta)
        last[0] = 0;
        return false;
    }
#endif
    unsigned long el = millis() - t0;
    bool skip = el > 700 && M5Cardputer.Keyboard.isPressed();
    if (skip || (el > 2200 && (!busy || el > 15000))) { t0 = 0; return true; }
    return false;
}


// =====================================================================
//  TONO CW: sinusoide pura con attacco/rilascio dolci (~5 ms) come LCWO.
//  M5.Speaker.tone() produce un'onda quadra con fronti netti: armoniche e "click"
//  che affaticano l'ascolto. Qui ogni elemento e' una sinusoide con inviluppo
//  a coseno rialzato; 16 campioni per periodo, frequenza esatta.
// =====================================================================
static int16_t* cwBuf[2] = {nullptr, nullptr};
static size_t cwBufCap[2] = {0, 0};
static int cwBufIdx = 0;
static int16_t cwCyc[16];
static int16_t cwEdge[2][160];                      // attacco / rilascio per il tasto verticale
static bool cwCycReady = false;

static void cwPrepCycle() {
    if (cwCycReady) return;
    for (int i = 0; i < 16; i++) cwCyc[i] = (int16_t)(30000.0f * sinf(2.0f * 3.14159265f * i / 16.0f));
    cwCycReady = true;
}

static size_t cwRampLen(uint32_t rate) {            // circa 8 ms, multiplo di 16 campioni
    size_t r = ((size_t)(rate * 0.008f) / 16) * 16;
    if (r < 16) r = 16;
    if (r > 240) r = 240;
    return r;
}

static void cwTone(uint32_t freq, uint32_t ms) {
    if (ms == 0) return;
    cwPrepCycle();
    uint32_t rate = freq * 16;
    size_t n = ((size_t)rate * ms / 1000 / 16) * 16;
    size_t ramp = cwRampLen(rate);
    if (n < ramp * 2) n = ramp * 2;
    cwBufIdx ^= 1;
    int k = cwBufIdx;
    if (cwBufCap[k] < n) {
        free(cwBuf[k]);
        cwBuf[k] = (int16_t*)malloc(n * sizeof(int16_t));
        cwBufCap[k] = cwBuf[k] ? n : 0;
        if (!cwBuf[k]) { M5.Speaker.tone(freq, ms); return; }   // memoria insufficiente: tono semplice
    }
    int16_t* b = cwBuf[k];
    for (size_t i = 0; i < n; i++) {
        float v = cwCyc[i & 15];
        if (i < ramp) v *= 0.5f - 0.5f * cosf(3.14159265f * i / ramp);
        else if (i >= n - ramp) v *= 0.5f - 0.5f * cosf(3.14159265f * (n - 1 - i) / ramp);
        b[i] = (int16_t)v;
    }
    M5.Speaker.playRaw(b, n, rate, false, 1, -1, false);
}

// tasto verticale: attacco dolce, poi il periodo si ripete finche' il tasto resta premuto
static void cwToneStart(uint32_t freq) {
    cwPrepCycle();
    uint32_t rate = freq * 16;
    size_t ramp = cwRampLen(rate);
    for (size_t i = 0; i < ramp; i++) {
        float e = 0.5f - 0.5f * cosf(3.14159265f * i / ramp);
        cwEdge[0][i] = (int16_t)(cwCyc[i & 15] * e);
        cwEdge[1][i] = (int16_t)(cwCyc[i & 15] * (1.0f - e));
    }
    M5.Speaker.playRaw(cwEdge[0], ramp, rate, false, 1, -1, true);
    M5.Speaker.playRaw(cwCyc, 16, rate, false, 0x3FFFFFFF, -1, false);
}

static void cwToneStop(uint32_t freq) {
    uint32_t rate = freq * 16;
    size_t ramp = cwRampLen(rate);
    M5.Speaker.playRaw(cwEdge[1], ramp, rate, false, 1, -1, true);
}

// =====================================================================
//  LAUNCHER
// =====================================================================
// Etichette sotto le icone: qui si potranno tradurre in futuro (impostazione lingua)
static const char* const appLabelsIt[14] = {"LOG QSO", "CW TRAINER", "REMOTE LOOP", "DX CLUSTER", "POTA / SOTA", "SETTAGGI", "PASSAGGI", "SAT", "RADIO 705", "", "INFO", "CLUSTER", "CONTEST", "CW ASSIST"};
static const char* const appLabelsEn[14] = {"LOG QSO", "CW TRAINER", "REMOTE LOOP", "DX CLUSTER", "POTA / SOTA", "SETTINGS", "PASSES", "SAT", "RADIO 705", "", "INFO", "CLUSTER", "CONTEST", "CW ASSIST"};
#define appLabels I18N_ARR(appLabels)   // v2.9


// =====================================================================
//  LAUNCHER TYPOGRAPHIC (scritte colorate, nessuna icona)
// =====================================================================
static uint16_t colorForAppSuite(int appId) {
    switch (appId) {
        case 0:  return 0xFEC7;      // LOG QSO       -> oro
        case 1:  return 0xFACD;      // CW TRAINER    -> rosa
        case 2:  return 0x4F8E;      // LOOP MAGNET   -> verde
        case 5:  return 0xC618;      // SETTAGGI      -> argento
        case 7:  return 0x4E7F;      // SAT           -> ciano
        case 8:  return 0xFC68;      // RADIO 705     -> arancione
        case 10: return 0x6D3F;      // INFO          -> blu
        case 11: return 0x35FF;      // CLUSTER       -> azzurro
        case 12: return 0xFEC7;      // CONTEST       -> oro
        case 13: return 0xFD20;      // CW ASSIST     -> arancio
        default: return TFT_WHITE;
    }
}
static const char* taglineForAppSuite(int appId) {
    switch (appId) {
        case 0:  return "Light QRP Log ADIF";
        case 1:  return T("Allenamento Morse", "Morse training");
        case 2:  return T("Controllo remoto antenna loop", "Remote loop antenna control");
        case 5:  return T("Impostazioni", "Settings");
        case 7:  return T("Passaggi e tracking", "Passes and tracking");
        case 8:  return T("Controllo remoto IC-705", "IC-705 remote control");
        case 10: return T("Guida e versione", "Help and version");
        case 11: return T("DX, POTA/SOTA, propagazione", "DX, POTA/SOTA, propagation");
        case 12: return T("Lista contest HF/VHF", "HF/VHF contest list");
        case 13: return T("Decoder CW e QSO con la 705", "CW decoder and QSO with the 705");
        default: return "";
    }
}
static void drawLauncherTypoInt() {
    SCR.fillScreen(TFT_BLACK);
    int cur = launcherIndex;
    if (cur < 0) cur = 0;
    if (cur >= totalApps) cur = totalApps - 1;
    const int appId  = appList[cur];
    uint16_t col = colorForAppSuite(appId);

    // Triangolini di navigazione al centro verticale ai lati
    if (totalApps > 1) {
        SCR.fillTriangle(14, 60, 4, 68, 14, 76, TFT_DARKGREY);         // sinistra
        SCR.fillTriangle(226, 60, 236, 68, 226, 76, TFT_DARKGREY);     // destra
    }

    // Nome gigante colorato centrale, piu' in alto
    SCR.setTextSize(3);
    SCR.setTextColor(col, TFT_BLACK);
    SCR.drawCentreString(appLabels[appId], 120, 38, 1);

    // Tagline bianca sotto
    SCR.setTextSize(1);
    SCR.setTextColor(TFT_WHITE, TFT_BLACK);
    SCR.drawCentreString(taglineForAppSuite(appId), 120, 80, 1);

    if (!sdOk) {
        SCR.setTextColor(TFT_RED, TFT_BLACK);
        SCR.setCursor(3, 125);
        SCR.print(T("SD ASSENTE! R=riprova", "NO SD CARD! R=retry"));
    }
}
// Riduce la dimensione del testo finche' non entra in maxW (evita i tagli ai lati sul display esterno)
static float extFitSize(float wantSize, const char* s, int maxW) {
    extLcd.setTextSize(wantSize);
    while (wantSize > 1.0f && extLcd.textWidth(s) > maxW) {
        wantSize -= 0.5f;
        extLcd.setTextSize(wantSize);
    }
    return wantSize;
}
static void drawLauncherTypoExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);

    int cur = launcherIndex;
    if (cur < 0) cur = 0;
    if (cur >= totalApps) cur = totalApps - 1;
    const int appId = appList[cur];
    uint16_t col = colorForAppSuite(appId);

    extLcd.fillRect(0, 0, 320, 32, 0x0841);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_YELLOW, 0x0841);
    extLcd.setCursor(6, 6); extLcd.print("OLR SUITE QRP");
    extLcd.setTextColor(TFT_GREEN, 0x0841);
    extLcd.setCursor(252, 6); extLcd.print("v" APP_VERSION);

    extFitSize(5, appLabels[appId], 300);
    extLcd.setTextColor(col, TFT_BLACK);
    extLcd.drawCentreString(appLabels[appId], 160, 70, 1);

    extFitSize(2, taglineForAppSuite(appId), 300);
    extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
    extLcd.drawCentreString(taglineForAppSuite(appId), 160, 130, 1);

    // Stato rapido, sempre visibile mentre si scorre il menu (al posto delle righe
    // "< precedente / successiva >" e dell'hint INVIO/ESC, ritenuti superflui)
    extLcd.fillRect(0, 160, 320, 80, TFT_BLACK);
    extLcd.setTextSize(2);
    extLcd.setTextColor(sdOk ? TFT_GREEN : TFT_RED, TFT_BLACK);
    extLcd.setCursor(8, 165); extLcd.print(sdOk ? "SD ok" : T("SD assente", "No SD card"));
#if FEAT_NET
    {
        char wb[16]; snprintf(wb, sizeof(wb), "WiFi: %d", wifiSavedCount());
        extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
        int ww = extLcd.textWidth(wb);
        extLcd.setCursor(312 - ww, 165); extLcd.print(wb);
    }
    if (opCallsign[0]) {
        extLcd.setTextColor(TFT_YELLOW, TFT_BLACK);
        extLcd.setCursor(8, 187); extLcd.print(opCallsign);
    }
#if FEAT_LOG
    if (clockSet) {
        int Y, M, D, h, mi, s2; clockNow(Y, M, D, h, mi, s2);
        int v = countValidToday(dateInt(Y, M, D));
        char qb[16]; snprintf(qb, sizeof(qb), "QSO %d/10", v);
        extLcd.setTextColor(v >= 10 ? TFT_GREEN : TFT_LIGHTGREY, TFT_BLACK);
        int qw = extLcd.textWidth(qb);
        extLcd.setCursor(312 - qw, 187); extLcd.print(qb);
    }
#endif
#endif
#if FEAT_SAT
    {
        uint32_t now = clockSet ? nowEpoch() : 0;
        int best = -1; long bestDt = 0;
        for (int i = 0; i < nPasses; i++) {
            if (passes[i].los < now) continue;
            long dt = (long)passes[i].aos - (long)now;
            if (dt < 0) dt = 0;
            if (best < 0 || dt < bestDt) { best = i; bestDt = dt; }
        }
        if (best >= 0) {
            const Pass& p = passes[best];
            char d[12]; fmtDur((long)(p.aos > now ? p.aos - now : p.los - now), d, sizeof(d));
            char pb[64];
            snprintf(pb, sizeof(pb), T("Prossimo: %s %s %s  max %d", "Next: %s %s %s  max %d"), sats[p.sat].name,
                     p.aos > now ? T("AOS tra", "AOS in") : T("LOS tra", "LOS in"), d, (int)(p.maxEl + 0.5f));
            extFitSize(2, pb, 304);
            extLcd.setTextColor(p.aos <= now ? TFT_GREEN : TFT_CYAN, TFT_BLACK);
            extLcd.setCursor(8, 212); extLcd.print(pb);
        } else if (predValid) {
            extLcd.setTextSize(2);
            extLcd.setTextColor(TFT_DARKGREY, TFT_BLACK);
            extLcd.setCursor(8, 212); extLcd.print(T("Nessun passaggio nelle 24 h", "No passes in the next 24 h"));
        }
    }
#endif
}

void drawLauncherMenu() {
    // Launcher typographic (scritte colorate, no icone)
    if (extEnabled) { extBeginNative(); drawLauncherTypoExt(); }
    drawLauncherTypoInt();
}

void drawRleOn(LovyanGFX& g, int x0, int y0, const RleImg& im) {
    g.startWrite();
    int x = 0, y = 0;
    for (uint32_t i = 0; i + 1 < im.len; i += 2) {
        int cnt = pgm_read_byte(im.data + i);
        uint16_t col = pgm_read_word(im.pal + pgm_read_byte(im.data + i + 1));
        while (cnt > 0 && y < im.h) {
            int seg = cnt < (int)im.w - x ? cnt : (int)im.w - x;
            if (col != 0) g.drawFastHLine(x0 + x, y0 + y, seg, col);
            x += seg; cnt -= seg;
            if (x >= (int)im.w) { x = 0; y++; }
        }
    }
    g.endWrite();
}



void handleLauncherInput() {
    if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
        if (navPrev(false) || M5Cardputer.Keyboard.isKeyPressed(',')) {
            launcherIndex = (launcherIndex - 1 + totalApps) % totalApps;
            needsRedraw = true;
        }
        if (navNext(false) || M5Cardputer.Keyboard.isKeyPressed('/')) {
            launcherIndex = (launcherIndex + 1) % totalApps;
            needsRedraw = true;
        }
        if (M5Cardputer.Keyboard.isKeyPressed('r') || M5Cardputer.Keyboard.isKeyPressed('R')) {
            sdOk = initSD();
            if (sdOk) {
                loadConfigFromSD();
#if FEAT_SAT
                applyQth(); loadSats(); loadTle();
#endif
            }
            needsRedraw = true;
        }

        if (M5Cardputer.Keyboard.isKeyPressed(KEY_ENTER)) {
            const int appId = appList[launcherIndex];
            if (appId == 5) { currentAppState = APP_SETTINGS; settingsPos = 0; settingsTop = 0; }
#if FEAT_LOG
            else if (appId == 0) { bgSyncRetry(); syncSetupFieldsFromClock(); currentAppState = APP_LOG_CONFIG; logConfigPos = 0; lastClockMinute = -1; }
            else if (appId == 3) { currentAppState = APP_CLUSTER; clSel = 0; clTop = 0; clAutoStart = true; }
            else if (appId == 4) { currentAppState = APP_POTA; pSel = 0; pTop = 0; pAutoStart = true; }
#endif
#if FEAT_CW
            else if (appId == 1) { currentAppState = APP_CW_SEL; cwSelIndex = 0; }
#endif
#if FEAT_LOOP
            else if (appId == 2) { currentAppState = APP_LOOP_MENU; loopMenuIndex = 0; }
#endif
#if FEAT_SAT
            else if (appId == 7) {
                bgSyncRetry();
                currentAppState = APP_SAT_MENU;
                if (!predRunning && (predNeeded || !predValid || nowEpoch() - predStart > 3600)) predStartAll();
            }
            else if (appId == 8) { currentAppState = APP_RADIO; radioShownState = -1; }
#endif
            else if (appId == 10) { pInfoPage = 0; currentAppState = APP_INFO; }
            else if (appId == 11) { currentAppState = APP_CLUSTER_MENU; }
            else if (appId == 12) { contestOpen(); }
#if FEAT_CWA
            else if (appId == 13) { currentAppState = APP_CWA; cwa::enter(); }
#endif
            needsRedraw = true;
        }
    }
}

// =====================================================================
//  SETTAGGI GENERALI (standby, luminosita', WiFi, sincronizzazione UTC)
// =====================================================================

static void drawGlobalClockLine() {
    SCR.fillRect(0, 0, 240, 13, TFT_BLACK);
    SCR.setCursor(3, 3);
    SCR.setTextSize(1);
    if (clockSet) {
        int Y, M, D, h, mi, s;
        clockNow(Y, M, D, h, mi, s);
        SCR.setTextColor(clockSynced ? TFT_GREEN : TFT_YELLOW, TFT_BLACK);
        SCR.printf("UTC %02d/%02d/%04d %02d:%02d %s", D, M, Y, h, mi, clockSynced ? "(sync)" : T("(manuale)", "(manual)"));
    } else {
        SCR.setTextColor(TFT_RED, TFT_BLACK);
        SCR.print(T("UTC non impostato", "UTC not set"));
    }
}

void drawGlobalSettings() {
    if (extEnabled) { extBeginNative(); drawGlobalSettingsExt(); }
    SCR.fillScreen(TFT_BLACK);
#if FEAT_NET
    drawGlobalClockLine();
#endif
    char name[32], val[16], ob[16];
    const int ROWS = 6, ROWH = 15;
    for (int k = 0; k < ROWS; k++) {
        int i = settingsTop + k;
        if (i >= SETTINGS_ITEMS) break;
        const int id = setMap[i];
        name[0] = 0; val[0] = 0;
        switch (id) {
        case 24: strcpy(name, "Lingua / Language"); strcpy(val, langCfg == 1 ? "EN" : "IT"); break;   // v2.9
        case 0:
            strcpy(name, T("Standby schermo", "Screen standby"));
            if (sleepSecs > 0) snprintf(val, sizeof(val), "%ds", sleepSecs);
            else strcpy(val, T("mai", "never"));
            break;
        case 1: strcpy(name, T("Luminosita'", "Brightness")); snprintf(val, sizeof(val), "%d%%", displayBrightness * 100 / 255); break;
        case 2: strcpy(name, "Volume CW"); snprintf(val, sizeof(val), "%d%%", volumeLevel * 100 / 255); break;
        case 3: offsetStr(ob, sizeof(ob)); strcpy(name, T("Fuso locale", "Local time zone")); snprintf(val, sizeof(val), "%s", ob); break;
        case 4: strcpy(name, T("Reti WiFi salvate", "Saved WiFi networks")); snprintf(val, sizeof(val), "%d", wifiSavedCount()); break;
        case 5: strcpy(name, T("Sincronizza ora", "Sync time now")); strcpy(val, T("INVIO", "ENTER")); break;
        case 6: strcpy(name, T("Sync ora auto", "Auto time sync")); strcpy(val, autoSyncTime ? T("SI", "YES") : "NO"); break;
#if FEAT_LOG
        case 7: strcpy(name, "Cluster"); snprintf(val, sizeof(val), "%.10s", clHost); break;
        case 8: {
            static const char* const sz[3] = {T("grande", "large"), T("medio", "medium"), T("normale", "normal")};
            strcpy(name, T("Testo cluster", "Cluster text"));
            snprintf(val, sizeof(val), "%s", sz[clSize]);
            break;
        }
        case 9:
            strcpy(name, "Spot auto");
            if (autoSpotMin == 0) strcpy(val, "NO");
            else snprintf(val, sizeof(val), "%d min", autoSpotMin);
            break;
#endif
#if FEAT_SAT
        case 11: strcpy(name, T("Data/ora a mano", "Manual date/time")); strcpy(val, T("INVIO", "ENTER")); break;
        case 12: strcpy(name, T("Locatore", "Locator")); snprintf(val, sizeof(val), "%s", qthLoc[0] ? qthLoc : "---"); break;
        case 13: strcpy(name, T("Altitudine", "Altitude")); snprintf(val, sizeof(val), "%d m", qthAltM); break;
        case 14: strcpy(name, T("Elev. minima", "Min. elevation")); snprintf(val, sizeof(val), T("%d gradi", "%d deg"), minElev); break;
        case 15: strcpy(name, T("Orari passaggi", "Pass times")); strcpy(val, timeLocal ? T("locale", "local") : "UTC"); break;
        case 16: strcpy(name, T("Aggiorna TLE", "Update TLE")); strcpy(val, T("INVIO", "ENTER")); break;
        case 17: strcpy(name, T("TLE all'avvio", "TLE at startup")); strcpy(val, bootUpdate ? T("SI", "YES") : "NO"); break;
#endif
        case 18: strcpy(name, T("Display esterno", "External display")); strcpy(val, extEnabled ? T("SI", "YES") : "NO"); break;
        case 23: strcpy(name, T("Modello display est.", "Ext. display model")); strcpy(val, extModel == 0 ? "Standard" : "Area512"); break;
#if FEAT_SAT
        case 19: strcpy(name, T("Allarme AOS", "AOS alarm")); strcpy(val, aosAlarmOn ? T("SI", "YES") : "NO"); break;
#endif
        case 20: strcpy(name, T("GPS (ora e locatore)", "GPS (time and locator)")); strcpy(val, gpsOn ? T("SI", "YES") : "NO"); break;
        case 21: strcpy(name, "GPS pin RX"); snprintf(val, sizeof(val), "G%d", gpsRxPin); break;
        case 22: strcpy(name, "GPS baud"); snprintf(val, sizeof(val), "%d", gpsBaud); break;
        default: strcpy(name, T("Informazioni / guida", "Information / help")); strcpy(val, ""); break;
        }
        int y = 16 + k * ROWH;
        bool sel = (settingsPos == i);
        // Area selezione si ferma a x=224 lasciando libero il canale frecce di scroll (226-238)
        if (sel) SCR.fillRect(2, y - 1, 222, ROWH, TFT_GREEN);
        SCR.setTextSize(1.25f);
        SCR.setTextColor(sel ? TFT_BLACK : TFT_WHITE, sel ? TFT_GREEN : TFT_BLACK);
        SCR.setCursor(6, y + 1);
        SCR.print(name);
        // Valore right-aligned, misurato in pixel; finisce a x=222 (prima del canale frecce)
        SCR.setTextColor(sel ? TFT_BLACK : TFT_CYAN, sel ? TFT_GREEN : TFT_BLACK);
        int vw = SCR.textWidth(val);
        SCR.setCursor(222 - vw, y + 1);
        SCR.print(val);
    }
    SCR.setTextSize(1);
    SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
    // Frecce nel loro canale a destra (x=230), fuori dall'area di selezione/valore
    if (settingsTop > 0) { SCR.setCursor(230, 16); SCR.print("^"); }
    if (settingsTop + ROWS < SETTINGS_ITEMS) { SCR.setCursor(230, 92); SCR.print("v"); }

    const int sid = setMap[settingsPos];
    if (syncStatus.length() > 0) {
        SCR.setCursor(10, 104);
        SCR.setTextColor(syncStatusColor, TFT_BLACK);
        SCR.print(syncStatus);
    }
#if FEAT_SAT
    else if (sid == 16 && tleDownloaded > 0) {
        int Y, M, D, h, mi, s;
        fromEpoch(tleDownloaded, Y, M, D, h, mi, s);
        SCR.setCursor(10, 104);
        SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
        SCR.printf(T("Ultimo aggiornamento %02d/%02d %02d:%02d UTC", "Last update %02d/%02d %02d:%02d UTC"), D, M, h, mi);
    }
#endif
    if (sid >= 20 && sid <= 22) {
        uint16_t gc; const char* gs = gpsStatus(&gc);
        SCR.setCursor(10, 104); SCR.setTextColor(gc, TFT_BLACK); SCR.print(gs);
        if (gpsOn && gpsP.fix.sats > 0) { SCR.setCursor(10, 114); SCR.setTextColor(TFT_DARKGREY, TFT_BLACK); SCR.printf(T("satelliti %d  frasi %lu", "satellites %d  sentences %lu"), gpsP.fix.sats, (unsigned long)gpsP.fix.sentences); }
    }
    if (!sdOk) {
        SCR.setCursor(10, 114);
        SCR.setTextColor(TFT_RED, TFT_BLACK);
        SCR.print(T("SD assente: nulla verra' salvato", "No SD card: nothing will be saved"));
    }
    if (sid == 24) drawHint(T(K_LF K_RT " IT/EN   INVIO = riavvia ora", K_LF K_RT " IT/EN   ENTER = restart now"));   // v2.9: la lingua cambia al riavvio
    else if (sid == 4) drawHint(T("INVIO = gestisci le reti WiFi", "ENTER = manage WiFi networks"));
    else if (sid == 5) drawHint(T("INVIO = sincronizza ora (WiFi)", "ENTER = sync time (WiFi)"));
    else if (sid == 6) drawHint(T(K_UP K_DN " voce  " K_LF K_RT " SI/NO  ESC", K_UP K_DN " item  " K_LF K_RT " YES/NO  ESC"));
    else if (sid == 20) drawHint(T(K_LF K_RT " SI/NO | Unit GPS: RX G1 115200", K_LF K_RT " YES/NO | Unit GPS: RX G1 115200"));
    else if (sid == 21) drawHint(T(K_LF K_RT " pin del TX del modulo GPS", K_LF K_RT " GPS module TX pin"));
    else if (sid == 7) drawHint(T("INVIO = modifica server e porta", "ENTER = edit server and port"));
    else if (sid == 9) drawHint(T(K_UP K_DN " voce  " K_LF K_RT " intervallo  ESC", K_UP K_DN " item  " K_LF K_RT " interval  ESC"));
    else if (sid == 10) drawHint(T("INVIO = informazioni e guida tasti", "ENTER = information and key help"));
    else if (sid == 11 || sid == 12) drawHint(T("INVIO = modifica", "ENTER = edit"));
    else if (sid == 16) drawHint(T("INVIO = scarica i TLE (WiFi)", "ENTER = download TLE (WiFi)"));
    else if (sid == 23) drawHint(T(K_LF K_RT " Standard/Area512  INVIO = test live  ESC", K_LF K_RT " Standard/Area512  ENTER = live test  ESC"));
    else drawHint(T(K_UP K_DN " voce  " K_LF K_RT " valore  ESC", K_UP K_DN " item  " K_LF K_RT " value  ESC"));
}

void handleGlobalSettingsInput() {
    auto& kb = M5Cardputer.Keyboard;

    int d = keyRepeatDir();
    if (d != 0) {
        const bool first = lastRepeatWasFirst;
        switch (setMap[settingsPos]) {
        case 24:   // v2.9: lingua - vale dal prossimo avvio (le scritte gia' a schermo non cambiano a meta')
            if (first) {
                langCfg = langCfg ? 0 : 1;
                saveConfigToSD();
                syncStatus = (langCfg == 1) ? "Restart to apply (ENTER)" : "Riavvia per applicare (INVIO)";
                syncStatusColor = TFT_YELLOW;
                needsRedraw = true;
            }
            break;
        case 0: cycleSleep(d); needsRedraw = true; break;
        case 1:
            displayBrightness = constrain(displayBrightness + d * 15, 20, 255);
            M5.Display.setBrightness(displayBrightness);
            needsRedraw = true;
            break;
        case 2:
            volumeLevel = constrain(volumeLevel + d * 10, 20, 255);
            M5.Speaker.setVolume(volumeLevel);
            cwTone(toneHz, 60);          // tono di prova
            needsRedraw = true;
            break;
        case 3:
            utcOffsetMin = constrain(utcOffsetMin + d * 30, -720, 840);
#if FEAT_SAT
            predNeeded = true;
#endif
            needsRedraw = true;
            break;
        case 6: if (first) { autoSyncTime = !autoSyncTime; needsRedraw = true; } break;
        case 20: if (first) { gpsOn = !gpsOn; if (!gpsOn) gpsStop(); needsRedraw = true; } break;
        case 21: if (first) { gpsRxPin = (gpsRxPin + d + 49) % 49; needsRedraw = true; } break;
        case 22:
            if (first) {
                static const int bd[4] = {9600, 38400, 57600, 115200};
                int k = 3;
                for (int q = 0; q < 4; q++) if (bd[q] == gpsBaud) k = q;
                gpsBaud = bd[(k + (d > 0 ? 1 : 3)) % 4];
                needsRedraw = true;
            }
            break;
        case 18: if (first) { extEnabled = !extEnabled; extApply(); saveConfigToSD(); needsRedraw = true; } break;
        case 23: if (first) { extModel = extModel ? 0 : 1; if (extEnabled) extApply(); saveConfigToSD(); needsRedraw = true; } break;
#if FEAT_SAT
        case 19: if (first) { aosAlarmOn = !aosAlarmOn; saveConfigToSD(); needsRedraw = true; } break;
#endif
        // case 20: rimosso
        case 8: if (first) { clSize = constrain(clSize - d, 0, 2); needsRedraw = true; } break;   // '=' piu' grande, '-' piu' piccolo
        case 9:
            if (first) {
                static const int opt[5] = {0, 1, 5, 10, 15};
                int k = 0;
                for (int q = 0; q < 5; q++) if (opt[q] == autoSpotMin) k = q;
                k = (k + (d > 0 ? 1 : 4)) % 5;
                autoSpotMin = opt[k];
#if FEAT_LOG
                if (autoSpotMin > 0) spotLastFetch = 0;      // scarica subito al prossimo controllo
#endif
                needsRedraw = true;
            }
            break;
#if FEAT_SAT
        case 13: qthAltM = constrain(qthAltM + d * 10, -400, 9000); applyQth(); needsRedraw = true; break;
        case 14: minElev = constrain(minElev + d, 0, 60); predNeeded = true; needsRedraw = true; break;
        case 15: if (first) { timeLocal = !timeLocal; needsRedraw = true; } break;
        case 17: if (first) { bootUpdate = !bootUpdate; needsRedraw = true; } break;
#endif
        default: break;
        }
    }

    if (!(kb.isChange() && kb.isPressed())) return;

    if (escPressed()) {
        M5.Speaker.stop();
        saveConfigToSD();
        syncStatus = "";
        currentAppState = LAUNCHER;
        needsRedraw = true;
        return;
    }
    bool moved = false;
    if (navPrev(false)) { settingsPos = (settingsPos + SETTINGS_ITEMS - 1) % SETTINGS_ITEMS; moved = true; }
    else if (navNext(false)) { settingsPos = (settingsPos + 1) % SETTINGS_ITEMS; moved = true; }
    if (moved) {
        if (settingsPos < settingsTop) settingsTop = settingsPos;
        if (settingsPos > settingsTop + 5) settingsTop = settingsPos - 5;
        syncStatus = "";
        needsRedraw = true;
    } else if (kb.isKeyPressed(KEY_ENTER)) {
        syncStatus = "";
        switch (setMap[settingsPos]) {
        case 24: saveConfigToSD(); delay(100); ESP.restart(); break;   // v2.9: riavvio per cambiare lingua
#if FEAT_NET
        case 4: wifiListSel = 0; currentAppState = APP_WIFI_LIST; break;
        case 5:
            saveConfigToSD();
            syncClockViaWifi();
#if FEAT_SAT
            if (clockSynced) predNeeded = true;
#endif
            break;
#endif
#if FEAT_LOG
        case 7: clEditField = 0; currentAppState = APP_CLUSTER_EDIT; break;
#endif

#if FEAT_SAT
        case 11:
            if (clockSet) {                               // propone l'ora locale attuale
                int Y, M, D, h, mi, s;
                int64_t e = (int64_t)nowEpoch() + (int64_t)utcOffsetMin * 60;
                fromEpoch((uint32_t)(e < 0 ? 0 : e), Y, M, D, h, mi, s);
                snprintf(dateStr, sizeof(dateStr), "%02d%02d%02d", D, M, Y % 100);
                snprintf(timeStr, sizeof(timeStr), "%02d%02d", h, mi);
            } else { dateStr[0] = 0; timeStr[0] = 0; }
            timeEditPos = 0; editError = "";
            currentAppState = APP_TIME_EDIT;
            break;
        case 12: strcpy(locEdit, qthLoc); editError = ""; currentAppState = APP_LOC_EDIT; break;
        case 16: saveConfigToSD(); updateSatData(); break;
#endif
        case 23:
            if (extEnabled) { currentAppState = APP_EXTTEST; }   // prova live su invert/colore/rotazione
            break;
        default: break;
        }
        needsRedraw = true;
    }
}

// giorni dal 1/1/1970 (calendario civile) - va tenuta fuori da QUALSIASI #if di feature (anche FEAT_NET,
// non solo FEAT_LOG) perche' la usa anche cstNowMin() (Contest), sempre compilata in ogni build "a pezzi"
static long daysFromCivil(int y, int m, int d) {
    y -= m <= 2;
    long era = (y >= 0 ? y : y - 399) / 400;
    long yoe = y - era * 400;
    long doy = (153L * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

#if FEAT_NET   // ---- da qui: WiFi, ora via internet, aggiornamento in background ----
void drawWifiList() {
    if (extEnabled) extBeginMirror();
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setCursor(5, 3);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.printf(T("Reti WiFi (max %d)", "WiFi networks (max %d)"), MAX_WIFI);
    SCR.setTextSize(1.5f);
    for (int i = 0; i < MAX_WIFI; i++) {
        SCR.setCursor(8, 20 + i * 17);
        SCR.setTextColor(i == wifiListSel ? TFT_BLACK : TFT_WHITE, i == wifiListSel ? TFT_GREEN : TFT_BLACK);
        const char* ss = wifiSsid[i];
        SCR.printf("%d: %.18s ", i + 1, strlen(ss) ? ss : T("(vuota)", "(empty)"));
    }
    SCR.setTextSize(1);
    drawHint(T(K_UP K_DN " | INVIO modifica | DEL cancella | ESC", K_UP K_DN " | ENTER edit | DEL delete | ESC"));
}

void handleWifiListInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;
    if (escPressed()) {
        saveConfigToSD();
        currentAppState = APP_SETTINGS;
        needsRedraw = true;
        return;
    }
    if (navPrev(false)) { wifiListSel = (wifiListSel + MAX_WIFI - 1) % MAX_WIFI; needsRedraw = true; }
    else if (navNext(false)) { wifiListSel = (wifiListSel + 1) % MAX_WIFI; needsRedraw = true; }
    else if (kb.isKeyPressed(KEY_ENTER)) {
        wifiEditSlot = wifiListSel;
        wifiEditField = 0;
        currentAppState = APP_WIFI_EDIT;
        needsRedraw = true;
    } else if (kb.isKeyPressed(KEY_BACKSPACE)) {
        wifiSsid[wifiListSel][0] = '\0';
        wifiPass[wifiListSel][0] = '\0';
        saveConfigToSD();
        needsRedraw = true;
    }
}

void drawWifiEdit() {
    if (extEnabled) extBeginMirror();
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setCursor(5, 3);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.printf(T("Rete WiFi %d di %d", "WiFi network %d of %d"), wifiEditSlot + 1, MAX_WIFI);

    SCR.setCursor(10, 28);
    SCR.setTextColor(wifiEditField == 0 ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
    SCR.print(T("Nome rete (SSID):", "Network name (SSID):"));
    SCR.setCursor(10, 40);
    SCR.printf("%s%s ", wifiSsid[wifiEditSlot], wifiEditField == 0 ? "_" : "");

    SCR.setCursor(10, 62);
    SCR.setTextColor(wifiEditField == 1 ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
    SCR.print("Password:");
    SCR.setCursor(10, 74);
    SCR.printf("%s%s ", wifiPass[wifiEditSlot], wifiEditField == 1 ? "_" : "");

    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    printFit(10, 92, 1.25f, 226, T("TAB = cerca le reti WiFi", "TAB = scan WiFi networks"));
    SCR.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    printFit(10, 106, 1.0f, 226, T("oppure scrivi il nome a mano", "or type the name by hand"));
    drawHint(T("TAB cerca | INVIO avanti | ESC", "TAB scan | ENTER next | ESC"));
}

void handleWifiEditInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;

    if (escPressed()) {
        saveConfigToSD();
        currentAppState = APP_WIFI_LIST;
        needsRedraw = true;
        return;
    }
    if (kb.keysState().tab) { wifiScanRun(); return; }
    char* buf = wifiEditField == 0 ? wifiSsid[wifiEditSlot] : wifiPass[wifiEditSlot];
    size_t maxLen = wifiEditField == 0 ? 32 : 63;

    if (kb.isKeyPressed(KEY_ENTER)) {
        if (wifiEditField == 0) wifiEditField = 1;
        else {
            saveConfigToSD();
            currentAppState = APP_WIFI_LIST;
        }
        needsRedraw = true;
    } else if (kb.isKeyPressed(KEY_BACKSPACE)) {
        if (backspaceChar(buf)) needsRedraw = true;
    } else {
        char c = typedChar();
        if (c >= 32 && c < 127 && appendChar(buf, maxLen, c)) needsRedraw = true;
    }
}

// ---- ricerca reti WiFi ----
void wifiScanRun() {
    SCR.fillRect(0, 96, 240, 28, TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setCursor(10, 100);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.print(T("Ricerca reti in corso...", "Scanning networks..."));

    WiFi.disconnect(true);
    WiFi.mode(WIFI_STA);
    delay(100);
    int n = WiFi.scanNetworks();
    scanCount = 0;
    for (int i = 0; i < n; i++) {
        String ss = WiFi.SSID(i);
        if (ss.length() == 0) continue;                  // reti nascoste: da scrivere a mano
        int rssi = WiFi.RSSI(i);
        bool open = (WiFi.encryptionType(i) == WIFI_AUTH_OPEN);
        int found = -1;
        for (int j = 0; j < scanCount; j++) if (ss.equals(scanList[j].ssid)) { found = j; break; }
        if (found >= 0) { if (rssi > scanList[found].rssi) scanList[found].rssi = rssi; continue; }
        if (scanCount >= MAX_SCAN) continue;
        copyStr(scanList[scanCount].ssid, sizeof(scanList[scanCount].ssid), ss);
        scanList[scanCount].rssi = rssi;
        scanList[scanCount].open = open;
        scanCount++;
    }
    WiFi.scanDelete();
    WiFi.mode(WIFI_OFF);
    for (int a = 1; a < scanCount; a++) {                // ordina per segnale decrescente
        ScanNet t = scanList[a];
        int b = a - 1;
        while (b >= 0 && scanList[b].rssi < t.rssi) { scanList[b + 1] = scanList[b]; b--; }
        scanList[b + 1] = t;
    }
    scanSel = 0; scanTop = 0;
    currentAppState = APP_WIFI_SCAN;
    needsRedraw = true;
}

void drawWifiScan() {
    if (extEnabled) extBeginMirror();
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setCursor(5, 3);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.printf(T("Reti trovate: %d  (solo 2,4 GHz)", "Networks found: %d  (2.4 GHz only)"), scanCount);

    if (scanCount == 0) {
        SCR.setCursor(10, 40);
        SCR.setTextColor(TFT_WHITE, TFT_BLACK);
        SCR.print(T("Nessuna rete trovata.", "No networks found."));
        SCR.setCursor(10, 54);
        SCR.print(T("R = riprova, ESC = scrivi a mano", "R = retry, ESC = type by hand"));
    }
    for (int r = 0; r < 8; r++) {
        int k = scanTop + r;
        if (k >= scanCount) break;
        bool sel = (k == scanSel);
        char nm[24];
        int m = 0;
        for (int i = 0; scanList[k].ssid[i] && m < 20; i++) {
            unsigned char c = scanList[k].ssid[i];
            if (c < 32 || c > 126) c = '?';                   // caratteri speciali non visualizzabili
            nm[m++] = c;
        }
        nm[m] = '\0';
        SCR.setCursor(3, 16 + r * 12);
        SCR.setTextColor(sel ? TFT_BLACK : TFT_WHITE, sel ? TFT_GREEN : TFT_BLACK);
        SCR.printf("%-20s %-6s %4d ", nm, scanList[k].open ? T("aperta", "open") : "pass.", scanList[k].rssi);
    }
    drawHint(T(K_UP K_DN " INVIO scegli  R rifai  ESC", K_UP K_DN " ENTER choose  R rescan  ESC"));
}

void handleWifiScanInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;

    if (escPressed()) {
        currentAppState = APP_WIFI_EDIT;
        needsRedraw = true;
        return;
    }
    if (navPrev(false)) {
        if (scanSel > 0) scanSel--;
        if (scanSel < scanTop) scanTop = scanSel;
        needsRedraw = true;
    } else if (navNext(false)) {
        if (scanSel < scanCount - 1) scanSel++;
        if (scanSel > scanTop + 7) scanTop = scanSel - 7;
        needsRedraw = true;
    } else if (kb.isKeyPressed('r') || kb.isKeyPressed('R')) {
        SCR.fillRect(0, 112, 240, 12, TFT_BLACK);
        SCR.setCursor(3, 114);
        SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
        SCR.print(T("Ricerca...", "Scanning..."));
        wifiScanRun();
    } else if (kb.isKeyPressed(KEY_ENTER)) {
        if (scanCount == 0) return;
        if (strcmp(wifiSsid[wifiEditSlot], scanList[scanSel].ssid) != 0) wifiPass[wifiEditSlot][0] = '\0';
        copyStr(wifiSsid[wifiEditSlot], sizeof(wifiSsid[wifiEditSlot]), String(scanList[scanSel].ssid));
        if (scanList[scanSel].open) {
            wifiPass[wifiEditSlot][0] = '\0';
            saveConfigToSD();
            currentAppState = APP_WIFI_LIST;
        } else {
            wifiEditField = 1;                                  // resta solo la password
            currentAppState = APP_WIFI_EDIT;
        }
        needsRedraw = true;
    }
}

// ---- sincronizzazione data/ora UTC via WiFi + NTP ----
static void syncShow(const String& msg, uint16_t color) {
    syncStatus = msg;
    syncStatusColor = color;
    SCR.fillRect(0, 102, 240, 12, TFT_BLACK);
    SCR.setCursor(10, 104);
    SCR.setTextSize(1);
    SCR.setTextColor(color, TFT_BLACK);
    SCR.print(msg);
}

static bool syncAborted() {
    M5Cardputer.update(); uiPresentTick();
    lastActivityMillis = millis();
    return escPressed();
}

static bool wifiConnectTo(int slot) {
    WiFi.disconnect(true);
    delay(100);
    WiFi.mode(WIFI_STA);
    WiFi.begin(wifiSsid[slot], wifiPass[slot]);
    unsigned long t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 12000) {
        if (syncAborted()) { syncCancelled = true; return false; }
        delay(100);
    }
    return WiFi.status() == WL_CONNECTED;
}

// Dall'esito di una scansione (n reti) ricava le reti salvate presenti, ordinate dalla piu' forte.
// Se la scansione e' fallita (n < 0) restituisce tutte le salvate nell'ordine dell'elenco.
static int wifiBuildCandidates(int n, int* cand, int* rs) {
    int cc = 0;
    for (int i = 0; i < MAX_WIFI; i++) {
        if (strlen(wifiSsid[i]) == 0) continue;
        int best = -1000;
        bool seen = (n < 0);
        for (int j = 0; j < n; j++) {
            if (WiFi.SSID(j) == String(wifiSsid[i])) { seen = true; if (WiFi.RSSI(j) > best) best = WiFi.RSSI(j); }
        }
        if (seen) { cand[cc] = i; rs[cc] = best; cc++; }
    }
    for (int a = 1; a < cc; a++) {                     // piu' forte per primo
        int c0 = cand[a], r0 = rs[a], b = a - 1;
        while (b >= 0 && rs[b] < r0) { cand[b + 1] = cand[b]; rs[b + 1] = rs[b]; b--; }
        cand[b + 1] = c0; rs[b + 1] = r0;
    }
    return cc;
}

// Cerca le reti presenti, sceglie la piu' forte tra quelle salvate e si collega (se fallisce prova la successiva).
// Ritorno: slot collegato (>=0), -1 nessuna rete salvata, -2 annullato, -3 nessuna rete nota qui vicino, -4 collegamento fallito
static int wifiConnectBest(void (*show)(const String&, uint16_t)) {
    syncCancelled = false;
    if (wifiSavedCount() == 0) return -1;
    show(T("Ricerca reti...", "Scanning networks..."), TFT_YELLOW);
    WiFi.disconnect(true);
    delay(100);
    WiFi.mode(WIFI_STA);
    delay(100);
    int n = WiFi.scanNetworks();
    int cand[MAX_WIFI], rs[MAX_WIFI];
    int cc = wifiBuildCandidates(n, cand, rs);
    WiFi.scanDelete();
    if (cc == 0) return -3;
    for (int k = 0; k < cc; k++) {
        show(String("WiFi ") + wifiSsid[cand[k]] + "...", TFT_YELLOW);
        if (wifiConnectTo(cand[k])) return cand[k];
        if (syncCancelled) return -2;
    }
    return -4;
}

static void ntpApply(time_t now) {
    clockBaseEpoch = (uint32_t)(now - 946684800L);
    clockRefMillis = millis();
    clockSet = true;
    clockSynced = true;
    syncSetupFieldsFromClock();
    lastClockMinute = -1;
}

// Sincronizzazione automatica: parte appena collegati e si completa in background
static void ntpStart() {
    configTime(0, 0, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
    ntpPending = true;
    ntpStartMillis = millis();
}

void ntpPoll() {
    if (!ntpPending) return;
    unsigned long el = millis() - ntpStartMillis;
    if (el < 2000) return;                             // lascia il tempo di ricevere la risposta
    time_t now = time(nullptr);
    if (now > 1700000000L) { ntpApply(now); ntpPending = false; needsRedraw = true; return; }
    if (el > 20000) ntpPending = false;                // nessuna risposta: si lascia l'ora com'e'
}

// ---- sincronizzazione automatica in background (all'accensione o all'apertura di Log/Cluster) ----
enum { BG_IDLE, BG_SCAN, BG_CONN, BG_NTP, BG_FETCH };
static int bgState = BG_IDLE;
static unsigned long bgT0 = 0, bgLastTry = 0;
static bool bgTried = false;
static bool bgWantNtp = false, bgWantSpots = false;
static int bgCand[MAX_WIFI], bgRs[MAX_WIFI], bgCc = 0, bgIdx = 0;

static void bgFinish() {
#if FEAT_LOG
    if (bgWantSpots) spotLastFetch = millis() | 1;     // riprova al prossimo intervallo anche se non e' andata
#endif
    bgWantSpots = bgWantNtp = false;
    WiFi.scanDelete();
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    bgState = BG_IDLE;
    bgLastTry = millis();
    needsRedraw = true;
}

bool bgSyncBusy() { return bgState != BG_IDLE; }

void bgSyncCancel() {
    if (bgState == BG_IDLE) return;
    ntpPending = false;
#if FEAT_LOG
    if (bgState == BG_FETCH) spotFetchEnd(false);      // attende la fine del download in background
#endif
    bgFinish();
}

#if FEAT_LOG
static bool spotDue() {
    return autoSpotMin > 0 && (spotLastFetch == 0 || millis() - spotLastFetch >= (unsigned long)autoSpotMin * 60000UL);
}
#else
static bool spotDue() { return false; }
#endif

static void bgBegin(bool ntp, bool spots) {
#if FEAT_LOG
    if (clConnected) { Serial.println("[BGSYNC] abort: cluster gia' connesso"); return; }
#endif
#if FEAT_RADIO
    if (radioUsesWifi()) { Serial.println("[BGSYNC] abort: radio sta usando il WiFi"); return; }
#endif
#if FEAT_LOOP
    if (loopPaired) { Serial.println("[BGSYNC] abort: loop agganciata via ESP-NOW, non toccare il WiFi"); return; }
#endif
#if FEAT_SAT
    if (rotorPaired) { Serial.println("[BGSYNC] abort: rotore agganciato via ESP-NOW, non toccare il WiFi"); return; }
#endif
    if (bgState != BG_IDLE) { Serial.println("[BGSYNC] abort: bgState non IDLE"); return; }
    if (wifiSavedCount() == 0) { Serial.println("[BGSYNC] abort: nessuna rete WiFi salvata"); return; }
    if (spots && !ntp && autoSyncTime && !clockSynced) ntp = true;     // gia' collegati: si sincronizza anche l'ora
    if (!ntp && !spots) { Serial.printf("[BGSYNC] abort: niente da fare (ntp=%d spots=%d autoSync=%d clockSynced=%d)\n", ntp, spots, autoSyncTime, clockSynced); return; }
    bgWantNtp = ntp; bgWantSpots = spots;
    WiFi.disconnect(true);
    WiFi.mode(WIFI_STA);
    WiFi.scanNetworks(true);                           // scansione asincrona: non blocca
    bgState = BG_SCAN;
    bgT0 = millis();
    bgTried = true;
    needsRedraw = true;
    Serial.printf("[BGSYNC] avviato: ntp=%d spots=%d\n", ntp, spots);
}

void bgSyncBegin() { bgBegin(autoSyncTime && !clockSynced, spotDue()); }

// aggiornamento periodico degli spot (non durante Cluster/POTA/allenamento/TX e a schermo spento)
#if FEAT_LOG
void spotAutoTick() {
    static unsigned long lastChk = 0;
    unsigned long now = millis();
    if (now - lastChk < 2000) return;
    lastChk = now;
    if (autoSpotMin == 0 || bgState != BG_IDLE || screenAsleep || !spotDue()) return;
    switch (currentAppState) {
        case APP_CLUSTER: case APP_POTA: case APP_CW_TRAINING: case APP_CW_TX: case APP_WIFI_SCAN: case APP_WIFI_EDIT: return;
#if FEAT_SAT
        case APP_TRACK: case APP_RADIO: case APP_RADIO_EDIT: return;
#endif
        default: break;
    }
    bgBegin(false, true);
}

static void bgBeginFetch(unsigned long now) {
    if (!spotFetchStart()) { bgFinish(); return; }
    bgState = BG_FETCH;
    bgT0 = now;
}
#else
static void bgBeginFetch(unsigned long) { bgFinish(); }
#endif

// Riprova (al massimo ogni 2 minuti) se l'ora non e' ancora sincronizzata
void bgSyncRetry() {
    if (bgState != BG_IDLE) return;
    if (bgTried && millis() - bgLastTry < 120000UL) return;
    bgSyncBegin();
}

void bgSyncStep() {
    if (bgState == BG_IDLE) return;
    unsigned long now = millis();
    if (bgState == BG_SCAN) {
        int n = WiFi.scanComplete();
        if (n == WIFI_SCAN_RUNNING) { if (now - bgT0 > 15000) { Serial.println("[BGSYNC] SCAN timeout"); bgFinish(); } return; }
        Serial.printf("[BGSYNC] SCAN risultato n=%d\n", n);
        bgCc = wifiBuildCandidates(n, bgCand, bgRs);
        WiFi.scanDelete();
        if (bgCc == 0) { Serial.println("[BGSYNC] abort: nessuna rete nota trovata nella scansione"); bgFinish(); return; }
        bgIdx = 0;
        Serial.printf("[BGSYNC] CONN a '%s' (candidato %d/%d)\n", wifiSsid[bgCand[0]], 1, bgCc);
        WiFi.begin(wifiSsid[bgCand[0]], wifiPass[bgCand[0]]);
        bgT0 = now;
        bgState = BG_CONN;
    } else if (bgState == BG_CONN) {
        if (WiFi.status() == WL_CONNECTED) {
            Serial.println("[BGSYNC] CONN riuscita");
            if (bgWantNtp) { ntpStart(); bgState = BG_NTP; bgT0 = now; Serial.println("[BGSYNC] NTP avviato"); }
            else if (bgWantSpots) bgBeginFetch(now);
            else bgFinish();
            return;
        }
        if (now - bgT0 > 12000) {
            bgIdx++;
            if (bgIdx >= bgCc) { Serial.println("[BGSYNC] abort: connessione fallita su tutte le reti candidate"); bgFinish(); return; }
            Serial.printf("[BGSYNC] CONN a '%s' (candidato %d/%d)\n", wifiSsid[bgCand[bgIdx]], bgIdx + 1, bgCc);
            WiFi.disconnect(false);
            WiFi.begin(wifiSsid[bgCand[bgIdx]], wifiPass[bgCand[bgIdx]]);
            bgT0 = now;
        }
    } else if (bgState == BG_NTP) {                    // ntpPoll() applica l'ora
        if (!ntpPending || now - bgT0 > 25000) {
            Serial.printf("[BGSYNC] NTP fine (clockSynced=%d)\n", clockSynced);
            ntpPending = false;
            if (bgWantSpots) bgBeginFetch(now); else bgFinish();
        }
    } else {                                           // BG_FETCH: scarico spot in un altro task
#if FEAT_LOG
        if (spotFetchDone()) { spotFetchEnd(true); bgFinish(); }
#else
        bgFinish();
#endif
    }
}

// testo di stato sotto il logo all'avvio
const char* splashStatus(uint16_t* col, bool* busy) {
    *busy = (bgState != BG_IDLE) || pBgFetch;
    switch (bgState) {
        case BG_SCAN:  *col = TFT_CYAN; return T("Cerco la rete WiFi...", "Looking for WiFi...");
        case BG_CONN:  *col = TFT_CYAN; return T("Connessione WiFi...", "Connecting WiFi...");
        case BG_NTP:   *col = TFT_CYAN; return T("Sincronizzo data e ora...", "Syncing date and time...");
        case BG_FETCH: *col = TFT_CYAN; return T("Scarico gli spot...", "Downloading spots...");
        default: break;
    }
    if (!sdOk) { *col = TFT_RED; return T("SD non trovata (FAT32) - R: riprova", "SD not found (FAT32) - R: retry"); }
    if (clockSynced) { *col = TFT_GREEN; return T("Ora UTC sincronizzata", "UTC time synced"); }
    if (wifiSavedCount() == 0) { *col = TFT_LIGHTGREY; return T("Nessuna rete WiFi salvata", "No saved WiFi network"); }
    if (bgTried && autoSyncTime) { *col = TFT_ORANGE; return T("Sincronizzazione non riuscita", "Time sync failed"); }
    *col = TFT_LIGHTGREY;
    return T("Pronto", "Ready");
}

// due piccole frecce (una va, una viene) vicino alla batteria quando il WiFi sta scaricando
void netIndicatorTick() {
    static bool wasBusy = false, ph = false;
    static unsigned long last = 0;
    if (screenAsleep) return;
    bool busy = (bgState != BG_IDLE) || pBgFetch;
    unsigned long now = millis();
    if (!busy) {
        if (wasBusy) { SCR.fillRect(188, 0, 16, 11, TFT_BLACK); wasBusy = false; }
        return;
    }
    if (wasBusy && now - last < 350) return;
    wasBusy = true; last = now; ph = !ph;
    uint16_t on = TFT_CYAN, off = 0x4208;
    SCR.fillRect(188, 0, 16, 11, TFT_BLACK);
    SCR.fillTriangle(193, 1, 190, 6, 196, 6, ph ? on : off);      // su (invio)
    SCR.fillTriangle(200, 9, 197, 4, 203, 4, ph ? off : on);      // giu' (ricezione)
}

void syncClockViaWifi() {
    bgSyncCancel();
    syncCancelled = false;
    ntpPending = false;
    int r = wifiConnectBest(syncShow);
    if (r < 0) {
        WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
        if (r == -1) syncShow(T("Nessuna rete: aggiungi WiFi", "No network: add a WiFi"), TFT_RED);
        else if (r == -2) syncShow(T("Annullato", "Cancelled"), TFT_ORANGE);
        else if (r == -3) syncShow(T("Nessuna rete nota qui vicino", "No known network nearby"), TFT_RED);
        else syncShow(T("WiFi non connesso (password?)", "WiFi not connected (password?)"), TFT_RED);
        return;
    }

    syncShow(T("Richiesta ora (NTP)...", "Requesting time (NTP)..."), TFT_YELLOW);
    configTime(0, 0, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
    unsigned long t0 = millis();
    time_t now = 0;
    while (millis() - t0 < 10000) {
        now = time(nullptr);
        if (now > 1700000000L && millis() - t0 > 1500) break;
        if (syncAborted()) { syncCancelled = true; break; }
        delay(100);
    }
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);

    if (syncCancelled) { syncShow(T("Annullato", "Cancelled"), TFT_ORANGE); return; }
    if (now <= 1700000000L) { syncShow(T("Server NTP non raggiungibile", "NTP server unreachable"), TFT_RED); return; }

    ntpApply(now);
    syncShow(T("Ora UTC sincronizzata!", "UTC time synced!"), TFT_GREEN);
}

#if FEAT_LOG   // ---- da qui: DX Cluster e POTA/SOTA ----
// =====================================================================
//  DX CLUSTER (telnet, es. dxfun.com:8000)
// =====================================================================
void drawClusterEdit() {
    if (extEnabled) extBeginMirror();
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setCursor(5, 3);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.print("Server DX Cluster");

    SCR.setCursor(10, 28);
    SCR.setTextColor(clEditField == 0 ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
    SCR.print(T("Indirizzo (host):", "Address (host):"));
    SCR.setCursor(10, 40);
    SCR.printf("%s%s ", clHost, clEditField == 0 ? "_" : "");

    SCR.setCursor(10, 62);
    SCR.setTextColor(clEditField == 1 ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
    SCR.print(T("Porta:", "Port:"));
    SCR.setCursor(10, 74);
    SCR.printf("%d%s ", clPort, clEditField == 1 ? "_" : "");

    SCR.setCursor(10, 98);
    SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
    SCR.print(T("Per il login usa il tuo nominativo", "Your callsign is used for login"));
    drawHint(T("INVIO campo/fine | DEL cancella | ESC", "ENTER field/done | DEL delete | ESC"));
}

void handleClusterEditInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;

    if (escPressed() || (kb.isKeyPressed(KEY_ENTER) && clEditField == 1)) {
        if (strlen(clHost) == 0) strcpy(clHost, "dxfun.com");
        if (clPort < 1 || clPort > 65535) clPort = 8000;
        saveConfigToSD();
        currentAppState = APP_SETTINGS;
        needsRedraw = true;
        return;
    }
    if (kb.isKeyPressed(KEY_ENTER)) {
        clEditField = 1;
        needsRedraw = true;
    } else if (kb.isKeyPressed(KEY_BACKSPACE)) {
        if (clEditField == 0) { if (backspaceChar(clHost)) needsRedraw = true; }
        else { clPort /= 10; needsRedraw = true; }
    } else {
        char c = typedChar();
        if (clEditField == 0) {
            if (c >= 33 && c < 127 && appendChar(clHost, 40, tolower(c))) needsRedraw = true;
        } else if (isdigit(c) && clPort < 6553) {
            clPort = clPort * 10 + (c - '0');
            needsRedraw = true;
        }
    }
}

static void clShow(const String& msg, uint16_t color) {
    clStatus = msg;
    clStatusColor = color;
    SCR.fillRect(0, 108, 240, 12, TFT_BLACK);
    SCR.setCursor(3, 109);
    SCR.setTextSize(1);
    SCR.setTextColor(color, TFT_BLACK);
    SCR.print(msg);
}

static void clusterStop() {
    clClient.stop();
    clConnected = false;
    clStatus = "";
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
}

void clusterStart() {
    if (clConnected) return;
    if (strlen(opCallsign) == 0) { clShow(T("Imposta il nominativo nel Log Setup", "Set your callsign in Log Setup"), TFT_RED); return; }
    bgSyncCancel();
    int wr = wifiConnectBest(clShow);
    if (wr < 0) {
        clusterStop();
        if (wr == -1) clShow(T("Nessuna rete: vedi Settaggi", "No network: see Settings"), TFT_RED);
        else if (wr == -2) clShow(T("Annullato (R: riprova)", "Cancelled (R: retry)"), TFT_ORANGE);
        else if (wr == -3) clShow(T("Nessuna rete nota (R: riprova)", "No known network (R: retry)"), TFT_RED);
        else clShow(T("WiFi non connesso (R: riprova)", "WiFi not connected (R: retry)"), TFT_RED);
        return;
    }
    if (autoSyncTime) ntpStart();

    clShow(String(T("Connessione a ", "Connecting to ")) + clHost + "...", TFT_YELLOW);
    if (!clClient.connect(clHost, clPort, 8000)) {
        clusterStop();
        clShow(T("Cluster non raggiungibile (R)", "Cluster unreachable (R)"), TFT_RED);
        return;
    }
    clSel = 0; clTop = 0;
    clReplaceOnFirst = true;
    clLine = "";
    clStage = 0;
    clConnectMillis = millis();
    clLastRxMs = clConnectMillis;
    clShTries = 0; clShGot = false;
    clConnected = true;
    clBackfill = false;
    clShow(T("Connesso, login...", "Connected, login..."), TFT_GREEN);
}

// Banda -> indice in clBandNames (0 = fuori banda)
static uint8_t bandIndexOf(float mhz) {
    String b = getBandFromFreq(mhz);
    for (int i = 1; i < 12; i++) if (b == clBandNames[i]) return i;
    return 0;
}

static void guessMode(char tokUpper[][14], int first, int last, float khz, char* mode) {
    static const char* const exact[] = {"FT8", "FT4", "RTTY", "CW", "SSB", "USB", "LSB", "FM", "AM", "DIGI", "FST4", "WSPR", "SSTV"};
    for (int t = first; t <= last; t++) {
        for (unsigned k = 0; k < sizeof(exact) / sizeof(exact[0]); k++)
            if (strcmp(tokUpper[t], exact[k]) == 0) {
                strcpy(mode, (strcmp(exact[k], "USB") == 0 || strcmp(exact[k], "LSB") == 0) ? "SSB" : exact[k]);
                return;
            }
        if (strncmp(tokUpper[t], "PSK", 3) == 0) { strcpy(mode, "PSK"); return; }
        if (strncmp(tokUpper[t], "JT", 2) == 0)  { strcpy(mode, "JT"); return; }
        if (strncmp(tokUpper[t], "MSK", 3) == 0) { strcpy(mode, "MSK"); return; }
    }
    // nessuna indicazione nel commento: deduce dalla frequenza
    static const float ft8[] = {1840, 3573, 7074, 10136, 14074, 18100, 21074, 24915, 28074, 50313};
    for (unsigned k = 0; k < sizeof(ft8) / sizeof(ft8[0]); k++)
        if (fabsf(khz - ft8[k]) < 3.0f) { strcpy(mode, "FT8"); return; }
    static const float cw[][2] = {{1800, 1840}, {3500, 3600}, {7000, 7040}, {10100, 10150}, {14000, 14070},
                                  {18068, 18095}, {21000, 21070}, {24890, 24915}, {28000, 28070}};
    for (unsigned k = 0; k < sizeof(cw) / sizeof(cw[0]); k++)
        if (khz >= cw[k][0] && khz < cw[k][1]) { strcpy(mode, "CW"); return; }
    strcpy(mode, "SSB");
}

// Riga dell'elenco di "sh/dx" (DXSpider): "  7074.0  DL1XYZ      29-Oct-2026 1832Z FT8 -10dB     <SP9AB>"
// frequenza, nominativo, [data], ora "hhmmZ", commento, <spotter>
static bool parseShowDxLine(const char* line, Spot& sp) {
    char buf[160];
    strncpy(buf, line, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    char tok[24][14];
    int n = 0;
    for (char* p = strtok(buf, " \t"); p && n < 24; p = strtok(NULL, " \t")) {
        strncpy(tok[n], p, 13);
        tok[n][13] = '\0';
        n++;
    }
    if (n < 4) return false;
    for (const char* p = tok[0]; *p; p++) if (!isdigit((unsigned char)*p) && *p != '.') return false;   // frequenza: solo cifre e punto
    float khz = atof(tok[0]);
    if (khz < 1000.0f || khz > 500000.0f) return false;
    int d = 0, l = 0, cl = strlen(tok[1]);
    if (cl < 3 || cl > 12) return false;
    for (const char* p = tok[1]; *p; p++) {
        if (isdigit((unsigned char)*p)) d++;
        else if (isalpha((unsigned char)*p)) l++;
        else if (*p != '/') return false;
    }
    if (!d || !l) return false;
    int ti = -1;                                   // ora: 4 cifre + Z
    for (int i = 2; i < n && i < 5; i++) {
        if (strlen(tok[i]) == 5 && tok[i][4] == 'Z' && isdigit((unsigned char)tok[i][0]) && isdigit((unsigned char)tok[i][1]) &&
            isdigit((unsigned char)tok[i][2]) && isdigit((unsigned char)tok[i][3])) { ti = i; break; }
    }
    if (ti < 0) return false;
    memset(&sp, 0, sizeof(sp));
    strncpy(sp.call, tok[1], sizeof(sp.call) - 1);
    for (char* c = sp.call; *c; c++) *c = toupper(*c);
    sp.khz10 = (uint32_t)(khz * 10.0f + 0.5f);
    sp.hhmm = (uint16_t)atoi(tok[ti]);
    sp.band = bandIndexOf(khz / 1000.0f);
    int last = n - 1;
    if (last > ti && tok[last][0] == '<') last--;                  // l'ultimo token e' lo spotter <SP9AB>
    char up[24][14];
    for (int i = ti + 1; i <= last; i++) for (int k = 0; k < 14; k++) up[i][k] = toupper(tok[i][k]);
    guessMode(up, ti + 1, last, khz, sp.mode);
    sp.mcat = strcmp(sp.mode, "CW") == 0 ? 1 : ((strcmp(sp.mode, "SSB") == 0 || strcmp(sp.mode, "AM") == 0 || strcmp(sp.mode, "FM") == 0) ? 2 : 3);
    return true;
}

// "DX de SP9AB:   7074.0  DL1XYZ   FT8 -10dB   1832Z JO90"
static bool parseSpotLine(const char* line, Spot& sp) {
    if (strncmp(line, "DX de ", 6) != 0) return parseShowDxLine(line, sp);
    char buf[160];
    strncpy(buf, line, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    char tok[24][14];
    int n = 0;
    for (char* p = strtok(buf, " \t"); p && n < 24; p = strtok(NULL, " \t")) {
        strncpy(tok[n], p, 13);
        tok[n][13] = '\0';
        n++;
    }
    if (n < 6) return false;
    float khz = atof(tok[3]);
    if (khz < 1000.0f || khz > 500000.0f) return false;

    int ti = -1;                                   // token ora: 4 cifre + Z
    for (int i = n - 1; i >= 5; i--) {
        if (strlen(tok[i]) == 5 && tok[i][4] == 'Z' && isdigit(tok[i][0]) && isdigit(tok[i][1]) && isdigit(tok[i][2]) && isdigit(tok[i][3])) { ti = i; break; }
    }
    memset(&sp, 0, sizeof(sp));
    strncpy(sp.call, tok[4], sizeof(sp.call) - 1);
    for (char* c = sp.call; *c; c++) *c = toupper(*c);
    sp.khz10 = (uint32_t)(khz * 10.0f + 0.5f);
    sp.hhmm = ti >= 0 ? (uint16_t)atoi(tok[ti]) : 0;
    sp.band = bandIndexOf(khz / 1000.0f);

    char up[24][14];
    int last = ti >= 0 ? ti - 1 : n - 1;
    for (int i = 5; i <= last; i++) {
        for (int k = 0; k < 14; k++) up[i][k] = toupper(tok[i][k]);
    }
    guessMode(up, 5, last, khz, sp.mode);
    sp.mcat = strcmp(sp.mode, "CW") == 0 ? 1 : ((strcmp(sp.mode, "SSB") == 0 || strcmp(sp.mode, "AM") == 0 || strcmp(sp.mode, "FM") == 0) ? 2 : 3);
    return true;
}

static void addSpot(const Spot& sp) {
    if (clBackfill) {                              // elenco iniziale: arriva dal piu' recente
        clShGot = true;
        if (clReplaceOnFirst) { spotCount = 0; clReplaceOnFirst = false; }   // sostituisce quello vecchio solo ora
        if (spotCount < MAX_SPOTS) spots[spotCount++] = sp;
    } else {                                       // spot nuovi: in cima
        memmove(spots + 1, spots, (MAX_SPOTS - 1) * sizeof(Spot));
        spots[0] = sp;
        if (spotCount < MAX_SPOTS) spotCount++;
        if (clSel > 0) clSel++;
    }
    clDirty = true;
}

void clusterPump() {
    if (!clConnected) return;
    unsigned long now = millis();

    if (!clClient.connected() && !clClient.available()) {
        clConnected = false;
        clClient.stop();
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);
        clStatus = T("Disconnesso (R: riconnetti)", "Disconnected (R: reconnect)");
        clStatusColor = TFT_RED;
        clDirty = true;
        return;
    }

    if (clStage == 0 && now - clConnectMillis > 1500) {
        clClient.print(String(opCallsign) + "\r\n");
        clStage = 1; clStageMillis = now;
    } else if (clStage == 1 && now - clStageMillis > CL_LOGIN_MIN_MS &&
               (now - clLastRxMs > CL_QUIET_MS || now - clStageMillis > CL_LOGIN_MAX_MS)) {
        // il login e' stato inviato da un po' e il server ha smesso di scrivere (banner, messaggio del giorno): ora il comando non si perde
        clClient.print("sh/dx 30\r\n");
        clStage = 2;
        clShTries = 1; clShGot = false; clShMs = now;
        clBackfill = true;
        clBackfillUntil = now + 5000;
        clStatus = T("Connesso", "Connected");
        clStatusColor = TFT_GREEN;
        clDirty = true;
    } else if (clStage == 2 && clShTries == 1 && !clShGot && now - clShMs > 7000) {
        // nessuno spot dell'elenco: il comando e' stato ignorato, si riprova una volta (l'elenco sostituisce quello attuale)
        clClient.print("sh/dx 30\r\n");
        clShTries = 2; clShMs = now;
        clReplaceOnFirst = true;
        clBackfill = true;
        clBackfillUntil = now + 5000;
    }
    if (clBackfill && now > clBackfillUntil) clBackfill = false;

    int guard = 0;
    while (clClient.available() && guard++ < 600) {
        int c = clClient.read();
        if (c < 0) break;
        clLastRxMs = now;
        if (c == 255) {                            // negoziazione telnet: rifiuta tutto
            unsigned long t = millis();
            while (!clClient.available() && millis() - t < 50) delay(1);
            int cmd = clClient.read();
            if (cmd == 251 || cmd == 252 || cmd == 253 || cmd == 254) {
                while (!clClient.available() && millis() - t < 100) delay(1);
                int opt = clClient.read();
                if (cmd == 253 || cmd == 251) {
                    uint8_t r[3] = {255, (uint8_t)(cmd == 253 ? 252 : 254), (uint8_t)opt};
                    clClient.write(r, 3);
                }
            }
            continue;
        }
        if (c == '\n') {
            Spot sp;
            if (parseSpotLine(clLine.c_str(), sp)) addSpot(sp);
            clLine = "";
        } else if (c >= 32 && c < 127) {
            if (clLine.length() < 150) clLine += (char)c;
        }
    }
}

static int clBuildView(int* idx) {
    int n = 0;
    for (int i = 0; i < spotCount; i++) {
        if (clBandFilter && spots[i].band != clBandFilter) continue;
        if (clModeFilter && spots[i].mcat != clModeFilter) continue;
        idx[n++] = i;
    }
    return n;
}

static float clScale() { return clSize == 0 ? 1.5f : (clSize == 1 ? 1.25f : 1.0f); }
static int clRowH()   { return clSize == 0 ? 12 : (clSize == 1 ? 10 : 9); }
static int clRows()   { return (108 - 24) / clRowH(); }          // 7, 8 o 9 righe

// minuti trascorsi da un orario hhmm UTC (-1 se l'ora non e' sincronizzata)
static int ageFromHhmm(uint16_t hhmm) {
    if (!clockSynced) return -1;
    int Y, M, D, h, mi, s;
    clockNow(Y, M, D, h, mi, s);
    int a = (h * 60 + mi) - ((hhmm / 100) * 60 + hhmm % 100);
    if (a < 0) a += 1440;
    return a;
}

// "12m", "3h", ">1d" in 3 caratteri; senza orologio sincronizzato resta l'orario hhmm
static void ageText(char* out, size_t n, int minutes, uint16_t hhmm) {
    char t[8];
    if (minutes < 0) { snprintf(out, n, "%04d", (int)(hhmm % 10000)); return; }
    if (minutes < 100) snprintf(t, sizeof(t), "%dm", minutes);
    else if (minutes < 1440) snprintf(t, sizeof(t), "%dh", minutes / 60);
    else snprintf(t, sizeof(t), ">1d");
    snprintf(out, n, "%3s", t);
}

void drawCluster() {
    clDirty = false;
    clLastDraw = millis();
    int idx[MAX_SPOTS];
    int n = clBuildView(idx);
    int rows = clRows();
    if (clSel >= n) clSel = n > 0 ? n - 1 : 0;
    if (clSel < clTop) clTop = clSel;
    if (clSel > clTop + rows - 1) clTop = clSel - rows + 1;

    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setCursor(3, 3);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.print("DX CLUSTER");
    SCR.setCursor(80, 3);
    SCR.setTextColor(clConnected ? TFT_GREEN : TFT_RED, TFT_BLACK);
    SCR.print(clConnected ? "ON " : "OFF");
    SCR.setTextColor(TFT_WHITE, TFT_BLACK);
    SCR.printf(" %d/%d", n, spotCount);

    SCR.setCursor(3, 13);
    SCR.setTextColor(TFT_CYAN, TFT_BLACK);
    SCR.printf(T("Banda: %s   Modo: %s", "Band: %s   Mode: %s"), clBandNames[clBandFilter], clModeNames[clModeFilter]);

    int rh = clRowH();
    bool ageOk = clockSynced;
    int callW = clSize == 0 ? (ageOk ? 9 : 8) : 11;
    for (int r = 0; r < rows; r++) {
        int k = clTop + r;
        if (k >= n) break;
        const Spot& sp = spots[idx[k]];
        bool sel = (k == clSel);
        int y = 24 + r * rh;
        if (sel) SCR.fillRect(0, y - 1, 240, rh, TFT_GREEN);
        // frequenza: niente ".0"; il decimale compare solo se diverso da zero. Campo fisso di 7 caratteri
        // allineato a destra (se non entra, ad es. VHF con decimale, si toglie il decimale)
        char fq[16];
        unsigned long fWhole = sp.khz10 / 10, fDec = sp.khz10 % 10;
        if (fDec == 0) snprintf(fq, sizeof(fq), "%lu", fWhole);
        else snprintf(fq, sizeof(fq), "%lu.%lu", fWhole, fDec);
        if (strlen(fq) > 7) snprintf(fq, sizeof(fq), "%lu", fWhole);
        char line[48], ag[8];
        ageText(ag, sizeof(ag), ageFromHhmm(sp.hhmm), sp.hhmm);
        snprintf(line, sizeof(line), "%7.7s %-*.*s %-4.4s %s", fq, callW, callW, sp.call, sp.mode, ag);
        SCR.setTextSize(clScale());
        SCR.setCursor(3, y);
        SCR.setTextColor(sel ? TFT_BLACK : TFT_WHITE, sel ? TFT_GREEN : TFT_BLACK);
        SCR.print(line);
        if (workedToday(sp.call)) SCR.drawFastHLine(2, y + (int)(4 * clScale()), 236, sel ? TFT_BLACK : TFT_RED);   // gia' lavorato oggi
        SCR.setTextSize(1);
    }
    if (n == 0) {
        SCR.setCursor(3, 50);
        SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
        SCR.print(clConnected ? T("In attesa di spot...", "Waiting for spots...") : T("Nessuno spot", "No spots"));
    }

    if (clStatus.length() > 0) {
        SCR.setTextSize(1);
        SCR.setCursor(3, 109);
        SCR.setTextColor(clStatusColor, TFT_BLACK);
        SCR.print(clStatus);
    }
    drawHint(T(K_UP K_DN "  B banda  M modo  T sint. A apri INVIO log", K_UP K_DN "  B band  M mode  T tune A open ENTER log"));
    if (extEnabled) drawClusterExt();
}

// Layout a 320x240 per il monitor esterno: 12 righe di spot, testo grande
void drawClusterExt() {
    if (!extEnabled || !extUp) return;
    extBeginNative();
    int idx[MAX_SPOTS];
    int n = clBuildView(idx);
    extLcd.fillScreen(TFT_BLACK);

    // Barra superiore
    extLcd.fillRect(0, 0, 320, 22, 0x0841);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_YELLOW, 0x0841);
    extLcd.setCursor(4, 3); extLcd.print("DX CLUSTER");
    extLcd.setTextColor(clConnected ? TFT_GREEN : TFT_RED, 0x0841);
    extLcd.setCursor(154, 3); extLcd.print(clConnected ? "ON " : "OFF");
    extLcd.setTextColor(TFT_WHITE, 0x0841);
    char hd[16]; snprintf(hd, sizeof(hd), "%d/%d", n, spotCount);
    extLcd.setCursor(200, 3); extLcd.print(hd);
    extLcd.setTextSize(1);
    extLcd.setTextColor(TFT_CYAN, 0x0841);
    extLcd.setCursor(4, 24-10); extLcd.setCursor(4, 25);  // (riga sotto)

    // Filtri sotto la barra
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_CYAN, TFT_BLACK);
    extLcd.setCursor(4, 26);
    extLcd.printf(T("Banda:%s  Modo:%s", "Band:%s  Mode:%s"), clBandNames[clBandFilter], clModeNames[clModeFilter]);

    // Elenco spot: 12 righe da 16 px, da y=50 a y=50+192=242
    const int ROW = 16, ROWS_EXT = 11;
    int selRow = clSel - clTop;
    if (selRow < 0 || selRow >= ROWS_EXT) {       // riallinea per il nostro numero di righe
        if (clSel < clTop) clTop = clSel;
        else if (clSel >= clTop + ROWS_EXT) clTop = clSel - ROWS_EXT + 1;
    }
    for (int r = 0; r < ROWS_EXT; r++) {
        int k = clTop + r;
        if (k >= n) break;
        const Spot& sp = spots[idx[k]];
        bool sel = (k == clSel);
        int y = 50 + r * ROW;
        if (sel) extLcd.fillRect(0, y - 1, 320, ROW, TFT_GREEN);
        char fq[16];
        unsigned long fW = sp.khz10 / 10, fD = sp.khz10 % 10;
        if (fD == 0) snprintf(fq, sizeof(fq), "%lu", fW);
        else snprintf(fq, sizeof(fq), "%lu.%lu", fW, fD);
        if (strlen(fq) > 7) snprintf(fq, sizeof(fq), "%lu", fW);
        char ag[8]; ageText(ag, sizeof(ag), ageFromHhmm(sp.hhmm), sp.hhmm);
        char line[64];
        snprintf(line, sizeof(line), "%7.7s %-9.9s %-4.4s %s", fq, sp.call, sp.mode, ag);
        extLcd.setTextSize(2);
        extLcd.setTextColor(sel ? TFT_BLACK : TFT_WHITE, sel ? TFT_GREEN : TFT_BLACK);
        extLcd.setCursor(4, y);
        extLcd.print(line);
        if (workedToday(sp.call)) extLcd.drawFastHLine(2, y + 7, 316, sel ? TFT_BLACK : TFT_RED);
    }
    if (n == 0) {
        extLcd.setTextSize(2);
        extLcd.setTextColor(TFT_DARKGREY, TFT_BLACK);
        extLcd.setCursor(10, 100);
        extLcd.print(clConnected ? T("In attesa di spot...", "Waiting for spots...") : T("Nessuno spot", "No spots"));
    }

    // Stato in basso
    extLcd.fillRect(0, 228, 320, 12, TFT_BLACK);
    extLcd.setTextSize(1);
    if (clStatus.length() > 0) {
        extLcd.setCursor(4, 230);
        extLcd.setTextColor(clStatusColor, TFT_BLACK);
        extLcd.print(clStatus);
    }
}


void handleClusterInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;

    if (escPressed()) {
        clusterStop();
        currentAppState = LAUNCHER;
        needsRedraw = true;
        return;
    }
    int idx[MAX_SPOTS];
    int n = clBuildView(idx);

    if (navPrev(false)) { if (clSel > 0) clSel--; needsRedraw = true; }
    else if (navNext(false)) { if (clSel < n - 1) clSel++; needsRedraw = true; }
    else if (kb.isKeyPressed('b') || kb.isKeyPressed('B')) { clBandFilter = (clBandFilter + 1) % 12; clSel = 0; clTop = 0; needsRedraw = true; }
    else if (kb.isKeyPressed('m') || kb.isKeyPressed('M')) { clModeFilter = (clModeFilter + 1) % 4; clSel = 0; clTop = 0; needsRedraw = true; }
    else if (kb.isKeyPressed('r') || kb.isKeyPressed('R')) {
        if (!clConnected) { clusterStart(); needsRedraw = true; }
    }
#if FEAT_SAT
    else if (kb.isKeyPressed('t') || kb.isKeyPressed('T')) {
        if (n == 0) return;
        if (!radioTuneAvailable()) { clShow(T("Collega prima la radio (Settaggi Radio)", "Connect the radio first (Radio settings)"), TFT_ORANGE); return; }
        const Spot& sp = spots[idx[clSel]];
        uint32_t hz = (uint32_t)((sp.khz10 + 5) / 10) * 1000UL;
        const char* mstr = sp.mcat == 1 ? "CW" : (sp.mcat == 2 ? "SSB" : "DIGI");
        radioTuneTo(hz, mstr);
        clShow(T("Radio sintonizzata", "Radio tuned"), TFT_GREEN);
        needsRedraw = true;
    }
    else if (kb.isKeyPressed('a') || kb.isKeyPressed('A')) {
        if (n == 0) return;
        if (!radioTuneAvailable()) { clShow(T("Collega prima la radio (Settaggi Radio)", "Connect the radio first (Radio settings)"), TFT_ORANGE); return; }
        if (!logSessionActive) { clShow(T("Avvia prima il Log (Log Setup)", "Start the Log first (Log Setup)"), TFT_ORANGE); return; }
        const Spot& sp = spots[idx[clSel]];
        uint32_t hz = (uint32_t)((sp.khz10 + 5) / 10) * 1000UL;
        const char* mstr = sp.mcat == 1 ? "CW" : (sp.mcat == 2 ? "SSB" : "DIGI");
        radioTuneTo(hz, mstr);
        memset(logCallsign, 0, sizeof(logCallsign));
        strncpy(logCallsign, sp.call, 14);
        snprintf(logFreq, sizeof(logFreq), "%05lu", (unsigned long)((sp.khz10 + 5) / 10));
        strcpy(logMode, mstr);
        setDefaultRst();
        logInputPos = 1;
        clusterStop();
        currentAppState = APP_LOG_ENTRY;
        lastHeaderMillis = 0;
        needsRedraw = true;
    }
#endif
    else if (kb.isKeyPressed(KEY_ENTER)) {
        if (n == 0) return;
        if (!logSessionActive) { clShow(T("Avvia prima il Log (Log Setup)", "Start the Log first (Log Setup)"), TFT_ORANGE); return; }
        const Spot& sp = spots[idx[clSel]];
        memset(logCallsign, 0, sizeof(logCallsign));
        strncpy(logCallsign, sp.call, 14);
        snprintf(logFreq, sizeof(logFreq), "%05lu", (unsigned long)((sp.khz10 + 5) / 10));
        strcpy(logMode, sp.mcat == 1 ? "CW" : (sp.mcat == 2 ? "SSB" : "DIGI"));
        setDefaultRst();
        logInputPos = 1;
        clusterStop();
        currentAppState = APP_LOG_ENTRY;
        lastHeaderMillis = 0;
        needsRedraw = true;
    }
}

// =====================================================================
//  POTA / SOTA - spot via internet (api.pota.app, api2.sota.org.uk)
// =====================================================================
static void pShow(const String& msg, uint16_t color) {
    pStatus = msg;
    pStatusColor = color;
    SCR.fillRect(0, 108, 240, 12, TFT_BLACK);
    SCR.setCursor(3, 109);
    SCR.setTextSize(1);
    SCR.setTextColor(color, TFT_BLACK);
    SCR.print(msg);
}

static void potaStop() {
    if (pBgFetch) { spotFetchEnd(false); pBgFetch = false; }
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
}

// estrae il valore di "key" da un oggetto JSON piatto (stringa o numero); ignora i caratteri non ASCII
static bool jsonGet(const String& o, const char* key, char* out, size_t n) {
    out[0] = 0;
    String k = String("\"") + key + "\":";
    int p = o.indexOf(k);
    if (p < 0) return false;
    p += k.length();
    int L = o.length();
    while (p < L && o[p] == ' ') p++;
    if (p >= L) return false;
    size_t w = 0;
    if (o[p] == '"') {
        p++;
        while (p < L && o[p] != '"') {
            char c = o[p];
            if (c == '\\' && p + 1 < L) {
                p++;
                c = o[p];
                if (c == 'u') { p += 4; c = '?'; }
                else if (c == 'n' || c == 't') c = ' ';
            }
            if ((unsigned char)c >= 32 && (unsigned char)c < 127 && w < n - 1) out[w++] = c;
            p++;
        }
    } else {
        while (p < L && o[p] != ',' && o[p] != '}' && w < n - 1) out[w++] = o[p++];
    }
    out[w] = 0;
    if (strcmp(out, "null") == 0 && o[p - 1] != '"') { out[0] = 0; return false; }   // valore null del JSON = vuoto
    return w > 0;
}

static void pAdd(const PSpot& sp) {
    for (int i = 0; i < (*pDstN); i++) {                 // stesso attivatore e stessa fonte: tiene il piu' recente
        if (pDst[i].src == sp.src && strcmp(pDst[i].call, sp.call) == 0) {
            if (sp.ts > pDst[i].ts) pDst[i] = sp;
            return;
        }
    }
    // ogni fonte ha la sua quota: gli spot POTA (tanti e recenti) non devono spingere fuori quelli SOTA
    int cap = sp.src == 0 ? 60 : 40, have = 0, old = -1;
    for (int i = 0; i < (*pDstN); i++) {
        if (pDst[i].src != sp.src) continue;
        have++;
        if (old < 0 || pDst[i].ts < pDst[old].ts) old = i;
    }
    if (have < cap && (*pDstN) < MAX_PSPOTS) { pDst[(*pDstN)++] = sp; return; }
    if (old >= 0 && sp.ts > pDst[old].ts) pDst[old] = sp;
}

static void pHandleObject(const String& o, int src) {
    char a[40], f[24], m[16], ref[24], nm[40], t[40], b[16];
    PSpot sp;
    memset(&sp, 0, sizeof(sp));
    sp.src = src;
    if (src == 0) {
        if (!jsonGet(o, "activator", a, sizeof(a))) return;
        jsonGet(o, "frequency", f, sizeof(f));
        jsonGet(o, "mode", m, sizeof(m));
        jsonGet(o, "reference", ref, sizeof(ref));
        jsonGet(o, "parkName", nm, sizeof(nm));
        if (nm[0] == 0) jsonGet(o, "name", nm, sizeof(nm));
        if (nm[0] == 0) jsonGet(o, "locationDesc", nm, sizeof(nm));
        jsonGet(o, "spotTime", t, sizeof(t));
    } else {
        if (!jsonGet(o, "activatorCallsign", a, sizeof(a))) return;
        jsonGet(o, "frequency", f, sizeof(f));
        jsonGet(o, "mode", m, sizeof(m));
        jsonGet(o, "associationCode", ref, sizeof(ref));
        jsonGet(o, "summitCode", b, sizeof(b));
        strncat(ref, "/", sizeof(ref) - strlen(ref) - 1);
        strncat(ref, b, sizeof(ref) - strlen(ref) - 1);
        jsonGet(o, "summitDetails", nm, sizeof(nm));
        jsonGet(o, "timeStamp", t, sizeof(t));
    }
    float khz = atof(f);
    if (src == 1) khz *= 1000.0f;                          // SOTA: MHz
    else if (khz > 0 && khz < 500) khz *= 1000.0f;
    if (khz < 1000.0f || khz > 500000.0f) return;
    for (char* c = a; *c; c++) *c = toupper(*c);
    // l'attivatore puo' avere un prefisso "ZZ/" o suffisso /P: si tiene cosi' com'e'
    strncpy(sp.call, a, sizeof(sp.call) - 1);
    strncpy(sp.ref, ref, sizeof(sp.ref) - 1);
    strncpy(sp.name, nm, sizeof(sp.name) - 1);
    for (char* c = m; *c; c++) *c = toupper(*c);
    if (strcmp(m, "DATA") == 0 || strcmp(m, "DIGITAL") == 0) strcpy(m, "DIGI");
    if (strcmp(m, "USB") == 0 || strcmp(m, "LSB") == 0) strcpy(m, "SSB");
    if (m[0] == 0) strcpy(m, "?");
    strncpy(sp.mode, m, sizeof(sp.mode) - 1);
    sp.mcat = strcmp(sp.mode, "CW") == 0 ? 1 : ((strcmp(sp.mode, "SSB") == 0 || strcmp(sp.mode, "AM") == 0 || strcmp(sp.mode, "FM") == 0) ? 2 : 3);
    sp.khz10 = (uint32_t)(khz * 10.0f + 0.5f);
    sp.band = bandIndexOf(khz / 1000.0f);
    // "2026-10-15T12:34:56"
    if (strlen(t) >= 16 && t[10] == 'T') {
        int Y = atoi(t), Mo = atoi(t + 5), D = atoi(t + 8), h = atoi(t + 11), mi = atoi(t + 14);
        sp.hhmm = h * 100 + mi;
        sp.ts = (uint32_t)(daysFromCivil(Y, Mo, D) * 1440L + h * 60 + mi);
    }
    pAdd(sp);
}

// scarica e analizza l'elenco un oggetto alla volta (niente grossi buffer). Ritorna il numero di spot letti,
// -1 errore di connessione, -2 annullato, altrimenti il codice HTTP negativo
static int pFetch(const char* url, int src, bool bg) {
    WiFiClientSecure cli;
    cli.setInsecure();                                      // solo dati pubblici: niente verifica del certificato
    HTTPClient http;
    http.setConnectTimeout(8000);
    http.setTimeout(8000);
    http.useHTTP10(true);
    http.setReuse(false);
    if (!http.begin(cli, url)) return -1;
    int code = http.GET();
    if (code != 200) { http.end(); return code > 0 ? -code : -1; }
    WiFiClient* st = http.getStreamPtr();
    String obj;
    obj.reserve(1024);
    bool in = false, instr = false, esc = false;
    int count = 0, result = 0;
    uint8_t buf[256];
    unsigned long last = millis();
    while (http.connected() || st->available()) {
        if (bg) {
            if (spotTaskAbort) { result = -2; break; }       // task in background: niente tastiera
        } else {
            M5Cardputer.update(); uiPresentTick();
            auto& kb = M5Cardputer.Keyboard;
            if (kb.isChange() && kb.isPressed() && escPressed()) { result = -2; break; }
        }
        int av = st->available();
        if (av <= 0) {
            if (millis() - last > 8000) break;
            delay(5);
            continue;
        }
        int n = st->readBytes(buf, av > (int)sizeof(buf) ? sizeof(buf) : av);
        last = millis();
        for (int i = 0; i < n; i++) {
            char c = (char)buf[i];
            if (!in) {
                if (c == '{') { in = true; obj = "{"; instr = false; esc = false; }
                continue;
            }
            obj += c;
            if (esc) { esc = false; continue; }
            if (instr) { if (c == '\\') esc = true; else if (c == '"') instr = false; }
            else if (c == '"') instr = true;
            else if (c == '}') { in = false; pHandleObject(obj, src); count++; }
            if (obj.length() > 1800) in = false;            // oggetto anomalo: si scarta
        }
    }
    http.end();
    return result < 0 ? result : count;
}

static void pSortSpots(PSpot* a, int n) {                    // dal piu' recente
    for (int i = 1; i < n; i++) {
        PSpot x = a[i];
        int j = i - 1;
        while (j >= 0 && a[j].ts < x.ts) { a[j + 1] = a[j]; j--; }
        a[j + 1] = x;
    }
}

static const char* const POTA_URL = "https://api.pota.app/spot/activator";
static const char* const SOTA_URL = "https://api2.sota.org.uk/api/spots/60/all";

// ---- scarico in background: un task sull'altro core riempie un buffer; il merge avviene nel loop principale ----
// Istantanea del DX Cluster: login, "sh/dx 30", si leggono gli spot e ci si scollega. Ritorna il numero di spot o -1.
static int clSnapshot(Spot* out, int maxN) {
    if (strlen(opCallsign) == 0) return -1;
    WiFiClient c;
    if (!c.connect(clHost, clPort, 8000)) return -1;
    unsigned long t0 = millis(), tc = 0, ts = 0, lastRx = millis();
    bool sentCall = false, sentSh = false, retried = false;
    String line;
    int n = 0;
    while (millis() - t0 < 26000 && (c.connected() || c.available())) {
        if (spotTaskAbort) { n = -1; break; }
        unsigned long now = millis();
        if (!sentCall && now - t0 > 1500) { c.print(String(opCallsign) + "\r\n"); sentCall = true; tc = now; }
        else if (sentCall && !sentSh && now - tc > CL_LOGIN_MIN_MS && (now - lastRx > CL_QUIET_MS || now - tc > CL_LOGIN_MAX_MS)) { c.print("sh/dx 30\r\n"); sentSh = true; ts = now; }
        else if (sentSh && !retried && n == 0 && now - ts > 7000) { c.print("sh/dx 30\r\n"); retried = true; ts = now; }    // comando ignorato: una seconda volta
        if (sentSh && now - ts > 5000) break;
        if (!c.available()) { delay(5); continue; }
        int ch = c.read();
        if (ch < 0) continue;
        lastRx = now;
        if (ch == 255) {                                   // negoziazione telnet: rifiuta tutto
            unsigned long t = millis();
            while (!c.available() && millis() - t < 50) delay(1);
            int cmd = c.read();
            if (cmd == 251 || cmd == 252 || cmd == 253 || cmd == 254) {
                while (!c.available() && millis() - t < 100) delay(1);
                int opt = c.read();
                if (cmd == 253 || cmd == 251) {
                    uint8_t r[3] = {255, (uint8_t)(cmd == 253 ? 252 : 254), (uint8_t)opt};
                    c.write(r, 3);
                }
            }
            continue;
        }
        if (ch == '\n') {
            Spot sp;
            if (sentSh && n < maxN && parseSpotLine(line.c_str(), sp)) out[n++] = sp;
            line = "";
        } else if (ch >= 32 && ch < 127) {
            if (line.length() < 150) line += (char)ch;
        }
    }
    if (c.connected()) { c.print("bye\r\n"); }
    c.stop();
    return n;
}

static void spotTask(void*) {
    spotTmpN = 0;
    pDst = spotTmp; pDstN = &spotTmpN;
    spotTaskA = pFetch(POTA_URL, 0, true);
    spotTaskB = -1;
    if (spotTaskA != -2) spotTaskB = pFetch(SOTA_URL, 1, true);
    clSnapN = -1;
    if (clSnapTmp && !spotTaskAbort) clSnapN = clSnapshot(clSnapTmp, MAX_SPOTS);
    spotTaskDone = true;
    vTaskDelete(NULL);
}

bool spotFetchStart() {
    if (spotTmp) return false;
    spotTmp = (PSpot*)malloc(sizeof(PSpot) * MAX_PSPOTS);
    if (!spotTmp) return false;
    clSnapTmp = (Spot*)malloc(sizeof(Spot) * MAX_SPOTS);       // se manca memoria si salta solo il cluster
    clSnapN = -1;
    spotTaskDone = false; spotTaskAbort = false; spotTaskA = spotTaskB = -1;
    if (xTaskCreatePinnedToCore(spotTask, "spots", 16384, nullptr, 1, nullptr, 0) != pdPASS) {
        free(spotTmp); spotTmp = nullptr;
        free(clSnapTmp); clSnapTmp = nullptr;
        return false;
    }
    return true;
}

bool spotFetchDone() { return spotTaskDone; }

// keep = true: copia nell'archivio principale; false: scarta (e chiede al task di fermarsi)
void spotFetchEnd(bool keep) {
    if (!spotTmp) return;
    if (!keep) spotTaskAbort = true;
    unsigned long t0 = millis();
    while (!spotTaskDone && millis() - t0 < 20000) delay(10);
    if (!spotTaskDone) return;                              // non dovrebbe succedere: meglio una perdita che un crash
    pDst = pspots; pDstN = &pspotCount;
    if (keep && (spotTaskA >= 0 || spotTaskB >= 0)) {
        pSortSpots(spotTmp, spotTmpN);
        memcpy(pspots, spotTmp, sizeof(PSpot) * spotTmpN);
        pspotCount = spotTmpN;
        spotOkMillis = millis() | 1;
        needsRedraw = true;
    }
    if (keep && clSnapTmp && clSnapN > 0 && !clConnected) {   // istantanea del cluster (non se c'e' una sessione cluster aperta)
        memcpy(spots, clSnapTmp, sizeof(Spot) * clSnapN);
        spotCount = clSnapN;
        clDirty = true;
        spotOkMillis = millis() | 1;
    }
    free(spotTmp);
    spotTmp = nullptr;
    free(clSnapTmp);
    clSnapTmp = nullptr;
}

// ---- riconoscimento nel Log: il nominativo e' tra gli spot POTA/SOTA recenti? ----
static long spotNowMin() {
    if (!clockSynced) return -1;
    int Y, M, D, h, mi, s;
    clockNow(Y, M, D, h, mi, s);
    return daysFromCivil(Y, M, D) * 1440L + h * 60 + mi;
}

// tra le parti separate da '/' sceglie la piu' lunga che contiene una cifra (IU1OLR/P, DL/IU1OLR -> IU1OLR)
static void callBase(const char* c, char* out, size_t n) {
    char tmp[20];
    strncpy(tmp, c, sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = 0;
    const char* best = tmp;
    size_t bl = 0;
    for (char* p = strtok(tmp, "/"); p; p = strtok(NULL, "/")) {
        bool dg = false;
        for (const char* q = p; *q; q++) if (isdigit((unsigned char)*q)) dg = true;
        size_t l = strlen(p);
        if (dg && l > bl) { best = p; bl = l; }
    }
    strncpy(out, best, n - 1);
    out[n - 1] = 0;
}

static const PSpot* spotForCall(const char* call, int* age) {
    if (age) *age = -1;
    if (!call || !call[0] || pspotCount == 0) return nullptr;
    char b[20], sb[20];
    callBase(call, b, sizeof(b));
    long now = spotNowMin();
    const PSpot* best = nullptr;
    for (int i = 0; i < pspotCount; i++) {
        callBase(pspots[i].call, sb, sizeof(sb));
        if (strcmp(sb, b) != 0) continue;
        if (now >= 0 && pspots[i].ts > 0) {
            long a = now - (long)pspots[i].ts;
            if (a > 90 || a < -10) continue;                // solo spot degli ultimi 90 minuti
        }
        if (!best || pspots[i].ts > best->ts) best = &pspots[i];
    }
    if (best && age && now >= 0 && best->ts > 0) { long a = now - (long)best->ts; *age = a < 0 ? 0 : (int)a; }
    return best;
}

void potaRefresh() {
    if (pBgFetch) { spotFetchEnd(false); pBgFetch = false; }
    bgSyncCancel();                                         // se sta scaricando in background, attende la fine
    pDst = pspots; pDstN = &pspotCount;
    if (WiFi.status() != WL_CONNECTED) {
        int wr = wifiConnectBest(pShow);
        if (wr < 0) {
            potaStop();
            if (wr == -1) pShow(T("Nessuna rete: vedi Settaggi", "No network: see Settings"), TFT_RED);
            else if (wr == -2) pShow(T("Annullato (R: riprova)", "Cancelled (R: retry)"), TFT_ORANGE);
            else if (wr == -3) pShow(T("Nessuna rete nota (R: riprova)", "No known network (R: retry)"), TFT_RED);
            else pShow(T("WiFi non connesso (R: riprova)", "WiFi not connected (R: retry)"), TFT_RED);
            return;
        }
        if (autoSyncTime) ntpStart();
    }
    // gli spot vecchi restano visibili: si scarica in un buffer e si sostituisce solo a scarico riuscito
    PSpot* tmp = (PSpot*)malloc(sizeof(PSpot) * MAX_PSPOTS);
    int tmpN = 0;
    if (tmp) { pDst = tmp; pDstN = &tmpN; }
    else { pspotCount = 0; pSel = 0; pTop = 0; }
    pShow(T("Scarico spot POTA...", "Downloading POTA spots..."), TFT_YELLOW);
    int a = pFetch(POTA_URL, 0, false);
    int b = -1;
    if (a != -2) {
        pShow(T("Scarico spot SOTA...", "Downloading SOTA spots..."), TFT_YELLOW);
        b = pFetch(SOTA_URL, 1, false);
    }
    pDst = pspots; pDstN = &pspotCount;
    if (tmp) {
        if (a >= 0 || b >= 0) {
            pSortSpots(tmp, tmpN);
            memcpy(pspots, tmp, sizeof(PSpot) * tmpN);
            pspotCount = tmpN; pSel = 0; pTop = 0;
        }
        free(tmp);
    } else {
        pSortSpots(pspots, pspotCount);
    }
    if (a >= 0 || b >= 0) { spotLastFetch = millis() | 1; spotOkMillis = millis() | 1; }
    char msg[48];
    if (a == -2 || b == -2) pShow(T("Annullato (R: riprova)", "Cancelled (R: retry)"), TFT_ORANGE);
    else if (a < 0 && b < 0) { snprintf(msg, sizeof(msg), T("Errore rete %d/%d heap:%u", "Network error %d/%d heap:%u"), a, b, (unsigned)ESP.getFreeHeap()); pShow(msg, TFT_RED); }
    else if (a < 0) { snprintf(msg, sizeof(msg), T("POTA non disponibile, SOTA %d", "POTA unavailable, SOTA %d"), b); pShow(msg, TFT_ORANGE); }
    else if (b < 0) { snprintf(msg, sizeof(msg), T("POTA %d, SOTA non disponibile", "POTA %d, SOTA unavailable"), a); pShow(msg, TFT_ORANGE); }
    else { snprintf(msg, sizeof(msg), T("POTA %d   SOTA %d   (R aggiorna)", "POTA %d   SOTA %d   (R refresh)"), a, b); pShow(msg, TFT_GREEN); }
}

// con la schermata POTA aperta e il WiFi collegato, riscarica da sola ogni "autoSpotMin" minuti (in background)
void potaAutoTick() {
    static unsigned long lastChk = 0;
    unsigned long now = millis();
    if (now - lastChk < 1000) return;
    lastChk = now;
    if (pBgFetch) {
        if (spotFetchDone()) {
            spotFetchEnd(true);
            pBgFetch = false;
            spotLastFetch = millis() | 1;
            char msg[48];
            snprintf(msg, sizeof(msg), T("Aggiornato: POTA/SOTA %d, DX %d", "Updated: POTA/SOTA %d, DX %d"), pspotCount, spotCount);
            pStatus = msg;
            pStatusColor = TFT_GREEN;
            needsRedraw = true;
        }
        return;
    }
    if (autoSpotMin <= 0 || spotLastFetch == 0 || WiFi.status() != WL_CONNECTED) return;
    if (now - spotLastFetch < (unsigned long)autoSpotMin * 60000UL) return;
    if (spotFetchStart()) { pBgFetch = true; pShow(T("Aggiornamento in background...", "Updating in background..."), TFT_YELLOW); }
}

static int pBuildView(int* idx) {
    int n = 0;
    for (int i = 0; i < pspotCount; i++) {
        if (pSrc && pspots[i].src != pSrc - 1) continue;
        if (pBand && pspots[i].band != pBand) continue;
        if (pMode && pspots[i].mcat != pMode) continue;
        idx[n++] = i;
    }
    return n;
}

void drawPota() {
    if (extEnabled) { extBeginNative(); drawPotaExt(); }
    int idx[MAX_PSPOTS];
    int n = pBuildView(idx);
    const int rh = clRowH();                         // stessa dimensione del testo del Cluster (Settaggi)
    const int rows = (87 - 24) / rh;                 // 5, 6 o 7 righe: sotto restano i dettagli dello spot
    if (pSel >= n) pSel = n > 0 ? n - 1 : 0;
    if (pSel < pTop) pTop = pSel;
    if (pSel > pTop + rows - 1) pTop = pSel - rows + 1;

    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setCursor(3, 3);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.print("POTA / SOTA");
    SCR.setTextColor(TFT_WHITE, TFT_BLACK);
    SCR.printf("  %d/%d", n, pspotCount);

    static const char* const srcNames[3] = {T("TUTTE", "ALL"), "POTA", "SOTA"};
    SCR.setCursor(3, 13);
    SCR.setTextColor(TFT_CYAN, TFT_BLACK);
    SCR.printf(T("Fonte:%s Banda:%s Modo:%s", "Src:%s Band:%s Mode:%s"), srcNames[pSrc], clBandNames[pBand], clModeNames[pMode]);

    for (int r = 0; r < rows; r++) {
        int k = pTop + r;
        if (k >= n) break;
        const PSpot& sp = pspots[idx[k]];
        bool sel = (k == pSel);
        int y = 24 + r * rh;
        if (sel) SCR.fillRect(0, y - 1, 240, rh, TFT_GREEN);
        char fq[16];
        unsigned long fw = sp.khz10 / 10, fd = sp.khz10 % 10;
        if (fd == 0) snprintf(fq, sizeof(fq), "%lu", fw); else snprintf(fq, sizeof(fq), "%lu.%lu", fw, fd);
        if (strlen(fq) > 7) snprintf(fq, sizeof(fq), "%lu", fw);
        char line[56];
        char ag[8];
        long nowM = spotNowMin();
        int amin = (sp.ts > 0 && nowM >= 0) ? (int)(nowM - (long)sp.ts) : ageFromHhmm(sp.hhmm);
        if (sp.ts > 0 && nowM >= 0 && amin < 0) amin = 0;
        ageText(ag, sizeof(ag), amin, sp.hhmm);
        bool a3 = strlen(ag) <= 3;
        if (clSize == 2) snprintf(line, sizeof(line), "%7.7s %-10.10s %-9.9s %-4.4s %s", fq, sp.call, sp.ref, sp.mode, ag);
        else { int cwd = clSize == 0 ? (a3 ? 9 : 8) : 11; snprintf(line, sizeof(line), "%7.7s %-*.*s %-4.4s %s", fq, cwd, cwd, sp.call, sp.mode, ag); }   // il riferimento e' nei dettagli
        SCR.setTextSize(clScale());
        SCR.setCursor(3, y);
        SCR.setTextColor(sel ? TFT_BLACK : (sp.src == 0 ? TFT_WHITE : TFT_ORANGE), sel ? TFT_GREEN : TFT_BLACK);
        SCR.print(line);
        if (workedToday(sp.call)) SCR.drawFastHLine(2, y + (int)(4 * clScale()), 236, sel ? TFT_BLACK : TFT_RED);   // gia' lavorato oggi
        SCR.setTextSize(1);
    }
    if (n == 0) {
        SCR.setCursor(3, 50);
        SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
        SCR.print(pspotCount > 0 ? T("Nessuno spot con questi filtri", "No spots with these filters") : T("Nessuno spot (R per scaricare)", "No spots (R to download)"));
    } else {
        const PSpot& sp = pspots[idx[pSel]];
        char l1[48];
        snprintf(l1, sizeof(l1), "%s %s %s", sp.src == 0 ? "POTA" : "SOTA", sp.ref, clBandNames[sp.band]);
        SCR.setTextColor(TFT_CYAN, TFT_BLACK);
        SCR.setCursor(3, 89);
        SCR.print(l1);
        SCR.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
        SCR.setCursor(3, 98);
        SCR.printf("%.39s", sp.name);
    }
    if (pStatus.length() > 0) {
        SCR.setCursor(3, 109);
        SCR.setTextColor(pStatusColor, TFT_BLACK);
        SCR.print(pStatus);
    }
    drawHint(T(K_UP K_DN " B banda M modo S fonte R agg. INVIO", K_UP K_DN " B band M mode S src R refr. ENTER"));
}

void handlePotaInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;

    if (escPressed()) {
        potaStop();
        currentAppState = LAUNCHER;
        needsRedraw = true;
        return;
    }
    int idx[MAX_PSPOTS];
    int n = pBuildView(idx);
    if (navPrev(false)) { if (pSel > 0) pSel--; needsRedraw = true; }
    else if (navNext(false)) { if (pSel < n - 1) pSel++; needsRedraw = true; }
    else if (kb.isKeyPressed('b') || kb.isKeyPressed('B')) { pBand = (pBand + 1) % 12; pSel = 0; pTop = 0; needsRedraw = true; }
    else if (kb.isKeyPressed('m') || kb.isKeyPressed('M')) { pMode = (pMode + 1) % 4; pSel = 0; pTop = 0; needsRedraw = true; }
    else if (kb.isKeyPressed('s') || kb.isKeyPressed('S')) { pSrc = (pSrc + 1) % 3; pSel = 0; pTop = 0; needsRedraw = true; }
    else if (kb.isKeyPressed('r') || kb.isKeyPressed('R')) { potaRefresh(); needsRedraw = true; }
#if FEAT_SAT
    else if (kb.isKeyPressed('t') || kb.isKeyPressed('T')) {
        if (n == 0) return;
        if (!radioTuneAvailable()) { pShow(T("Collega prima la radio (Settaggi Radio)", "Connect the radio first (Radio settings)"), TFT_ORANGE); return; }
        const PSpot& sp = pspots[idx[pSel]];
        uint32_t hz = (uint32_t)((sp.khz10 + 5) / 10) * 1000UL;
        const char* mstr = sp.mcat == 1 ? "CW" : (sp.mcat == 2 ? "SSB" : "DIGI");
        radioTuneTo(hz, mstr);
        pShow(T("Radio sintonizzata", "Radio tuned"), TFT_GREEN);
        needsRedraw = true;
    }
    else if (kb.isKeyPressed('a') || kb.isKeyPressed('A')) {
        if (n == 0) return;
        if (!radioTuneAvailable()) { pShow(T("Collega prima la radio (Settaggi Radio)", "Connect the radio first (Radio settings)"), TFT_ORANGE); return; }
        if (!logSessionActive) { pShow(T("Avvia prima il Log (Log Setup)", "Start the Log first (Log Setup)"), TFT_ORANGE); return; }
        const PSpot& sp = pspots[idx[pSel]];
        uint32_t hz = (uint32_t)((sp.khz10 + 5) / 10) * 1000UL;
        const char* mstr = sp.mcat == 1 ? "CW" : (sp.mcat == 2 ? "SSB" : "DIGI");
        radioTuneTo(hz, mstr);
        memset(logCallsign, 0, sizeof(logCallsign));
        strncpy(logCallsign, sp.call, 14);
        snprintf(logFreq, sizeof(logFreq), "%05lu", (unsigned long)((sp.khz10 + 5) / 10));
        strcpy(logMode, mstr);
        setDefaultRst();
        logInputPos = 1;
        potaStop();
        currentAppState = APP_LOG_ENTRY;
        lastHeaderMillis = 0;
        needsRedraw = true;
    }
#endif
    else if (kb.isKeyPressed(KEY_ENTER)) {
        if (n == 0) return;
        if (!logSessionActive) { pShow(T("Avvia prima il Log (Log Setup)", "Start the Log first (Log Setup)"), TFT_ORANGE); return; }
        const PSpot& sp = pspots[idx[pSel]];
        memset(logCallsign, 0, sizeof(logCallsign));
        strncpy(logCallsign, sp.call, 14);
        snprintf(logFreq, sizeof(logFreq), "%05lu", (unsigned long)((sp.khz10 + 5) / 10));
        strcpy(logMode, sp.mcat == 1 ? "CW" : (sp.mcat == 2 ? "SSB" : "DIGI"));
        setDefaultRst();
        logInputPos = 1;
        potaStop();
        currentAppState = APP_LOG_ENTRY;
        lastHeaderMillis = 0;
        needsRedraw = true;
    }
}

#endif          // ---- fine DX Cluster e POTA/SOTA ----
#endif          // ---- fine parte di rete ----

#if !FEAT_NET
const char* splashStatus(uint16_t* col, bool* busy) {
    *busy = false;
    if (!sdOk) { *col = TFT_RED; return T("SD non trovata (FAT32) - R: riprova", "SD not found (FAT32) - R: retry"); }
    *col = TFT_LIGHTGREY;
    return T("Pronto", "Ready");
}
#endif

#if FEAT_SAT   // ---- da qui: satelliti, passaggi, tracking e radio IC-705 ----
static void buildFavList() {
    favList[0] = 0;
    for (int i = 0; i < nSats; i++) {
        if (!sats[i].fav) continue;
        char b[12];
        snprintf(b, sizeof(b), "%s%lu", favList[0] ? "," : "", (unsigned long)sats[i].norad);
        strncat(favList, b, sizeof(favList) - strlen(favList) - 1);
    }
    favDefault = false;
}

// Aggiorna nel /config.txt condiviso solo le chiavi comuni, copiando tutte le altre righe cosi' come sono

// =====================================================================
//  ELENCO SATELLITI  (/705SAT/sats.txt, modificabile a mano)
//  NOME;NORAD;TIPO;UP_DA;UP_A;DN_DA;DN_A;TONO;NOTE
//  TIPO: FM, LIN (lineare invertente), LINN (lineare non invertente). Frequenze in MHz.
// =====================================================================
static const char* const defaultSats[] = {
    "# 705-Sat - elenco satelliti (una riga per transponder). Modificabile a mano.",
    "# NOME;NORAD;TIPO;UP_DA;UP_A;DN_DA;DN_A;TONO;NOTE",
    "# TIPO: FM, LIN (lineare invertente), LINN (lineare non invertente). Frequenze in MHz, tono in Hz (0 = nessuno).",
    "# Dopo aver aggiunto un satellite: Settaggi > Aggiorna dati satelliti, per scaricarne il TLE.",
    "SO-50;27607;FM;145.850;145.850;436.795;436.795;67.0;Attivare con 74.4 Hz per 2 s",
    "AO-91;43017;FM;435.250;435.250;145.960;145.960;67.0;Solo al sole (batteria debole)",
    "AO-123;61781;FM;145.850;145.850;435.400;435.400;67.0;ASRTU-1",
    "ISS;25544;FM;145.990;145.990;437.800;437.800;67.0;Ripetitore FM, quando attivo",
    "PO-101;43678;FM;437.500;437.500;145.900;145.900;141.3;Su programma, in degrado",
    "CAS-3H;40908;FM;144.350;144.350;437.200;437.200;0;LilacSat-2, senza orari fissi",
    "RS95S;67291;FM;145.920;145.920;436.950;436.950;67.0;QMR-KWT-2, in test",
    "RS-44;44909;LIN;145.935;145.995;435.610;435.670;0;Beacon CW 435.605",
    "FO-29;24278;LIN;145.900;146.000;435.800;435.900;0;Acceso su programma",
    "AO-7 B;7530;LIN;432.125;432.175;145.925;145.975;0;Solo al sole",
    "AO-7 A;7530;LINN;145.850;145.950;29.400;29.500;0;Solo al sole, downlink 10 m",
    "AO-73;39444;LIN;435.130;435.150;145.950;145.970;0;Transponder in eclisse",
    "JO-97;43803;LIN;435.100;435.120;145.855;145.875;0;Telemetria guasta",
    "TO-108;44881;LIN;435.270;435.290;145.915;145.935;0;Intermittente"
};
static const uint32_t defaultFavs[] = {27607, 43017, 61781, 25544, 44909, 24278, 7530, 39444};

// =====================================================================
//  SATELLITE DEMO: passaggio simulato (geometria orbitale esatta su Terra sferica, senza TLE).
//  Parte DEMO_LEAD secondi dopo che lo si seleziona (entrando nel tracking) e dura DEMO_DUR secondi;
//  poi continua a girare (un'orbita ogni ~63 minuti), quindi lo si puo' riselezionare per ripartire.
//  Servire a provare se la radio segue frequenza, split e Doppler.
// =====================================================================
#define DEMO_NORAD 99999
static const double DEMO_LEAD = 12.0;            // secondi dalla selezione alla levata
static const double DEMO_DUR  = 480.0;           // durata del passaggio (levata -> tramonto)
static const double DEMO_H    = 550.0;           // quota (km)
static const double DEMO_RE   = 6371.0;          // raggio terrestre (km)
static const double DEMO_GAMMA = 0.06;           // distanza angolare della traccia dall'osservatore (rad): culmina a ~50 gradi
static double demoTca = 0;                       // istante di massimo avvicinamento (0 = DEMO mai selezionato)

static bool demoLook(double t, sgp4lite::Look& L) {
    if (demoTca == 0) return false;
    const double Rs = DEMO_RE + DEMO_H;
    const double cg = cos(DEMO_GAMMA), sg = sin(DEMO_GAMMA);
    const double psiH = acos(DEMO_RE / (Rs * cg));        // angolo (dal punto di massimo) a cui il sat tocca l'orizzonte
    const double w = 2.0 * psiH / DEMO_DUR;                // velocita' angolare: levata -> tramonto in DEMO_DUR secondi
    const double psi = w * (t - demoTca);
    const double cp = cos(psi), sp = sin(psi);
    // satellite visto dall'osservatore: x = est, y = nord, z = alto
    const double sx = Rs * sp, sy = Rs * sg * cp, sz = Rs * cg * cp - DEMO_RE;
    const double rho = sqrt(sx * sx + sy * sy + sz * sz);
    L.range = rho;
    L.el = asin(sz / rho) / sgp4lite::DEG;
    double az = atan2(sx, sy) / sgp4lite::DEG;
    if (az < 0) az += 360.0;
    L.az = az;
    const double vx = Rs * w * cp, vy = -Rs * w * sg * sp, vz = -Rs * w * cg * sp;
    L.rangeRate = (sx * vx + sy * vy + sz * vz) / rho;      // km/s, positivo = si allontana
    L.alt = DEMO_H;
    L.centralAngle = acos(cg * cp);
    L.lat = qthLat + asin(sg * cp) / sgp4lite::DEG;
    double cl = cos(qthLat * sgp4lite::DEG);
    L.lon = qthLon + (psi / sgp4lite::DEG) / (cl < 0.2 ? 0.2 : cl);
    return true;
}

// Il DEMO non ha un'orbita vera quindi predStep() lo salta: per poterlo scegliere SEMPRE
// (sia da ELENCO, dove c'e' gia' di suo, sia da PASSAGGI, utile per fare dei test es. col
// rotore senza aspettare un satellite vero) gli teniamo un'unica voce sintetica dedicata in
// passes[], che si rinfresca ad ogni apertura della schermata PASSAGGI così non scade mai
// (altrimenti con los = adesso+8min, se non la si rinfresca, dopo 8 minuti scompare).
// demoTca e' usato solo qui, in prestito, e ripristinato subito dopo: non sposta il
// passaggio DEMO eventualmente in corso sul tracking vero e proprio.
static void refreshDemoPassEntry() {
    if (!clockSet || !qthOk) return;
    int di = -1;
    for (int i = 0; i < nSats; i++) if (sats[i].norad == DEMO_NORAD) { di = i; break; }
    if (di < 0) return;
    // si cerca per contenuto (sat == DEMO), non per indice: l'array passes[] viene
    // riordinato ad ogni chiamata (qsort per AOS), quindi un indice salvato da una
    // volta all'altra non e' piu' affidabile e creerebbe una voce duplicata ad ogni giro.
    int slot = -1;
    for (int i = 0; i < nPasses; i++) if (passes[i].sat == (uint8_t)di) { slot = i; break; }
    uint32_t now = nowEpoch();
    if (slot >= 0 && passes[slot].los >= now) return;   // ancora valida (in corso o nel futuro): non la si ricrea ad ogni redraw, altrimenti il conto alla rovescia resterebbe sempre fermo a 15s
    if (slot < 0) {
        if (nPasses >= MAX_PASSES) return;
        slot = nPasses++;
    }
    double saveTca = demoTca;
    double aos = nowT() + 15.0;
    demoTca = aos + DEMO_DUR / 2.0;
    sgp4lite::Look La, Lm, Ll;
    demoLook(aos, La);
    demoLook(aos + DEMO_DUR / 2.0, Lm);
    demoLook(aos + DEMO_DUR, Ll);
    demoTca = saveTca;
    Pass& p = passes[slot];
    memset(&p, 0, sizeof(p));
    p.sat = (uint8_t)di;
    p.aos = (uint32_t)lround(aos);
    p.tca = (uint32_t)lround(aos + DEMO_DUR / 2.0);
    p.los = (uint32_t)lround(aos + DEMO_DUR);
    p.maxEl = (float)Lm.el;
    p.aosAz = (float)La.az;
    p.losAz = (float)Ll.az;
}

static uint32_t mhzToHz(const String& s) {
    double v = atof(s.c_str());
    return (uint32_t)(v * 1000000.0 + 0.5);
}

static void addXpdrLine(const String& lineIn) {
    String line = lineIn;
    line.trim();
    if (line.length() == 0 || line[0] == '#' || nXp >= MAX_XP) return;
    String f[9];
    int n = 0, start = 0;
    for (int i = 0; i <= (int)line.length() && n < 9; i++) {
        if (i == (int)line.length() || line[i] == ';') {
            f[n] = line.substring(start, i);
            f[n].trim();
            n++;
            start = i + 1;
        }
    }
    if (n < 8) return;
    Xpdr& x = xps[nXp];
    memset(&x, 0, sizeof(x));
    copyStr(x.label, sizeof(x.label), f[0]);
    x.norad = (uint32_t)strtoul(f[1].c_str(), nullptr, 10);
    String t = f[2];
    t.toUpperCase();
    x.type = (t == "FM") ? XP_FM : (t == "LINN" ? XP_LINN : XP_LIN);
    x.upLo = mhzToHz(f[3]); x.upHi = mhzToHz(f[4]);
    x.dnLo = mhzToHz(f[5]); x.dnHi = mhzToHz(f[6]);
    if (x.upHi < x.upLo) { uint32_t s = x.upHi; x.upHi = x.upLo; x.upLo = s; }
    if (x.dnHi < x.dnLo) { uint32_t s = x.dnHi; x.dnHi = x.dnLo; x.dnLo = s; }
    x.tone10 = (uint16_t)(atof(f[7].c_str()) * 10.0 + 0.5);
    if (n > 8) copyStr(x.note, sizeof(x.note), f[8]);
    if (x.norad == 0 || x.dnLo == 0) return;

    int si = -1;
    for (int i = 0; i < nSats; i++) if (sats[i].norad == x.norad) { si = i; break; }
    if (si < 0) {
        if (nSats >= MAX_SATS) return;
        si = nSats++;
        Sat& s = sats[si];
        memset(&s, 0, sizeof(s));
        s.norad = x.norad;
        // nome del satellite = etichetta fino al primo spazio ("AO-7 B" -> "AO-7")
        int k = 0;
        while (x.label[k] && x.label[k] != ' ' && k < (int)sizeof(s.name) - 1) { s.name[k] = x.label[k]; k++; }
        s.name[k] = 0;
    }
    x.sat = si;
    nXp++;
}

static bool favContains(uint32_t norad) {
    if (favDefault) {
        for (unsigned i = 0; i < sizeof(defaultFavs) / sizeof(defaultFavs[0]); i++) if (defaultFavs[i] == norad) return true;
        return false;
    }
    char b[12];
    snprintf(b, sizeof(b), "%lu", (unsigned long)norad);
    const char* p = favList;
    size_t bl = strlen(b);
    while (*p) {
        if (strncmp(p, b, bl) == 0 && (p[bl] == ',' || p[bl] == 0)) return true;
        p = strchr(p, ',');
        if (!p) break;
        p++;
    }
    return false;
}

void loadSats() {
    nXp = 0; nSats = 0;
    const int nDef = sizeof(defaultSats) / sizeof(defaultSats[0]);
    if (sdOk && !SD.exists(DIR_705)) SD.mkdir(DIR_705);   // mancava: senza la cartella, sats.txt non si poteva ne' leggere ne' scrivere
    if (sdOk && !SD.exists(SATS_FILE)) {
        File f = SD.open(SATS_FILE, FILE_WRITE);
        if (f) {
            for (int i = 0; i < nDef; i++) f.printf("%s\n", defaultSats[i]);
            f.close();
        }
    }
    if (sdOk && SD.exists(SATS_FILE)) {
        File f = SD.open(SATS_FILE, FILE_READ);
        if (f) {
            while (f.available()) addXpdrLine(f.readStringUntil('\n'));
            f.close();
        }
    }
    if (nXp == 0) for (int i = 0; i < nDef; i++) addXpdrLine(String(defaultSats[i]));   // senza SD: elenco interno
    // Satellite DEMO (sempre ultimo): passaggio simulato per provare frequenza, split e Doppler con la radio
    addXpdrLine("DEMO;99999;FM;145.850;145.850;436.795;436.795;67.0;Prova: il passaggio parte dopo ~12 s");
    addXpdrLine("DEMO LIN;99999;LIN;145.935;145.995;435.610;435.670;0;Prova lineare (come RS-44)");
    for (int i = 0; i < nSats; i++) sats[i].fav = favContains(sats[i].norad) && sats[i].norad != DEMO_NORAD;
}

// Legge /705SAT/tle.txt (nome, riga 1, riga 2) e prepara il modello SGP4 dei satelliti in elenco
void loadTle() {
    for (int i = 0; i < nSats; i++) sats[i].hasTle = (sats[i].norad == DEMO_NORAD);   // il DEMO e' sempre calcolabile
    if (!sdOk || !SD.exists(TLE_FILE)) return;
    File f = SD.open(TLE_FILE, FILE_READ);
    if (!f) return;
    String prev = "";
    while (f.available()) {
        String line = f.readStringUntil('\n');
        line.trim();
        if (line.startsWith("2 ") && prev.startsWith("1 ") && line.length() >= 69 && prev.length() >= 69) {
            sgp4lite::Elements e;
            if (sgp4lite::parseTLE(prev.c_str(), line.c_str(), e)) {
                for (int i = 0; i < nSats; i++) {
                    if (sats[i].norad != e.norad) continue;
                    sgp4lite::init(e, sats[i].m);
                    sats[i].hasTle = sats[i].m.ok;
                }
            }
        }
        prev = line;
    }
    f.close();
    predNeeded = true;
    predValid = false;
}

static float tleAgeDays(int si) {
    if (!sats[si].hasTle || !clockSet) return -1;
    if (sats[si].norad == DEMO_NORAD) return -1;
    return (float)((nowT() - sats[si].m.epoch) / 86400.0);
}

// =====================================================================
//  CALCOLO DEI PASSAGGI (in background, a piccoli passi)
//  Per ogni satellite si cerca nelle prossime 24 ore quando sale sopra l'orizzonte.
//  Quando il satellite e' lontano dalla zona visibile si avanza a passi lunghi
//  (mai piu' veloci di quanto possa avvicinarsi), vicino all'orizzonte a passi brevi;
//  l'istante di levata e di tramonto si affina per bisezione.
// =====================================================================
static const double PRED_WINDOW = 24.0 * 3600.0;
static int  pSat = 0;
static double pT = 0, pTEnd = 0, pPrevT = 0;
static bool pInPass = false, pFirst = true;
static Pass pCur;

static bool lookAt(int si, double t, sgp4lite::Look& L) {
    if (sats[si].norad == DEMO_NORAD) return demoLook(t, L);
    return sgp4lite::look(sats[si].m, obs, t, L);
}

// istante in cui l'elevazione passa per lo zero tra ta e tb (ta e tb con segno diverso)
static double bisectHorizon(int si, double ta, double tb, bool rising) {
    sgp4lite::Look L;
    for (int i = 0; i < 12; i++) {
        double tm = 0.5 * (ta + tb);
        if (!lookAt(si, tm, L)) break;
        bool above = L.el > 0;
        if (above == rising) tb = tm; else ta = tm;
        if (tb - ta < 0.5) break;
    }
    return 0.5 * (ta + tb);
}

// ricerca del massimo (culminazione) intorno a tc
static void refineMax(int si, double tc, Pass& p) {
    double a = tc - 20, b = tc + 20;
    sgp4lite::Look L1, L2;
    for (int i = 0; i < 14; i++) {
        double m1 = a + (b - a) / 3.0, m2 = b - (b - a) / 3.0;
        if (!lookAt(si, m1, L1) || !lookAt(si, m2, L2)) return;
        if (L1.el < L2.el) a = m1; else b = m2;
    }
    double tm = 0.5 * (a + b);
    if (lookAt(si, tm, L1) && L1.el > p.maxEl) { p.maxEl = L1.el; p.tca = (uint32_t)tm; }
}

static void addPass(const Pass& p) {
    if (nPasses < MAX_PASSES) { passes[nPasses++] = p; return; }
    int last = 0;                                       // elenco pieno: tiene i piu' vicini
    for (int i = 1; i < nPasses; i++) if (passes[i].aos > passes[last].aos) last = i;
    if (p.aos < passes[last].aos) passes[last] = p;
}

// Passo del calcolo per il satellite si. Ritorna la durata del passo successivo (secondi).
// minEl: elevazione minima del passaggio per tenerlo. out: se non nullo, si ferma al primo passaggio trovato.
static double searchStep(int si, double& t, double& prevT, bool& inPass, bool& first, Pass& cur, int minEl, Pass* out, bool& done) {
    sgp4lite::Look L;
    done = false;
    if (!lookAt(si, t, L)) { done = true; return 0; }
    if (first) {
        first = false;
        if (L.el > 0) {                                  // passaggio gia' in corso: trova la levata
            double tb = t;
            sgp4lite::Look B;
            int g = 0;
            while (g++ < 80 && lookAt(si, tb - 30, B) && B.el > 0) tb -= 30;
            cur.sat = si;
            cur.aos = (uint32_t)bisectHorizon(si, tb - 30, tb, true);
            lookAt(si, cur.aos, B);
            cur.aosAz = B.az;
            cur.maxEl = L.el; cur.tca = (uint32_t)t;
            if (B.el > cur.maxEl) { cur.maxEl = B.el; cur.tca = cur.aos; }
            inPass = true;
            prevT = t;
            return 15;
        }
    }
    double dt;
    if (!inPass) {
        if (L.el > 0) {
            cur.sat = si;
            cur.aos = (uint32_t)bisectHorizon(si, prevT, t, true);
            sgp4lite::Look A;
            lookAt(si, cur.aos, A);
            cur.aosAz = A.az;
            cur.maxEl = L.el; cur.tca = (uint32_t)t;
            inPass = true;
            dt = 15;
        } else {
            // quanto manca, al minimo, perche' il satellite entri nella zona visibile
            double lambda0 = acos(6378.0 / (6378.0 + (L.alt > 150 ? L.alt : 150)));
            double dist = (L.centralAngle - lambda0) / sgp4lite::DEG;      // gradi
            dt = dist > 2.0 ? (dist - 1.5) / 5.0 * 60.0 : 20.0;              // al massimo ~5 gradi al minuto
            if (dt < 20) dt = 20;
            if (dt > 1800) dt = 1800;
        }
    } else {
        if (L.el > cur.maxEl) { cur.maxEl = L.el; cur.tca = (uint32_t)t; }
        if (L.el <= 0) {
            cur.los = (uint32_t)bisectHorizon(si, prevT, t, false);
            sgp4lite::Look B;
            lookAt(si, cur.los, B);
            cur.losAz = B.az;
            refineMax(si, cur.tca, cur);
            inPass = false;
            if (cur.maxEl >= minEl) {
                if (out) { *out = cur; done = true; return 0; }
                addPass(cur);
            }
        }
        dt = 15;
    }
    prevT = t;
    return dt;
}

void predStartAll() {
    if (!clockSet || !qthOk) { predRunning = false; return; }
    nPasses = 0;
    pSat = 0;
    predStart = nowEpoch();
    pT = predStart - 600.0;
    pTEnd = predStart + PRED_WINDOW;
    pPrevT = pT;
    pInPass = false; pFirst = true;
    predRunning = true;
    predNeeded = false;
}

static int passCmp(const void* a, const void* b) {
    uint32_t x = ((const Pass*)a)->aos, y = ((const Pass*)b)->aos;
    return x < y ? -1 : (x > y ? 1 : 0);
}

void predStep() {
    if (!predRunning) return;
    unsigned long t0 = millis();
    while (millis() - t0 < 15) {
        if (pSat >= nSats) {
            refreshDemoPassEntry();
            qsort(passes, nPasses, sizeof(Pass), passCmp);
            predRunning = false;
            predValid = true;
            if (currentAppState == APP_PASSES) needsRedraw = true;
            return;
        }
        if (!sats[pSat].hasTle || sats[pSat].norad == DEMO_NORAD || (pT > pTEnd && !pInPass)) {
            pSat++;
            pT = predStart - 600.0; pPrevT = pT; pInPass = false; pFirst = true;
            continue;
        }
        bool done;
        double dt = searchStep(pSat, pT, pPrevT, pInPass, pFirst, pCur, minElev, nullptr, done);
        if (done || pT > pTEnd + 3600) { pT = pTEnd + 1; pInPass = false; continue; }
        pT += dt;
    }
}

static int predProgress() {
    if (!predRunning || nSats == 0) return 100;
    double f = (pSat + (pT - (predStart - 600.0)) / (PRED_WINDOW + 600.0)) / nSats;
    int p = (int)(f * 100);
    return constrain(p, 0, 99);
}

// Primo passaggio (anche basso) di un satellite da adesso: per il tracking
static bool findNextPass(int si, Pass& p) {
    if (!sats[si].hasTle || !clockSet || !qthOk) return false;
    double t = nowEpoch() - 1.0, prevT = t;
    bool inPass = false, first = true, done = false;
    Pass cur;
    memset(&cur, 0, sizeof(cur));
    memset(&p, 0, sizeof(p));
    double end = t + PRED_WINDOW;
    for (int i = 0; i < 6000 && t < end + 3600; i++) {
        double dt = searchStep(si, t, prevT, inPass, first, cur, 0, &p, done);
        if (done) return p.los > 0;
        if (!inPass && t > end) break;
        t += dt;
    }
    return false;
}

// =====================================================================
//  SCHERMATA PASSAGGI
// =====================================================================
static int passBuildView(int* idx) {
    refreshDemoPassEntry();                               // sempre presente e mai scaduto
    if (nPasses > 0) qsort(passes, nPasses, sizeof(Pass), passCmp);   // riordina per AOS piu' vicino
    int n = 0;
    uint32_t now = clockSet ? nowEpoch() : 0;
    for (int i = 0; i < nPasses; i++) {
        if (passes[i].los + 0 < now) continue;
        bool isDemo = sats[passes[i].sat].norad == DEMO_NORAD;
        if (passFavOnly && !sats[passes[i].sat].fav && !isDemo) continue;   // il DEMO si vede sempre, serve per i test
        idx[n++] = i;
    }
    return n;
}

void drawPasses() {
    if (extEnabled) { extBeginNative(); drawPassesExt(); }
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setCursor(3, 3);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.print(T("PASSAGGI", "PASSES"));
    SCR.setTextColor(TFT_CYAN, TFT_BLACK);
    SCR.printf("  %s el>%d %s", passFavOnly ? T("preferiti", "favourites") : T("tutti", "all"), minElev, timeLocal ? T("locale", "local") : "UTC");
    // Prossimo AOS (banner lampeggiante se imminente)
    {
        uint32_t nn = nowEpoch();
        const Pass* nxt = nullptr;
        for (int i = 0; i < nPasses; i++) {
            if (passes[i].aos <= nn) continue;
            if (passFavOnly && !sats[passes[i].sat].fav) continue;
            if (!nxt || passes[i].aos < nxt->aos) nxt = &passes[i];
        }
        if (nxt) {
            long dt = (long)nxt->aos - (long)nn;
            char d[12]; fmtDur(dt, d, sizeof(d));
            char b[40]; snprintf(b, sizeof(b), T("Prossimo: %-7.7s in %s", "Next: %-7.7s in %s"), sats[nxt->sat].name, d);
            bool imm = dt < 60;
            bool blink = imm && ((millis() / 500) & 1);
            SCR.setTextSize(1);
            if (imm) { SCR.fillRect(0, 125, 240, 10, blink ? TFT_RED : TFT_BLACK);
                SCR.setTextColor(blink ? TFT_WHITE : TFT_YELLOW, blink ? TFT_RED : TFT_BLACK); }
            else { SCR.setTextColor(TFT_GREEN, TFT_BLACK); }
            SCR.setCursor(5, 126); SCR.print(b);
        }
    }

    const char* problem = nullptr;
    if (!clockSet) problem = T("Ora non impostata: vedi Settaggi", "Time not set: see Settings");
    else if (!qthOk) problem = T("Locatore mancante: vedi Settaggi", "Locator missing: see Settings");
    else {
        int withTle = 0;
        for (int i = 0; i < nSats; i++) if (sats[i].hasTle) withTle++;
        if (withTle == 0) problem = T("Nessun TLE: Settaggi > Aggiorna dati", "No TLE: Settings > Update data");
    }
    if (problem) {
        SCR.setTextColor(TFT_RED, TFT_BLACK);
        printFit(-1, 50, 1.25f, 234, problem);
        drawHint(T("ESC indietro", "ESC back"));
        return;
    }
    if (predRunning) {
        int pr = predProgress();
        SCR.setTextColor(TFT_WHITE, TFT_BLACK);
        SCR.setCursor(10, 46);
        SCR.printf(T("Calcolo passaggi... %d%%", "Computing passes... %d%%"), pr);
        SCR.drawRect(10, 60, 220, 10, TFT_LIGHTGREY);
        SCR.fillRect(11, 61, 218 * pr / 100, 8, TFT_GREEN);
        drawHint(T("ESC indietro", "ESC back"));
        return;
    }

    int idx[MAX_PASSES];
    int n = passBuildView(idx);
    const int rows = 7;
    if (passSel >= n) passSel = n > 0 ? n - 1 : 0;
    if (passSel < passTop) passTop = passSel;
    if (passSel > passTop + rows - 1) passTop = passSel - rows + 1;
    uint32_t now = nowEpoch();

    for (int r = 0; r < rows; r++) {
        int k = passTop + r;
        if (k >= n) break;
        const Pass& p = passes[idx[k]];
        bool sel = (k == passSel);
        bool live = p.aos <= now && now <= p.los;
        int y = 15 + r * 12;
        uint16_t col = live ? TFT_GREEN : (p.maxEl >= 45 ? TFT_YELLOW : TFT_WHITE);
        if (sel) SCR.fillRect(0, y - 1, 240, 12, col);
        char hm[8];
        fmtHM(p.aos, hm, sizeof(hm));
        char line[48];
        snprintf(line, sizeof(line), "%s%s %-7.7s %2d %3dm %s>%s", live ? ">" : "", hm, sats[p.sat].name,
                 (int)(p.maxEl + 0.5f), (int)((p.los - p.aos + 30) / 60), compass(p.aosAz), compass(p.losAz));
        SCR.setTextSize(1.25f);
        SCR.setTextColor(sel ? TFT_BLACK : col, sel ? col : TFT_BLACK);
        SCR.setCursor(3, y);
        SCR.print(line);
        SCR.setTextSize(1);
    }
    if (n == 0) {
        SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
        SCR.setCursor(10, 50);
        SCR.print(predValid ? T("Nessun passaggio nelle prossime 24 h", "No passes in the next 24 h") : T("R = calcola i passaggi", "R = compute passes"));
    } else {
        const Pass& p = passes[idx[passSel]];
        char b[48];
        if (p.aos > now) {
            char d[12];
            fmtDur((long)(p.aos - now), d, sizeof(d));
            snprintf(b, sizeof(b), T("%s tra %s, max %d gradi alle ", "%s in %s, max %d deg at "), sats[p.sat].name, d, (int)(p.maxEl + 0.5f));
        } else {
            char d[12];
            fmtDur((long)(p.los - now), d, sizeof(d));
            snprintf(b, sizeof(b), T("%s in vista, LOS tra %s  ", "%s in view, LOS in %s  "), sats[p.sat].name, d);
        }
        char tc[8];
        fmtHM(p.tca, tc, sizeof(tc));
        if (p.aos > now) strncat(b, tc, sizeof(b) - strlen(b) - 1);
        SCR.setTextColor(TFT_CYAN, TFT_BLACK);
        SCR.setCursor(3, 101);
        SCR.print(b);
    }
    if (rotorPaired) drawHint(T(K_UP K_DN " INVIO segui+invia rotore  F pref.  R ricalc.", K_UP K_DN " ENTER track+send rotor  F fav.  R recomp."));
    else drawHint(T(K_UP K_DN " INVIO segui  F preferiti  R ricalc.", K_UP K_DN " ENTER track  F favourites  R recomp."));
}

void handlePassesInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;
    if (escPressed()) { currentAppState = APP_SAT_MENU; needsRedraw = true; return; }
    int idx[MAX_PASSES];
    int n = passBuildView(idx);
    if (navPrev(false)) { if (passSel > 0) passSel--; needsRedraw = true; }
    else if (navNext(false)) { if (passSel < n - 1) passSel++; needsRedraw = true; }
    else if (kb.isKeyPressed('f') || kb.isKeyPressed('F')) { passFavOnly = !passFavOnly; passSel = 0; passTop = 0; needsRedraw = true; }
    else if (kb.isKeyPressed('r') || kb.isKeyPressed('R')) { predStartAll(); passSel = 0; passTop = 0; needsRedraw = true; }
    else if (kb.isKeyPressed(KEY_ENTER)) {
        if (n == 0 || predRunning) return;
        enterTracking(passes[idx[passSel]].sat, APP_PASSES);
    }
}

// =====================================================================
//  SCHERMATA SATELLITI (elenco, preferiti, eta' del TLE)
// =====================================================================
static const char* xpTypeName(uint8_t t) { return t == XP_FM ? "FM" : (t == XP_LIN ? "SSB/CW" : T("SSB/CW n.i.", "SSB/CW n.a.")); }

static int firstXpOf(int si) {
    for (int i = 0; i < nXp; i++) if (xps[i].sat == si) return i;
    return -1;
}

// Ordine di visualizzazione dell'elenco satelliti: prima chi ha il passaggio
// piu' vicino nel tempo, poi gli altri (nessun passaggio calcolato/trovato)
// nell'ordine originale. Si appoggia a "passes[]", gia' ordinato per aos
// crescente da predStep()/qsort, cosi' non deve ricalcolare nulla.
static int satBuildView(int* idx) {
    uint32_t now = clockSet ? nowEpoch() : 0;
    uint32_t nextAos[MAX_SATS];
    for (int i = 0; i < nSats; i++) { idx[i] = i; nextAos[i] = 0xFFFFFFFFu; }
    for (int i = 0; i < nPasses; i++) {
        if (passes[i].aos <= now) continue;
        int si = passes[i].sat;
        if (si < 0 || si >= nSats) continue;
        if (nextAos[si] == 0xFFFFFFFFu) nextAos[si] = passes[i].aos;
    }
    for (int i = 1; i < nSats; i++) {               // insertion sort stabile
        int j = i;
        while (j > 0 && nextAos[idx[j - 1]] > nextAos[idx[j]]) {
            int t = idx[j - 1]; idx[j - 1] = idx[j]; idx[j] = t;
            j--;
        }
    }
    return nSats;
}

void drawSatList() {
    if (extEnabled) { extBeginNative(); drawSatListExt(); }
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setCursor(3, 3);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.printf(T("SATELLITI  %d", "SATELLITES  %d"), nSats);
    const int rows = 7;
    int svIdx[MAX_SATS];
    satBuildView(svIdx);
    if (satSel >= nSats) satSel = nSats > 0 ? nSats - 1 : 0;
    if (satSel < satTop) satTop = satSel;
    if (satSel > satTop + rows - 1) satTop = satSel - rows + 1;
    for (int r = 0; r < rows; r++) {
        int k = satTop + r;
        if (k >= nSats) break;
        int si = svIdx[k];
        const Sat& s = sats[si];
        bool sel = (k == satSel);
        int y = 15 + r * 12;
        if (sel) SCR.fillRect(0, y - 1, 240, 12, TFT_GREEN);
        int xi = firstXpOf(si);
        char age[12];
        float a = tleAgeDays(si);
        if (!s.hasTle) strcpy(age, "no TLE");
        else if (a < 0) strcpy(age, "TLE ok");
        else snprintf(age, sizeof(age), T("TLE %dg", "TLE %dd"), (int)(a + 0.5f));
        char line[48];
        snprintf(line, sizeof(line), "%c %-8.8s %-6.6s %s", s.fav ? '*' : ' ', s.name, xi >= 0 ? xpTypeName(xps[xi].type) : "?", age);
        SCR.setTextSize(1.25f);
        uint16_t fg = sel ? TFT_BLACK : (!s.hasTle || a > 7 ? TFT_ORANGE : (s.fav ? TFT_YELLOW : TFT_WHITE));
        SCR.setTextColor(fg, sel ? TFT_GREEN : TFT_BLACK);
        SCR.setCursor(3, y);
        SCR.print(line);
        SCR.setTextSize(1);
    }
    if (nSats > 0) {
        int xi = firstXpOf(svIdx[satSel]);
        if (xi >= 0) {
            const Xpdr& x = xps[xi];
            SCR.setTextColor(TFT_CYAN, TFT_BLACK);
            SCR.setCursor(3, 101);
            SCR.printf("%.3f/%.3f %.30s", x.upLo / 1e6, x.dnLo / 1e6, x.note);
        }
    }
    drawHint(T(K_UP K_DN " INVIO segui  SPAZIO preferito  ESC", K_UP K_DN " ENTER track  SPACE favourite  ESC"));
}

// ===== Display esterno: Lista Passaggi 320x240 =====
void drawPassesExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    extLcd.fillRect(0, 0, 320, 26, 0x0841);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_YELLOW, 0x0841);
    extLcd.setCursor(6, 5); extLcd.print(T("PASSAGGI", "PASSES"));
    extLcd.setTextColor(TFT_CYAN, 0x0841);
    char hd[40];
    snprintf(hd, sizeof(hd), "%s el>%d %s", passFavOnly ? T("preferiti", "favourites") : T("tutti", "all"), minElev, timeLocal ? "loc" : "UTC");
    extLcd.setCursor(132, 5); extLcd.print(hd);

    const char* problem = nullptr;
    if (!clockSet) problem = T("Ora non impostata", "Time not set");
    else if (!qthOk) problem = T("Locatore mancante", "Locator missing");
    else {
        int withTle = 0;
        for (int i = 0; i < nSats; i++) if (sats[i].hasTle) withTle++;
        if (withTle == 0) problem = T("Nessun TLE: aggiorna i dati", "No TLE: update the data");
    }
    if (problem) {
        extLcd.setTextSize(2);
        extLcd.setTextColor(TFT_RED, TFT_BLACK);
        extLcd.drawCentreString(problem, 160, 110);
        return;
    }
    if (predRunning) {
        int pr = predProgress();
        extLcd.setTextSize(2);
        extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
        extLcd.setCursor(10, 60); extLcd.printf(T("Calcolo passaggi...%d%%", "Computing passes...%d%%"), pr);
        extLcd.drawRect(10, 90, 300, 16, TFT_LIGHTGREY);
        extLcd.fillRect(12, 92, 296 * pr / 100, 12, TFT_GREEN);
        return;
    }

    int idx[MAX_PASSES];
    int n = passBuildView(idx);
    const int ROWS = 10, ROWH = 18;   // 10 righe (non 11): con 11 l'ultima riga arrivava fino a y=240 e si
                                       // sovrapponeva alla riga di dettaglio sotto, che risultava "tagliata"
    if (passSel >= n) passSel = n > 0 ? n - 1 : 0;
    if (passSel < passTop) passTop = passSel;
    if (passSel > passTop + ROWS - 1) passTop = passSel - ROWS + 1;
    uint32_t now = nowEpoch();

    // Intestazione colonne
    extLcd.setTextSize(1);
    extLcd.setTextColor(TFT_DARKGREY, TFT_BLACK);
    extLcd.setCursor(6, 30); extLcd.print(T("ORA   SATEL. EL DUR  AZ->AZ (min)", "TIME  SATEL. EL DUR  AZ->AZ (min)"));

    for (int r = 0; r < ROWS; r++) {
        int k = passTop + r;
        if (k >= n) break;
        const Pass& p = passes[idx[k]];
        bool sel = (k == passSel);
        bool live = p.aos <= now && now <= p.los;
        int y = 42 + r * ROWH;
        uint16_t col = live ? TFT_GREEN : (p.maxEl >= 45 ? TFT_YELLOW : TFT_WHITE);
        if (sel) extLcd.fillRect(0, y - 2, 320, ROWH, col);
        char hm[8]; fmtHM(p.aos, hm, sizeof(hm));
        extLcd.setTextSize(2);
        extLcd.setTextColor(sel ? TFT_BLACK : col, sel ? col : TFT_BLACK);
        extLcd.setCursor(4, y);
        extLcd.printf("%s%s %-6.6s %2d %3d %s>%s", live ? ">" : " ", hm,
                      sats[p.sat].name, (int)(p.maxEl + 0.5f),
                      (int)((p.los - p.aos + 30) / 60),
                      compass(p.aosAz), compass(p.losAz));
    }

    if (n == 0) {
        extLcd.setTextSize(2);
        extLcd.setTextColor(TFT_DARKGREY, TFT_BLACK);
        extLcd.drawCentreString(predValid ? T("Nessun passaggio 24h", "No passes 24h") : T("R = calcola i passaggi", "R = compute passes"), 160, 120);
    }

    // Dettaglio del selezionato in basso
    // y=220-230: sopra la riga di hint mirrorata da drawHint() (che occupa 231-240) -
    // prima stava a 230/231 e la riga di hint la cancellava quasi subito dopo averla disegnata
    if (n > 0) {
        extLcd.fillRect(0, 220, 320, 10, TFT_BLACK);
        const Pass& p = passes[idx[passSel]];
        char b[48]; char d[12];
        if (p.aos > now) {
            fmtDur((long)(p.aos - now), d, sizeof(d));
            snprintf(b, sizeof(b), T("%s tra %s, max %d", "%s in %s, max %d"), sats[p.sat].name, d, (int)(p.maxEl + 0.5f));
        } else {
            fmtDur((long)(p.los - now), d, sizeof(d));
            snprintf(b, sizeof(b), T("%s in vista, LOS tra %s", "%s in view, LOS in %s"), sats[p.sat].name, d);
        }
        extLcd.setTextSize(1);
        extLcd.setTextColor(TFT_CYAN, TFT_BLACK);
        extLcd.setCursor(4, 221); extLcd.print(b);
    }
}

// ===== Display esterno: Lista Satelliti 320x240 =====
void drawSatListExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    extLcd.fillRect(0, 0, 320, 26, 0x0841);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_YELLOW, 0x0841);
    extLcd.setCursor(6, 5); extLcd.printf(T("SATELLITI  %d", "SATELLITES  %d"), nSats);
    extLcd.setTextColor(TFT_DARKGREY, 0x0841);
    extLcd.setCursor(240, 5); extLcd.print(T("*=pref.", "*=fav."));

    const int ROWS = 10, ROWH = 18;   // 10 righe (non 11): con 11 l'ultima riga arrivava fino a y=240 e si
                                       // sovrapponeva al dettaglio transponder sotto, che risultava "tagliato"
    int svIdx[MAX_SATS];
    satBuildView(svIdx);
    if (satSel >= nSats) satSel = nSats > 0 ? nSats - 1 : 0;
    if (satSel < satTop) satTop = satSel;
    if (satSel > satTop + ROWS - 1) satTop = satSel - ROWS + 1;

    extLcd.setTextSize(1);
    extLcd.setTextColor(TFT_DARKGREY, TFT_BLACK);
    extLcd.setCursor(6, 30); extLcd.print(T("    NOME    TIPO        TLE", "    NAME    TYPE        TLE"));

    for (int r = 0; r < ROWS; r++) {
        int k = satTop + r;
        if (k >= nSats) break;
        int si = svIdx[k];
        const Sat& s = sats[si];
        bool sel = (k == satSel);
        int y = 42 + r * ROWH;
        int xi = firstXpOf(si);
        char age[8];
        float a = tleAgeDays(si);
        if (!s.hasTle) strcpy(age, "no");
        else if (a < 0) strcpy(age, "ok");
        else { int ag = (int)(a + 0.5f); if (ag > 99) ag = 99; snprintf(age, sizeof(age), T("%dg", "%dd"), ag); }
        uint16_t fg = sel ? TFT_BLACK : (!s.hasTle || a > 7 ? TFT_ORANGE : (s.fav ? TFT_YELLOW : TFT_WHITE));
        uint16_t bg = sel ? TFT_GREEN : TFT_BLACK;
        if (sel) extLcd.fillRect(0, y - 2, 320, ROWH, TFT_GREEN);
        extLcd.setTextSize(2);
        extLcd.setTextColor(fg, bg);
        extLcd.setCursor(4, y);
        extLcd.printf("%c %-7.7s %-9.9s TLE %s",
                      s.fav ? '*' : ' ', s.name,
                      xi >= 0 ? xpTypeName(xps[xi].type) : "?",
                      age);
    }

    // Dettaglio transponder
    // y=220-230: sopra la riga di hint mirrorata da drawHint() (231-240) - prima
    // stava a 226-240 e veniva quasi del tutto cancellata dal fillRect del hint
    if (nSats > 0) {
        int xi = firstXpOf(svIdx[satSel]);
        if (xi >= 0) {
            const Xpdr& x = xps[xi];
            extLcd.fillRect(0, 220, 320, 10, TFT_BLACK);
            extLcd.setTextSize(1);
            extLcd.setTextColor(TFT_CYAN, TFT_BLACK);
            extLcd.setCursor(4, 221);
            extLcd.printf("%.3f/%.3f %.30s", x.upLo / 1e6, x.dnLo / 1e6, x.note);
        }
    }
}


void handleSatListInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;
    if (escPressed()) { saveConfigToSD(); currentAppState = APP_SAT_MENU; needsRedraw = true; return; }
    int svIdx[MAX_SATS];
    satBuildView(svIdx);
    if (navPrev(false)) { if (satSel > 0) satSel--; needsRedraw = true; }
    else if (navNext(false)) { if (satSel < nSats - 1) satSel++; needsRedraw = true; }
    else if (kb.isKeyPressed(' ')) {
        if (nSats == 0) return;
        if (favDefault) buildFavList();
        int si = svIdx[satSel];
        sats[si].fav = !sats[si].fav;
        buildFavList();
        needsRedraw = true;
    } else if (kb.isKeyPressed(KEY_ENTER)) {
        if (nSats == 0) return;
        saveConfigToSD();
        enterTracking(svIdx[satSel], APP_SATLIST);
    }
}

// =====================================================================
//  TRACKING: azimut, elevazione, vista polare e frequenze corrette (Doppler)
// =====================================================================
static const double C_KMS = 299792.458;

static void trkComputeTrack() {
    rotorPassSent = false;   // il passaggio (ri)calcolato e' diverso da quello eventualmente gia' inviato al rotore
    trkPassOk = findNextPass(trkSat, trkPass);
    if (!trkPassOk) return;
    double span = (double)trkPass.los - trkPass.aos;
    for (int i = 0; i < TRK_PTS; i++) {
        sgp4lite::Look L;
        double t = trkPass.aos + span * i / (TRK_PTS - 1);
        if (lookAt(trkSat, t, L)) { trkAz[i] = L.az; trkEl[i] = L.el < 0 ? 0 : L.el; }
        else { trkAz[i] = 0; trkEl[i] = -1; }
    }
}

// Calcola il centro-arco (bearing bussola) e la semi-ampiezza del passaggio
// attualmente in trkAz[]/trkEl[] (gia' popolati da trkComputeTrack()), usando
// l'arco circolare minimo che contiene tutti i campioni sopra l'orizzonte.
static bool rotorPassCenterAz(float& centerAz, float& halfSpan) {
    float azs[TRK_PTS]; int n = 0;
    for (int i = 0; i < TRK_PTS; i++) if (trkEl[i] >= 0) azs[n++] = trkAz[i];
    if (n == 0) return false;
    for (int i = 1; i < n; i++) { float k = azs[i]; int j = i - 1; while (j >= 0 && azs[j] > k) { azs[j + 1] = azs[j]; j--; } azs[j + 1] = k; }
    float maxGap = -1; int gapIdx = 0;
    for (int i = 0; i < n; i++) {
        float a = azs[i];
        float b = (i + 1 < n) ? azs[i + 1] : azs[0] + 360.0f;
        float gap = b - a;
        if (gap > maxGap) { maxGap = gap; gapIdx = i; }
    }
    float arcSpan = 360.0f - maxGap;
    float startArc = azs[(gapIdx + 1) % n];
    float center = startArc + arcSpan / 2.0f;
    while (center >= 360.0f) center -= 360.0f;
    while (center < 0.0f) center += 360.0f;
    centerAz = center;
    halfSpan = arcSpan / 2.0f;
    return true;
}

// Invio automatico in background az/el al rotore durante un passaggio, 1 volta al
// secondo, indipendentemente dalla schermata mostrata - si ferma da sola al LOS.
static void rotorTick() {
    if (!rotorPaired || !rotorCalibrated) return;
    if (rotorTrackedSat != trkSat || !trkPassOk) return;
    if (rotorPassSent) return;   // il rotore ha gia' l'intero passaggio e lo segue da solo: non serve piu' niente
    double t = nowT();
    if (t < trkPass.aos || t > trkPass.los) return;   // fuori dalla finestra del passaggio
    if (millis() - rotorLastSendMs < 1000) return;
    rotorLastSendMs = millis();

    sgp4lite::Look L;
    if (!lookAt(trkSat, t, L)) return;
    float az = L.az, el = L.el < 0 ? 0 : L.el;

    float diff = rotorAngDiff(az, rotorCalibCenterAz);   // -180..180 rispetto al centro corsa
    if (rotorAzReverse) diff = -diff;   // corno del servo azimut montato al contrario
    // NB: tecnica "flip" (az+180 / el=180-el) RIMOSSA volutamente: manderebbe l'elevazione oltre i
    // 90 gradi (verso/oltre lo zenit), e con un boom lungo un metro questo porta il boom a impattare
    // fisicamente sulla forcella del rotore. Meglio perdere l'inseguimento esatto nei pochi gradi
    // finali di un passaggio quasi-zenitale (diff resta all'estremo) che rischiare una collisione.
    diff = constrain(diff, -134.0f, 134.0f);
    el = constrain(el, 0.0f, ROTOR_EL_MAX_DEG);   // mai oltre il massimo di sicurezza meccanico (vedi sotto)

    int16_t azDeci = ROTOR_SERVO_CENTER + (int16_t)roundf(diff * 10.0f) + rotorTrimDeciDeg;
    int16_t elDeci = ROTOR_SERVO_CENTER + (int16_t)roundf(el * 10.0f) + rotorElTrimDeciDeg;
    azDeci = constrain(azDeci, ROTOR_SERVO_MIN, ROTOR_SERVO_MAX);
    elDeci = constrain(elDeci, ROTOR_SERVO_MIN, ROTOR_SERVO_MAX);
    rotorSendRaw(RCMD_GOTO, azDeci, elDeci);
}

// Manda al rotore l'intero passaggio gia' calcolato in trkAz[]/trkEl[] (TRK_PTS punti), convertiti
// in angoli servo con la stessa logica di rotorTick() punto per punto. Da quel momento il rotore
// lo segue da solo col proprio clock: il Cardputer puo' usare il WiFi per altro (es. il 705) senza
// interrompere il tracciamento.
static bool rotorSendPass() {
    if (!rotorPaired || !rotorCalibrated || !trkPassOk) return false;
    double t0 = nowT();
    double startDelay = trkPass.aos - t0;
    if (startDelay < 0) startDelay = 0;
    double duration = trkPass.los - trkPass.aos;
    if (duration <= 0) return false;

    RotorPassCmd pc = {};
    pc.magic = ROTOR_MAGIC; pc.type = RCMD_PASS_LOAD; pc.proto = ROTOR_PROTO;
    pc.count = TRK_PTS;
    pc.seq = ++rotorSeq;
    pc.startDelayMs = (uint32_t)lround(startDelay * 1000.0);
    pc.durationMs = (uint32_t)lround(duration * 1000.0);

    for (int i = 0; i < TRK_PTS; i++) {
        float az = trkAz[i], el = trkEl[i] < 0 ? 0 : trkEl[i];
        float diff = rotorAngDiff(az, rotorCalibCenterAz);
        if (rotorAzReverse) diff = -diff;
        diff = constrain(diff, -134.0f, 134.0f);
        el = constrain(el, 0.0f, ROTOR_EL_MAX_DEG);
        int16_t azDeci = ROTOR_SERVO_CENTER + (int16_t)roundf(diff * 10.0f) + rotorTrimDeciDeg;
        int16_t elDeci = ROTOR_SERVO_CENTER + (int16_t)roundf(el * 10.0f) + rotorElTrimDeciDeg;
        pc.pts[i].az = constrain(azDeci, ROTOR_SERVO_MIN, ROTOR_SERVO_MAX);
        pc.pts[i].el = constrain(elDeci, ROTOR_SERVO_MIN, ROTOR_SERVO_MAX);
    }

    rotorEspNowInit();
    esp_now_send(rotorMac, (uint8_t*)&pc, sizeof(pc));
    rotorPassSent = true;
    rotorTrackedSat = trkSat;
    return true;
}

// STOP/PARK esplicito: cancella un eventuale passaggio autonomo caricato sul rotore e lo centra.
static void rotorSendStopPark() {
    rotorSendRaw(RCMD_PARK, 0, 0);
    rotorPassSent = false;
}

static int trkXpCount() {
    int c = 0;
    for (int i = 0; i < nXp; i++) if (xps[i].sat == trkSat) c++;
    return c;
}

static int trkXpIndex(int k) {            // k-esimo transponder del satellite seguito
    int c = 0;
    for (int i = 0; i < nXp; i++) if (xps[i].sat == trkSat) { if (c == k) return i; c++; }
    return -1;
}

static void trkResetTuning() {
    int xi = trkXpIndex(trkXp);
    if (xi < 0) return;
    trkDnSat = (xps[xi].dnLo + xps[xi].dnHi) / 2;
}

// uplink al satellite corrispondente al punto di ascolto dnSat
static double trkUpFor(const Xpdr& x, double dnSat) {
    if (x.type == XP_FM) return x.upLo;
    return (x.type == XP_LIN) ? (double)x.upLo + ((double)x.dnHi - dnSat) : (double)x.upLo + (dnSat - (double)x.dnLo);
}

// fattore Doppler adesso: frequenza a terra = frequenza al satellite * k
static bool trkDopK(double& k) {
    sgp4lite::Look L;
    if (!(clockSet && qthOk && sats[trkSat].hasTle && lookAt(trkSat, nowT(), L))) return false;
    k = 1.0 - L.rangeRate / C_KMS;
    return true;
}

void enterTracking(int satIdx, AppState back) {
    if (sats[satIdx].norad == DEMO_NORAD && clockSet) demoTca = nowT() + DEMO_LEAD + DEMO_DUR / 2.0;   // levata fra DEMO_LEAD secondi
    trkSat = satIdx;
    trkXp = 0;
    trkPage = 0;
    trkBack = back;
    trkResetTuning();
    if (!trkSprites) {
        polarSpr.setColorDepth(16);
        textSpr.setColorDepth(16);
        bool a = polarSpr.createSprite(106, 106) != nullptr;
        bool b = textSpr.createSprite(132, 108) != nullptr;
        trkSprites = a && b;
        if (!trkSprites) { polarSpr.deleteSprite(); textSpr.deleteSprite(); }
    }
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.setCursor(10, 60);
    SCR.print(T("Calcolo del passaggio...", "Computing the pass..."));
    trkComputeTrack();

    // Rotore: se agganciato, verifica se la base e' orientata per QUESTO passaggio
    // (centro-arco entro 20 gradi da quello calibrato) prima di entrare nel tracking.
    if (rotorPaired) {
        float cAz, cHalf;
        bool have = rotorPassCenterAz(cAz, cHalf);
        bool needCalib = have && (!rotorCalibrated || rotorTrackedSat != satIdx
                          || fabs(rotorAngDiff(cAz, rotorCalibCenterAz)) > 20.0f);
        if (needCalib) {
            rotorCalibTargetAz = cAz;
            rotorCalibHalfSpan = cHalf;
            rotorCalibNudgeDeciDeg = 0;
            rotorPendingAfterCalib = APP_TRACK;
            rotorUiState = ROTOR_UI_CALIB;
            rotorTrackedSat = satIdx;
            rotorCalibrated = false;
            rotorSendRaw(RCMD_PARK, 0, 0);   // centra e spegne i PWM: pronto per ruotare il cavalletto
            currentAppState = APP_TRACK_ROT;
            needsRedraw = true;
            return;
        }
    }

    // Base gia' orientata per questo passaggio (o rotore non agganciato): si invia subito,
    // senza dover passare per la schermata ROTORE e premere T a mano.
    if (rotorPaired && trkPassOk) {
        if (rotorSendPass()) radioSetMsg(T("Passaggio inviato al rotore (autonomo)", "Pass sent to the rotor (autonomous)"), TFT_GREEN);
        else radioSetMsg(T("Rotore: invio al passaggio non riuscito", "Rotor: sending the pass failed"), TFT_RED);
    }

    currentAppState = APP_TRACK;
    needsRedraw = true;
}

void leaveTracking() {
    radioDisengage(false);                               // la radio torna com'era
    if (trkSprites) { polarSpr.deleteSprite(); textSpr.deleteSprite(); trkSprites = false; }
    currentAppState = trkBack;
    needsRedraw = true;
}

// posizione sulla vista polare
static void polarXY(float az, float el, int cx, int cy, int R, int& x, int& y) {
    float rr = R * (90.0f - el) / 90.0f;
    float a = az * (float)sgp4lite::DEG;
    x = cx + (int)lroundf(rr * sinf(a));
    y = cy - (int)lroundf(rr * cosf(a));
}

static void drawPolar(LovyanGFX& g, int cx, int cy, int R, bool haveNow, float az, float el) {
    uint16_t grid = 0x4208;                         // grigio scuro
    g.drawCircle(cx, cy, R, TFT_DARKGREY);
    g.drawCircle(cx, cy, R * 2 / 3, grid);
    g.drawCircle(cx, cy, R / 3, grid);
    g.drawFastHLine(cx - R, cy, 2 * R + 1, grid);
    g.drawFastVLine(cx, cy - R, 2 * R + 1, grid);
    g.setTextSize(1);
    g.setTextColor(TFT_LIGHTGREY);
    g.drawString("N", cx - 2, cy - R + 1);
    g.drawString("E", cx + R - 6, cy - 3);
    g.drawString("S", cx - 2, cy + R - 8);
    g.drawString("O", cx - R + 2, cy - 3);
    if (trkPassOk) {
        int px = 0, py = 0;
        bool have = false;
        for (int i = 0; i < TRK_PTS; i++) {
            if (trkEl[i] < 0) { have = false; continue; }
            int x, y;
            polarXY(trkAz[i], trkEl[i], cx, cy, R, x, y);
            if (have) { g.drawLine(px, py, x, y, TFT_GREEN); g.drawLine(px + 1, py, x + 1, y, TFT_GREEN); }
            px = x; py = y; have = true;
        }
        int x, y;
        polarXY(trkAz[0], 0, cx, cy, R, x, y);
        g.fillRect(x - 1, y - 1, 3, 3, TFT_CYAN);                // levata (AOS)
    }
    if (haveNow && el > 0) {
        int x, y;
        polarXY(az, el, cx, cy, R, x, y);
        g.fillCircle(x, y, 3, TFT_YELLOW);
        g.drawCircle(x, y, 4, TFT_WHITE);
    }
}

static void fmtMHz(double hz, char* b, size_t n) { snprintf(b, n, "%.4f", hz / 1e6); }

// Riga in basso: aiuto dei tasti, oppure per qualche secondo l'ultimo messaggio della radio
static void trkHintDraw(bool force) {
    static uint32_t lastSig = 0;
    int xi = trkXpIndex(trkXp);
    bool lin = xi >= 0 && xps[xi].type != XP_FM;
    bool msg = radioMsgRecent();
    uint32_t sig = (uint32_t)trkPage * 7u + (uint32_t)engState * 131u + (linLocked ? 1000u : 0) + (lin ? 5000u : 0)
                 + (msg ? (radioMsgMs & 0xFFFF) * 17u + 70000u : 0);
    if (!force && sig == lastSig) return;
    lastSig = sig;
    SCR.fillRect(0, 124, 240, 11, TFT_BLACK);
    if (msg) {
        SCR.setTextSize(1);
        SCR.setTextColor(radioMsgCol, TFT_BLACK);
        SCR.setCursor(3, 125);
        SCR.print(radioMsg);
        return;
    }
    if (trkPage == 1) drawHint(T("TAB tracking   R ricalcola   ESC", "TAB tracking   R recompute   ESC"));
    else if (engState == ENG_OFF) drawHint(T("R radio " K_UP K_DN " transp. " K_LF K_RT " sint. TAB ESC", "R radio " K_UP K_DN " transp. " K_LF K_RT " tune TAB ESC"));
    else if (!lin) drawHint(T("R sgancia radio  " K_UP K_DN " transp.  TAB  ESC", "R release radio  " K_UP K_DN " transp.  TAB  ESC"));
    else if (!linLocked) drawHint(T("INVIO aggancia  M SSB/CW  R sgancia", "ENTER lock  M SSB/CW  R release"));
    else drawHint(T("INVIO ricerca " K_LF K_RT " fine M modo R sgancia", "ENTER search " K_LF K_RT " fine M mode R release"));
}

void drawTracking(bool full) {
    if (extEnabled) { extBeginNative(); drawTrackingExt(full); }
    const Sat& s = sats[trkSat];
    int xi = trkXpIndex(trkXp);
    if (full) {
        SCR.fillScreen(TFT_BLACK);
    }
    trkHintDraw(full);
    uint32_t now = clockSet ? nowEpoch() : 0;
    if (trkPassOk && now > trkPass.los + 5) {              // passaggio finito: radio com'era, poi il prossimo
        if (engState != ENG_OFF) radioDisengage(false);
        trkComputeTrack();
    }

    sgp4lite::Look L;
    bool have = clockSet && qthOk && s.hasTle && lookAt(trkSat, nowT(), L);

    // ---- intestazione
    SCR.fillRect(0, 0, 204, 12, TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setCursor(3, 2);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.print(s.name);
    if (xi >= 0 && trkXpCount() > 1) { SCR.setTextColor(TFT_CYAN, TFT_BLACK); SCR.printf(" [%s]", xps[xi].label); }
    if (clockSet) {
        char hms[12];
        fmtHMS(now, hms, sizeof(hms));
        SCR.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
        SCR.setCursor(146, 2);
        SCR.print(hms);
    }

#if FEAT_SAT
    if (rotorPaired) {
        bool rLinked = rotorIsLinked();
        bool rThis = rLinked && rotorCalibrated && rotorTrackedSat == trkSat && trkPassOk;
        SCR.fillRect(204, 0, 36, 12, TFT_BLACK);
        SCR.setCursor(204, 2);
        if (rotorPassSent) {
            // passaggio autonomo caricato: non serve piu' il link ESP-NOW continuo, quindi
            // niente a che fare col colore rosso/verde del link - stato a parte, sempre verde.
            SCR.setTextColor(TFT_GREEN, TFT_BLACK);
            SCR.print("AUTO");
        } else {
            uint16_t rCol = !rLinked ? TFT_RED : (rThis ? TFT_GREEN : TFT_ORANGE);
            SCR.setTextColor(rCol, TFT_BLACK);
            SCR.print("ROT");
        }
    } else {
        SCR.fillRect(204, 0, 36, 12, TFT_BLACK);
    }
#endif

    if (!have) {
        SCR.fillRect(0, 14, 240, 108, TFT_BLACK);
        SCR.setTextColor(TFT_RED, TFT_BLACK);
        const char* why = !clockSet ? T("Ora non impostata", "Time not set") : (!qthOk ? T("Locatore mancante", "Locator missing") : (!s.hasTle ? T("Manca il TLE: aggiorna i dati", "TLE missing: update the data") : T("Satellite non calcolabile", "Satellite cannot be computed")));
        printFit(-1, 56, 1.25f, 234, why);
        return;
    }

    if (trkPage == 1) {                                   // ---- dettagli del passaggio
        if (!full) return;
        int y = 16;
        auto line = [&](uint16_t col, const char* t) {
            SCR.setCursor(5, y);
            SCR.setTextColor(col, TFT_BLACK);
            SCR.print(t);
            y += 11;
        };
        char b[56], h1[12], h2[12], h3[12];
        if (trkPassOk) {
            fmtHMS(trkPass.aos, h1, sizeof(h1)); fmtHMS(trkPass.tca, h2, sizeof(h2)); fmtHMS(trkPass.los, h3, sizeof(h3));
            snprintf(b, sizeof(b), "AOS %s  az %3d %s", h1, (int)trkPass.aosAz, compass(trkPass.aosAz)); line(TFT_CYAN, b);
            snprintf(b, sizeof(b), "MAX %s  el %d", h2, (int)(trkPass.maxEl + 0.5f)); line(TFT_YELLOW, b);
            snprintf(b, sizeof(b), "LOS %s  az %3d %s", h3, (int)trkPass.losAz, compass(trkPass.losAz)); line(TFT_CYAN, b);
            snprintf(b, sizeof(b), T("Durata %d min (%s)", "Length %d min (%s)"), (int)((trkPass.los - trkPass.aos + 30) / 60), timeLocal ? T("ora locale", "local time") : "UTC"); line(TFT_WHITE, b);
        } else line(TFT_ORANGE, T("Nessun passaggio nelle prossime 24 h", "No passes in the next 24 h"));
        snprintf(b, sizeof(b), T("Sotto il sat: %.1f %.1f  %d km", "Sub-sat point: %.1f %.1f  %d km"), L.lat, L.lon, (int)L.alt); line(TFT_WHITE, b);
        float a = tleAgeDays(trkSat);
        snprintf(b, sizeof(b), T("NORAD %lu  TLE di %.1f giorni", "NORAD %lu  TLE %.1f days old"), (unsigned long)s.norad, a);
        line(a > 7 ? TFT_ORANGE : TFT_WHITE, b);
        if (xi >= 0 && xps[xi].note[0]) line(TFT_LIGHTGREY, xps[xi].note);
        return;
    }

    // ---- colonna dati (sprite: niente sfarfallio)
    LovyanGFX* tg = trkSprites ? (LovyanGFX*)&textSpr : scrp;
    int ox = trkSprites ? 0 : 0, oy = trkSprites ? 0 : 14;
    if (trkSprites) textSpr.fillSprite(TFT_BLACK); else SCR.fillRect(0, 14, 132, 108, TFT_BLACK);
    bool up = L.el > 0;
    char b[40];
    tg->setTextSize(2);
    tg->setTextColor(up ? TFT_GREEN : TFT_DARKGREY);
    tg->setCursor(ox + 2, oy + 1);
    tg->printf("El%5.1f", L.el);
    tg->setCursor(ox + 2, oy + 19);
    tg->setTextColor(up ? TFT_WHITE : TFT_DARKGREY);
    tg->printf("Az%5.1f", L.az);
    tg->setTextSize(1);
    tg->setTextColor(TFT_LIGHTGREY);
    tg->setCursor(ox + 2, oy + 37);
    tg->printf("%s %dkm %+.2fkm/s", compass(L.az), (int)L.range, L.rangeRate);

    tg->setCursor(ox + 2, oy + 48);
    if (trkPassOk) {
        char d[12];
        if (now < trkPass.aos) { fmtDur((long)(trkPass.aos - now), d, sizeof(d)); tg->setTextColor(TFT_CYAN); snprintf(b, sizeof(b), T("AOS tra %s max%d", "AOS in %s max%d"), d, (int)(trkPass.maxEl + 0.5f)); }
        else { fmtDur((long)(trkPass.los - now), d, sizeof(d)); tg->setTextColor(TFT_GREEN); snprintf(b, sizeof(b), T("LOS tra %s", "LOS in %s"), d); }
        tg->print(b);
    } else { tg->setTextColor(TFT_ORANGE); tg->print(T("Nessun passaggio 24h", "No passes 24h")); }

    if (xi >= 0) {
        const Xpdr& x = xps[xi];
        double k = 1.0 - L.rangeRate / C_KMS;
        bool eng = engState == ENG_ON;
        bool scan = eng && x.type != XP_FM && !linLocked;          // ricerca dal VFO della radio
        double dnSat = (x.type == XP_FM) ? (double)x.dnLo : (scan ? scanDnSat : (double)trkDnSat);
        double upSat = trkUpFor(x, dnSat);
        double rx = dnSat * k;               // quello che si riceve a terra
        double tx = upSat / k;               // quello da trasmettere perche' arrivi giusto al satellite
        if (eng && trkRxNow > 0) { rx = trkRxNow; if (!scan || scanInBand) tx = trkTxNow; }
        char f1[16], f2[16];
        fmtMHz(rx, f1, sizeof(f1)); fmtMHz(tx, f2, sizeof(f2));
        tg->setTextSize(1.5f);
        tg->setCursor(ox + 2, oy + 60);
        tg->setTextColor(TFT_CYAN);
        tg->printf("RX %s", f1);
        tg->setCursor(ox + 2, oy + 74);
        tg->setTextColor(TFT_YELLOW);
        tg->printf("TX %s", f2);
        tg->setTextSize(1);
        tg->setCursor(ox + 2, oy + 89);
        tg->setTextColor(TFT_LIGHTGREY);
        long dRx = lround(rx - dnSat), dTx = lround(tx - upSat);
        tg->printf("Dop %+.1f/%+.1fk", dRx / 1000.0, dTx / 1000.0);
        tg->setCursor(ox + 2, oy + 99);
        if (x.type == XP_FM) {
            if (x.tone10) tg->printf(T("FM tono %.1f Hz", "FM tone %.1f Hz"), x.tone10 / 10.0);
            else tg->print(T("FM senza tono", "FM no tone"));
        } else if (scan && !scanInBand) {
            tg->setTextColor(TFT_RED);
            tg->print(T("FUORI BANDA", "OUT OF BAND"));
        } else if (scan) {
            tg->setTextColor(TFT_ORANGE);
            tg->printf(T("RICERCA %.3f", "SEARCH %.3f"), dnSat / 1e6);
        } else if (eng) {
            tg->setTextColor(TFT_GREEN);
            tg->printf(T("AGGANC. %.3f", "LOCKED %.3f"), dnSat / 1e6);
        } else {
            tg->printf("%s sat %.3f", x.type == XP_LIN ? "INV" : "N.I.", dnSat / 1e6);
        }
    }
    if (trkSprites) textSpr.pushSprite(scrp, 0, 14);

    // ---- vista polare
    if (trkSprites) {
        polarSpr.fillSprite(TFT_BLACK);
        drawPolar(polarSpr, 53, 53, 51, true, L.az, L.el);
        if (engState != ENG_OFF) {                           // radio agganciata
            uint16_t bc = engState == ENG_ON ? TFT_GREEN : TFT_YELLOW;
            polarSpr.fillRoundRect(0, 0, 22, 11, 2, bc);
            polarSpr.setTextColor(TFT_BLACK);
            polarSpr.drawString("705", 2, 2);
            if (xi >= 0 && xps[xi].type != XP_FM) {
                polarSpr.setTextColor(TFT_LIGHTGREY);
                polarSpr.drawString(linCw ? "CW" : "SSB", 0, 96);
            }
        }
        if (engState == ENG_ON && radioTx) {
            polarSpr.fillRoundRect(88, 0, 18, 11, 2, TFT_RED);
            polarSpr.setTextColor(TFT_WHITE);
            polarSpr.drawString("TX", 91, 2);
        }
        polarSpr.pushSprite(scrp, 134, 15);
    } else {
        SCR.fillRect(134, 15, 106, 106, TFT_BLACK);
        drawPolar(SCR, 187, 68, 51, true, L.az, L.el);
    }
}

// Tracking satellite - layout 320x240 per il monitor esterno
void drawTrackingExt(bool full) {
    if (!extEnabled || !extUp) return;
    const Sat& s = sats[trkSat];
    int xi = trkXpIndex(trkXp);
    sgp4lite::Look L;
    bool have = clockSet && qthOk && s.hasTle && lookAt(trkSat, nowT(), L);
    uint32_t now = clockSet ? nowEpoch() : 0;

    if (full) extLcd.fillScreen(TFT_BLACK);

    // Intestazione
    extLcd.fillRect(0, 0, 320, 22, 0x0841);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_YELLOW, 0x0841);
    extLcd.setCursor(4, 4); extLcd.print(s.name);
    if (xi >= 0 && trkXpCount() > 1) {
        extLcd.setTextColor(TFT_CYAN, 0x0841);
        extLcd.print(" ["); extLcd.print(xps[xi].label); extLcd.print("]");
    }
    if (clockSet) {
        char hms[12];
        fmtHMS(now, hms, sizeof(hms));
        extLcd.setTextColor(TFT_LIGHTGREY, 0x0841);
        extLcd.setCursor(224, 4); extLcd.print(hms);
    }

    if (!have) {
        extLcd.fillRect(0, 22, 320, 218, TFT_BLACK);
        extLcd.setTextSize(2);
        extLcd.setTextColor(TFT_RED, TFT_BLACK);
        const char* why = !clockSet ? T("Ora non impostata", "Time not set") : (!qthOk ? T("Locatore mancante", "Locator missing") : (!s.hasTle ? T("Manca il TLE: aggiorna i dati", "TLE missing: update the data") : T("Satellite non calcolabile", "Satellite cannot be computed")));
        extLcd.drawCentreString(why, 160, 110);
        return;
    }

    if (trkPage == 1) {
        // Dettagli passaggio - pagina larga
        extLcd.fillRect(0, 22, 320, 218, TFT_BLACK);
        int y = 36;
        auto line = [&](uint16_t col, const char* t) {
            extLcd.setCursor(10, y);
            extLcd.setTextColor(col, TFT_BLACK);
            extLcd.print(t);
            y += 24;
        };
        extLcd.setTextSize(2);
        char b[64], h1[12], h2[12], h3[12];
        if (trkPassOk) {
            fmtHMS(trkPass.aos, h1, sizeof(h1)); fmtHMS(trkPass.tca, h2, sizeof(h2)); fmtHMS(trkPass.los, h3, sizeof(h3));
            snprintf(b, sizeof(b), "AOS %s  az %3d %s", h1, (int)trkPass.aosAz, compass(trkPass.aosAz)); line(TFT_CYAN, b);
            snprintf(b, sizeof(b), "MAX %s  el %d", h2, (int)(trkPass.maxEl + 0.5f)); line(TFT_YELLOW, b);
            snprintf(b, sizeof(b), "LOS %s  az %3d %s", h3, (int)trkPass.losAz, compass(trkPass.losAz)); line(TFT_CYAN, b);
            snprintf(b, sizeof(b), T("Durata %d min (%s)", "Length %d min (%s)"), (int)((trkPass.los - trkPass.aos + 30) / 60), timeLocal ? T("ora locale", "local time") : "UTC"); line(TFT_WHITE, b);
        } else line(TFT_ORANGE, T("Nessun passaggio nelle prossime 24 h", "No passes in the next 24 h"));
        snprintf(b, sizeof(b), T("Sotto il sat: %.1f %.1f  %d km", "Sub-sat point: %.1f %.1f  %d km"), L.lat, L.lon, (int)L.alt); line(TFT_WHITE, b);
        float a = tleAgeDays(trkSat);
        snprintf(b, sizeof(b), T("NORAD %lu  TLE %.1fg", "NORAD %lu  TLE %.1fd"), (unsigned long)s.norad, a);
        line(a > 7 ? TFT_ORANGE : TFT_WHITE, b);
        if (xi >= 0 && xps[xi].note[0]) {
            extLcd.setTextSize(1);
            extLcd.setCursor(10, y);
            extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
            extLcd.print(xps[xi].note);
        }
        return;
    }

    // Pagina tracking: polare a sinistra, dati a destra
    extLcd.fillRect(0, 22, 320, 218, TFT_BLACK);
    drawPolar(extLcd, 100, 115, 86, true, L.az, L.el);

    // Pannello dati a destra: x da 200 a 320
    int rx = 200;
    extLcd.setTextSize(2);
    char b[32];
    extLcd.setTextColor(L.el > 0 ? TFT_GREEN : TFT_DARKGREY, TFT_BLACK);
    extLcd.setCursor(rx, 32); snprintf(b, sizeof(b), "El%+5.1f", L.el); extLcd.print(b);
    extLcd.setTextColor(L.el > 0 ? TFT_WHITE : TFT_DARKGREY, TFT_BLACK);
    extLcd.setCursor(rx, 54); snprintf(b, sizeof(b), "Az%5.1f", L.az); extLcd.print(b);
    extLcd.setTextSize(1);
    extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    extLcd.setCursor(rx, 76); extLcd.printf("%s  %dkm", compass(L.az), (int)L.range);
    extLcd.setCursor(rx, 88); extLcd.printf("%+.2f km/s", L.rangeRate);

    extLcd.setTextSize(2);
    if (trkPassOk) {
        char d[12];
        if (now < trkPass.aos) {
            fmtDur((long)(trkPass.aos - now), d, sizeof(d));
            extLcd.setTextColor(TFT_CYAN, TFT_BLACK);
            extLcd.setCursor(rx, 110); extLcd.printf("AOS");
            extLcd.setCursor(rx, 128); extLcd.print(d);
            extLcd.setTextSize(1); extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
            extLcd.setCursor(rx, 148); extLcd.printf("max %d", (int)(trkPass.maxEl + 0.5f));
            extLcd.setTextSize(2);
        } else {
            fmtDur((long)(trkPass.los - now), d, sizeof(d));
            extLcd.setTextColor(TFT_GREEN, TFT_BLACK);
            extLcd.setCursor(rx, 110); extLcd.printf("LOS");
            extLcd.setCursor(rx, 128); extLcd.print(d);
        }
    } else {
        extLcd.setTextColor(TFT_ORANGE, TFT_BLACK);
        extLcd.setCursor(rx, 110); extLcd.print("No pass");
        extLcd.setCursor(rx, 128); extLcd.print("24h");
    }

#if FEAT_SAT
    extLcd.fillRect(rx, 160, 120, 18, TFT_BLACK);
    if (rotorPaired) {
        bool rLinked = rotorIsLinked();
        bool rThis = rLinked && rotorCalibrated && rotorTrackedSat == trkSat && trkPassOk;
        uint16_t rCol = !rLinked ? TFT_RED : (rThis ? TFT_GREEN : TFT_ORANGE);
        extLcd.setTextSize(1);
        extLcd.setTextColor(rotorPassSent ? TFT_GREEN : rCol, TFT_BLACK);
        extLcd.setCursor(rx, 160);
        extLcd.print(rotorPassSent ? T("Rotore: passaggio autonomo", "Rotor: autonomous pass") : (!rLinked ? T("Rotore: LINK PERSO", "Rotor: LINK LOST") : (rThis ? T("Rotore: AGGANCIATO", "Rotor: LINKED") : T("Rotore: in attesa", "Rotor: waiting"))));
        if (rLinked) {
            extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
            extLcd.setCursor(rx, 170);
            extLcd.printf("Az%5.1f  El%5.1f", rotorRemoteAz / 10.0f, rotorRemoteEl / 10.0f);
        }
    }
#endif

    // RX / TX e Doppler in basso (riga larga)
    if (xi >= 0) {
        const Xpdr& x = xps[xi];
        double k = 1.0 - L.rangeRate / C_KMS;
        bool eng = engState == ENG_ON;
        bool scan = eng && x.type != XP_FM && !linLocked;
        double dnSat = (x.type == XP_FM) ? (double)x.dnLo : (scan ? scanDnSat : (double)trkDnSat);
        double upSat = trkUpFor(x, dnSat);
        double rxF = dnSat * k;
        double txF = upSat / k;
        if (eng && trkRxNow > 0) { rxF = trkRxNow; if (!scan || scanInBand) txF = trkTxNow; }
        char f1[16], f2[16];
        fmtMHz(rxF, f1, sizeof(f1)); fmtMHz(txF, f2, sizeof(f2));

        extLcd.fillRect(0, 180, 320, 48, TFT_BLACK);
        extLcd.setTextSize(2);
        extLcd.setTextColor(TFT_CYAN, TFT_BLACK);
        extLcd.setCursor(4, 184); extLcd.printf("RX %s", f1);
        extLcd.setTextColor(TFT_YELLOW, TFT_BLACK);
        extLcd.setCursor(4, 204); extLcd.printf("TX %s", f2);

        extLcd.setTextSize(1);
        extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
        long dRx = lround(rxF - dnSat), dTx = lround(txF - upSat);
        extLcd.setCursor(200, 188); extLcd.printf("Dop RX %+.1fk", dRx / 1000.0);
        extLcd.setCursor(200, 208); extLcd.printf("Dop TX %+.1fk", dTx / 1000.0);

        // Stato aggancio - in basso
        extLcd.fillRect(0, 228, 320, 12, TFT_BLACK);
        extLcd.setTextSize(1);
        if (x.type == XP_FM) {
            extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
            extLcd.setCursor(4, 230);
            if (x.tone10) extLcd.printf(T("FM  tono %.1f Hz", "FM  tone %.1f Hz"), x.tone10 / 10.0);
            else extLcd.print(T("FM senza tono", "FM no tone"));
        } else if (scan && !scanInBand) {
            extLcd.setTextColor(TFT_RED, TFT_BLACK); extLcd.setCursor(4, 230); extLcd.print(T("FUORI BANDA", "OUT OF BAND"));
        } else if (scan) {
            extLcd.setTextColor(TFT_ORANGE, TFT_BLACK); extLcd.setCursor(4, 230); extLcd.printf(T("Ricerca %.4f", "Search %.4f"), dnSat / 1e6);
        } else if (eng) {
            extLcd.setTextColor(TFT_GREEN, TFT_BLACK); extLcd.setCursor(4, 230); extLcd.printf(T("Agganciato %s", "Locked %s"), linCw ? "CW" : "SSB");
        } else {
            extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK); extLcd.setCursor(4, 230); extLcd.printf("%s satellite %.4f", x.type == XP_LIN ? "INV" : "N.I.", dnSat / 1e6);
        }
        if (eng && radioTx) {
            extLcd.fillRoundRect(272, 226, 44, 14, 3, TFT_RED);
            extLcd.setTextColor(TFT_WHITE, TFT_RED);
            extLcd.setCursor(286, 229); extLcd.print("TX");
        } else if (eng) {
            extLcd.drawRoundRect(272, 226, 44, 14, 3, TFT_DARKGREY);
            extLcd.setTextColor(TFT_DARKGREY, TFT_BLACK);
            extLcd.setCursor(286, 229); extLcd.print("RX");
        }
    }
}


void handleTrackingInput() {
    auto& kb = M5Cardputer.Keyboard;
    int d = keyRepeatDir();
    int xi = trkXpIndex(trkXp);
    bool lin = xi >= 0 && xps[xi].type != XP_FM;
    if (d != 0 && trkPage == 0 && lin) {
        if (engState == ENG_OFF) {                             // senza radio: 1 kHz per passo
            long v = (long)trkDnSat + d * 1000L;
            trkDnSat = (uint32_t)constrain(v, (long)xps[xi].dnLo, (long)xps[xi].dnHi);
        } else if (linLocked) {                                // agganciato: ritocco fine, 50 Hz per passo
            long v = (long)trkDnSat + d * 50L;
            trkDnSat = (uint32_t)constrain(v, (long)xps[xi].dnLo, (long)xps[xi].dnHi);
        }
        drawTracking(false);
        trkLastDraw = millis();
    }
    if (!(kb.isChange() && kb.isPressed())) return;
    if (escPressed()) { leaveTracking(); return; }
    if (kb.keysState().tab) { trkPage = 1 - trkPage; needsRedraw = true; return; }
    bool keyR = kb.isKeyPressed('r') || kb.isKeyPressed('R');
    if (trkPage == 1) { if (keyR) { trkComputeTrack(); needsRedraw = true; } return; }
    if (keyR) {                                                // aggancia / sgancia la radio
        if (engState == ENG_OFF) radioEngageRequest();
        else radioDisengage(false);
        drawTracking(false);
        return;
    }
    if (kb.isKeyPressed(KEY_ENTER) && lin && engState == ENG_ON) {
        if (linLocked) { linLocked = false; radioSetMsg(T("Ricerca: usa il VFO della radio", "Search: use the radio VFO"), TFT_ORANGE); }
        else if (rxReadOk && scanInBand) {
            trkDnSat = (uint32_t)lround(scanDnSat);           // da qui le frequenze le corregge il Cardputer
            lastSetRx = rxRead;
            linLocked = true;
            radioSetMsg(T("Agganciato: non toccare il VFO", "Locked: do not touch the VFO"), TFT_GREEN);
        } else radioSetMsg(T("Fuori dal transponder: non aggancio", "Outside the transponder: no lock"), TFT_RED);
        drawTracking(false);
        return;
    }
    if ((kb.isKeyPressed('m') || kb.isKeyPressed('M')) && lin) {
        linCw = !linCw;
        radioSetLinModes();
        drawTracking(false);
        return;
    }
    int n = trkXpCount();
    if (n > 1 && (navPrev(false) || navNext(false))) {
        trkXp = (trkXp + (navNext(false) ? 1 : n - 1)) % n;
        trkResetTuning();
        radioReconfigure();
        needsRedraw = true;
    } else if (kb.isKeyPressed(' ') && !(engState != ENG_OFF && lin && !linLocked)) {
        trkResetTuning();                              // torna al centro del transponder
        needsRedraw = true;
    }
#if FEAT_SAT
    // Rotore: T/P funzionano anche da QUI, la schermata su cui si resta normalmente
    // durante un passaggio (vista polare + Doppler) - prima erano raggiungibili solo
    // dalla schermata dedicata ROTORE (SAT MENU), che non si visita mai in questo flusso.
    if (kb.isKeyPressed('t') && rotorPaired && !rotorPassSent && trkSat >= 0 && trkPassOk) {
        if (rotorSendPass()) radioSetMsg(T("Passaggio inviato al rotore (autonomo)", "Pass sent to the rotor (autonomous)"), TFT_GREEN);
        else radioSetMsg(!rotorCalibrated ? T("Rotore non calibrato per questo passaggio", "Rotor not calibrated for this pass") : T("Passaggio troppo breve/invalido", "Pass too short/invalid"), TFT_RED);
        drawTracking(false);
    }
    if (kb.isKeyPressed('p') && rotorPaired) {
        rotorSendStopPark();
        radioSetMsg(T("STOP/PARK rotore", "STOP/PARK rotor"), TFT_ORANGE);
        drawTracking(false);
    }
#endif
}

// =====================================================================
//  AGGIORNAMENTO DATI (TLE da CelesTrak, riserva AMSAT)
// =====================================================================
struct TleRec { uint32_t norad; char l1[70]; char l2[70]; bool found; };
static TleRec* tleRecs = nullptr;
static int tleRecN = 0;
static char tlePrev[80];

static void tleOnLine(const char* line) {
    if (line[0] == '2' && line[1] == ' ' && tlePrev[0] == '1' && tlePrev[1] == ' ' && strlen(line) >= 69 && strlen(tlePrev) >= 69) {
        uint32_t n = (uint32_t)atol(tlePrev + 2);
        for (int i = 0; i < tleRecN; i++) {
            if (tleRecs[i].norad != n || tleRecs[i].found) continue;
            sgp4lite::Elements e;
            if (!sgp4lite::parseTLE(tlePrev, line, e)) break;
            memcpy(tleRecs[i].l1, tlePrev, 69); tleRecs[i].l1[69] = 0;
            memcpy(tleRecs[i].l2, line, 69); tleRecs[i].l2[69] = 0;
            tleRecs[i].found = true;
        }
    }
    strncpy(tlePrev, line, sizeof(tlePrev) - 1);
    tlePrev[sizeof(tlePrev) - 1] = 0;
}

static void showStatus(const String& msg, uint16_t color) {
    syncStatus = msg;
    syncStatusColor = color;
    SCR.fillRect(0, 102, 240, 12, TFT_BLACK);
    SCR.setCursor(10, 104);
    SCR.setTextSize(1);
    SCR.setTextColor(color, TFT_BLACK);
    SCR.print(msg);
}

// Scarica un testo riga per riga. Ritorna le righe lette, -1 errore di rete, -2 annullato, -codice HTTP
static int fetchLines(const char* url, void (*onLine)(const char*)) {
    WiFiClientSecure cli;
    cli.setInsecure();                                  // solo dati pubblici
    HTTPClient http;
    http.setConnectTimeout(10000);
    http.setTimeout(10000);
    http.useHTTP10(true);
    http.setReuse(false);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setUserAgent("OLR-Suite/" APP_VERSION " (M5Cardputer)");
    if (!http.begin(cli, url)) return -1;
    int code = http.GET();
    if (code != 200) { http.end(); return code > 0 ? -code : -1; }
    WiFiClient* st = http.getStreamPtr();
    char line[96];
    int ll = 0, lines = 0, result = 0;
    uint8_t buf[256];
    unsigned long last = millis();
    while (http.connected() || st->available()) {
        M5Cardputer.update(); uiPresentTick();
        auto& kb = M5Cardputer.Keyboard;
        if (kb.isChange() && kb.isPressed() && escPressed()) { result = -2; break; }
        int av = st->available();
        if (av <= 0) {
            if (millis() - last > 10000) break;
            delay(5);
            continue;
        }
        int n = st->readBytes(buf, av > (int)sizeof(buf) ? sizeof(buf) : av);
        last = millis();
        for (int i = 0; i < n; i++) {
            char c = (char)buf[i];
            if (c == '\n') {
                while (ll > 0 && (line[ll - 1] == '\r' || line[ll - 1] == ' ')) ll--;
                line[ll] = 0;
                onLine(line);
                lines++;
                ll = 0;
            } else if (ll < (int)sizeof(line) - 1) line[ll++] = c;
        }
    }
    if (ll > 0 && result == 0) { line[ll] = 0; onLine(line); lines++; }
    http.end();
    return result < 0 ? result : lines;
}

static int wifiConnectBest(void (*show)(const String&, uint16_t));
static void ntpApply(time_t now);
static bool syncAborted();


// Collega il WiFi, sincronizza l'ora e scarica i TLE.
// boot = true: avvio automatico (nessun messaggio se non c'e' una rete nota; i TLE si riscaricano
// solo se hanno piu' di 2 ore, per rispetto dei server di CelesTrak che bloccano chi scarica troppo spesso)
static void updateAll(ShowFn show, bool boot) {
    bgSyncCancel();
    // radio collegata: nel modo "stessa rete" internet c'e' gia', nel modo AP no
    bool shareWifi = radioUsesWifi() && radioCfg.mode == icom705::MODE_NET && WiFi.status() == WL_CONNECTED;
    if (radioUsesWifi() && !shareWifi) { show(T("Radio collegata (AP): niente internet", "Radio connected (AP): no internet"), TFT_ORANGE); return; }
    int wr = shareWifi ? 0 : wifiConnectBest(show);
    if (wr < 0) {
        WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
        if (wr == -1) show(boot ? "" : T("Nessuna rete: aggiungi WiFi", "No network: add a WiFi"), TFT_RED);
        else if (wr == -2) show(T("Annullato", "Cancelled"), TFT_ORANGE);
        else if (wr == -3) show(boot ? T("Nessuna rete nota: dati dalla SD", "No known network: data from SD") : T("Nessuna rete nota qui vicino", "No known network nearby"), boot ? TFT_LIGHTGREY : TFT_RED);
        else show(T("WiFi non connesso (password?)", "WiFi not connected (password?)"), TFT_RED);
        return;
    }
    // ---- ora esatta (serve anche per sapere quanto sono vecchi i TLE)
    if ((autoSyncTime && !clockSynced) || !clockSet) {
        show(T("Sincronizzo l'ora (NTP)...", "Syncing time (NTP)..."), TFT_YELLOW);
        configTime(0, 0, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
        unsigned long t0 = millis();
        time_t tn = 0;
        while (millis() - t0 < 8000) {
            tn = time(nullptr);
            if (tn > 1700000000L && millis() - t0 > 1500) break;
            if (syncAborted()) break;
            delay(100);
        }
        if (tn > 1700000000L) ntpApply(tn);
    }
    if (!sdOk) { if (!shareWifi) { WiFi.disconnect(true); WiFi.mode(WIFI_OFF); } show(T("SD assente: TLE non salvabili", "No SD card: TLE cannot be saved"), TFT_RED); return; }
    if (boot && clockSet && tleDownloaded > 0 && nowEpoch() >= tleDownloaded && nowEpoch() - tleDownloaded < 7200) {
        bool all = true;
        for (int i = 0; i < nSats; i++) if (!sats[i].hasTle) all = false;
        if (all) {
            if (!shareWifi) { WiFi.disconnect(true); WiFi.mode(WIFI_OFF); }
            show(clockSynced ? T("Ora sincronizzata, TLE recenti", "Time synced, TLE up to date") : T("TLE recenti", "TLE up to date"), TFT_GREEN);
            return;
        }
    }

    tleRecN = nSats;
    if (tleRecN > 0 && sats[tleRecN - 1].norad == DEMO_NORAD) tleRecN--;     // il DEMO e' sempre ultimo e non ha TLE da scaricare
    tleRecs = (TleRec*)calloc(tleRecN > 0 ? tleRecN : 1, sizeof(TleRec));
    if (!tleRecs) { show(T("Memoria insufficiente", "Not enough memory"), TFT_RED); if (!shareWifi) { WiFi.disconnect(true); WiFi.mode(WIFI_OFF); } return; }
    for (int i = 0; i < tleRecN; i++) tleRecs[i].norad = sats[i].norad;

    // Test diagnostico: un sito HTTPS generico e sicuramente affidabile, per capire se il problema
    // e' specifico di celestrak/pota/sota/contest o se e' un problema generale di TLS su questo dispositivo
    {
        show(T("Test HTTPS generico...", "Generic HTTPS test..."), TFT_YELLOW);
        M5Cardputer.update(); uiPresentTick();          // forza il disegno subito: se la connessione fallisce
                                                         // all'istante, il messaggio altrimenti non si vede mai
        tlePrev[0] = 0;
        int tr = fetchLines("https://example.com/", tleOnLine);
        char tb[64];
        snprintf(tb, sizeof(tb), T("Test generico: %d heap:%u", "Generic test: %d heap:%u"), tr, (unsigned)ESP.getFreeHeap());
        show(tb, tr >= 0 ? TFT_GREEN : TFT_RED);
        unsigned long tShowT0 = millis();
        while (millis() - tShowT0 < 3000) { M5Cardputer.update(); uiPresentTick(); delay(10); }
    }

    show(T("Scarico TLE (CelesTrak)...", "Downloading TLE (CelesTrak)..."), TFT_YELLOW);
    tlePrev[0] = 0;
    int r = fetchLines("https://celestrak.org/NORAD/elements/gp.php?GROUP=amateur&FORMAT=tle", tleOnLine);
    bool aborted = (r == -2);
    int missing = 0;
    for (int i = 0; i < tleRecN; i++) if (!tleRecs[i].found) missing++;
    // quelli non presenti nel gruppo "amateur": uno per uno
    for (int i = 0; i < tleRecN && !aborted && missing > 0 && missing <= 6 && r >= 0; i++) {
        if (tleRecs[i].found) continue;
        char url[96];
        snprintf(url, sizeof(url), "https://celestrak.org/NORAD/elements/gp.php?CATNR=%lu&FORMAT=tle", (unsigned long)tleRecs[i].norad);
        show(String(T("Scarico TLE ", "Downloading TLE ")) + sats[i].name + "...", TFT_YELLOW);
        tlePrev[0] = 0;
        if (fetchLines(url, tleOnLine) == -2) aborted = true;
    }
    missing = 0;
    for (int i = 0; i < tleRecN; i++) if (!tleRecs[i].found) missing++;
    if (!aborted && missing > 0) {                      // riserva: elenco AMSAT
        show(T("Scarico TLE (AMSAT)...", "Downloading TLE (AMSAT)..."), TFT_YELLOW);
        tlePrev[0] = 0;
        if (fetchLines("https://www.amsat.org/tle/current/nasabare.txt", tleOnLine) == -2) aborted = true;
    }

    time_t tnow = time(nullptr);
    if (!clockSynced && tnow > 1700000000L && (autoSyncTime || !clockSet)) ntpApply(tnow);
    if (!shareWifi) { WiFi.disconnect(true); WiFi.mode(WIFI_OFF); }

    int found = 0;
    for (int i = 0; i < tleRecN; i++) if (tleRecs[i].found) found++;
    if (aborted) show(T("Annullato", "Cancelled"), TFT_ORANGE);
    else if (found == 0) { char hb[48]; snprintf(hb, sizeof(hb), T("Nessun TLE (rete?) heap:%u", "No TLE (network?) heap:%u"), (unsigned)ESP.getFreeHeap()); show(hb, TFT_RED); }
    else {
        if (!SD.exists(DIR_705)) SD.mkdir(DIR_705);   // mancava: se la cartella non c'e' (es. dopo aver formattato la SD) la scrittura falliva
        File f = SD.open(TLE_TMP, FILE_WRITE);
        bool ok = (bool)f;
        if (ok) {
            for (int i = 0; i < tleRecN; i++) {
                if (!tleRecs[i].found) continue;
                f.printf("%s\n%s\n%s\n", sats[i].name, tleRecs[i].l1, tleRecs[i].l2);
            }
            f.close();
            SD.remove(TLE_FILE);
            ok = SD.rename(TLE_TMP, TLE_FILE);
        }
        if (!ok) show(T("Errore di scrittura su SD", "SD write error"), TFT_RED);
        else {
            if (clockSet) tleDownloaded = nowEpoch();
            saveConfigToSD();
            loadTle();
            char m[48];
            if (found == tleRecN) snprintf(m, sizeof(m), T("TLE aggiornati: %d satelliti", "TLE updated: %d satellites"), found);
            else snprintf(m, sizeof(m), T("TLE: %d su %d (alcuni non trovati)", "TLE: %d of %d (some not found)"), found, tleRecN);
            show(m, found == tleRecN ? TFT_GREEN : TFT_ORANGE);
        }
    }
    free(tleRecs);
    tleRecs = nullptr;
    tleRecN = 0;
}

void updateSatData() { updateAll(showStatus, false); }

// all'avvio, con i messaggi in fondo allo splash; se i TLE sono recenti non si collega nemmeno
static void splashShowMsg(const String& m, uint16_t c) { drawSplashStatus(m.c_str(), c); }
void satBootUpdate() {
    if (clockSet && tleDownloaded > 0 && nowEpoch() >= tleDownloaded && nowEpoch() - tleDownloaded < 7200) {
        bool all = true;
        for (int i = 0; i < nSats; i++) if (!sats[i].hasTle) all = false;
        if (all) return;
    }
    drawSplashStatus(T("Ricerca reti... (ESC salta)", "Scanning networks... (ESC skip)"), TFT_YELLOW);
    updateAll(splashShowMsg, true);
    delay(1200);                                  // il tempo di leggere l'esito
}

// =====================================================================
//  RADIO IC-705: impostazioni del collegamento e prova
// =====================================================================
static bool radioOn() { return radioType == RT_QMX ? (qmx::busy() || qmx::ready()) : (icom705::busy() || icom705::ready()); }
// la radio occupa il WiFi del Cardputer (non con il cavo USB)
static bool radioUsesWifi() { return radioType == RT_IC705 && radioOn() && radioCfg.mode != icom705::MODE_USB; }

static const char* const radioModeNamesIt[3] = {"AP del 705", "Stessa rete", "Cavo USB"};
static const char* const radioModeNamesEn[3] = {"705 AP", "Same network", "USB cable"};
#define radioModeNames I18N_ARR(radioModeNames)   // v2.9

static void radioSetMsg(const String& m, uint16_t col);
static const char* civModeName(int m) {
    switch (m) {
    case 0x00: return "LSB"; case 0x01: return "USB"; case 0x02: return "AM"; case 0x03: return "CW";
    case 0x04: return "RTTY"; case 0x05: return "FM"; case 0x06: return "WFM"; case 0x07: return "CW-R";
    case 0x08: return "RTTY-R"; case 0x17: return "DV";
    default: return "";
    }
}

static void civSend(uint8_t cmd, const uint8_t* data, int n) {
    uint8_t f[24];
    int k = 0;
    f[k++] = 0xFE; f[k++] = 0xFE; f[k++] = civAddr; f[k++] = 0xE0; f[k++] = cmd;
    for (int i = 0; i < n && k < 22; i++) f[k++] = data[i];
    f[k++] = 0xFD;
    icom705::sendCiv(f, k);
}

// =====================================================================
//  CI-V: coda dei comandi. Si manda un comando alla volta e si aspetta
//  la risposta della radio (FB = ok, FA = rifiutato, oppure il dato letto).
// =====================================================================
static uint32_t bcdToU(const uint8_t* d, int n) {          // frequenze: BCD, prima la cifra meno significativa
    uint32_t f = 0, mul = 1;
    for (int k = 0; k < n; k++) {
        f += (uint32_t)(d[k] & 0x0F) * mul; mul *= 10;
        f += (uint32_t)(d[k] >> 4) * mul; mul *= 10;
    }
    return f;
}
static void uToBcd(uint32_t f, uint8_t* d) {
    for (int k = 0; k < 5; k++) { uint8_t lo = f % 10; f /= 10; uint8_t hi = f % 10; f /= 10; d[k] = (uint8_t)((hi << 4) | lo); }
}
static uint16_t toneFromBcd(const uint8_t* d) {             // toni: 3 byte BCD, 00 06 70 = 67.0 Hz
    uint32_t v = 0;
    for (int k = 0; k < 3; k++) v = v * 100 + (d[k] >> 4) * 10 + (d[k] & 0x0F);
    return (uint16_t)v;
}
static void toneToBcd(uint16_t t, uint8_t* d) {
    uint32_t v = t;
    for (int k = 2; k >= 0; k--) { uint8_t x = v % 100; v /= 100; d[k] = (uint8_t)(((x / 10) << 4) | (x % 10)); }
}

enum { T_ACK, T_SOFT, T_XCHG, T_POLL, T_RD_F, T_RD_M, T_RD_TON, T_RD_TSQ, T_RD_TF, T_RD_SF, T_RD_SPLIT, T_RD_TX, T_MARK };
enum { M_SNAP2 = 1, M_SNAP3, M_ENG2, M_ENGAGED, M_DOP, M_REST2, M_REST3, M_RESTDONE };
struct CivJob { uint8_t tag, slot, n; uint8_t b[12]; };
static const int CQN = 48;
static CivJob cq[CQN];
static int cqH = 0, cqT = 0;
static bool cqBusy = false;
static unsigned long cqSentMs = 0;
static CivJob cqCur;
static int cqFails = 0;                     // comandi rifiutati o senza risposta nel lavoro in corso
static bool xchgOk = false;                 // esito dell'ultimo scambio VFO A/B

// ===== Dispatcher radio: ponte verso il driver attivo =====
static bool radioTuneAvailable() {
    if (radioType == RT_QMX) return qmx::ready();
    return icom705::ready() && radioLastReply != 0 && (millis() - radioLastReply) < 4000;
}

// Frequenza del QSO nel Log: se una radio e' collegata e pronta, il campo segue il VFO
// della radio invece di essere digitato a mano. Senza radio collegata, resta manuale
// come prima. Disponibile anche nelle build senza FEAT_RADIO (ritorna sempre "niente radio").
#if FEAT_RADIO
static bool logFreqFromRadio() { return radioTuneAvailable(); }
static uint32_t logRadioFreqHz() { return (radioType == RT_QMX) ? qmx::g_freq : (uint32_t)radioFreq; }
#else
static bool logFreqFromRadio() { return false; }
static uint32_t logRadioFreqHz() { return 0; }
#endif

// Modi: codici CI-V (IC-705 nativo), convertiti al Kenwood se radio = QMX
static uint8_t civModeFromCat(const char* mode) {
    if (!strcmp(mode, "CW")) return 0x03;
    if (!strcmp(mode, "SSB")) return 0x01;        // default USB
    if (!strcmp(mode, "LSB")) return 0x00;
    if (!strcmp(mode, "USB")) return 0x01;
    if (!strcmp(mode, "AM")) return 0x02;
    if (!strcmp(mode, "FM")) return 0x05;
    if (!strcmp(mode, "RTTY")) return 0x04;
    if (!strcmp(mode, "DIGI")) return 0x01;       // DIGI -> USB
    return 0x01;
}

// Per SSB sotto 10 MHz si usa LSB, sopra USB
static uint8_t civModeAuto(const char* mode, uint32_t hz) {
    if (!strcmp(mode, "SSB")) return hz < 10000000 ? 0x00 : 0x01;
    return civModeFromCat(mode);
}

static void radioTuneTo(uint32_t hz, const char* modeStr) {
    uint8_t m = civModeAuto(modeStr, hz);
    if (radioType == RT_QMX) {
        qmx::setFreq(hz);
        qmx::setMode(m);
    } else {
        qSetMode(true, m, 0, 1);
        qSetFreq(true, hz);
    }
    radioSetMsg(T("Sintonizzato", "Tuned"), TFT_GREEN);
}

static VfoSnap ver[2];                      // rilettura dopo il ripristino
static RadioSnap snapTmp;
static bool snapRunning = false, engageAfterSnap = false, stopAfterRestore = false, stopWhenIdle = false;
static unsigned long dopLastMs = 0;

static bool cqEmpty() { return cqH == cqT; }
static void cqClear() { cqH = cqT = 0; }
static void cqPush(uint8_t tag, uint8_t slot, uint8_t cmd, const uint8_t* d, int n) {
    int nx = (cqT + 1) % CQN;
    if (nx == cqH) return;                  // coda piena (non dovrebbe succedere)
    CivJob& j = cq[cqT];
    j.tag = tag; j.slot = slot; j.n = 0;
    if (tag != T_MARK) {
        if (n > 11) n = 11;
        j.b[0] = cmd;
        for (int i = 0; i < n; i++) j.b[1 + i] = d[i];
        j.n = (uint8_t)(1 + n);
    }
    cqT = nx;
}
static void q0(uint8_t tag, uint8_t slot, uint8_t cmd) { cqPush(tag, slot, cmd, nullptr, 0); }
static void q1(uint8_t tag, uint8_t slot, uint8_t cmd, uint8_t a) { cqPush(tag, slot, cmd, &a, 1); }
static void q2(uint8_t tag, uint8_t slot, uint8_t cmd, uint8_t a, uint8_t b) { uint8_t d[2] = {a, b}; cqPush(tag, slot, cmd, d, 2); }
static void qMark(uint8_t m) { cqPush(T_MARK, m, 0, nullptr, 0); }
static void qSetFreq(bool sel, uint32_t f) { uint8_t d[6]; d[0] = sel ? 0 : 1; uToBcd(f, d + 1); cqPush(T_ACK, 0, 0x25, d, 6); }
static void qSetMode(bool sel, uint8_t mode, uint8_t data, uint8_t fil) {
    uint8_t d[4] = {(uint8_t)(sel ? 0 : 1), mode, data, fil};
    cqPush(T_ACK, 0, 0x26, d, 4);
}
static void qSetTone(uint8_t tag, bool tsql, uint16_t t) { uint8_t d[4]; d[0] = tsql ? 1 : 0; toneToBcd(t, d + 1); cqPush(tag, 0, 0x1B, d, 4); }
static void qReadVfoTones(uint8_t slot) {
    q1(T_RD_TON, slot, 0x16, 0x42); q1(T_RD_TSQ, slot, 0x16, 0x43);
    q1(T_RD_TF, slot, 0x1B, 0x00);  q1(T_RD_SF, slot, 0x1B, 0x01);
}
static void qXchg() { xchgOk = false; q1(T_XCHG, 0, 0x07, 0xB0); }      // scambio dei VFO A/B

static void radioSetMsg(const String& m, uint16_t col) { radioMsg = m; radioMsgCol = col; radioMsgMs = millis(); }
static bool radioMsgRecent() { return radioMsgMs && millis() - radioMsgMs < 8000; }

// ---------------------------------------------------------------------
//  Punto di ripristino sulla SD
// ---------------------------------------------------------------------
static void saveSnap() {
    if (!sdOk) return;
    SD.remove(RESTORE_FILE);
    File f = SD.open(RESTORE_FILE, FILE_WRITE);
    if (!f) return;
    f.println("# 705-Sat: punto di ripristino della radio");
    f.println("# DIRTY=1: la radio e' stata modificata e non ancora ripristinata");
    f.printf("DIRTY=%d\nTIME=%lu\nSPLIT=%d\nHSPLIT=%d\n", snap.dirty ? 1 : 0, (unsigned long)snap.time, snap.split, snap.haveSplit ? 1 : 0);
    for (int i = 0; i < 2; i++) {
        const VfoSnap& v = snap.v[i];
        const char* p = i ? "U" : "S";              // S = VFO selezionato (ricezione), U = l'altro
        f.printf("%s_HAVE=%d\n%s_F=%lu\n%s_MODE=%d\n%s_DATA=%d\n%s_FIL=%d\n", p, v.have, p, (unsigned long)v.f, p, v.mode, p, v.data, p, v.fil);
        f.printf("%s_TON=%d\n%s_TSQ=%d\n%s_TF=%d\n%s_SF=%d\n", p, v.toneOn, p, v.tsqlOn, p, v.tone, p, v.tsql);
    }
    f.close();
}

static void loadSnap() {
    memset(&snap, 0, sizeof(snap));
    if (!sdOk) return;
    File f = SD.open(RESTORE_FILE);
    if (!f) return;
    while (f.available()) {
        String l = f.readStringUntil('\n');
        l.trim();
        int e = l.indexOf('=');
        if (e < 0 || l[0] == '#') continue;
        String k = l.substring(0, e);
        long v = l.substring(e + 1).toInt();
        if (k == "DIRTY") snap.dirty = v != 0;
        else if (k == "TIME") snap.time = (uint32_t)v;
        else if (k == "SPLIT") snap.split = (uint8_t)v;
        else if (k == "HSPLIT") snap.haveSplit = v != 0;
        else if (k.length() > 2 && k[1] == '_') {
            VfoSnap& s = snap.v[k[0] == 'U' ? 1 : 0];
            String n = k.substring(2);
            if (n == "HAVE") s.have = (uint8_t)v;
            else if (n == "F") s.f = (uint32_t)v;
            else if (n == "MODE") s.mode = (uint8_t)v;
            else if (n == "DATA") s.data = (uint8_t)v;
            else if (n == "FIL") s.fil = (uint8_t)v;
            else if (n == "TON") s.toneOn = (uint8_t)v;
            else if (n == "TSQ") s.tsqlOn = (uint8_t)v;
            else if (n == "TF") s.tone = (uint16_t)v;
            else if (n == "SF") s.tsql = (uint16_t)v;
        }
    }
    f.close();
    snap.valid = (snap.v[0].have & (H_F | H_M)) == (H_F | H_M);
}

static void fmtSnapTime(char* b, size_t n) {
    if (!snap.time) { snprintf(b, n, "--/-- --:--"); return; }
    int64_t e = (int64_t)snap.time + (timeLocal ? (int64_t)utcOffsetMin * 60 : 0);
    if (e < 0) e = 0;
    int Y, M, D, h, mi, s;
    fromEpoch((uint32_t)e, Y, M, D, h, mi, s);
    snprintf(b, n, "%02d/%02d %02d:%02d", D, M, h, mi);
}

// ---------------------------------------------------------------------
//  Risposte della radio
// ---------------------------------------------------------------------
static VfoSnap* slotV(uint8_t s) {
    if (s <= 1) return &snapTmp.v[s];
    if (s == 3 || s == 4) return &ver[s - 3];
    return nullptr;
}

static void civReply(uint8_t cmd, const uint8_t* d, int dn) {
    const CivJob& j = cqCur;
    if (cmd == 0xFA) {
        if (j.tag != T_SOFT && j.tag != T_POLL) cqFails++;
        if (j.tag == T_XCHG) xchgOk = false;
        return;
    }
    if (cmd == 0xFB) { if (j.tag == T_XCHG) xchgOk = true; return; }
    VfoSnap* v = slotV(j.slot);
    switch (j.tag) {
    case T_RD_F:
        if (cmd == 0x25 && dn >= 6) {
            uint32_t f = bcdToU(d + 1, 5);
            if (j.slot == 2) { rxRead = f; rxReadOk = true; radioFreq = f; }
            else if (v) { v->f = f; v->have |= H_F; }
        }
        break;
    case T_RD_M:   if (cmd == 0x26 && dn >= 4 && v) { v->mode = d[1]; v->data = d[2]; v->fil = d[3]; v->have |= H_M; } break;
    case T_RD_TON: if (cmd == 0x16 && dn >= 2 && v) { v->toneOn = d[1]; v->have |= H_TON; } break;
    case T_RD_TSQ: if (cmd == 0x16 && dn >= 2 && v) { v->tsqlOn = d[1]; v->have |= H_TSQ; } break;
    case T_RD_TF:  if (cmd == 0x1B && dn >= 4 && v) { v->tone = toneFromBcd(d + 1); v->have |= H_TF; } break;
    case T_RD_SF:  if (cmd == 0x1B && dn >= 4 && v) { v->tsql = toneFromBcd(d + 1); v->have |= H_SF; } break;
    case T_RD_SPLIT: if (cmd == 0x0F && dn >= 1) { snapTmp.split = d[0]; snapTmp.haveSplit = true; } break;
    case T_RD_TX:  if (cmd == 0x1C && dn >= 2) { radioTx = d[1] != 0; txKnown = true; } break;
    default: break;
    }
}

// Legge tutti i messaggi CI-V arrivati dalla radio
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
            radioLastReply = millis();
            if ((cmd == 0x03 || cmd == 0x00) && dn >= 5) radioFreq = bcdToU(d, 5);
            else if ((cmd == 0x04 || cmd == 0x01) && dn >= 1) radioModeCode = d[0];
            // risposta al comando in corso (i messaggi spontanei arrivano all'indirizzo 00)
            if (to == 0xE0 && cqBusy && (cmd == 0xFB || cmd == 0xFA || cmd == cqCur.b[0])) {
                civReply(cmd, d, dn);
                cqBusy = false;
            }
        }
        i = e + 1;
    }
}

static void civMarker(uint8_t m);

static void cqPump() {
    if (cqBusy && millis() - cqSentMs > 350) {               // nessuna risposta
        if (cqCur.tag != T_SOFT && cqCur.tag != T_POLL) cqFails++;
        if (cqCur.tag == T_XCHG) xchgOk = false;
        if (cqCur.tag == T_RD_TX) txKnown = false;
        cqBusy = false;
    }
    int guard = 0;
    while (!cqBusy && !cqEmpty() && guard++ < 8) {
        cqCur = cq[cqH];
        cqH = (cqH + 1) % CQN;
        if (cqCur.tag == T_MARK) { civMarker(cqCur.slot); continue; }
        civSend(cqCur.b[0], cqCur.b + 1, cqCur.n - 1);
        cqBusy = true;
        cqSentMs = millis();
    }
}

// ---------------------------------------------------------------------
//  Fotografia della radio (punto di ripristino)
//  VFO selezionato e l'altro: frequenza, modo, DATA, filtro, toni; split.
//  Per leggere i toni dell'altro VFO si scambiano A/B due volte.
// ---------------------------------------------------------------------
static void engageStart();

static void snapStart(bool thenEngage) {
    memset(&snapTmp, 0, sizeof(snapTmp));
    cqFails = 0;
    snapRunning = true;
    engageAfterSnap = thenEngage;
    q0(T_RD_SPLIT, 0, 0x0F);
    q1(T_RD_F, 0, 0x25, 0x00); q1(T_RD_M, 0, 0x26, 0x00); qReadVfoTones(0);
    q1(T_RD_F, 1, 0x25, 0x01); q1(T_RD_M, 1, 0x26, 0x01);
    qXchg();
    qMark(M_SNAP2);
}

static void snapFinish(bool swapped) {
    snapRunning = false;
    snapTmp.valid = (snapTmp.v[0].have & (H_F | H_M)) == (H_F | H_M);
    snapTmp.time = clockSet ? nowEpoch() : 0;
    if (!snapTmp.valid) {
        engageAfterSnap = false;
        radioSetMsg(T("Punto di ripristino NON salvato", "Restore point NOT saved"), TFT_ORANGE);
        return;
    }
    snapTmp.dirty = swapped;                                 // VFO rimasti scambiati: da ripristinare
    snap = snapTmp;
    saveSnap();
    if (engageAfterSnap) { engageAfterSnap = false; engageStart(); }
    else radioSetMsg(swapped ? T("VFO A/B scambiati: ripristina", "VFO A/B swapped: restore") : T("Punto di ripristino salvato", "Restore point saved"), swapped ? TFT_ORANGE : TFT_GREEN);
}

// ---------------------------------------------------------------------
//  Aggancio: split, modi, toni e prime frequenze corrette
// ---------------------------------------------------------------------
static void linModes(const Xpdr& x, uint8_t& rxM, uint8_t& txM) {
    if (x.type == XP_FM) { rxM = txM = 0x05; return; }
    if (linCw) { rxM = txM = 0x03; return; }
    rxM = 0x01;                                              // si riceve in USB
    txM = (x.type == XP_LIN) ? 0x00 : 0x01;                  // invertente: si trasmette in LSB
}

static void qFmTones(const Xpdr& x) {
    q2(T_SOFT, 0, 0x16, 0x43, 0x00);                         // niente tone squelch
    if (x.tone10) qSetTone(T_ACK, false, x.tone10);
    q2(T_ACK, 0, 0x16, 0x42, x.tone10 ? 1 : 0);              // tono subaudio in trasmissione
}

static void engageStart() {
    int xi = trkXpIndex(trkXp);
    double k;
    if (xi < 0 || !trkDopK(k)) { engState = ENG_OFF; return; }
    const Xpdr& x = xps[xi];
    linLocked = false;
    radioTx = false; txKnown = false;
    double dn = (x.type == XP_FM) ? (double)x.dnLo : (double)trkDnSat;
    uint32_t rx = (uint32_t)lround(dn * k), tx = (uint32_t)lround(trkUpFor(x, dn) / k);
    uint8_t rxM, txM;
    linModes(x, rxM, txM);
    if (!snap.dirty) { snap.dirty = true; saveSnap(); }     // da qui la radio va ripristinata
    engState = ENG_SETUP;
    cqFails = 0;
    q1(T_SOFT, 0, 0x0F, 0x10);                               // niente DUP- / DUP+
    q1(T_ACK, 0, 0x0F, 0x00);                                // split spento mentre si prepara
    qSetMode(true, rxM, 0, 1);  qSetFreq(true, rx);          // VFO selezionato = ricezione
    qSetMode(false, txM, 0, 1); qSetFreq(false, tx);         // l'altro VFO = trasmissione
    lastSetRx = rx; lastSetTx = tx;
    trkRxNow = rx; trkTxNow = tx;
    if (x.type == XP_FM) {
        qFmTones(x);
        qXchg();                                             // il tono va anche sul VFO di trasmissione
        qMark(M_ENG2);
    } else {
        q1(T_ACK, 0, 0x0F, 0x01);                            // split acceso
        qMark(M_ENGAGED);
    }
}

// ---------------------------------------------------------------------
//  Ripristino
// ---------------------------------------------------------------------
static void qTonesRestore(const VfoSnap& v) {
    if (v.have & H_TF)  qSetTone(T_ACK, false, v.tone);
    if (v.have & H_SF)  qSetTone(T_ACK, true, v.tsql);
    if (v.have & H_TON) q2(T_ACK, 0, 0x16, 0x42, v.toneOn);
    if (v.have & H_TSQ) q2(T_ACK, 0, 0x16, 0x43, v.tsqlOn);
}

static void restoreStart(bool thenStop) {
    stopAfterRestore = thenStop;
    restorePrompt = false;
    engageAfterSnap = false;
    linLocked = false;
    if (!snap.valid) {
        engState = ENG_OFF;
        radioSetMsg(T("Nessun punto di ripristino", "No restore point"), TFT_ORANGE);
        if (thenStop) { stopAfterRestore = false; stopWhenIdle = true; }
        return;
    }
    cqClear();                                               // via i comandi non ancora mandati
    snapRunning = false;
    engState = ENG_RESTORING;
    cqFails = 0;
    memset(ver, 0, sizeof(ver));
    const VfoSnap& s0 = snap.v[0];
    const VfoSnap& s1 = snap.v[1];
    q1(T_ACK, 0, 0x0F, 0x00);
    if (s1.have & H_M) qSetMode(false, s1.mode, s1.data, s1.fil);
    if (s1.have & H_F) qSetFreq(false, s1.f);
    if (s0.have & H_M) qSetMode(true, s0.mode, s0.data, s0.fil);
    if (s0.have & H_F) qSetFreq(true, s0.f);
    qTonesRestore(s0);
    if (s1.have & (H_TON | H_TSQ | H_TF | H_SF)) { qXchg(); qMark(M_REST2); }
    else qMark(M_REST3);
}

static void restoreDone() {
    bool ok = cqFails == 0;
    const VfoSnap& s0 = snap.v[0];
    const VfoSnap& s1 = snap.v[1];
    if ((s0.have & H_F) && (!(ver[0].have & H_F) || ver[0].f != s0.f)) ok = false;
    if ((s1.have & H_F) && (!(ver[1].have & H_F) || ver[1].f != s1.f)) ok = false;
    if ((s0.have & H_M) && (!(ver[0].have & H_M) || ver[0].mode != s0.mode)) ok = false;
    engState = ENG_OFF;
    radioTx = false;
    if (ok) { snap.dirty = false; saveSnap(); radioSetMsg(T("Radio ripristinata", "Radio restored"), TFT_GREEN); }
    else radioSetMsg(T("Ripristino incompleto: controlla", "Restore incomplete: check"), TFT_ORANGE);
    if (stopAfterRestore) { stopAfterRestore = false; stopWhenIdle = true; }
}

// ---------------------------------------------------------------------
//  Doppler: 4 volte al secondo
// ---------------------------------------------------------------------
static void dopplerStep() {
    if (engState != ENG_ON) return;
    int xi = trkXpIndex(trkXp);
    double k;
    if (xi < 0 || !trkDopK(k)) return;
    const Xpdr& x = xps[xi];
    bool fm = x.type == XP_FM;
    double rx, tx;
    bool sendRx = true;
    if (fm) { rx = x.dnLo * k; tx = x.upLo / k; }
    else if (linLocked) { rx = trkDnSat * k; tx = trkUpFor(x, trkDnSat) / k; }
    else {                                                   // ricerca: comanda il VFO della radio
        if (!rxReadOk) return;
        rx = rxRead;
        sendRx = false;
        scanDnSat = rxRead / k;
        scanInBand = scanDnSat >= x.dnLo && scanDnSat <= x.dnHi;
        trkRxNow = rx;
        if (!scanInBand) return;                             // fuori dal transponder: non si trasmette li'
        tx = trkUpFor(x, scanDnSat) / k;
    }
    trkRxNow = rx; trkTxNow = tx;
    if (txKnown && radioTx) return;                          // in trasmissione non si tocca nulla
    double thr = fm ? 50.0 : 10.0;                           // Hz
    if (sendRx && fabs(rx - lastSetRx) >= thr) { uint32_t r = (uint32_t)lround(rx); qSetFreq(true, r); lastSetRx = r; }
    if (fabs(tx - lastSetTx) >= thr) { uint32_t t = (uint32_t)lround(tx); qSetFreq(false, t); lastSetTx = t; }
}

static void civMarker(uint8_t m) {
    switch (m) {
    case M_SNAP2:
        if (xchgOk) { qReadVfoTones(1); qXchg(); qMark(M_SNAP3); }
        else snapFinish(false);
        break;
    case M_SNAP3:
        snapFinish(!xchgOk);
        break;
    case M_ENG2: {
        int xi = trkXpIndex(trkXp);
        if (xchgOk && xi >= 0) { qFmTones(xps[xi]); qXchg(); }
        q1(T_ACK, 0, 0x0F, 0x01);
        qMark(M_ENGAGED);
        break;
    }
    case M_ENGAGED:
        engState = ENG_ON;
        dopLastMs = 0;
        if (cqFails) radioSetMsg(T("Agganciata, ma comandi rifiutati", "Linked, but commands refused"), TFT_ORANGE);
        else radioSetMsg(T("Radio agganciata", "Radio linked"), TFT_GREEN);
        break;
    case M_DOP:
        dopplerStep();
        break;
    case M_REST2:
        if (xchgOk) { qTonesRestore(snap.v[1]); qXchg(); }
        qMark(M_REST3);
        break;
    case M_REST3:
        if (snap.haveSplit) q1(T_ACK, 0, 0x0F, snap.split);
        q1(T_RD_F, 3, 0x25, 0x00); q1(T_RD_F, 4, 0x25, 0x01); q1(T_RD_M, 3, 0x26, 0x00);
        qMark(M_RESTDONE);
        break;
    case M_RESTDONE:
        restoreDone();
        break;
    }
}

// ---------------------------------------------------------------------
//  Richieste dal tracking e dalla schermata RADIO 705
// ---------------------------------------------------------------------
static void radioEngageRequest() {
    if (!icom705::ready()) { radioSetMsg(T("Radio non collegata: vedi RADIO 705", "Radio not connected: see RADIO 705"), TFT_ORANGE); return; }
    double k;
    if (!trkDopK(k)) { radioSetMsg(T("Servono ora, locatore e TLE", "Time, locator and TLE needed"), TFT_ORANGE); return; }
    if (engState != ENG_OFF || engageAfterSnap) return;
    restorePrompt = false;
    if (snapRunning) { engageAfterSnap = true; return; }     // la fotografia e' gia' in corso
    if (snap.valid && snap.dirty) engageStart();             // c'e' gia' un punto da ripristinare: si tiene quello
    else snapStart(true);                                    // fotografia fresca, poi aggancio
    radioSetMsg(T("Aggancio della radio...", "Linking the radio..."), TFT_YELLOW);
}

static void radioDisengage(bool thenStop) {
    engageAfterSnap = false;
    if (engState == ENG_SETUP || engState == ENG_ON) { restoreStart(thenStop); return; }
    if (engState == ENG_RESTORING) { if (thenStop) stopAfterRestore = true; return; }
    if (thenStop) stopWhenIdle = true;                       // si scollega appena finiti i comandi in corso
}

static void radioReconfigure() {                             // cambio di transponder con la radio agganciata
    if (engState != ENG_SETUP && engState != ENG_ON) return;
    cqClear();
    engageStart();
}

static void radioSetLinModes() {                             // SSB <-> CW con la radio agganciata
    int xi = trkXpIndex(trkXp);
    if (engState != ENG_ON || xi < 0 || xps[xi].type == XP_FM) return;
    uint8_t rxM, txM;
    linModes(xps[xi], rxM, txM);
    qSetMode(true, rxM, 0, 1);
    qSetMode(false, txM, 0, 1);
}

void radioService() {
    uint8_t f[48], n;
    while (icom705::recvCiv(f, n)) civParse(f, n);
    if (icom705::ready()) {
        if (radioReadyMillis == 0) {                         // appena collegata
            radioReadyMillis = millis(); radioLastPoll = 0; radioFreq = 0; radioModeCode = -1; radioLastReply = 0;
            cqClear(); cqBusy = false;
            engState = ENG_OFF; snapRunning = engageAfterSnap = stopAfterRestore = stopWhenIdle = false;
            loadSnap();
            if (snap.valid && snap.dirty) restorePrompt = true;  // la volta scorsa non e' stata ripristinata
            else snapStart(false);
        }
        cqPump();
        if (engState == ENG_ON && !cqBusy && cqEmpty() && millis() - dopLastMs >= 250) {
            dopLastMs = millis();
            txKnown = false;
            q1(T_RD_TX, 0, 0x1C, 0x00);
            int xi = trkXpIndex(trkXp);
            if (xi >= 0 && xps[xi].type != XP_FM && !linLocked) { rxReadOk = false; q1(T_RD_F, 2, 0x25, 0x00); }
            qMark(M_DOP);
            cqPump();
        } else if (engState == ENG_OFF && !snapRunning && !cqBusy && cqEmpty() && millis() - radioLastPoll > 1000) {
            radioLastPoll = millis();                        // lettura periodica: frequenza e modo
            q0(T_POLL, 0, 0x03);
            q0(T_POLL, 0, 0x04);
            cqPump();
        }
        if (stopWhenIdle && !cqBusy && cqEmpty()) { stopWhenIdle = false; icom705::stop(); }
    } else {
        if (radioReadyMillis != 0) {                         // collegamento finito
            if (engState != ENG_OFF) radioSetMsg(T("Radio persa: ripristino in sospeso", "Radio lost: restore pending"), TFT_RED);
            engState = ENG_OFF;
            cqClear(); cqBusy = false;
            snapRunning = engageAfterSnap = stopAfterRestore = stopWhenIdle = false;
            restorePrompt = false; linLocked = false; radioTx = false;
        }
        radioReadyMillis = 0;
    }
    // modo "stessa rete": alla fine del collegamento il WiFi lo chiude il programma
    if (radioNetWifi && !icom705::busy() && !icom705::ready()) {
        radioNetWifi = false;
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);
    }
}

static void radioPanelMsg(const String& msg, uint16_t col) {
    radioLocalErr = msg;
    SCR.fillRect(6, 106, 228, 12, TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setTextColor(col, TFT_BLACK);
    SCR.setCursor(30, 108);
    SCR.print(msg);
}

static void radioConnect() {
    radioLocalErr = "";
    saveConfigToSD();
    if (typeIsKenwood(radioType)) { qmx::start(qmxCfg); return; }
    // Icom family (incluse Xiegu): usano il driver icom705 (CI-V), ma con indirizzo diverso
    // Per Xiegu si usa sempre USB (nessun WiFi)
    if (!typeHasWifi(radioType)) radioCfg.mode = icom705::MODE_USB;
    if (radioCfg.mode == icom705::MODE_USB) { icom705::start(radioCfg); return; }
    bgSyncCancel();
    ntpPending = false;
    if (radioCfg.mode == icom705::MODE_NET) {               // prima la rete di casa / hotspot
        if (!radioCfg.user[0]) { icom705::start(radioCfg); return; }
        if (!radioCfg.ip[0]) { icom705::g_err = icom705::E_NO_IP; icom705::g_state = icom705::ST_ERROR; return; }
        if (WiFi.status() != WL_CONNECTED) {
            int wr = wifiConnectBest(radioPanelMsg);
            if (wr < 0) {
                WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
                radioLocalErr = wr == -2 ? T("Annullato", "Cancelled") : (wr == -1 ? T("Nessuna rete WiFi salvata", "No saved WiFi network") : T("Rete di casa/hotspot non trovata", "Home network/hotspot not found"));
                icom705::g_err = icom705::E_NONE; icom705::g_state = icom705::ST_ERROR;
                return;
            }
        }
        radioNetWifi = true;
    }
    icom705::start(radioCfg);
}

static void radioRowText(int i, char* buf, size_t n) {
    switch (i) {
    case 0: snprintf(buf, n, "Radio: %s", radioTypeNames[radioType]); break;
    case 1:
        if (typeHasWifi(radioType)) snprintf(buf, n, T("Collegamento: %s", "Connection: %s"), radioModeNames[radioCfg.mode]);
        else snprintf(buf, n, T("Collegamento: Cavo USB", "Connection: USB cable"));
        break;
    case 2: snprintf(buf, n, T("Rete del 705: %s", "705 network: %s"), radioCfg.ssid[0] ? radioCfg.ssid : T("(da inserire)", "(not set)")); break;
    case 3: snprintf(buf, n, T("Password rete: %s", "Network password: %s"), radioCfg.wpass[0] ? "********" : T("(nessuna)", "(none)")); break;
    case 4: snprintf(buf, n, "IP radio: %s", radioCfg.ip[0] ? radioCfg.ip : (radioCfg.mode == icom705::MODE_AP ? T("automatico", "automatic") : T("(da inserire)", "(not set)"))); break;
    case 5: snprintf(buf, n, T("Utente radio: %s", "Radio user: %s"), radioCfg.user[0] ? radioCfg.user : T("(da inserire)", "(not set)")); break;
    case 6: snprintf(buf, n, T("Password radio: %s", "Radio password: %s"), radioCfg.pass[0] ? "********" : T("(nessuna)", "(none)")); break;
    case 7: snprintf(buf, n, T("Indirizzo CI-V: %02Xh", "CI-V address: %02Xh"), civAddr); break;
    case 8: snprintf(buf, n, "%s", radioOn() ? "[ SCOLLEGA ]" : "[ COLLEGA ]"); break;
    default: {
        char t[16];
        fmtSnapTime(t, sizeof(t));
        if (snap.valid) snprintf(buf, n, T("Ripristina radio (%s)%s", "Restore radio (%s)%s"), t, snap.dirty ? " !" : "");
        else snprintf(buf, n, T("Ripristina radio (nessun punto)", "Restore radio (no point)"));
        break;
    }
    }
}

// voci che non servono nel modo scelto (mostrate in grigio)
static bool radioRowUnused(int i) {
    if (i == 0) return false;                               // Radio: sempre modificabile
    if (i == 1) return !typeHasWifi(radioType);             // Collegamento: solo per radio con WiFi
    if (i == 7) return !typeIsIcom(radioType);              // CI-V: solo per Icom
    if (i == 9) return !snap.valid;                         // Ripristina: solo se c'e' un punto
    // Campi WiFi (2..6): visibili solo per IC-705 in modo WiFi
    if (!typeHasWifi(radioType)) return i >= 2 && i <= 6;
    if (radioCfg.mode == icom705::MODE_USB) return i >= 2 && i <= 6;
    if (radioCfg.mode == icom705::MODE_NET) return i == 2 || i == 3;
    return false;
}

// ---- diagnostica USB: cosa vede il Cardputer sulla presa USB-C
static uint32_t radioDiagSig() {
    uint32_t sg = (uint32_t)icom705::g_ddN * 2654435761u ^ (icom705::g_ddNew << 8) ^ (icom705::g_ddGone << 16) ^ (uint32_t)icom705::g_ddErr;
    const icom705::DiagHw& hw = icom705::g_dh;
    sg ^= ((uint32_t)hw.curmod | hw.conid << 1 | hw.asess << 2 | hw.bsess << 3 | hw.pwr << 4 | hw.conn << 5 | hw.ena << 6 | hw.spd << 7 | hw.lnst << 9) * 40503u;
    for (int i = 0; i < icom705::g_ddN; i++) sg ^= ((uint32_t)icom705::g_dd[i].vid << 16 | icom705::g_dd[i].pid) * (uint32_t)(i + 3);
    return sg;
}

static void drawRadioDiag() {
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setCursor(3, 2);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.print(T("DIAGNOSTICA USB", "USB DIAGNOSTICS"));
    int y = 16;
    SCR.setCursor(3, y); y += 11;
    if (icom705::g_ddErr == 1) { SCR.setTextColor(TFT_RED, TFT_BLACK); SCR.print(T("Host USB non avviato", "USB host not started")); }
    else if (icom705::g_ddErr == 2) { SCR.setTextColor(TFT_RED, TFT_BLACK); SCR.print(T("Client USB non registrato", "USB client not registered")); }
    else { SCR.setTextColor(TFT_GREEN, TFT_BLACK); SCR.print(T("Host USB attivo", "USB host active")); }
    {
        const icom705::DiagHw& hw = icom705::g_dh;
        SCR.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
        SCR.setCursor(3, y); y += 11;
        SCR.printf("OTG: %s  ID %d  Aval %d  Bval %d", hw.curmod ? "host" : "DEVICE", hw.conid, hw.asess, hw.bsess);
        SCR.setCursor(3, y); y += 11;
        SCR.printf(T("Porta: pwr %d  conn %d  ena %d  linea D+%d D-%d", "Port: pwr %d  conn %d  ena %d  line D+%d D-%d"), hw.pwr, hw.conn, hw.ena, hw.lnst & 1, (hw.lnst >> 1) & 1);
    }
    SCR.setTextColor(TFT_WHITE, TFT_BLACK);
    SCR.setCursor(3, y); y += 11;
    SCR.printf(T("Dispositivi: %d   arrivi %lu  partenze %lu", "Devices: %d   arrived %lu  left %lu"), icom705::g_ddN, (unsigned long)icom705::g_ddNew, (unsigned long)icom705::g_ddGone);
    static const char* const spd[] = {"LS", "FS", "HS"};
    for (int i = 0; i < icom705::g_ddN; i++) {
        const icom705::DiagDev& d = icom705::g_dd[i];
        SCR.setTextColor(TFT_CYAN, TFT_BLACK);
        SCR.setCursor(3, y); y += 11;
        SCR.printf("%04X:%04X %s USB%X.%02X cls%02X", d.vid, d.pid, d.speed < 3 ? spd[d.speed] : "?", d.bcd >> 8, d.bcd & 0xFF, d.cls);
        SCR.setTextColor(TFT_WHITE, TFT_BLACK);
        SCR.setCursor(3, y); y += 11;
        SCR.printf(T("  interfacce %d  seriali CDC %d  audio %d%s", "  interfaces %d  CDC serial %d  audio %d%s"), d.nIntf, d.nCdc, d.nAudio, d.vid == 0x0C26 ? "  (Icom)" : "");
    }
    SCR.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    SCR.setCursor(3, y + 2);
    if (icom705::g_ddN == 0) SCR.print(T("Nessun dispositivo: radio non vista (manca 5V?)", "No device: radio not seen (no 5V?)"));
    else if (icom705::g_ddN > 0) SCR.print(T("Dispositivo visto. Annota i codici per me.", "Device seen. Note the codes for me."));
    drawHint(T("ESC esci", "ESC exit"));
}

void drawRadio() {
    if (radioDiag) { if (extEnabled) extBeginMirror(); drawRadioDiag(); return; }
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setCursor(3, 2);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    char titleBuf[24]; snprintf(titleBuf, sizeof(titleBuf), "RADIO %s", radioTypeNames[radioType]);
    SCR.print(titleBuf);
    const int rows = 6;
    if (radioSel < radioTop) radioTop = radioSel;
    if (radioSel > radioTop + rows - 1) radioTop = radioSel - rows + 1;
    char buf[56];
    for (int k = 0; k < rows; k++) {
        int i = radioTop + k;
        if (i >= RADIO_ITEMS) break;
        radioRowText(i, buf, sizeof(buf));
        bool sel = (i == radioSel);
        uint16_t hc = i == 8 ? TFT_CYAN : (i == 9 ? TFT_ORANGE : TFT_GREEN);
        uint16_t fg = radioRowUnused(i) ? TFT_DARKGREY : (i >= 8 ? hc : TFT_WHITE);
        SCR.setCursor(8, 14 + k * 11);
        SCR.setTextColor(sel ? TFT_BLACK : fg, sel ? hc : TFT_BLACK);
        SCR.print(buf);
        SCR.print(" ");
    }
    SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
    if (radioTop > 0) { SCR.setCursor(230, 14); SCR.print("^"); }
    if (radioTop + rows < RADIO_ITEMS) { SCR.setCursor(230, 69); SCR.print("v"); }

    drawRadioPanel();
    if (extEnabled) drawRadioExt();
    bool usbIdle = !radioOn() && radioCfg.mode == icom705::MODE_USB;
    if (restorePrompt) drawHint(T("INVIO ripristina la radio   ESC no", "ENTER restore the radio   ESC no"));
    else if (radioSel == 9) drawHint(T("INVIO ripristina la radio   ESC indietro", "ENTER restore the radio   ESC back"));
    else if (usbIdle && radioSel == 0) drawHint(T(K_UP K_DN " voce  " K_LF K_RT " radio  D=diagnosi USB", K_UP K_DN " item  " K_LF K_RT " radio  D=USB diag."));
    else if (usbIdle && radioSel == 8) drawHint(T("INVIO collega  D=diagnosi USB  ESC", "ENTER connect  D=USB diag.  ESC"));
    else if (radioSel == 0 || radioSel == 1 || radioSel == 7) drawHint(T(K_UP K_DN " voce  " K_LF K_RT " cambia  ESC", K_UP K_DN " item  " K_LF K_RT " change  ESC"));
    else if (radioSel == 8) drawHint(radioOn() ? T("INVIO scollega   ESC indietro", "ENTER disconnect   ESC back") : T("INVIO collega   ESC indietro", "ENTER connect   ESC back"));
    else if (usbIdle) drawHint(T(K_UP K_DN " voce  INVIO modifica  D=diagnosi USB", K_UP K_DN " item  ENTER edit  D=USB diag."));
    else drawHint(T(K_UP K_DN " voce  INVIO modifica  ESC", K_UP K_DN " item  ENTER edit  ESC"));
}

// Un hash semplice: cambia quando qualche campo da mostrare cambia
uint32_t radioExtSig() {
    uint32_t h = 2166136261u;
    #define MIX(x) do { uint32_t v = (uint32_t)(x); h = (h ^ v) * 16777619u; } while(0)
    MIX(icom705::g_state);
    MIX((uint32_t)(radioFreq & 0xFFFFFFFF));
    MIX((uint32_t)(radioFreq >> 32));
    MIX(radioModeCode + 1);
    MIX(radioTx ? 1 : 0);
    MIX(snap.valid ? 1 : 0);
    MIX(snap.v[0].f);
    MIX(snap.v[1].f);
    MIX(snap.v[0].mode | (snap.v[0].data << 8) | (snap.v[0].fil << 16));
    MIX(snap.v[1].mode | (snap.v[1].data << 8) | (snap.v[1].fil << 16));
    MIX(snap.split ? 1 : 0);
    MIX(snap.haveSplit ? 2 : 0);
    MIX(radioMsgRecent() ? (uint32_t)radioMsgMs : 0);
    MIX(radioLastReply != 0 && millis() - radioLastReply < 4000);
    #undef MIX
    return h;
}

static void drawBigFreq(int x, int y, uint64_t hz, uint16_t col) {
    char s[20];
    unsigned long mhz = (unsigned long)(hz / 1000000ULL);
    unsigned long khz = (unsigned long)((hz / 1000ULL) % 1000ULL);
    unsigned long hzp = (unsigned long)(hz % 1000ULL);
    snprintf(s, sizeof(s), "%lu.%03lu.%03lu", mhz, khz, hzp);
    extLcd.setTextSize(4);
    extLcd.setTextColor(col, TFT_BLACK);
    extLcd.setCursor(x, y);
    extLcd.print(s);
}

// Layout 320x240 "stazione IC-705"
void drawRadioExt() {
    if (!extEnabled || !extUp) return;
    extBeginNative();
    extLcd.fillScreen(TFT_BLACK);

    // Barra titolo + stato
    int st = icom705::g_state;
    bool civOk = radioLastReply != 0 && millis() - radioLastReply < 4000;
    uint16_t statCol; const char* statTxt;
    if (st == icom705::ST_READY && civOk) { statCol = TFT_GREEN; statTxt = T("COLLEGATO", "CONNECTED"); }
    else if (st == icom705::ST_READY) { statCol = TFT_YELLOW; statTxt = T("LETTURA...", "READING..."); }
    else if (st == icom705::ST_ERROR) { statCol = TFT_RED; statTxt = T("ERRORE", "ERROR"); }
    else if (st > icom705::ST_IDLE) { statCol = TFT_YELLOW; statTxt = T("COLLEGAMENTO", "CONNECTING"); }
    else { statCol = TFT_DARKGREY; statTxt = T("NON COLLEGATO", "NOT CONNECTED"); }

    extLcd.fillRect(0, 0, 320, 24, 0x0841);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_YELLOW, 0x0841);
    extLcd.setCursor(4, 4); extLcd.print(radioTypeNames[radioType]);
    // pallino + testo stato a destra (si restringe se non entra)
    extLcd.fillCircle(170, 12, 6, statCol);
    extFitSize(2, statTxt, 128);
    extLcd.setTextColor(statCol, 0x0841);
    extLcd.setCursor(184, 6); extLcd.print(statTxt);
    extLcd.setTextSize(2);

    if (st != icom705::ST_READY || !civOk) {
        // Non collegata: messaggio centrale grande
        extLcd.setTextSize(3);
        extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
        extLcd.drawCentreString(statTxt, 160, 100);
        extLcd.setTextSize(2);
        extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
        char foot[48];
        snprintf(foot, sizeof(foot), T("Collegamento: %s", "Connection: %s"), radioModeNames[radioCfg.mode]);
        extLcd.drawCentreString(foot, 160, 150);
        if (radioMsgRecent()) {
            extLcd.setTextColor(radioMsgCol, TFT_BLACK);
            extLcd.drawCentreString(radioMsg.c_str(), 160, 180);
        }
        return;
    }

    // Riquadro VFO A - grande
    extLcd.drawRoundRect(2, 30, 316, 90, 6, TFT_DARKGREY);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_CYAN, TFT_BLACK);
    extLcd.setCursor(10, 38); extLcd.print("VFO A");
    // modo
    const char* modeN = radioModeCode >= 0 ? civModeName(radioModeCode) : "---";
    extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
    extLcd.setCursor(240, 38); extLcd.print(modeN);
    // frequenza grande
    if (radioFreq > 0) drawBigFreq(14, 68, radioFreq, TFT_GREEN);
    else { extLcd.setTextSize(3); extLcd.setTextColor(TFT_DARKGREY, TFT_BLACK); extLcd.setCursor(14, 70); extLcd.print("---"); }
    // TX/RX
    if (radioTx) extLcd.fillRoundRect(260, 94, 50, 20, 3, TFT_RED);
    else extLcd.drawRoundRect(260, 94, 50, 20, 3, TFT_DARKGREY);
    extLcd.setTextSize(2);
    extLcd.setTextColor(radioTx ? TFT_WHITE : TFT_DARKGREY, radioTx ? TFT_RED : TFT_BLACK);
    extLcd.setCursor(275, 97); extLcd.print(radioTx ? "TX" : "RX");

    // Riquadro VFO B / SPLIT - sotto, piu' basso
    extLcd.drawRoundRect(2, 128, 316, 60, 6, TFT_DARKGREY);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_CYAN, TFT_BLACK);
    extLcd.setCursor(10, 136); extLcd.print("VFO B");
    // indicatore split
    if (snap.haveSplit) {
        extLcd.fillRoundRect(80, 134, 56, 20, 3, snap.split ? TFT_ORANGE : 0x2104);
        extLcd.setTextColor(snap.split ? TFT_BLACK : TFT_DARKGREY, snap.split ? TFT_ORANGE : 0x2104);
        extLcd.setCursor(85, 137); extLcd.print("SPLIT");
    }
    if (snap.valid && (snap.v[1].have & 0x01) && snap.v[1].f > 0) {
        extLcd.setTextSize(3);
        char s[20];
        unsigned long mhz = (unsigned long)(snap.v[1].f / 1000000UL);
        unsigned long khz = (unsigned long)((snap.v[1].f / 1000UL) % 1000UL);
        unsigned long hzp = (unsigned long)(snap.v[1].f % 1000UL);
        snprintf(s, sizeof(s), "%lu.%03lu.%03lu", mhz, khz, hzp);
        extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
        extLcd.setCursor(14, 160); extLcd.print(s);
        if (snap.v[1].have & 0x02) {
            extLcd.setTextSize(2);
            extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
            extLcd.setCursor(240, 165); extLcd.print(civModeName(snap.v[1].mode));
        }
    } else {
        extLcd.setTextSize(2);
        extLcd.setTextColor(TFT_DARKGREY, TFT_BLACK);
        extLcd.setCursor(14, 160); extLcd.print(T("(premi R per aggiornare)", "(press R to refresh)"));
    }

    // Riga info in basso
    extLcd.fillRect(0, 196, 320, 44, TFT_BLACK);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    char foot[64];
    snprintf(foot, sizeof(foot), "%s   CI-V %02Xh   %s", radioModeNames[radioCfg.mode], civAddr,
             icom705::g_radioName[0] ? icom705::g_radioName : "IC-705");
    extLcd.setCursor(6, 202); extLcd.print(foot);
    if (radioMsgRecent()) {
        extLcd.setTextSize(1);
        extLcd.setTextColor(radioMsgCol, TFT_BLACK);
        extLcd.setCursor(6, 220); extLcd.print(radioMsg);
    }
}


// "impronta" di cio' che mostra il riquadro: si ridisegna solo quando cambia (niente sfarfallio)
static uint32_t radioPanelSig() {
    int st = icom705::g_state;
    bool civOk = radioLastReply != 0 && millis() - radioLastReply < 4000;
    uint32_t sig = (uint32_t)st * 2654435761u;
    sig ^= civOk ? 0x1000 : 0;
    sig ^= (uint32_t)(radioFreq / 10) * 40503u;
    sig ^= (uint32_t)(radioModeCode + 1) << 20;
    sig ^= (uint32_t)radioLocalErr.length() << 26;
    sig ^= (radioReadyMillis && millis() - radioReadyMillis > 4000) ? 0x40000000 : 0;
    sig ^= restorePrompt ? 0x80000000u : 0;
    sig ^= (uint32_t)engState * 0x9E3779B1u;
    if (radioMsgRecent()) sig ^= (uint32_t)radioMsgMs * 2246822519u;
    if (st > icom705::ST_IDLE && st < icom705::ST_READY) sig ^= (uint32_t)(millis() / 600) << 8;   // animazione
    return sig;
}

static void drawRadioPanel() {
    SCR.fillRect(0, 81, 240, 43, TFT_BLACK);
    // ---- riquadro con l'esito del collegamento
    int st = icom705::g_state;
    uint16_t col;
    const char* title;
    char detail[48] = "";
    bool civOk = radioLastReply != 0 && millis() - radioLastReply < 4000;
    uint16_t detCol = TFT_WHITE;
    if (st == icom705::ST_READY && restorePrompt) {
        col = TFT_ORANGE;
        title = T("RIPRISTINO?", "RESTORE?");
        char t[16];
        fmtSnapTime(t, sizeof(t));
        snprintf(detail, sizeof(detail), T("Radio come al %s?", "Radio as on %s?"), t);
    } else if (st == icom705::ST_READY && engState == ENG_RESTORING) {
        col = TFT_YELLOW;
        title = T("RIPRISTINO", "RESTORE");
        snprintf(detail, sizeof(detail), T("Ripristino della radio...", "Restoring the radio..."));
    } else if (st == icom705::ST_READY) {
        if (civOk && radioMsgRecent()) {
            col = TFT_GREEN;
            title = T("COLLEGATO", "CONNECTED");
            snprintf(detail, sizeof(detail), "%s", radioMsg.c_str());
            detCol = radioMsgCol;
        } else if (civOk) {
            col = TFT_GREEN;
            title = T("COLLEGATO", "CONNECTED");
            if (radioFreq > 0) {
                unsigned long mhz = radioFreq / 1000000UL, khz = (radioFreq / 1000UL) % 1000UL, hz = radioFreq % 1000UL;
                snprintf(detail, sizeof(detail), "%s  %lu.%03lu.%03lu %s", icom705::g_radioName[0] ? icom705::g_radioName : "IC-705",
                         mhz, khz, hz, civModeName(radioModeCode));
            } else snprintf(detail, sizeof(detail), T("%s risponde", "%s answers"), icom705::g_radioName[0] ? icom705::g_radioName : "IC-705");
        } else if (radioReadyMillis && millis() - radioReadyMillis > 4000) {
            col = TFT_ORANGE;
            title = T("COLLEGATO?", "CONNECTED?");
            snprintf(detail, sizeof(detail), T("Nessuna risposta CI-V: indirizzo %02Xh?", "No CI-V answer: address %02Xh?"), civAddr);
        } else {
            col = TFT_YELLOW;
            title = T("COLLEGATO", "CONNECTED");
            snprintf(detail, sizeof(detail), T("Lettura dalla radio...", "Reading from the radio..."));
        }
    } else if (st == icom705::ST_ERROR) {
        col = TFT_RED;
        title = T("ERRORE", "ERROR");
        snprintf(detail, sizeof(detail), "%s", radioLocalErr.length() ? radioLocalErr.c_str() : icom705::errText(icom705::g_err));
    } else if (st == icom705::ST_IDLE) {
        col = TFT_DARKGREY;
        title = T("NON COLLEGATO", "NOT CONNECTED");
        if (radioMsgRecent() && !radioLocalErr.length()) { snprintf(detail, sizeof(detail), "%s", radioMsg.c_str()); detCol = radioMsgCol; }
        else snprintf(detail, sizeof(detail), "%s", radioLocalErr.length() ? radioLocalErr.c_str() :
                 (radioCfg.mode == icom705::MODE_USB ? T("5V su PORTA, interruttore su 5VIN", "5V on PORT, switch on 5VIN") : T("COLLEGA per provare", "CONNECT to test")));
    } else {
        col = TFT_YELLOW;
        title = T("COLLEGAMENTO", "CONNECTING");
        int dots = (int)((millis() / 600) % 4);
        snprintf(detail, sizeof(detail), "%s%.*s", icom705::stateText(st), dots, "...");
    }
    SCR.drawRoundRect(2, 82, 236, 40, 5, col);
    SCR.drawRoundRect(3, 83, 234, 38, 4, col);
    // "spia" a sinistra
    SCR.fillCircle(17, 101, 9, col);
    SCR.drawCircle(17, 101, 10, TFT_WHITE);
    if (st == icom705::ST_READY && civOk) {               // segno di spunta
        SCR.drawLine(12, 101, 16, 105, TFT_BLACK); SCR.drawLine(16, 105, 23, 96, TFT_BLACK);
        SCR.drawLine(12, 102, 16, 106, TFT_BLACK); SCR.drawLine(16, 106, 23, 97, TFT_BLACK);
    } else if (st == icom705::ST_ERROR) {                  // croce
        SCR.drawLine(13, 97, 21, 105, TFT_BLACK); SCR.drawLine(21, 97, 13, 105, TFT_BLACK);
        SCR.drawLine(14, 97, 22, 105, TFT_BLACK); SCR.drawLine(22, 97, 14, 105, TFT_BLACK);
    }
    // avanzamento dei passaggi del collegamento
    if (st > icom705::ST_IDLE && st < icom705::ST_READY) {
        for (int k = 0; k < 6; k++) SCR.fillRect(32 + k * 12, 113, 10, 4, k < st ? TFT_YELLOW : 0x4208);
    }
    SCR.setTextColor(col, TFT_BLACK);
    SCR.setTextSize(2);
    SCR.setCursor(32, 88);
    SCR.print(title);
    SCR.setTextSize(1);
    SCR.setTextColor(detCol, TFT_BLACK);
    if (!(st > icom705::ST_IDLE && st < icom705::ST_READY)) { SCR.setCursor(32, 108); SCR.print(detail); }
    else { SCR.setCursor(110, 112); SCR.print(detail); }
}

static char* radioFieldPtr(int f, size_t& maxLen) {
    switch (f) {
    case 2: maxLen = 32; return radioCfg.ssid;
    case 3: maxLen = 63; return radioCfg.wpass;
    case 4: maxLen = 15; return radioCfg.ip;
    case 5: maxLen = 16; return radioCfg.user;
    default: maxLen = 16; return radioCfg.pass;    // case 6
    }
}

void handleRadioInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (radioDiag) {
        icom705::usbDiagPoll();
        static uint32_t lastDs = 0;
        uint32_t ds = radioDiagSig();
        if (ds != lastDs) { lastDs = ds; drawRadioDiag(); }
        if (kb.isChange() && kb.isPressed() && escPressed()) { icom705::usbDiagStop(); radioDiag = false; needsRedraw = true; }
        return;
    }
    int d = keyRepeatDir();
    if (d != 0 && !radioOn()) {
        if (radioSel == 0 && lastRepeatWasFirst) {
            int t = (radioType + RT_COUNT + d) % RT_COUNT;
            radioType = t;
            if (!typeHasWifi(radioType)) radioCfg.mode = icom705::MODE_USB;
            else if (radioCfg.mode == icom705::MODE_USB) radioCfg.mode = icom705::MODE_AP;    // 705: niente USB
            uint8_t da = typeDefaultCivAddr(radioType); if (da) civAddr = da;
            icom705::g_state = icom705::ST_IDLE; qmx::g_state = qmx::ST_IDLE; radioLocalErr = "";
            needsRedraw = true;
        }
        else if (radioSel == 1 && lastRepeatWasFirst && typeHasWifi(radioType)) {
            // Per il 705 cicla solo tra AP (0) e NET (1), MAI USB
            radioCfg.mode = (radioCfg.mode + 2 + d) % 2;
            icom705::g_state = icom705::ST_IDLE; radioLocalErr = "";
            needsRedraw = true;
        }
        else if (radioSel == 7 && typeIsIcom(radioType)) { int a = civAddr + d; if (a < 1) a = 0xDF; if (a > 0xDF) a = 1; civAddr = (uint8_t)a; needsRedraw = true; }
    }
    if (!(kb.isChange() && kb.isPressed())) return;
    if (restorePrompt) {                                   // domanda alla connessione
        if (kb.isKeyPressed(KEY_ENTER)) { restoreStart(false); needsRedraw = true; return; }
        if (escPressed()) { restorePrompt = false; radioSetMsg(T("Punto tenuto: RIPRISTINA a mano", "Point kept: RESTORE by hand"), TFT_ORANGE); needsRedraw = true; return; }
        return;
    }
    if (escPressed()) { saveConfigToSD(); currentAppState = LAUNCHER; needsRedraw = true; return; }
    if (kb.isKeyPressed('d') && !radioOn() && (radioCfg.mode == icom705::MODE_USB || !typeHasWifi(radioType))) {
        if (icom705::usbDiagStart()) radioDiag = true;
        else radioLocalErr = icom705::g_ddErr == 1 ? T("Host USB non avviato", "USB host not started") : T("Diagnosi non disponibile", "Diagnostics not available");
        needsRedraw = true;
        return;
    }
    if (navPrev(false)) {
        for (int k = 0; k < RADIO_ITEMS; k++) {
            radioSel = (radioSel + RADIO_ITEMS - 1) % RADIO_ITEMS;
            if (!radioRowUnused(radioSel)) break;
        }
        needsRedraw = true;
    }
    else if (navNext(false)) {
        for (int k = 0; k < RADIO_ITEMS; k++) {
            radioSel = (radioSel + 1) % RADIO_ITEMS;
            if (!radioRowUnused(radioSel)) break;
        }
        needsRedraw = true;
    }
    else if (kb.isKeyPressed(KEY_ENTER)) {
        if (radioSel == 8) {
            if (radioOn()) {
                if (radioType == RT_QMX || radioType == RT_TRUSDX) qmx::stop();
                else if (icom705::ready()) radioDisengage(true);
                else icom705::stop();
            } else radioConnect();
            needsRedraw = true;
        } else if (radioSel == 9) {
            if (!typeIsIcom(radioType)) radioSetMsg(T("Ripristino disponibile solo per Icom", "Restore available for Icom only"), TFT_ORANGE);
            else if (!snap.valid) radioSetMsg(T("Nessun punto di ripristino", "No restore point"), TFT_ORANGE);
            else if (!icom705::ready()) radioSetMsg(T("Collega prima la radio", "Connect the radio first"), TFT_ORANGE);
            else if (engState == ENG_OFF) restoreStart(false);
            needsRedraw = true;
        } else if (radioSel >= 2 && radioSel <= 6 && typeHasWifi(radioType) && radioCfg.mode != icom705::MODE_USB) {
            if (radioOn()) { radioLocalErr = T("Scollega prima di modificare", "Disconnect before editing"); needsRedraw = true; return; }
            radioEditField = radioSel;
            size_t ml;
            strncpy(radioEditBuf, radioFieldPtr(radioEditField, ml), sizeof(radioEditBuf) - 1);
            radioEditBuf[sizeof(radioEditBuf) - 1] = 0;
            currentAppState = APP_RADIO_EDIT;
            needsRedraw = true;
        }
    }
}

void drawRadioEdit() {
    if (extEnabled) extBeginMirror();
    static const char* const names[7] = {"", "", T("Nome della rete del 705 (SSID)", "705 network name (SSID)"), T("Password della rete del 705", "705 network password"), T("Indirizzo IP della radio", "Radio IP address"),
                                         T("Utente radio (Network User1)", "Radio user (Network User1)"), T("Password radio (Network User1)", "Radio password (Network User1)")};
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setCursor(5, 3);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.print(names[radioEditField]);
    String t = String(radioEditBuf) + "_";
    SCR.setTextColor(TFT_GREEN, TFT_BLACK);
    printFit(8, 34, 2.0f, 226, t.c_str());
    SCR.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    SCR.setCursor(8, 70);
    if (radioEditField == 2) SCR.print(T("Come compare nel menu WLAN del 705", "As shown in the 705 WLAN menu"));
    else if (radioEditField == 4) {
        SCR.print(T("Lo trovi nel menu WLAN del 705.", "You find it in the 705 WLAN menu."));
        SCR.setCursor(8, 82);
        SCR.print(T("Vuoto = automatico (modo AP)", "Empty = automatic (AP mode)"));
    } else if (radioEditField >= 5) {
        SCR.print("Menu > SET > WLAN Set > Remote");
        SCR.setCursor(8, 82);
        SCR.print("Settings > Network User1");
    }
    SCR.setCursor(8, 100);
    SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
    SCR.print(T("Salvato solo sulla SD di questo Cardputer", "Saved only on this Cardputer SD"));
    drawHint(T("INVIO salva | DEL cancella | ESC annulla", "ENTER save | DEL delete | ESC cancel"));
}

void handleRadioEditInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;
    if (escPressed()) { currentAppState = APP_RADIO; needsRedraw = true; return; }
    size_t maxLen;
    char* dst = radioFieldPtr(radioEditField, maxLen);
    if (kb.isKeyPressed(KEY_ENTER)) {
        if (radioEditField == 4 && radioEditBuf[0]) {
            IPAddress ip;
            if (!ip.fromString(radioEditBuf)) { radioLocalErr = T("Indirizzo IP non valido", "Invalid IP address"); currentAppState = APP_RADIO; needsRedraw = true; return; }
        }
        strncpy(dst, radioEditBuf, maxLen);
        dst[maxLen] = 0;
        radioLocalErr = "";
        icom705::g_state = icom705::ST_IDLE;
        saveConfigToSD();
        currentAppState = APP_RADIO;
        needsRedraw = true;
    } else if (kb.isKeyPressed(KEY_BACKSPACE)) {
        if (backspaceChar(radioEditBuf)) needsRedraw = true;
    } else {
        char c = typedChar();
        if (c < 32 || c > 126) return;
        if (radioEditField == 3 && !(isdigit(c) || c == '.')) return;
        if (appendChar(radioEditBuf, maxLen, c)) needsRedraw = true;
    }
}


// ---- locatore ----
void drawLocEdit() {
    if (extEnabled) extBeginMirror();
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setCursor(5, 3);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.print(T("Locatore della stazione", "Station locator"));
    char b[16];
    snprintf(b, sizeof(b), "%s_", locEdit);
    SCR.setTextColor(TFT_GREEN, TFT_BLACK);
    printFit(-1, 34, 3.0f, 230, b);
    double la, lo;
    SCR.setCursor(10, 78);
    if (locToLatLon(locEdit, la, lo)) {
        SCR.setTextColor(TFT_WHITE, TFT_BLACK);
        SCR.printf("Lat %.3f  Lon %.3f", la, lo);
    } else {
        SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
        SCR.print(T("4 o 6 caratteri, es. JN45 o JN45NP", "4 or 6 chars, e.g. JN45 or JN45NP"));
    }
    if (editError.length()) {
        SCR.setCursor(10, 100);
        SCR.setTextColor(TFT_RED, TFT_BLACK);
        SCR.print(editError);
    }
    drawHint(T("INVIO salva | DEL cancella | ESC", "ENTER save | DEL delete | ESC"));
}

void handleLocEditInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;
    if (escPressed()) { currentAppState = APP_SETTINGS; needsRedraw = true; return; }
    if (kb.isKeyPressed(KEY_ENTER)) {
        double la, lo;
        if (!locToLatLon(locEdit, la, lo)) { editError = T("Locatore non valido", "Invalid locator"); needsRedraw = true; return; }
        strcpy(qthLoc, locEdit);
        applyQth();
        saveConfigToSD();
        currentAppState = APP_SETTINGS;
        needsRedraw = true;
    } else if (kb.isKeyPressed(KEY_BACKSPACE)) {
        if (backspaceChar(locEdit)) needsRedraw = true;
    } else {
        char c = typedChar();
        if (!c) return;
        int l = strlen(locEdit);
        if (l < 2 && isalpha(c)) c = toupper(c);
        else if (l < 4 && isdigit(c)) {}
        else if (l < 6 && l >= 4 && isalpha(c)) c = tolower(c);
        else return;
        if (appendChar(locEdit, 6, c)) { editError = ""; needsRedraw = true; }
    }
}

void drawTimeEdit() {
    if (extEnabled) extBeginMirror();
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setCursor(5, 3);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.print(T("Data e ora (ora locale)", "Date and time (local time)"));
    SCR.setTextSize(2);
    SCR.setCursor(10, 26);
    SCR.setTextColor(timeEditPos == 0 ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
    SCR.printf(T("Data %s%s", "Date %s%s"), dateStr, timeEditPos == 0 ? "_" : "");
    SCR.setCursor(10, 52);
    SCR.setTextColor(timeEditPos == 1 ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
    SCR.printf(T("Ora  %s%s", "Time %s%s"), timeStr, timeEditPos == 1 ? "_" : "");
    SCR.setTextSize(1);
    char ob[16];
    offsetStr(ob, sizeof(ob));
    SCR.setCursor(10, 80);
    SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
    SCR.printf(T("GGMMAA e HHMM, fuso %s", "DDMMYY and HHMM, zone %s"), ob);
    SCR.setCursor(10, 92);
    SCR.print(T("Per i satelliti serve l'ora esatta:", "Satellites need the exact time:"));
    SCR.setCursor(10, 102);
    SCR.print(T("meglio la sincronizzazione WiFi.", "WiFi time sync is better."));
    if (editError.length()) {
        SCR.setCursor(10, 113);
        SCR.setTextColor(TFT_RED, TFT_BLACK);
        SCR.print(editError);
    }
    drawHint(T(K_UP K_DN " campo | INVIO conferma | ESC", K_UP K_DN " field | ENTER confirm | ESC"));
}

void handleTimeEditInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;
    if (escPressed()) { currentAppState = APP_SETTINGS; needsRedraw = true; return; }
    if (navPrev(true) || navNext(true)) { timeEditPos = 1 - timeEditPos; needsRedraw = true; return; }
    char* fld = timeEditPos == 0 ? dateStr : timeStr;
    if (kb.isKeyPressed(KEY_ENTER)) {
        if (timeEditPos == 0) { timeEditPos = 1; needsRedraw = true; return; }
        if (!validDateTime()) { editError = T("Data o ora non valide", "Invalid date or time"); needsRedraw = true; return; }
        int D = (dateStr[0] - '0') * 10 + (dateStr[1] - '0');
        int M = (dateStr[2] - '0') * 10 + (dateStr[3] - '0');
        int Y = 2000 + (dateStr[4] - '0') * 10 + (dateStr[5] - '0');
        int h = (timeStr[0] - '0') * 10 + (timeStr[1] - '0');
        int mi = (timeStr[2] - '0') * 10 + (timeStr[3] - '0');
        int64_t utc = (int64_t)toEpoch(Y, M, D, h, mi, 0) - (int64_t)utcOffsetMin * 60;
        clockBaseEpoch = (uint32_t)(utc < 0 ? 0 : utc);
        clockRefMillis = millis();
        clockSet = true;
        clockSynced = false;
        predNeeded = true;
        predValid = false;
        currentAppState = APP_SETTINGS;
        needsRedraw = true;
    } else if (kb.isKeyPressed(KEY_BACKSPACE)) {
        if (backspaceChar(fld)) needsRedraw = true;
    } else {
        char c = typedChar();
        if (isdigit(c) && appendChar(fld, timeEditPos == 0 ? 6 : 4, c)) { editError = ""; needsRedraw = true; }
    }
}

#endif          // ---- fine satelliti e radio ----

// =====================================================================
//  INFORMAZIONI
// =====================================================================

// ===== Novita' per versione (per la pagina 3 di Informazioni) =====
struct ChangeLogEntry { const char* ver; const char* note; };
static const ChangeLogEntry CHANGELOG[] = {
    {"2.7", "Schermata Satelliti (Elenco): ora ordinata per passaggio piu' vicino (chi passa prima in alto), invece dell'ordine di configurazione"},
    {"2.6c", "Altro fix compilazione BUILD_CW: daysFromCivil() era ancora dentro FEAT_NET (non solo FEAT_LOG)"},
    {"2.6b", "Fix compilazione BUILD_CW (solo CW Trainer): qthLoc/qthAltM e daysFromCivil() non erano disponibili fuori da FEAT_SAT/FEAT_LOG"},
    {"2.6", "CONFERMATO: POTA/SOTA/Contest funzionano con la RAM liberata. Fix: cartella /705SAT ricreata automaticamente se mancante (causava errore di scrittura TLE e reset dei satelliti ai default dopo aver formattato la SD)"},
    {"2.5", "Altra riduzione RAM: POTA/SOTA 60->40, Cluster 40->30 spot massimi"},
    {"2.4", "Causa trovata (log seriale): TLS fallisce per memoria insufficiente (-32512, SSL alloc failed) - Cardputer ADV non ha PSRAM. Ridotti MAX_QSO/PSPOTS/CEV/SPOTS/PASSES per liberare ~17KB di RAM"},
    {"2.3", "Fix: il messaggio del test HTTPS generico non si vedeva mai se la connessione falliva subito (schermo mai aggiornato); ora forzato"},
    {"2.2", "Diagnostica: messaggi di errore con heap libero; test HTTPS generico (example.com) prima del download TLE per isolare se il problema e' specifico di celestrak/pota/sota/contest"},
    {"2.1", "Test: buffer TLS ridotti (4K/512b) su POTA/SOTA/TLE/Contest per possibile errore di rete da heap frammentato; testo Passaggi/Contest ext che andava a capo"},
    {"2.0", "Fix vero del dettaglio Sat/Passaggi/POTA ext: la riga di hint (drawHint) cancellava quasi tutta la riga di dettaglio sottostante, ora sono separate (dettaglio a y 220-230, hint a 231-240)"},
    {"1.14", "Fix liste Sat/Passaggi/POTA ext (riga dettaglio tagliata); Propagazione sostituita da Attivita' Bande (dati veri dai Cluster); display esterno si ricollega riattivando l'impostazione"},
    {"1.13", "CW Assist: Rif. POTA/Rif. SOTA/Contest automatici (CQ e scambio); Log: Contest con progressivo e scambio ricevuto"},
    {"1.11", "GPS: data/ora, locatore e altitudine automatici"},
    {"1.10", "Contest: calendario WA7BNM dei prossimi giorni, salvato sulla SD e aggiornato quando c'e' rete"},
    {"1.9", "CW Assist: le macro 2 e 3 terminano con K"},
    {"1.8", "CW Assist: demo con la chiamata di risposta al CQ (IK1ABC DE <io>), il proprio nominativo dopo DE non conta come chiamata ricevuta"},
    {"1.7", "Cluster: legge anche il formato di sh/dx (DXSpider); POTA/SOTA di nuovo ok (tela solo dentro CW Assist)"},
    {"1.6", "Cluster: attesa dopo il login prima di sh/dx 30 (+ un secondo tentativo); CW Assist senza ridisegni inutili"},
    {"1.5", "CW Assist: parole del QSO colorate, macro proposta dal contesto (INVIO), dati rig/ant/QTH"},
    {"1.4", "Sat DEMO per provare freq/split/Doppler; CW Assist senza sfarfallio"},
    {"1.3", "CW Assist: menu iniziale, correzione DX (Fn+N), macro QSO (Fn+1..6), RST evidenziato, log (Fn+L), aiuto corretto"},
    {"1.2", "CW Assist nel launcher: decoder CW e TX con la 705"},
    {"2.78b", "Launcher Neon in Settaggi"},
    {"2.78", "Fix INFO; ESC torna al menu"},
    {"2.77", "Loop memorie, AOS fisso"},
    {"2.74", "QSO simulato: prefissi mondo intero con mix bilanciato per continente"},
    {"2.73", "Settaggi 2 colonne; Info testo piu' leggibile; passo finecorsa variabile"},
    {"2.72", "Loop: beep su min/max/memoria; fix GOTO memoria quando linkato"},
    {"2.71", "Calibrazione Loop: sblocca limiti per muoversi anche in negativo"},
    {"2.70", "SAT menu stile launcher (una pag); calibrazione passo veloce"},
    {"2.69", "Loop: calibrazione guidata (zero/max) con sync ESP"},
    {"2.68", "SAT: menu stile launcher, polar page TAB, AOS alarm"},
    {"2.67", "Launcher: Satelliti+Passaggi unificati sotto icona SAT"},
    {"2.66", "Cluster/POTA apertura immediata; CW feedback OK piu' leggibile"},
    {"2.65", "Loop Magnetica a tutto schermo (menu, memorie, finecorsa)"},
    {"2.64", "Radio: aggiunta riga Radio; 705 solo WiFi; correzioni righe"},
    {"2.63", "Splash e CW a tutto schermo (ext); pulita diagnostica Loop"},
    {"2.62", "Loop: protocollo compatibile OLR_LoopRX v2.0 (24B)"},
    {"2.61", "Pairing Loop: avvio esplicito WiFi driver"},
    {"2.60", "Diagnostica pairing Loop (init/send/canale a schermo)"},
    {"2.59", "Rimosso RBN; pairing ESP-NOW migliorato (invio ripetuto)"},
    {"2.58", "Loop ESP-NOW; ricezione in background"},
    {"2.57", "Correzioni display esterno"},
    {"2.56", "Satelliti: lista TLE compatta"},
    {"2.55", "T/A per sintonizzare la radio; opzione QMX"},
    {"2.54", "Correzioni intestazione Log e riga Passaggi"},
    {"2.53", "Launcher a tutto schermo (ext)"},
    {"2.52", "Lista sat e Passaggi a tutto schermo"},
    {"2.51", "CW Trainer a tutto schermo (ext)"},
    {"2.5", "Pagina Novita'; info a tutto schermo"},
    {"2.4", "Log e statistiche a tutto schermo"},
    {"2.3", "Cluster: colonna call accorciata"},
    {"2.2", "Tracking satelliti a tutto schermo"},
    {"2.1", "Controllo IC-705 a tutto schermo"},
    {"2.0", "Cluster a tutto schermo (ext)"},
    {"1.9", "Correzione bus SPI condiviso SD"},
    {"1.8", "Patch bus SPI display"},
    {"1.7", "Display esterno 2.8\" specchio"},
    {"1.6", "Diagnostica registri USB"},
    {"1.5", "Hint diagnosi su schermata Radio"},
    {"1.4", "Diagnostica collegamento USB"},
    {"1.3", "CW: WPM/tono regolabili in sessione"},
    {"1.2", "CW: impostazioni TX dedicate"},
    {"1.1", "Koch: spaziatura + digita in RX"},
    {"1.1", "Pagina Contest (lista + dettaglio)"},
    {"1.0", "Unione OLR Suite + 705-Sat"},
};
static const int CHANGELOG_N = sizeof(CHANGELOG) / sizeof(CHANGELOG[0]);

// =====================================================================
//  CONTEST — Lista contest radioamatoriali (Step 1: dati hardcoded)
//  I prossimi step aggiungeranno download iCal da WA7BNM e cache SD.
// =====================================================================
struct ContestEntry {
    const char* name;
    const char* mode;
    const char* bands;
    const char* exchange;
    const char* date;
    const char* url;
};

static const ContestEntry CONTESTS[] = {
    {"ARRL DX CW",        "CW",    "160-10m", "RST + State/Province",  "feb (3o wknd)",    "arrl.org/arrl-dx"},
    {"ARRL DX SSB",       "SSB",   "160-10m", "RS + State/Province",   "mar (1o wknd)",    "arrl.org/arrl-dx"},
    {"CQ WPX SSB",        "SSB",   "160-10m", "RS + Serial",           "mar (ult. wknd)",  "cqwpx.com"},
    {"SP DX Contest",     "MIX",   "80-10m",  "RST + 2-let SP area",   "apr (1o wknd)",    "spdxcontest.pzk.org.pl"},
    {"ARI Intl DX",       "MIX",   "160-10m", "RST + prov. IT (ITA)",  "mag (1o wknd)",    "aridx.i2wij.com"},
    {"CQ WPX CW",         "CW",    "160-10m", "RST + Serial",          "mag (ult. wknd)",  "cqwpx.com"},
    {"IARU HF World",     "MIX",   "160-10m", "RST + ITU Zone",        "lug (2o wknd)",    "iaru-hf.org"},
    {"RSGB IOTA",         "MIX",   "80-10m",  "RST + Serial + IOTA",   "lug (ult. wknd)",  "rsgbcc.org/hf"},
    {"WAE DX CW",         "CW",    "80-10m",  "RST + Serial + QTC",    "ago (2o wknd)",    "darc.de/wae"},
    {"WAE DX SSB",        "SSB",   "80-10m",  "RS + Serial + QTC",     "set (2o wknd)",    "darc.de/wae"},
    {"CQ WW RTTY",        "RTTY",  "80-10m",  "RST + CQZ + State",     "set (ult. wknd)",  "cqwwrtty.com"},
    {"Scand. Activity CW","CW",    "80-10m",  "RST + Serial",          "ott (2o wknd)",    "sactest.net"},
    {"CQ WW DX SSB",      "SSB",   "160-10m", "RS + CQ Zone",          "ott (ult. wknd)",  "cqww.com"},
    {"Russian WW CW",     "CW",    "160-10m", "RST + 2-let area RU",   "nov (2o wknd)",    "rdxc.org"},
    {"OK/OM DX CW",       "CW",    "80-10m",  "RST + 3-let distr.",    "nov (2o wknd)",    "okomdx.crk.cz"},
    {"CQ WW DX CW",       "CW",    "160-10m", "RST + CQ Zone",         "nov (ult. wknd)",  "cqww.com"},
    {"ARRL 160m",         "CW",    "160m",    "RST + ARRL Section",    "dic (1o wknd)",    "arrl.org/160-meter"},
    {"Marconi Memorial",  "CW",    "VHF 2m",  "RST + Locator",         "dic (1o wknd)",    "arimilano.it"},
    {"ARRL 10m",          "MIX",   "10m",     "RST + State/Serial",    "dic (2o wknd)",    "arrl.org/10-meter"},
};
static const int CONTESTS_N = sizeof(CONTESTS) / sizeof(CONTESTS[0]);
// contestSel e contestTop sono dichiarati in testa al file

// =====================================================================
//  CALENDARIO CONTEST (feed RSS del WA7BNM Contest Calendar, contestcalendar.com)
//  Si scaricano i contest dei prossimi giorni (il feed copre ~8 giorni), si salvano sulla SD
//  (/CONTEST/cache.txt) e si riscaricano solo se i dati hanno piu' di 12 ore. Senza rete si vede
//  l'ultimo elenco salvato; se non c'e' nemmeno quello, l'elenco "tipico" qui sopra.
//  Una richiesta ogni 12 ore al massimo (automatica) e mai piu' di una al minuto (manuale, tasto R).
// =====================================================================
#define CST_DIR  "/CONTEST"
#define CST_FILE "/CONTEST/cache.txt"
#define CST_TMP  "/CONTEST/cache.tmp"
static const char* const CST_URL = "https://contestcalendar.com/calendar.rss";
static const uint32_t CST_REFRESH_S = 12UL * 3600UL;       // i dati si considerano freschi per 12 ore
static const unsigned long CST_MIN_RETRY_MS = 60000UL;     // tra due tentativi di rete almeno un minuto
static const long CST_HORIZON_MIN = 10L * 1440L;           // si mostrano al massimo i prossimi 10 giorni
const int MAX_CEV = 30;               // ridotto da 56 (il feed WA7BNM copre ~8 giorni): libera ~2,3KB di RAM
ContestEv cev[MAX_CEV];
int cevN = 0;
uint32_t cevDownloaded = 0;                // quando e' stato scaricato (secondi dal 2000), 0 = non noto
int cevView[MAX_CEV];
int cevViewN = 0;
unsigned long cstLastTry = 0;
String cstStatus = "";
uint16_t cstStatusCol = TFT_LIGHTGREY;

static uint32_t cstNowEpoch() { return clockBaseEpoch + (millis() - clockRefMillis) / 1000UL; }
// minuti dal 1970 (UTC) adesso; -1 se l'ora non e' impostata
static long cstNowMin() {
    if (!clockSet) return -1;
    int Y, M, D, h, mi, s;
    clockNow(Y, M, D, h, mi, s);
    return daysFromCivil(Y, M, D) * 1440L + h * 60 + mi;
}
static void cstSort(ContestEv* a, int n) {
    for (int i = 1; i < n; i++) {
        ContestEv x = a[i];
        int j = i - 1;
        while (j >= 0 && a[j].start > x.start) { a[j + 1] = a[j]; j--; }
        a[j + 1] = x;
    }
}

static void cstSave() {
    if (!sdOk || cevN == 0) return;
    SD.mkdir(CST_DIR);
    SD.remove(CST_TMP);
    File f = SD.open(CST_TMP, FILE_WRITE);
    if (!f) return;
    f.print("V1\n");
    f.printf("DL;%lu\n", (unsigned long)cevDownloaded);
    for (int i = 0; i < cevN; i++) {
        const ContestEv& e = cev[i];
        char nm[sizeof(e.name)], wh[sizeof(e.when)];
        strcpy(nm, e.name); strcpy(wh, e.when);
        for (char* c = nm; *c; c++) if (*c == ';') *c = ',';
        for (char* c = wh; *c; c++) if (*c == ';') *c = ',';
        f.printf("E;%lu;%lu;%d;%d;%s;%s;%s;%s\n", (unsigned long)e.start, (unsigned long)e.end, e.local, e.weekly, e.mode, e.ref, wh, nm);
    }
    f.close();
    SD.remove(CST_FILE);
    SD.rename(CST_TMP, CST_FILE);
}
static void cstLoad() {
    cevN = 0;
    cevDownloaded = 0;
    if (!sdOk || !SD.exists(CST_FILE)) return;
    File f = SD.open(CST_FILE, FILE_READ);
    if (!f) return;
    while (f.available() && cevN < MAX_CEV) {
        String ln = f.readStringUntil('\n');
        ln.trim();
        if (ln.startsWith("DL;")) { cevDownloaded = (uint32_t)strtoul(ln.c_str() + 3, nullptr, 10); continue; }
        if (!ln.startsWith("E;")) continue;
        String fld[8];
        int n = 0, st = 2;
        for (int i = 2; i <= (int)ln.length() && n < 8; i++) {
            if (i == (int)ln.length() || (ln[i] == ';' && n < 7)) { fld[n++] = ln.substring(st, i); st = i + 1; }
        }
        if (n < 8) continue;
        ContestEv& e = cev[cevN];
        memset(&e, 0, sizeof(e));
        e.start = (uint32_t)strtoul(fld[0].c_str(), nullptr, 10);
        e.end = (uint32_t)strtoul(fld[1].c_str(), nullptr, 10);
        e.local = fld[2].toInt() != 0;
        e.weekly = fld[3].toInt() != 0;
        copyStr(e.mode, sizeof(e.mode), fld[4]);
        copyStr(e.ref, sizeof(e.ref), fld[5]);
        copyStr(e.when, sizeof(e.when), fld[6]);
        copyStr(e.name, sizeof(e.name), fld[7]);
        cevN++;
    }
    f.close();
}

// elenco da mostrare: quelli non ancora finiti e entro l'orizzonte, in ordine di inizio
static void cstBuildView() {
    long now = cstNowMin();
    cevViewN = 0;
    for (int i = 0; i < cevN; i++) {
        const ContestEv& e = cev[i];
        if (now >= 0 && e.start) {
            if ((long)e.end < now - 30 || (long)e.start > now + CST_HORIZON_MIN) continue;
        }
        cevView[cevViewN++] = i;
    }
    for (int i = 1; i < cevViewN; i++) {
        int x = cevView[i], j = i - 1;
        while (j >= 0 && cev[cevView[j]].start > cev[x].start) { cevView[j + 1] = cevView[j]; j--; }
        cevView[j + 1] = x;
    }
    if (contestSel >= cevViewN) contestSel = cevViewN > 0 ? cevViewN - 1 : 0;
}
static bool cstUseStatic() { return cevN == 0; }
static int cstCount() { return cstUseStatic() ? CONTESTS_N : cevViewN; }

static void cstShow(const String& msg, uint16_t col) {
    cstStatus = msg;
    cstStatusCol = col;
    SCR.fillRect(0, 105, 240, 12, TFT_BLACK);
    SCR.setCursor(3, 107);
    SCR.setTextSize(1);
    SCR.setTextColor(col, TFT_BLACK);
    SCR.print(msg);
}

#if FEAT_NET
// Scarica il feed RSS leggendolo a flusso (niente grossi buffer). Ritorna il numero di contest letti,
// -1 errore di rete, -2 annullato, altrimenti il codice HTTP negativo. Sostituisce l'elenco solo a scarico riuscito.
static int cstFetch() {
    ContestEv* tmp = (ContestEv*)malloc(sizeof(ContestEv) * MAX_CEV);
    if (!tmp) return -1;
    int tn = 0;
    WiFiClientSecure cli;
    cli.setInsecure();                                       // solo dati pubblici
    HTTPClient http;
    http.setConnectTimeout(8000);
    http.setTimeout(8000);
    http.useHTTP10(true);
    http.setReuse(false);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setUserAgent("OLR-Suite/" APP_VERSION " (M5Cardputer; WA7BNM contest calendar RSS, max 1 richiesta/12 h)");
    if (!http.begin(cli, CST_URL)) { free(tmp); return -1; }
    int code = http.GET();
    if (code != 200) { http.end(); free(tmp); return code > 0 ? -code : -1; }
    WiFiClient* st = http.getStreamPtr();

    CstRss rss;
    int baseY = 0, baseM = 0;
    if (clockSet) { int Y, M, D, h, mi, s; clockNow(Y, M, D, h, mi, s); baseY = Y; baseM = M; }   // se il feed non dice la data
    rss.begin(tmp, MAX_CEV, baseY, baseM);
    int result = 0;
    unsigned long last = millis();
    uint8_t buf[256];
    while (http.connected() || st->available()) {
        if (syncAborted()) { result = -2; break; }
        int av = st->available();
        if (av <= 0) {
            if (millis() - last > 8000) break;
            delay(5);
            continue;
        }
        int n = st->readBytes(buf, av > (int)sizeof(buf) ? sizeof(buf) : av);
        last = millis();
        rss.feed(buf, n);
    }
    tn = rss.count;
    http.end();
    if (result == 0 && tn > 0) {
        cstSort(tmp, tn);
        memcpy(cev, tmp, sizeof(ContestEv) * tn);
        cevN = tn;
        cevDownloaded = clockSet ? cstNowEpoch() : 0;
        cstSave();
    }
    free(tmp);
    return result < 0 ? result : tn;
}

static void cstAgeText(char* out, size_t n) {
    if (!cevDownloaded || !clockSet || cstNowEpoch() < cevDownloaded) { snprintf(out, n, T("salvato", "saved")); return; }
    uint32_t s = cstNowEpoch() - cevDownloaded;
    if (s < 3600) snprintf(out, n, T("agg. <1h fa", "upd. <1h ago"));
    else if (s < 86400) snprintf(out, n, T("agg. %luh fa", "upd. %luh ago"), (unsigned long)(s / 3600));
    else snprintf(out, n, T("agg. %lug fa", "upd. %lud ago"), (unsigned long)(s / 86400));
}

// connette il WiFi, scarica e si scollega. manual: messaggi anche quando manca la rete
static void cstRefresh(bool manual) {
    cstLastTry = millis() | 1;
    bgSyncCancel();
    if (wifiSavedCount() == 0) { if (manual) cstShow(T("Nessuna rete WiFi: vedi Settaggi", "No WiFi network: see Settings"), TFT_RED); return; }
    bool shareWifi = false;
#if FEAT_SAT
    shareWifi = radioUsesWifi() && radioCfg.mode == icom705::MODE_NET && WiFi.status() == WL_CONNECTED;
    if (radioUsesWifi() && !shareWifi) { if (manual) cstShow(T("Radio collegata (AP): niente internet", "Radio connected (AP): no internet"), TFT_ORANGE); return; }
#endif
    if (!shareWifi && WiFi.status() != WL_CONNECTED) {
        int wr = wifiConnectBest(cstShow);
        if (wr < 0) {
            WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
            if (wr == -2) cstShow(T("Annullato", "Cancelled"), TFT_ORANGE);
            else if (manual || cevN == 0) cstShow(wr == -3 ? T("Nessuna rete nota qui vicino", "No known network nearby") : T("WiFi non connesso", "WiFi not connected"), TFT_ORANGE);
            return;
        }
        if (autoSyncTime && !clockSynced) ntpStart();
    }
    cstShow(T("Scarico il calendario WA7BNM...", "Downloading WA7BNM calendar..."), TFT_YELLOW);
    int r = cstFetch();
    if (!shareWifi) { WiFi.disconnect(true); WiFi.mode(WIFI_OFF); }
    if (r > 0) {
        contestSel = 0; contestTop = 0;
        cstBuildView();
        char m[48];
        snprintf(m, sizeof(m), T("Aggiornato: %d contest", "Updated: %d contests"), r);
        cstShow(m, TFT_GREEN);
    } else if (r == -2) cstShow(T("Annullato", "Cancelled"), TFT_ORANGE);
    else { char cb[48]; snprintf(cb, sizeof(cb), T("Errore rete %d heap:%u", "Network error %d heap:%u"), r, (unsigned)ESP.getFreeHeap()); cstShow(cb, TFT_ORANGE); }
}
#else
static void cstAgeText(char* out, size_t n) { snprintf(out, n, T("salvato", "saved")); }
static void cstRefresh(bool) {}
#endif

// all'apertura: carica quanto salvato e, se i dati sono vecchi o mancano, prova ad aggiornare
void contestOpen() {
    cstLoad();
    contestSel = 0; contestTop = 0;
    cstBuildView();
    cstStatus = "";
    cstAutoStart = true;
    currentAppState = APP_CONTEST_LIST;
    needsRedraw = true;
}
static void cstAutoRefresh() {
    bool stale = cevN == 0 || !clockSet || cevDownloaded == 0 || cstNowEpoch() < cevDownloaded || cstNowEpoch() - cevDownloaded > CST_REFRESH_S;
    if (!stale) return;
    cstRefresh(false);
    needsRedraw = true;
}

// "Sa 31 12:00Z" a partire dai minuti dal 1970; shift = minuti da aggiungere (ora locale)
static void cstFmt(uint32_t m, int shiftMin, bool utcMark, char* out, size_t n) {
    uint32_t sec = (uint32_t)(((int64_t)m + shiftMin - 10957LL * 1440LL) * 60LL);      // secondi dal 2000
    int Y, M, D, h, mi, s;
    fromEpoch(sec, Y, M, D, h, mi, s);
    long days = (long)((int64_t)(m + shiftMin) / 1440);
    int wd = (int)((days + 4) % 7);                       // 1/1/1970 era giovedi'
    snprintf(out, n, "%s %02d %02d:%02d%s", CST_WD[wd], D, h, mi, utcMark ? "Z" : "");
}
static void cstDelta(long mins, char* out, size_t n) {
    if (mins < 0) mins = -mins;
    if (mins >= 1440) snprintf(out, n, T("%ldg %ldh", "%ldd %ldh"), mins / 1440, (mins % 1440) / 60);
    else if (mins >= 60) snprintf(out, n, "%ldh %ldm", mins / 60, mins % 60);
    else snprintf(out, n, "%ldm", mins);
}

static void drawContestListExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    extLcd.fillRect(0, 0, 320, 26, 0x0841);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_YELLOW, 0x0841);
    extLcd.setCursor(6, 5);
    extLcd.print(cstUseStatic() ? T("CONTEST (elenco tipico)", "CONTEST (typical list)") : "CONTEST WA7BNM");
    int total = cstCount();
    char hdr[28];
    if (cstUseStatic()) snprintf(hdr, sizeof(hdr), "%d/%d", total ? contestSel + 1 : 0, total);
    else {
        char age[16]; cstAgeText(age, sizeof(age));
        snprintf(hdr, sizeof(hdr), "%s  %d/%d", age, total ? contestSel + 1 : 0, total);
    }
    extLcd.setTextColor(TFT_LIGHTGREY, 0x0841);
    int hw = extLcd.textWidth(hdr);
    extLcd.setCursor(314 - hw, 5); extLcd.print(hdr);

    long now = cstNowMin();
    if (!cstUseStatic() && cevViewN == 0) {
        extLcd.setTextSize(1);
        extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
        extLcd.setCursor(8, 60); extLcd.print(T("Nessun contest nei prossimi giorni.", "No contests in the next days."));
        extLcd.setTextColor(TFT_DARKGREY, TFT_BLACK);
        extLcd.setCursor(8, 90); extLcd.print(T("R = aggiorna dal calendario WA7BNM", "R = update from WA7BNM calendar"));
    }
    const int ROWS = 8, ROWH = 20;
    for (int r = 0; r < ROWS; r++) {
        int i = contestTop + r;
        if (i >= total) break;
        int y = 32 + r * ROWH;
        bool sel = (i == contestSel);
        char ln[64];
        bool ongoing = false;
        if (cstUseStatic()) snprintf(ln, sizeof(ln), "%-26.26s %-4.4s %s", CONTESTS[i].name, CONTESTS[i].mode, CONTESTS[i].date);
        else {
            const ContestEv& e = cev[cevView[i]];
            char w[16] = "?";
            ongoing = now >= 0 && e.start && (long)e.start <= now && now <= (long)e.end;
            if (e.start) cstFmt(e.start, 0, !e.local, w, sizeof(w));
            snprintf(ln, sizeof(ln), "%c%-14.14s %-26.26s %-4.4s", ongoing ? '*' : ' ', w, e.name, e.mode);
        }
        if (sel) { extLcd.fillRect(0, y - 2, 320, ROWH, TFT_GREEN); extLcd.setTextColor(TFT_BLACK, TFT_GREEN); }
        else extLcd.setTextColor(ongoing ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
        extLcd.setTextSize(1);           // a size 2 la riga (fino a 47 caratteri) andava a capo: a 320px ci stanno ~26 car.
        extLcd.setCursor(6, y + 5);
        extLcd.print(ln);
    }
    if (cstStatus.length()) {
        extLcd.setTextSize(2);
        extLcd.setTextColor(cstStatusCol, TFT_BLACK);
        extLcd.setCursor(6, 206); extLcd.print(cstStatus.c_str());
    } else if (!cstUseStatic()) {
        extLcd.setTextSize(1);
        extLcd.setTextColor(TFT_DARKGREY, TFT_BLACK);
        extLcd.setCursor(6, 207); extLcd.print(T("* in corso   ore UTC (Z)   WA7BNM", "* running   UTC hours (Z)   WA7BNM"));
    } else {
        extLcd.setTextSize(1);
        extLcd.setTextColor(TFT_ORANGE, TFT_BLACK);
        extLcd.setCursor(6, 207); extLcd.print(T("Dati indicativi: R scarica il calendario", "Sample data: R downloads the calendar"));
    }
}
static void drawContestList() {
    if (extEnabled) { extBeginNative(); drawContestListExt(); }
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextWrap(false);
    SCR.setTextSize(1);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.setCursor(4, 3);
    SCR.print(cstUseStatic() ? T("CONTEST (elenco tipico)", "CONTEST (typical list)") : "CONTEST WA7BNM");
    int total = cstCount();
    char hdr[28];
    if (cstUseStatic()) snprintf(hdr, sizeof(hdr), "%d/%d", total ? contestSel + 1 : 0, total);
    else {
        char age[16];
        cstAgeText(age, sizeof(age));
        snprintf(hdr, sizeof(hdr), "%s  %d/%d", age, total ? contestSel + 1 : 0, total);
    }
    SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
    SCR.setCursor(236 - SCR.textWidth(hdr), 3);
    SCR.print(hdr);

    const int ROWS = 8;
    const int ROWH = 11;
    if (contestSel < contestTop) contestTop = contestSel;
    if (contestSel >= contestTop + ROWS) contestTop = contestSel - ROWS + 1;
    long now = cstNowMin();
    if (!cstUseStatic() && cevViewN == 0) {
        SCR.setTextColor(TFT_WHITE, TFT_BLACK);
        SCR.setCursor(5, 40); SCR.print(T("Nessun contest nei prossimi giorni.", "No contests in the next days."));
        SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
        SCR.setCursor(5, 54); SCR.print(T("R = aggiorna dal calendario WA7BNM", "R = update from WA7BNM calendar"));
    }
    for (int r = 0; r < ROWS; r++) {
        int i = contestTop + r;
        if (i >= total) break;
        int y = 15 + r * ROWH;
        bool sel = (i == contestSel);
        char ln[48];
        bool ongoing = false;
        if (cstUseStatic()) snprintf(ln, sizeof(ln), " %-20.20s %-4.4s %s", CONTESTS[i].name, CONTESTS[i].mode, CONTESTS[i].date);
        else {
            const ContestEv& e = cev[cevView[i]];
            char w[16] = "?";
            ongoing = now >= 0 && e.start && (long)e.start <= now && now <= (long)e.end;
            if (e.start) cstFmt(e.start, 0, !e.local, w, sizeof(w));
            snprintf(ln, sizeof(ln), "%c%-12.12s %-20.20s %-4.4s", ongoing ? '*' : ' ', w, e.name, e.mode);
        }
        if (sel) {
            SCR.fillRect(2, y - 1, 236, ROWH, TFT_GREEN);
            SCR.setTextColor(TFT_BLACK, TFT_GREEN);
        } else {
            SCR.setTextColor(ongoing ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
        }
        SCR.setCursor(4, y + 1);
        SCR.print(ln);
    }
    if (cstStatus.length()) cstShow(cstStatus, cstStatusCol);
    else if (!cstUseStatic()) {
        SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
        SCR.setCursor(3, 107);
        SCR.print(T("* in corso   ore UTC (Z)   WA7BNM", "* running   UTC hours (Z)   WA7BNM"));
    } else {
        SCR.setTextColor(TFT_ORANGE, TFT_BLACK);
        SCR.setCursor(3, 107);
        SCR.print(T("Dati indicativi: R scarica il calendario", "Sample data: R downloads the calendar"));
    }
    drawHint(T(K_UP K_DN " scorri  R aggiorna  INVIO  ESC", K_UP K_DN " scroll  R update  ENTER  ESC"));
}

static void handleContestListInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;
    if (escPressed()) { currentAppState = LAUNCHER; needsRedraw = true; return; }
    int total = cstCount();
    if (total > 0) {
        if (navPrev(false)) { contestSel = (contestSel - 1 + total) % total; cstStatus = ""; needsRedraw = true; }
        if (navNext(false)) { contestSel = (contestSel + 1) % total; cstStatus = ""; needsRedraw = true; }
    }
    if (kb.isKeyPressed('r') || kb.isKeyPressed('R')) {
        if (millis() - cstLastTry < CST_MIN_RETRY_MS && cstLastTry) cstShow(T("Aspetta un minuto tra due richieste", "Wait one minute between requests"), TFT_ORANGE);
        else { cstRefresh(true); needsRedraw = true; }
        return;
    }
    if (kb.isKeyPressed(KEY_ENTER) && total > 0) {
        currentAppState = APP_CONTEST_DETAIL;
        needsRedraw = true;
    }
}

static void drawContestDetail() {
    if (extEnabled) extBeginMirror();
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextWrap(false);
    int total = cstCount();
    if (contestSel < 0 || contestSel >= total) {
        currentAppState = APP_CONTEST_LIST; needsRedraw = true; return;
    }
    if (cstUseStatic()) {
        const ContestEntry& c = CONTESTS[contestSel];
        SCR.setTextSize(2);
        SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
        SCR.drawCentreString(c.name, 120, 4, 1);
        SCR.setTextSize(1);
        int y = 28;
        auto fld = [&](uint16_t col, const char* lbl, const char* val) {
            SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
            SCR.setCursor(6, y); SCR.print(lbl);
            SCR.setTextColor(col, TFT_BLACK);
            SCR.setCursor(80, y); SCR.print(val);
            y += 12;
        };
        fld(TFT_CYAN,  T("Modo:", "Mode:"),   c.mode);
        fld(TFT_CYAN,  T("Bande:", "Bands:"),  c.bands);
        fld(TFT_GREEN, T("Quando:", "When:"), c.date);
        y += 2;
        SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
        SCR.setCursor(6, y); SCR.print(T("Scambio:", "Exchange:"));
        SCR.setTextColor(TFT_WHITE, TFT_BLACK);
        SCR.setCursor(6, y + 11); SCR.print(c.exchange);
        y += 24;
        SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
        SCR.setCursor(6, y); SCR.print(T("Sito:", "Site:"));
        SCR.setTextColor(TFT_CYAN, TFT_BLACK);
        SCR.setCursor(6, y + 11); SCR.print(c.url);
        drawHint(T("ESC indietro", "ESC back"));
        return;
    }
    const ContestEv& e = cev[cevView[contestSel]];
    long now = cstNowMin();
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.setTextSize(1.5f);
    if (SCR.textWidth(e.name) > 232) SCR.setTextSize(1);
    SCR.setCursor(4, 4);
    SCR.print(e.name);
    SCR.setTextSize(1);
    int y = 24;
    auto fld = [&](uint16_t col, const char* lbl, const char* val) {
        SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
        SCR.setCursor(6, y); SCR.print(lbl);
        SCR.setTextColor(col, TFT_BLACK);
        SCR.setCursor(66, y); SCR.print(val);
        y += 12;
    };
    char b1[40], b2[40];
    if (e.start) {
        cstFmt(e.start, 0, !e.local, b1, sizeof(b1));
        fld(TFT_GREEN, T("Inizio:", "Start:"), b1);
        cstFmt(e.end, 0, !e.local, b1, sizeof(b1));
        fld(TFT_GREEN, T("Fine:", "End:"), b1);
        if (!e.local) {
            cstFmt(e.start, utcOffsetMin, false, b1, sizeof(b1));
            offsetStr(b2, sizeof(b2));
            char loc[56];
            snprintf(loc, sizeof(loc), "%s (%s)", b1, b2);
            fld(TFT_CYAN, T("Locale:", "Local:"), loc);
        }
        if (now >= 0) {
            char d[24];
            if ((long)e.end < now) fld(TFT_DARKGREY, T("Stato:", "Status:"), T("terminato", "finished"));
            else if ((long)e.start <= now) { cstDelta((long)e.end - now, d, sizeof(d)); snprintf(b1, sizeof(b1), T("IN CORSO, finisce tra %s", "RUNNING, ends in %s"), d); fld(TFT_ORANGE, T("Stato:", "Status:"), b1); }
            else { cstDelta((long)e.start - now, d, sizeof(d)); snprintf(b1, sizeof(b1), T("inizia tra %s", "starts in %s"), d); fld(TFT_WHITE, T("Stato:", "Status:"), b1); }
        }
    }
    fld(TFT_WHITE, T("Orari:", "Times:"), e.when);
    fld(TFT_CYAN, T("Modo:", "Mode:"), e.mode);
    SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
    SCR.setCursor(6, y); SCR.print(T("Regole:", "Rules:"));
    SCR.setTextColor(TFT_CYAN, TFT_BLACK);
    SCR.setCursor(66, y); SCR.print("contestcalendar.com");
    y += 11;
    SCR.setCursor(66, y);
    SCR.printf("%s?ref=%s", e.weekly ? "weeklycontdetails" : "contestdetails", e.ref);
    drawHint(T(K_UP K_DN " altro contest   ESC indietro", K_UP K_DN " other contest   ESC back"));
}

static void handleContestDetailInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;
    if (escPressed()) { currentAppState = APP_CONTEST_LIST; needsRedraw = true; return; }
    int total = cstCount();
    if (total > 0) {
        if (navPrev(false)) { contestSel = (contestSel - 1 + total) % total; needsRedraw = true; }
        if (navNext(false)) { contestSel = (contestSel + 1) % total; needsRedraw = true; }
    }
}

void drawInfoExt();
void drawInfo() {
    if (extEnabled) { extBeginNative(); drawInfoExt(); }
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextWrap(false, false);        // niente auto-wrap: evitiamo sovrapposizioni se una riga eccede
    SCR.setTextSize(1);
    SCR.setCursor(3, 2);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.printf("%s  v%s", APP_NAME, APP_VERSION);
    char b[64];
    int y = 16;
    auto line = [&](uint16_t col, const char* t) {
        SCR.setTextSize(1.25f);
        SCR.setCursor(5, y);
        SCR.setTextColor(col, TFT_BLACK);
        SCR.print(t);
        y += 13;
    };
    if (pInfoPage == 0) {
        line(TFT_GREEN, "de IU1OLR - M5Stack Cardputer ADV");
        snprintf(b, sizeof(b), "Build: %s", __DATE__);
        line(TFT_WHITE, b);
        if (battLevel >= 0) snprintf(b, sizeof(b), T("Batteria: %d%%", "Battery: %d%%"), battLevel); else snprintf(b, sizeof(b), T("Batteria: n.d.", "Battery: n/a"));
        line(TFT_WHITE, b);
        snprintf(b, sizeof(b), T("Memoria libera: %u kB", "Free memory: %u kB"), (unsigned)(ESP.getFreeHeap() / 1024));
        line(TFT_WHITE, b);
        if (sdOk) snprintf(b, sizeof(b), T("SD: ok, %u MB totali", "SD: ok, %u MB total"), (unsigned)(SD.cardSize() / (1024ULL * 1024ULL)));
        else snprintf(b, sizeof(b), T("SD: assente", "SD: missing"));
        line(sdOk ? TFT_WHITE : TFT_RED, b);
#if FEAT_SAT
        if (qthOk) snprintf(b, sizeof(b), "QTH %s  %.3f %.3f  %dm", qthLoc, qthLat, qthLon, qthAltM);
        else snprintf(b, sizeof(b), T("QTH: locatore da inserire", "QTH: locator not set"));
        line(qthOk ? TFT_WHITE : TFT_RED, b);
        int withTle = 0;
        for (int i = 0; i < nSats; i++) if (sats[i].hasTle) withTle++;
        snprintf(b, sizeof(b), T("Satelliti: %d, con TLE: %d", "Satellites: %d, with TLE: %d"), nSats, withTle);
        line(TFT_WHITE, b);
#endif
#if FEAT_NET
        snprintf(b, sizeof(b), T("Ora UTC: %s", "UTC time: %s"), clockSynced ? T("sincronizzata", "synced") : (clockSet ? T("manuale", "manual") : T("non impostata", "not set")));
        line(clockSynced ? TFT_GREEN : TFT_YELLOW, b);
        snprintf(b, sizeof(b), T("Reti WiFi salvate: %d   Nominativo: %s", "Saved WiFi: %d   Callsign: %s"), wifiSavedCount(), opCallsign);
        line(TFT_WHITE, b);
#endif
#if FEAT_LOG
        if (spotOkMillis == 0) snprintf(b, sizeof(b), T("Spot in memoria: POTA/SOTA %d, DX %d (mai agg.)", "Spots in memory: POTA/SOTA %d, DX %d (never upd.)"), pspotCount, spotCount);
        else snprintf(b, sizeof(b), T("Spot: POTA/SOTA %d, DX %d (%lu min fa)", "Spots: POTA/SOTA %d, DX %d (%lu min ago)"), pspotCount, spotCount, (millis() - spotOkMillis) / 60000UL);
        line(TFT_CYAN, b);
        snprintf(b, sizeof(b), T("Ult. scarico: P%d S%d DX%d  auto:%d min", "Last dl: P%d S%d DX%d  auto:%d min"), spotTaskA, spotTaskB, clSnapN, autoSpotMin);
        line(TFT_LIGHTGREY, b);
#endif
    } else if (pInfoPage == 1) {
        line(TFT_CYAN, T("; . = su/giu    , / = valore", "; . = up/down    , / = value"));
        line(TFT_WHITE, T("INVIO conferma   ESC indietro", "ENTER confirm   ESC back"));
#if FEAT_LOG
        line(TFT_WHITE, T("Log: TAB stat, U annulla, C correggi", "Log: TAB stats, U delete, C edit"));
        line(TFT_WHITE, "Cluster, POTA/SOTA:");
        line(TFT_WHITE, T(" B banda  M modo  S fonte  R agg.", " B band  M mode  S source  R refr."));
        line(TFT_WHITE, T(" INVIO = porta lo spot nel Log", " ENTER = copy the spot to the Log"));
#endif
#if FEAT_SAT
        line(TFT_WHITE, T("Passaggi: F preferiti  R ricalcola", "Passes: F favourites  R recompute"));
        line(TFT_WHITE, T("Satelliti: SPAZIO = preferito", "Satellites: SPACE = favourite"));
        line(TFT_WHITE, T("Tracking: su/giu transponder", "Tracking: up/down transponder"));
        line(TFT_WHITE, T(" , / sintonia lineari (1 kHz)", " , / linear tuning (1 kHz)"));
        line(TFT_WHITE, T(" SPAZIO centro   TAB dettagli", " SPACE centre   TAB details"));
#endif
#if FEAT_CW
        line(TFT_WHITE, T("Koch: +1 carattere con 90% su 10", "Koch: +1 char with 90% over 10"));
#endif
        line(TFT_WHITE, T("Impostazioni: /config.txt su SD", "Settings: /config.txt on SD"));
    } else {
        line(TFT_YELLOW, T("Ultime novita':", "Latest changes:"));
        // Solo le 3 release piu' recenti, nota troncata per stare in 240 px a textSize 1.25
        const int MAX_ROWS = 3;
        const int MAX_NOTE_CHARS = 28;   // ~30 colonne a textSize 1.25 su 240 px
        for (int k = 0; k < CHANGELOG_N && k < MAX_ROWS; k++) {
            char nb[48];
            strncpy(nb, CHANGELOG[k].note, MAX_NOTE_CHARS);
            nb[MAX_NOTE_CHARS] = 0;
            snprintf(b, sizeof(b), "v%s %s", CHANGELOG[k].ver, nb);
            line(k == 0 ? TFT_GREEN : TFT_WHITE, b);
        }
    }
    // Footer rimosso: le pagine 1/2/3 scorrono con frecce come sempre, ESC esce
}

void drawInfoExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    extLcd.setTextWrap(false, false);       // niente auto-wrap: evita sovrapposizioni tra righe
    // Barra titolo
    extLcd.fillRect(0, 0, 320, 24, 0x0841);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_YELLOW, 0x0841);
    extLcd.setCursor(4, 4); extLcd.print(APP_NAME);
    char hd[16]; snprintf(hd, sizeof(hd), "v%s", APP_VERSION);
    extLcd.setTextColor(TFT_GREEN, 0x0841);
    extLcd.setCursor(260, 4); extLcd.print(hd);

    if (pInfoPage == 0) {
        // Pagina 0: informazioni sistema
        extLcd.setTextSize(2);
        extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
        extLcd.setCursor(10, 36); extLcd.printf("Build: %s", __DATE__);
        extLcd.setCursor(10, 58); extLcd.print("de IU1OLR");
        extLcd.setCursor(10, 80); extLcd.printf(T("Batteria: %s%d%%", "Battery: %s%d%%"), battLevel < 0 ? "n.d. " : "", battLevel < 0 ? 0 : battLevel);
        extLcd.setCursor(10, 102); extLcd.printf(T("Memoria libera: %u kB", "Free memory: %u kB"), (unsigned)(ESP.getFreeHeap() / 1024));
        extLcd.setTextColor(sdOk ? TFT_WHITE : TFT_RED, TFT_BLACK);
        extLcd.setCursor(10, 124);
        if (sdOk) extLcd.printf("SD: %u MB", (unsigned)(SD.cardSize() / (1024ULL * 1024ULL)));
        else extLcd.print(T("SD: assente", "SD: missing"));
#if FEAT_NET
        extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
        extLcd.setCursor(10, 146); extLcd.printf(T("Nominativo: %s", "Callsign: %s"), opCallsign[0] ? opCallsign : T("(da inserire)", "(not set)"));
#endif
#if FEAT_SAT
        if (qthOk) { extLcd.setCursor(10, 168); extLcd.printf("QTH: %s", qthLoc); }
#endif
    } else if (pInfoPage == 1) {
        // Pagina 1: aiuto
        extLcd.setTextSize(2);
        extLcd.setTextColor(TFT_CYAN, TFT_BLACK);
        extLcd.setCursor(10, 36); extLcd.print(T("Tasti principali", "Main keys"));
        extLcd.setTextSize(1);
        extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
        int y = 62;
        auto l = [&](const char* t) { extLcd.setCursor(14, y); extLcd.print(t); y += 12; };
        l(T("; .  = su / giu'", "; .  = up / down"));
        l(T(", /  = valore (indietro / avanti)", ", /  = value (back / forward)"));
        l(T("INVIO = conferma   ESC = indietro", "ENTER = confirm   ESC = back"));
        l("");
        l(T("Log: TAB stat, U annulla, C correggi", "Log: TAB stats, U delete, C edit"));
        l("Cluster, POTA/SOTA:");
        l(T("  B banda  M modo  S fonte  R agg.", "  B band  M mode  S source  R refr."));
        l(T("  INVIO = porta lo spot nel Log", "  ENTER = copy the spot to the Log"));
        l(T("Satelliti:", "Satellites:"));
        l(T("  passaggi: F preferiti, R ricalcola", "  passes: F favourites, R recompute"));
        l(T("  tracking: su/giu transponder, TAB", "  tracking: up/down transponder, TAB"));
        l(T("CW Koch: +1 carattere con 90% su 10", "CW Koch: +1 char with 90% over 10"));
    } else {
        // Pagina 2: changelog - solo le ultime 3 versioni, testo troncato per non andare a capo
        extLcd.setTextSize(2);
        extLcd.setTextColor(TFT_YELLOW, TFT_BLACK);
        extLcd.setCursor(10, 36); extLcd.print(T("Ultime novita'", "Latest changes"));
        extLcd.setTextSize(1.5f);
        extLcd.setTextWrap(false, false);
        const int MAX_ROWS = 3;
        const int MAX_NOTE_CHARS = 26;
        int y = 66;
        for (int k = 0; k < CHANGELOG_N && k < MAX_ROWS; k++) {
            char nb[48];
            strncpy(nb, CHANGELOG[k].note, MAX_NOTE_CHARS);
            nb[MAX_NOTE_CHARS] = 0;
            uint16_t col = k == 0 ? TFT_GREEN : TFT_WHITE;
            extLcd.setTextColor(col, TFT_BLACK);
            extLcd.setCursor(10, y);
            extLcd.printf("v%s %s", CHANGELOG[k].ver, nb);
            y += 36;
        }
    }

    // Pie di pagina
    extLcd.setTextSize(1);
    extLcd.setTextColor(TFT_DARKGREY, TFT_BLACK);
    char foot[32];
    snprintf(foot, sizeof(foot), T("pagina %d/3   ; pag.prec   . pag.succ", "page %d/3   ; prev.page   . next page"), pInfoPage + 1);
    extLcd.setCursor(10, 228); extLcd.print(foot);
}

void handleInfoInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;
    if (escPressed()) { currentAppState = LAUNCHER; needsRedraw = true; return; }
    if (kb.isKeyPressed(';')) { pInfoPage = (pInfoPage + 3 - 1) % 3; needsRedraw = true; }
    else if (kb.isKeyPressed('.') || kb.isKeyPressed(KEY_ENTER)) { pInfoPage = (pInfoPage + 1) % 3; needsRedraw = true; }
}

#if FEAT_LOG
// =====================================================================
//  APP 1 - LIGHT QRP LOG
// =====================================================================
static const char* logExchTypeName(int t) {
    switch (t) { case 1: return T("Provincia", "Province"); case 2: return T("Zona CQ", "CQ zone"); case 3: return T("Regione", "Region"); default: return T("Progressivo", "Serial no."); }
}
// numero totale di voci della schermata Log Setup e posizione del tasto finale:
// 0 Nominativo, 1 Ref POTA/SOTA, 2 Data, 3 Ora, 4 Contest, [5 Tipo scambio se Contest], AVVIA
static int logConfigTotal() { return logContest ? 7 : 6; }
static int logConfigSavePos() { return logContest ? 6 : 5; }

void drawLogConfigExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    extLcd.fillRect(0, 0, 320, 28, 0x0841);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_YELLOW, 0x0841);
    extLcd.setCursor(6, 5); extLcd.print("LOG SETUP");

    auto row = [&](int y, int pos, const char* txt, bool cursor) {
        bool sel = (logConfigPos == pos);
        if (sel) extLcd.fillRect(0, y - 3, 320, 26, TFT_GREEN);
        extLcd.setTextSize(2);
        extLcd.setTextColor(sel ? TFT_BLACK : TFT_WHITE, sel ? TFT_GREEN : TFT_BLACK);
        extLcd.setCursor(8, y);
        extLcd.print(txt);
        if (cursor) extLcd.print("_");
    };
    char b[64];
    snprintf(b, sizeof(b), T("1. Nominativo: %s", "1. Callsign: %s"), opCallsign);
    row(38, 0, b, logConfigPos == 0);
    snprintf(b, sizeof(b), "2. Ref POTA/SOTA: %s", potaRef);
    row(68, 1, b, logConfigPos == 1);
    {   // riga Data/Ora accorpata: testo corto apposta per non andare a capo a 320px;
        // il colore (verde = sincronizzata) sostituisce la scritta "auto" che qui si sovrapponeva al testo
        bool sel3 = (logConfigPos == 2 || logConfigPos == 3);
        int ry = 98;
        if (sel3) extLcd.fillRect(0, ry - 3, 320, 26, TFT_GREEN);
        extLcd.setTextSize(2);
        extLcd.setTextColor(sel3 ? TFT_BLACK : (clockSynced ? TFT_GREEN : TFT_WHITE), sel3 ? TFT_GREEN : TFT_BLACK);
        extLcd.setCursor(8, ry);
        snprintf(b, sizeof(b), T("3. Data/Ora: %s%s %s%s", "3. Date/Time: %s%s %s%s"), dateStr, (logConfigPos == 2 && !clockSynced) ? "_" : "",
                 timeStr, (logConfigPos == 3 && !clockSynced) ? "_" : "");
        extLcd.print(b);
    }
    snprintf(b, sizeof(b), "4. Contest: %s", logContest ? T("SI", "YES") : "NO");
    row(128, 4, b, false);
    int y = 158;
    if (logContest) {
        snprintf(b, sizeof(b), T("5. Scambio ricevuto: %s", "5. Rcvd exchange: %s"), logExchTypeName(logExchType));
        row(y, 5, b, false);
        y += 30;
    }
    row(y, logConfigSavePos(), T("[ AVVIA LOGGING QSO ]", "[ START QSO LOGGING ]"), false);

    extLcd.setTextSize(1);
    if (!clockSynced) {
        char ob[16]; offsetStr(ob, sizeof(ob));
        extLcd.setTextColor(TFT_DARKGREY, TFT_BLACK);
        extLcd.setCursor(8, y + 24);
        snprintf(b, sizeof(b), T("diff. %s (cambia nei Settaggi)", "offset %s (change in Settings)"), ob);
        extLcd.print(b);
    }
    extLcd.setTextSize(2);
    if (setupError.length() > 0) {
        extLcd.setTextColor(TFT_RED, TFT_BLACK);
        extLcd.setCursor(8, y + 36); extLcd.print(setupError.c_str());
    } else if (bgSyncBusy() && !clockSynced) {
        extLcd.setTextColor(TFT_YELLOW, TFT_BLACK);
        extLcd.setCursor(8, y + 36); extLcd.print(T("Sincronizzazione ora...", "Syncing time..."));
    }
}

void drawLogConfigScreen() {
    if (extEnabled) { extBeginNative(); drawLogConfigExt(); }
    SCR.fillScreen(TFT_BLACK);
    SCR.setCursor(5, 3);
    SCR.setTextSize(1);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.print("Log Setup");

    SCR.setCursor(10, 22);
    SCR.setTextColor(logConfigPos == 0 ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
    SCR.printf(T("1. Nominativo: %s%s", "1. Callsign: %s%s"), opCallsign, logConfigPos == 0 ? "_" : "");

    SCR.setCursor(10, 42);
    SCR.setTextColor(logConfigPos == 1 ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
    SCR.printf("2. Ref POTA/SOTA: %s%s", potaRef, logConfigPos == 1 ? "_" : "");

    // data e ora accorpate su una sola riga (il cursore segue quale dei due campi e' selezionato)
    SCR.setCursor(10, 62);
    SCR.setTextColor((logConfigPos == 2 || logConfigPos == 3) ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
    SCR.printf(clockSynced ? T("3. Data/Ora UTC: %s%s %s%s", "3. Date/Time UTC: %s%s %s%s") : T("3. Data/Ora loc.: %s%s %s%s", "3. Date/Time loc.: %s%s %s%s"),
               dateStr, (logConfigPos == 2 && !clockSynced) ? "_" : "", timeStr, (logConfigPos == 3 && !clockSynced) ? "_" : "");
    if (clockSynced) { SCR.setTextColor(TFT_GREEN, TFT_BLACK); SCR.print(" auto"); }

    SCR.setCursor(10, 78);
    SCR.setTextColor(logConfigPos == 4 ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
    SCR.printf("4. Contest: < %s >", logContest ? T("SI", "YES") : "NO");

    int y = 94;
    if (logContest) {
        SCR.setCursor(10, y);
        SCR.setTextColor(logConfigPos == 5 ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
        SCR.printf(T("5. Scambio ricevuto: < %s >", "5. Rcvd exchange: < %s >"), logExchTypeName(logExchType));
        y += 16;
    }

    SCR.setCursor(10, y);
    bool selSave = logConfigPos == logConfigSavePos();
    SCR.setTextColor(selSave ? TFT_BLACK : TFT_CYAN, selSave ? TFT_CYAN : TFT_BLACK);
    SCR.print(T("[ AVVIA LOGGING QSO ]", "[ START QSO LOGGING ]"));
    y += 14;

    if (!clockSynced) {
        char ob[16]; offsetStr(ob, sizeof(ob));
        SCR.setCursor(10, y);
        SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
        SCR.printf(T("diff. %s (cambia in Settaggi)", "offset %s (change in Settings)"), ob);
        y += 10;
    }

    if (setupError.length() > 0) {
        SCR.setCursor(10, y);
        SCR.setTextColor(TFT_RED, TFT_BLACK);
        SCR.print(setupError);
    } else if (bgSyncBusy() && !clockSynced) {
        SCR.setCursor(10, y);
        SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
        SCR.print(T("Sincronizzazione ora...", "Syncing time..."));
    }
    drawHint(T(K_UP K_DN " campo | INVIO avanti | ESC", K_UP K_DN " field | ENTER next | ESC"));
}

void handleLogConfigInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;

    if (escPressed()) {
        saveConfigToSD();
        currentAppState = LAUNCHER;
        needsRedraw = true;
        return;
    }

    char* fields[4] = {opCallsign, potaRef, dateStr, timeStr};
    const size_t maxLens[4] = {14, 14, 6, 4};
    int total = logConfigTotal();
    int savePos = logConfigSavePos();

    if (navPrev(true)) {
        logConfigPos = (logConfigPos - 1 + total) % total;
        needsRedraw = true;
    } else if (navNext(true)) {
        logConfigPos = (logConfigPos + 1) % total;
        needsRedraw = true;
    } else if (kb.isKeyPressed(KEY_BACKSPACE)) {
        if (logConfigPos < 4 && !(clockSynced && logConfigPos >= 2) && backspaceChar(fields[logConfigPos])) needsRedraw = true;
    } else if (logConfigPos == 4 && (kb.isKeyPressed('-') || kb.isKeyPressed('=') || kb.isKeyPressed(',') || kb.isKeyPressed('/'))) {
        logContest = !logContest;
        needsRedraw = true;
    } else if (logConfigPos == 5 && logContest && (kb.isKeyPressed('-') || kb.isKeyPressed(',') )) {
        logExchType = (logExchType + 3) % 4;
        needsRedraw = true;
    } else if (logConfigPos == 5 && logContest && (kb.isKeyPressed('=') || kb.isKeyPressed('/'))) {
        logExchType = (logExchType + 1) % 4;
        needsRedraw = true;
    } else if (kb.isKeyPressed(KEY_ENTER)) {
        if (logConfigPos < savePos) {
            logConfigPos++;
        } else {
            if (strlen(opCallsign) == 0) {
                setupError = T("Inserisci il tuo nominativo", "Enter your callsign");
                logConfigPos = 0;
                needsRedraw = true;
                return;
            }
            if (clockSynced) syncSetupFieldsFromClock();
            if (!validDateTime()) {
                setupError = bgSyncBusy() ? T("Sincronizzazione ora in corso...", "Time sync in progress...") : T("Data/ora non valide (o: Settaggi>Sync)", "Invalid date/time (or: Settings>Sync)");
                needsRedraw = true;
                return;
            }
            setupError = "";
            saveConfigToSD();
            startLogSession();
            currentAppState = APP_LOG_ENTRY;
            logInputPos = 0;
            memset(logCallsign, 0, sizeof(logCallsign));
            memset(logExchR, 0, sizeof(logExchR));
            lastHeaderMillis = 0;
        }
        needsRedraw = true;
    } else {
        char c = typedChar();
        if (c != 0 && logConfigPos < 4 && !(clockSynced && logConfigPos >= 2)) {
            if (logConfigPos < 2) {
                c = toupper(c);
                if (isalnum(c) || c == '-' || c == '/') {
                    if (appendChar(fields[logConfigPos], maxLens[logConfigPos], c)) needsRedraw = true;
                }
            } else if (isdigit(c)) {
                if (appendChar(fields[logConfigPos], maxLens[logConfigPos], c)) needsRedraw = true;
            }
        }
    }
}

static void notify(const char* msg, uint16_t color) {
    notifyMsg = msg;
    notifyColor = color;
    showSaveNotification = true;
    saveNotificationMillis = millis();
}

// La frequenza si digita in kHz, solo cifre: 07150 / 7150 -> 7.150 MHz, 14250 -> 14.250 MHz
static float freqMhzFromInput() {
    long khz = atol(logFreq);
    if (khz <= 0) return 7.128f;
    return khz / 1000.0f;
}

static void formatFreq(char* out, size_t n) {
    long khz = atol(logFreq);
    if (khz < 0) khz = 0;
    snprintf(out, n, "%ld.%03ld", khz / 1000, khz % 1000);
}

// ---------------------------------------------------------------------
//  ARCHIVIO QSO IN RAM (dupe + contatore attivazione)
//  Regola POTA: stesso nominativo, stessa banda, stesso modo, stesso
//  giorno UTC = un solo QSO valido.
// ---------------------------------------------------------------------
struct QsoRec {
    char call[16];
    char band[6];
    char mode[6];
    uint32_t date;     // YYYYMMDD (UTC)
    uint16_t hhmm;
};
const int MAX_QSO = 100;             // ridotto da 400: libera ~10,5KB di RAM (serviva per il margine TLS)
QsoRec qsoLog[MAX_QSO];
int qsoLogCount = 0;

static uint32_t dateInt(int Y, int M, int D) { return (uint32_t)Y * 10000UL + M * 100 + D; }

// Indicativo "base": ignora /P /M /QRP e prefissi (tiene il pezzo piu' lungo)
static void baseCallOf(const char* in, char* out, size_t n) {
    char best[16] = "";
    char cur[16] = "";
    size_t cl = 0;
    for (size_t i = 0;; i++) {
        char c = in[i];
        if (c == '/' || c == '\0') {
            cur[cl] = '\0';
            if (strlen(cur) > strlen(best)) strcpy(best, cur);
            cl = 0;
            cur[0] = '\0';
            if (c == '\0') break;
        } else if (cl < sizeof(cur) - 1) {
            cur[cl++] = c;
        }
    }
    strncpy(out, best, n - 1);
    out[n - 1] = '\0';
}

static void addQsoRec(const char* call, const char* band, const char* mode, uint32_t date, uint16_t hhmm) {
    if (qsoLogCount >= MAX_QSO) {   // archivio pieno: scarta il piu' vecchio
        memmove(&qsoLog[0], &qsoLog[1], sizeof(QsoRec) * (MAX_QSO - 1));
        qsoLogCount = MAX_QSO - 1;
    }
    QsoRec& r = qsoLog[qsoLogCount++];
    strncpy(r.call, call, sizeof(r.call) - 1);  r.call[sizeof(r.call) - 1] = '\0';
    strncpy(r.band, band, sizeof(r.band) - 1);  r.band[sizeof(r.band) - 1] = '\0';
    strncpy(r.mode, mode, sizeof(r.mode) - 1);  r.mode[sizeof(r.mode) - 1] = '\0';
    r.date = date;
    r.hhmm = hhmm;
}

// QSO n. i valido = nessun QSO precedente con stesso call-base, banda, modo e giorno
static bool isValidQso(int i) {
    char bi[16];
    baseCallOf(qsoLog[i].call, bi, sizeof(bi));
    for (int j = 0; j < i; j++) {
        if (qsoLog[j].date != qsoLog[i].date) continue;
        if (strcmp(qsoLog[j].band, qsoLog[i].band) != 0) continue;
        if (strcmp(qsoLog[j].mode, qsoLog[i].mode) != 0) continue;
        char bj[16];
        baseCallOf(qsoLog[j].call, bj, sizeof(bj));
        if (strcmp(bi, bj) == 0) return false;
    }
    return true;
}

int countValidToday(uint32_t today) {
    int cnt = 0;
    for (int i = 0; i < qsoLogCount; i++)
        if (qsoLog[i].date == today && isValidQso(i)) cnt++;
    return cnt;
}

int countTotalToday(uint32_t today) {   // tutti i QSO di oggi, dupe compresi
    int cnt = 0;
    for (int i = 0; i < qsoLogCount; i++)
        if (qsoLog[i].date == today) cnt++;
    return cnt;
}

// Controlla il callsign in digitazione con banda (dalla frequenza) e modo correnti.
// 0 = nuovo, 1 = DUPE, 2 = gia' lavorato oggi ma su altra banda/modo. idx = QSO trovato.
int checkDupe(int& idx) {
    idx = -1;
    if (strlen(logCallsign) < 3) return 0;
    int Y, M, D, h, mi, s;
    clockNow(Y, M, D, h, mi, s);
    uint32_t today = dateInt(Y, M, D);
    char me[16];
    baseCallOf(logCallsign, me, sizeof(me));
    String band = getBandFromFreq(freqMhzFromInput());
    for (int i = qsoLogCount - 1; i >= 0; i--) {
        if (qsoLog[i].date != today) continue;
        char other[16];
        baseCallOf(qsoLog[i].call, other, sizeof(other));
        if (strcmp(me, other) != 0) continue;
        if (band == qsoLog[i].band && strcmp(logMode, qsoLog[i].mode) == 0) { idx = i; return 1; }
        if (idx < 0) idx = i;
    }
    return idx >= 0 ? 2 : 0;
}

// il nominativo (senza /P ecc.) e' gia' nel log di oggi, su qualunque banda/modo?
bool workedToday(const char* call) {
    if (!call || !call[0] || qsoLogCount == 0 || !clockSet) return false;
    int Y, M, D, h, mi, s;
    clockNow(Y, M, D, h, mi, s);
    uint32_t today = dateInt(Y, M, D);
    char me[16], other[16];
    baseCallOf(call, me, sizeof(me));
    for (int i = qsoLogCount - 1; i >= 0; i--) {
        if (qsoLog[i].date != today) continue;
        baseCallOf(qsoLog[i].call, other, sizeof(other));
        if (strcmp(me, other) == 0) return true;
    }
    return false;
}

static void setDefaultRst() {
    if (strcmp(logMode, "SSB") == 0) { strcpy(logRstS, "59"); strcpy(logRstR, "59"); }
    else { strcpy(logRstS, "599"); strcpy(logRstR, "599"); }
}


// ===== Display esterno: schermata Log a 320x240 =====
static void extClockLine(int y, uint16_t fg, uint16_t bg) {
    int Y, M, D, h, mi, s2;
    clockNow(Y, M, D, h, mi, s2);
    char b[32];
    snprintf(b, sizeof(b), "%02d:%02d:%02d UTC", h, mi, s2);
    extLcd.setTextSize(2);
    extLcd.setTextColor(fg, bg);
    extLcd.setCursor(192, y); extLcd.print(b);
}

void drawLogHeaderExt() {
    if (!extEnabled || !extUp) return;
    int Y, M, D, h, mi, s2;
    clockNow(Y, M, D, h, mi, s2);
    int valid = countValidToday(dateInt(Y, M, D));
    extLcd.fillRect(0, 0, 320, 24, 0x0841);
    extLcd.setTextSize(2);
    // nominativo + referenza (lato sinistro, massimo 15 caratteri)
    extLcd.setTextColor(TFT_YELLOW, 0x0841);
    extLcd.setCursor(4, 4);
    char lh[20];
    if (potaRef[0]) snprintf(lh, sizeof(lh), "%.8s %.6s", opCallsign, potaRef);
    else snprintf(lh, sizeof(lh), "%.14s", opCallsign);
    extLcd.print(lh);
    // orario HH:MM:SS (senza UTC: non c'e' spazio)
    extLcd.setTextColor(TFT_LIGHTGREY, 0x0841);
    char tb[16]; snprintf(tb, sizeof(tb), "%02d:%02d:%02d", h, mi, s2);
    extLcd.setCursor(188, 4); extLcd.print(tb);        // 8 car = 96 px -> 188..284
    // contatore QSO del giorno (lato destro, piccolo)
    extLcd.setTextSize(1);
    extLcd.setTextColor(valid >= 10 ? TFT_GREEN : TFT_WHITE, 0x0841);
    char b[16]; snprintf(b, sizeof(b), "%d/10", valid);
    extLcd.setCursor(290, 10); extLcd.print(b);
}

void drawLogExt(bool full) {
    if (!extEnabled || !extUp) return;
    if (full) extLcd.fillScreen(TFT_BLACK);
    drawLogHeaderExt();

    int dupIdx = -1;
    int dupKind = logEditing ? 0 : checkDupe(dupIdx);

    // Nominativo in grande
    extLcd.fillRect(0, 28, 320, 60, TFT_BLACK);
    extLcd.setTextSize(1);
    extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    extLcd.setCursor(6, 30); extLcd.print(T("NOMINATIVO", "CALLSIGN"));
    if (dupKind == 1) {
        extLcd.setTextColor(TFT_RED, TFT_BLACK);
        extLcd.setCursor(260, 30); extLcd.print("DUPE!");
    } else if (dupKind == 2) {
        extLcd.setTextColor(TFT_ORANGE, TFT_BLACK);
        extLcd.setCursor(180, 30); extLcd.print(T("gia' lavorato (altra banda/modo)", "worked before (other band/mode)"));
    }
    uint16_t cc = dupKind == 1 ? TFT_RED : (logInputPos == 0 ? TFT_GREEN : TFT_WHITE);
    extLcd.setTextSize(4);
    extLcd.setTextColor(cc, TFT_BLACK);
    extLcd.setCursor(10, 44);
    if (strlen(logCallsign) == 0 && logInputPos != 0) {
        extLcd.setTextColor(TFT_DARKGREY, TFT_BLACK);
        extLcd.print("Callsign");
    } else {
        extLcd.print(logCallsign);
        if (logInputPos == 0) extLcd.print("_");
    }

    // RST inv / ric
    extLcd.fillRect(0, 92, 320, 20, TFT_BLACK);
    extLcd.setTextSize(2);
    extLcd.setTextColor(logInputPos == 1 ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
    extLcd.setCursor(10, 94);
    extLcd.printf(T("RST inv %s%s", "RST sent %s%s"), logRstS, logInputPos == 1 ? "_" : "");
    extLcd.setTextColor(logInputPos == 2 ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
    extLcd.setCursor(176, 94);
    extLcd.printf(T("ric %s%s", "rcvd %s%s"), logRstR, logInputPos == 2 ? "_" : "");

    // Frequenza
    extLcd.fillRect(0, 116, 320, 20, TFT_BLACK);
    char fm[16]; formatFreq(fm, sizeof(fm));
    extLcd.setTextColor(logInputPos == 3 ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
    extLcd.setCursor(10, 118);
    extLcd.printf("Freq %s%s = %s MHz", logFreq, logInputPos == 3 ? "_" : "", fm);

    // Modo (+ progressivo da inviare, se Contest)
    extLcd.fillRect(0, 140, 200, 20, TFT_BLACK);
    extLcd.setTextSize(2);
    extLcd.setTextColor(logInputPos == 4 ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
    extLcd.setCursor(10, 142);
    if (logContest) extLcd.printf(T("Modo:<%s> S/N%03d", "Mode:<%s> S/N%03d"), logMode, contestSerial);
    else extLcd.printf(T("Modo: < %s >", "Mode: < %s >"), logMode);

    // POTA/SOTA badge se nominativo in uno spot, altrimenti (in Contest) lo scambio ricevuto
    int sage;
    const PSpot* ps = spotForCall(logCallsign, &sage);
    extLcd.fillRect(200, 140, 118, 20, TFT_BLACK);
    if (ps) {
        extLcd.fillRect(200, 140, 118, 20, ps->src == 0 ? TFT_GREEN : TFT_ORANGE);
        extLcd.setTextSize(1);
        extLcd.setTextColor(TFT_BLACK, ps->src == 0 ? TFT_GREEN : TFT_ORANGE);
        extLcd.setCursor(204, 142);
        extLcd.printf("%s %.9s", ps->src == 0 ? "POTA" : "SOTA", ps->ref);
        char b2[32];
        if (sage >= 0) snprintf(b2, sizeof(b2), "%lu %.4s %dm", (unsigned long)((ps->khz10 + 5) / 10), ps->mode, sage);
        else snprintf(b2, sizeof(b2), "%lu %.4s", (unsigned long)((ps->khz10 + 5) / 10), ps->mode);
        extLcd.setCursor(204, 152); extLcd.print(b2);
    } else if (logContest) {
        bool sel = logInputPos == 5;
        if (sel) extLcd.fillRect(200, 140, 118, 20, TFT_GREEN);
        extLcd.setTextSize(1);
        extLcd.setTextColor(sel ? TFT_BLACK : TFT_WHITE, sel ? TFT_GREEN : TFT_BLACK);
        extLcd.setCursor(204, 142);
        extLcd.printf(T("%.9s ric:", "%.9s rcvd:"), logExchTypeName(logExchType));
        extLcd.setCursor(204, 152);
        extLcd.printf("%s%s", logExchR, sel ? "_" : "");
    }

    // Pulsante SALVA
    extLcd.fillRect(0, 164, 320, 24, TFT_BLACK);
    bool selSave = logInputPos == logEntrySavePos();
    uint16_t sb = selSave ? TFT_CYAN : 0x2104;
    extLcd.fillRoundRect(60, 166, 200, 22, 4, sb);
    extLcd.setTextSize(2);
    extLcd.setTextColor(selSave ? TFT_BLACK : TFT_CYAN, sb);
    extLcd.setCursor(100, 170);
    extLcd.print(T("[ SALVA QSO ]", "[ SAVE QSO ]"));

    // Lista ultimi QSO (3 righe, lascia liberi gli ultimi 24 px per l'avviso/hint)
    extLcd.fillRect(0, 192, 320, 39, TFT_BLACK);
    extLcd.setTextSize(1);
    extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    extLcd.setCursor(4, 193); extLcd.print(T("Ultimi QSO di oggi:", "Today's last QSOs:"));
    {
        int Y, M, D, h, mi, s2; clockNow(Y, M, D, h, mi, s2);
        int tot = countTotalToday(dateInt(Y, M, D));
        char tb[16]; snprintf(tb, sizeof(tb), T("Totale: %d", "Total: %d"), tot);
        extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
        int tw = extLcd.textWidth(tb);
        extLcd.setCursor(316 - tw, 193); extLcd.print(tb);
    }
    int shown = 0;
    for (int i = qsoLogCount - 1; i >= 0 && shown < 3; i--) {
        extLcd.setTextSize(1);
        extLcd.setTextColor(isValidQso(i) ? TFT_WHITE : TFT_RED, TFT_BLACK);
        extLcd.setCursor(4, 204 + shown * 9);
        extLcd.printf("%02d:%02d  %-10.10s  %-4.4s  %-5.5s",
                      qsoLog[i].hhmm / 100, qsoLog[i].hhmm % 100,
                      qsoLog[i].call, qsoLog[i].band, qsoLog[i].mode);
        shown++;
    }
    if (shown == 0) {
        extLcd.setTextColor(TFT_DARKGREY, TFT_BLACK);
        extLcd.setCursor(4, 210); extLcd.print(T("(nessuno)", "(none)"));
    }

    // Avvisi: sopra alla riga generica dei suggerimenti (che drawHint() scrive per ultima)
    if (showSaveNotification) {
        extLcd.fillRect(0, 222, 320, 10, TFT_BLACK);
        extLcd.setTextColor(notifyColor, TFT_BLACK);
        extLcd.setCursor(4, 222); extLcd.print(notifyMsg.c_str());
    } else if (logEditing) {
        extLcd.fillRect(0, 222, 320, 10, TFT_BLACK);
        extLcd.setTextColor(TFT_YELLOW, TFT_BLACK);
        extLcd.setCursor(4, 222); extLcd.print(T("Correzione: SALVA sostituisce, ESC annulla", "Edit: SAVE replaces, ESC cancels"));
    }
}

void drawLogStatsExt() {
    if (!extEnabled || !extUp) return;
    int Y, M, D, h, mi, s2;
    clockNow(Y, M, D, h, mi, s2);
    uint32_t today = dateInt(Y, M, D);

    int total = 0, valid = 0;
    char bands[8][6]; int bandCnt[8]; int nb = 0;
    char modes[4][6]; int modeCnt[4]; int nm = 0;
    for (int i = 0; i < qsoLogCount; i++) {
        if (qsoLog[i].date != today) continue;
        total++;
        if (!isValidQso(i)) continue;
        valid++;
        int bi = -1;
        for (int k = 0; k < nb; k++) if (strcmp(bands[k], qsoLog[i].band) == 0) bi = k;
        if (bi < 0 && nb < 8) { strcpy(bands[nb], qsoLog[i].band); bandCnt[nb] = 0; bi = nb++; }
        if (bi >= 0) bandCnt[bi]++;
        int mj = -1;
        for (int k = 0; k < nm; k++) if (strcmp(modes[k], qsoLog[i].mode) == 0) mj = k;
        if (mj < 0 && nm < 4) { strcpy(modes[nm], qsoLog[i].mode); modeCnt[nm] = 0; mj = nm++; }
        if (mj >= 0) modeCnt[mj]++;
    }

    extLcd.fillScreen(TFT_BLACK);
    // Barra
    extLcd.fillRect(0, 0, 320, 24, 0x0841);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_YELLOW, 0x0841);
    extLcd.setCursor(4, 4);
    extLcd.printf(T("Statistiche %02d/%02d/%02d", "Statistics %02d/%02d/%02d"), D, M, Y % 100);

    // Grosso contatore 0/10
    bool done = valid >= 10;
    extLcd.setTextSize(5);
    extLcd.setTextColor(done ? TFT_GREEN : TFT_YELLOW, TFT_BLACK);
    char b[16]; snprintf(b, sizeof(b), "%d / 10", valid);
    extLcd.drawCentreString(b, 160, 40);
    if (done) {
        extLcd.setTextSize(2);
        extLcd.setTextColor(TFT_GREEN, TFT_BLACK);
        extLcd.drawCentreString(T("ATTIVAZIONE OK!", "ACTIVATION OK!"), 160, 86);
    }

    // Barra progresso
    extLcd.drawRoundRect(10, 112, 300, 14, 3, TFT_LIGHTGREY);
    int fillW = (valid >= 10 ? 10 : valid) * 296 / 10;
    if (fillW > 0) extLcd.fillRect(12, 114, fillW, 10, done ? TFT_GREEN : TFT_YELLOW);

    // Totale e dupe
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
    extLcd.setCursor(10, 134);
    extLcd.printf(T("Totale %d  Dupe %d", "Total %d  Dupe %d"), total, total - valid);

    // Bande e modi
    extLcd.setTextColor(TFT_CYAN, TFT_BLACK);
    extLcd.setCursor(10, 156);
    extLcd.print(T("Bande ", "Bands "));
    for (int k = 0; k < nb && k < 4; k++) {
        extLcd.printf("%s:%d ", strlen(bands[k]) > 0 ? bands[k] : "?", bandCnt[k]);
    }
    extLcd.setCursor(10, 176);
    extLcd.print(T("Modi  ", "Modes "));
    for (int k = 0; k < nm; k++) extLcd.printf("%s:%d ", modes[k], modeCnt[k]);

    // Ultimi QSO
    extLcd.setTextSize(1);
    extLcd.setTextColor(statsMsg.length() ? statsMsgColor : TFT_YELLOW, TFT_BLACK);
    extLcd.setCursor(10, 198);
    extLcd.print(statsMsg.length() ? statsMsg.c_str() : T("Ultimi QSO (rosso = dupe):", "Last QSOs (red = dupe):"));
    int shown = 0;
    for (int i = qsoLogCount - 1; i >= 0 && shown < 4; i--, shown++) {
        extLcd.setTextColor(isValidQso(i) ? TFT_WHITE : TFT_RED, TFT_BLACK);
        extLcd.setCursor(10, 210 + shown * 8);
        extLcd.printf("%02d:%02d %-10s %s %s",
                     qsoLog[i].hhmm / 100, qsoLog[i].hhmm % 100,
                     qsoLog[i].call, qsoLog[i].band, qsoLog[i].mode);
    }
    if (statsMode == 1) {
        extLcd.fillRect(0, 50, 320, 160, TFT_BLACK);
        extLcd.setTextSize(3);
        extLcd.setTextColor(TFT_RED, TFT_BLACK);
        extLcd.drawCentreString(T("Annullare ultimo QSO?", "Delete last QSO?"), 160, 80);
        char b2[48];
        snprintf(b2, sizeof(b2), "%s %s %s", lastQso.call, lastQso.freq, lastQso.mode);
        extLcd.setTextSize(2);
        extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
        extLcd.drawCentreString(b2, 160, 140);
        extLcd.setTextSize(2);
        extLcd.setTextColor(TFT_YELLOW, TFT_BLACK);
        extLcd.drawCentreString(T("INVIO = si    ESC = no", "ENTER = yes   ESC = no"), 160, 190);
    }
}

void drawLogHeader() {
    if (extEnabled) drawLogHeaderExt();
    int Y, M, D, h, mi, s;
    clockNow(Y, M, D, h, mi, s);
    int valid = countValidToday(dateInt(Y, M, D));

    SCR.fillRect(0, 0, 204, 13, TFT_BLACK);
    SCR.setCursor(3, 3);
    SCR.setTextSize(1);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.printf("%s %s %02d:%02d:%02d", opCallsign, potaRef, h, mi, s);

    SCR.setCursor(170, 3);
    SCR.setTextColor(valid >= 10 ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
    SCR.printf("%d/10", valid);
}

// posizioni della schermata QSO: 0 call,1 RST inv,2 RST ric,3 freq,4 modo,
// [5 scambio ricevuto se Contest],  poi SALVA (ultima posizione)
static int logEntryTotal() { return logContest ? 7 : 6; }
static int logEntrySavePos() { return logContest ? 6 : 5; }

void drawLogScreen() {
    if (extEnabled) { extBeginNative(); drawLogExt(true); }
    SCR.fillScreen(TFT_BLACK);
    drawLogHeader();
    SCR.setTextSize(1);

    int dupIdx = -1;
    int dupKind = logEditing ? 0 : checkDupe(dupIdx);   // 0 nuovo, 1 DUPE, 2 lavorato su altra banda/modo
    char buf[56];

    // nominativo: grande, si riduce da solo se e' molto lungo
    uint16_t cc = dupKind == 1 ? TFT_RED : (logInputPos == 0 ? TFT_GREEN : TFT_WHITE);
    if (strlen(logCallsign) == 0 && logInputPos != 0) {
        SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
        printFit(10, 20, 1.5f, 220, "Callsign");
    } else {
        snprintf(buf, sizeof(buf), "%s%s", logCallsign, logInputPos == 0 ? "_" : "");
        SCR.setTextColor(cc, TFT_BLACK);
        printFit(10, 18, 2.0f, dupKind == 1 ? 170 : 222, buf);
    }
    if (dupKind == 1) {
        SCR.setTextColor(TFT_RED, TFT_BLACK);
        printFit(188, 22, 1.5f, 50, "DUPE!");
    }

    // RST inviato / ricevuto sulla stessa riga
    SCR.setTextSize(1.5f);
    SCR.setCursor(10, 40);
    SCR.setTextColor(logInputPos == 1 ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
    SCR.printf(T("RST inv %s%s", "RST sent %s%s"), logRstS, logInputPos == 1 ? "_" : "");
    SCR.setTextColor(TFT_WHITE, TFT_BLACK);
    SCR.print("   ");
    SCR.setTextColor(logInputPos == 2 ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
    SCR.printf(T("ric %s%s", "rcvd %s%s"), logRstR, logInputPos == 2 ? "_" : "");
    SCR.setTextSize(1);

    {
        char fm[16];
        formatFreq(fm, sizeof(fm));
        bool fRadio = logFreqFromRadio();
        snprintf(buf, sizeof(buf), "Freq %s%s = %s MHz%s", logFreq, (logInputPos == 3 && !fRadio) ? "_" : "", fm, fRadio ? " (radio)" : "");
        SCR.setTextColor(logInputPos == 3 ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
        printFit(10, 58, 1.5f, 226, buf);
    }

    if (logContest) snprintf(buf, sizeof(buf), T("Modo: < %s >  S/N %03d", "Mode: < %s >  S/N %03d"), logMode, contestSerial);
    else snprintf(buf, sizeof(buf), T("Modo: < %s >", "Mode: < %s >"), logMode);
    SCR.setTextColor(logInputPos == 4 ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
    printFit(10, 76, 1.5f, 226, buf);

    {   // il nominativo e' in uno spot POTA/SOTA recente: piccolo riquadro con referenza, frequenza e "eta'" dello spot
        int sage;
        const PSpot* ps = spotForCall(logCallsign, &sage);
        if (ps) {
            SCR.fillRect(150, 73, 88, 19, ps->src == 0 ? TFT_GREEN : TFT_ORANGE);
            SCR.setTextSize(1);
            SCR.setTextColor(TFT_BLACK, ps->src == 0 ? TFT_GREEN : TFT_ORANGE);
            snprintf(buf, sizeof(buf), "%s %.9s", ps->src == 0 ? "POTA" : "SOTA", ps->ref);
            SCR.setCursor(153, 75);
            SCR.print(buf);
            if (sage >= 0) snprintf(buf, sizeof(buf), "%lu %.4s %dm", (unsigned long)((ps->khz10 + 5) / 10), ps->mode, sage);
            else snprintf(buf, sizeof(buf), "%lu %.4s", (unsigned long)((ps->khz10 + 5) / 10), ps->mode);
            SCR.setCursor(153, 84);
            SCR.print(buf);
        }
    }
    int ySave = 94;
    if (logContest) {
        ySave = 108;
        snprintf(buf, sizeof(buf), T("%s ric %s%s", "%s rcvd %s%s"), logExchTypeName(logExchType), logExchR, logInputPos == 5 ? "_" : "");
        SCR.setTextColor(logInputPos == 5 ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
        printFit(10, 94, 1.25f, 226, buf);
    }
    bool selSave = logInputPos == logEntrySavePos();
    SCR.setTextColor(selSave ? TFT_BLACK : TFT_CYAN, selSave ? TFT_CYAN : TFT_BLACK);
    printFit(10, ySave, 1.5f, 226, T("[ SALVA QSO ]", "[ SAVE QSO ]"));
    int yMsg = logContest ? 122 : 110;

    if (showSaveNotification) {
        SCR.setTextColor(notifyColor, TFT_BLACK);
        printFit(10, yMsg, 1.25f, 226, notifyMsg.c_str());
    } else if (logEditing) {
        SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
        printFit(10, yMsg, 1.25f, 226, T("CORREZIONE: SALVA sostituisce, ESC annulla", "EDIT: SAVE replaces, ESC cancels"));
    } else if (dupKind != 0 && dupIdx >= 0) {
        snprintf(buf, sizeof(buf), "%s %s %s %02d:%02d",
                 dupKind == 1 ? T("GIA' IN LOG:", "ALREADY LOGGED:") : T("Lavorato oggi:", "Worked today:"),
                 qsoLog[dupIdx].band, qsoLog[dupIdx].mode,
                 qsoLog[dupIdx].hhmm / 100, qsoLog[dupIdx].hhmm % 100);
        SCR.setTextColor(dupKind == 1 ? TFT_RED : TFT_YELLOW, TFT_BLACK);
        printFit(10, yMsg, 1.25f, 226, buf);
    }
    drawHint(T(K_UP K_DN " INVIO TAB=stat ESC", K_UP K_DN " ENTER TAB=stats ESC"));
}

void handleLogInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;

    if (escPressed()) {
        if (logEditing) {                       // annulla la correzione: l'ultimo QSO resta com'era
            logEditing = false;
            memset(logCallsign, 0, sizeof(logCallsign));
            setDefaultRst();
            logInputPos = 0;
            notify(T("Correzione annullata", "Edit cancelled"), TFT_ORANGE);
            needsRedraw = true;
            return;
        }
        syncSetupFieldsFromClock();
        currentAppState = APP_LOG_CONFIG;
        needsRedraw = true;
        return;
    }

    if (kb.keysState().tab) {
        statsMode = 0;
        statsMsg = "";
        currentAppState = APP_LOG_STATS;
        needsRedraw = true;
        return;
    }

    char* fields[4] = {logCallsign, logRstS, logRstR, logFreq};
    const size_t maxLens[4] = {14, 6, 6, 6};
    int total = logEntryTotal();
    int savePos = logEntrySavePos();

    if (navPrev(true)) {
        logInputPos = (logInputPos - 1 + total) % total;
        needsRedraw = true;
    } else if (navNext(true)) {
        logInputPos = (logInputPos + 1) % total;
        needsRedraw = true;
    } else if (kb.isKeyPressed(KEY_BACKSPACE)) {
        if (logInputPos < 4 && !(logInputPos == 3 && logFreqFromRadio()) && backspaceChar(fields[logInputPos])) needsRedraw = true;
        else if (logContest && logInputPos == 5 && backspaceChar(logExchR)) needsRedraw = true;
    } else if (kb.isKeyPressed(KEY_ENTER)) {
        if (logInputPos < savePos) {
            logInputPos++;
        } else {
            if (strlen(logCallsign) == 0) {
                notify(T("Callsign vuoto!", "Callsign empty!"), TFT_RED);
            } else {
                bool wasEdit = logEditing;
                LastQso old = lastQso;
                if (wasEdit && !undoLastQso()) {         // correzione: prima si toglie il vecchio record
                    notify(T("Correzione impossibile (SD)", "Edit failed (SD)"), TFT_RED);
                    logEditing = false;
                    needsRedraw = true;
                    return;
                }
                int di = -1;
                int dk = checkDupe(di);      // va valutato PRIMA di aggiungere il QSO
                gKeepTime = wasEdit ? &old : nullptr;
                bool okSave = saveQsoToSD();
                gKeepTime = nullptr;
                if (okSave) {
                    logEditing = false;
                    memset(logCallsign, 0, sizeof(logCallsign));
                    memset(logExchR, 0, sizeof(logExchR));
                    setDefaultRst();
                    logInputPos = 0;
                    if (wasEdit) notify(T("QSO corretto", "QSO corrected"), TFT_GREEN);
                    else if (dk == 1) notify(T("DUPE salvato (non conta)", "DUPE saved (not counted)"), TFT_ORANGE);
                    else if (getBandFromFreq(freqMhzFromInput()).length() == 0) notify(T("Salvato, freq fuori banda?", "Saved, freq out of band?"), TFT_YELLOW);
                    else notify(T("QSO salvato in /LOG", "QSO saved in /LOG"), TFT_GREEN);
                } else {
                    notify(T("ERRORE SD! QSO non salvato", "SD ERROR! QSO not saved"), TFT_RED);
                }
            }
        }
        needsRedraw = true;
    } else if (logInputPos == 4) {
        if (kb.isKeyPressed('-') || kb.isKeyPressed('=') || kb.isKeyPressed(',') || kb.isKeyPressed('/')) {
            if (strcmp(logMode, "SSB") == 0) strcpy(logMode, "CW");
            else if (strcmp(logMode, "CW") == 0) strcpy(logMode, "DIGI");
            else strcpy(logMode, "SSB");
            setDefaultRst();
            needsRedraw = true;
        }
    } else if (logContest && logInputPos == 5) {
        char c = typedChar();
        if (c != 0) {
            c = toupper(c);
            if (isalnum(c)) { if (appendChar(logExchR, sizeof(logExchR) - 1, c)) needsRedraw = true; }
        }
    } else if (logInputPos < 4) {
        char c = typedChar();
        if (c != 0) {
            if (logInputPos == 0) {
                c = toupper(c);
                if (isalnum(c) || c == '/') { if (appendChar(logCallsign, 14, c)) needsRedraw = true; }
            } else if (logInputPos == 1 || logInputPos == 2) {
                if (isdigit(c)) { if (appendChar(fields[logInputPos], maxLens[logInputPos], c)) needsRedraw = true; }
            } else {
                if (!logFreqFromRadio() && isdigit(c)) { if (appendChar(logFreq, 6, c)) needsRedraw = true; }
            }
        }
    }
}

void getCurrentQsoTime(char* timeBuffer) {
    int Y, M, D, h, mi, s;
    clockNow(Y, M, D, h, mi, s);
    sprintf(timeBuffer, "%02d%02d%02d", h, mi, s);
}

String getBandFromFreq(float f) {
    if (f >= 1.8 && f < 2.0) return "160m";
    if (f >= 3.5 && f < 4.0) return "80m";
    if (f >= 5.3 && f < 5.4) return "60m";
    if (f >= 7.0 && f < 7.3) return "40m";
    if (f >= 10.1 && f < 10.15) return "30m";
    if (f >= 14.0 && f < 14.35) return "20m";
    if (f >= 18.068 && f < 18.168) return "17m";
    if (f >= 21.0 && f < 21.45) return "15m";
    if (f >= 24.89 && f < 24.99) return "12m";
    if (f >= 28.0 && f < 29.7) return "10m";
    if (f >= 50.0 && f < 54.0) return "6m";
    return "";
}

static String safeName(const char* s) {
    String r;
    for (size_t i = 0; s[i]; i++) {
        char c = s[i];
        r += (isalnum(c) || c == '-' || c == '_') ? c : '-';
    }
    return r;
}

static String adifField(const char* tag, const String& v) {
    return "<" + String(tag) + ":" + String(v.length()) + ">" + v + " ";
}

// Un file ADIF per giorno UTC, ref e nominativo: /LOG/GGMMAA_REF_CALL.adi
static String logFilePath(const char* dateTag) {
    return "/LOG/" + safeName(dateTag) + "_" + safeName(potaRef) + "_" + safeName(opCallsign) + ".adi";
}

// Legge il valore di un campo ADIF da una riga: <CALL:6>IU1ABC
static String adifGet(const String& line, const char* tag) {
    String key = "<" + String(tag) + ":";
    int p = line.indexOf(key);
    if (p < 0) return "";
    int colon = p + key.length();
    int gt = line.indexOf('>', colon);
    if (gt < 0) return "";
    int len = line.substring(colon, gt).toInt();
    return line.substring(gt + 1, gt + 1 + len);
}

// Ricarica i QSO gia' salvati (riavvio a meta' attivazione): contatore e dupe restano corretti
static void loadQsosFromFile(const char* dateTag) {
    if (!sdOk) return;
    String path = logFilePath(dateTag);
    if (!SD.exists(path.c_str())) return;
    File f = SD.open(path.c_str(), FILE_READ);
    if (!f) return;
    while (f.available()) {
        String line = f.readStringUntil('\n');
        if (line.indexOf("<EOR>") < 0) continue;
        String call = adifGet(line, "CALL");
        if (call.length() == 0) continue;
        String band = adifGet(line, "BAND");
        String mode = adifGet(line, "MODE");
        String date = adifGet(line, "QSO_DATE");
        String t = adifGet(line, "TIME_ON");
        uint16_t hhmm = (t.length() >= 4) ? (uint16_t)t.substring(0, 4).toInt() : 0;
        addQsoRec(call.c_str(), band.c_str(), mode.c_str(), (uint32_t)date.toInt(), hhmm);
    }
    f.close();
}

// Avvio sessione: se l'orologio non e' sincronizzato via WiFi, converte l'ora locale inserita in UTC
void startLogSession() {
    if (clockSynced) {
        syncSetupFieldsFromClock();
    } else {
        int D = (dateStr[0] - '0') * 10 + (dateStr[1] - '0');
        int M = (dateStr[2] - '0') * 10 + (dateStr[3] - '0');
        int Y = 2000 + (dateStr[4] - '0') * 10 + (dateStr[5] - '0');
        int h = (timeStr[0] - '0') * 10 + (timeStr[1] - '0');
        int mi = (timeStr[2] - '0') * 10 + (timeStr[3] - '0');
        int64_t utc = (int64_t)toEpoch(Y, M, D, h, mi, 0) - (int64_t)utcOffsetMin * 60;
        if (utc < 0) utc = 0;
        bool same = false;
        if (clockSet) {
            uint32_t cur = clockBaseEpoch + (millis() - clockRefMillis) / 1000UL;
            same = (cur / 60 == (uint32_t)utc / 60);      // stesso minuto: non azzerare i secondi
        }
        if (!same) {
            clockBaseEpoch = (uint32_t)utc;
            clockRefMillis = millis();
            clockSet = true;
        }
    }
    // il file del log e' sempre il giorno UTC
    int Y, M, D, h, mi, s;
    clockNow(Y, M, D, h, mi, s);
    char utcDate[8];
    snprintf(utcDate, sizeof(utcDate), "%02d%02d%02d", D, M, Y % 100);
    qsoLogCount = 0;
    loadQsosFromFile(utcDate);
    logSessionActive = true;
}

// ---------------- STATISTICHE (TAB nel log) ----------------
void drawLogStats() {
    if (extEnabled) { extBeginNative(); drawLogStatsExt(); }
    int Y, M, D, h, mi, s;
    clockNow(Y, M, D, h, mi, s);
    uint32_t today = dateInt(Y, M, D);

    int total = 0, valid = 0;
    char bands[8][6];
    int bandCnt[8];
    int nb = 0;
    char modes[4][6];
    int modeCnt[4];
    int nm = 0;
    for (int i = 0; i < qsoLogCount; i++) {
        if (qsoLog[i].date != today) continue;
        total++;
        if (!isValidQso(i)) continue;
        valid++;
        int bi = -1;
        for (int k = 0; k < nb; k++) if (strcmp(bands[k], qsoLog[i].band) == 0) bi = k;
        if (bi < 0 && nb < 8) { strcpy(bands[nb], qsoLog[i].band); bandCnt[nb] = 0; bi = nb++; }
        if (bi >= 0) bandCnt[bi]++;
        int mj = -1;
        for (int k = 0; k < nm; k++) if (strcmp(modes[k], qsoLog[i].mode) == 0) mj = k;
        if (mj < 0 && nm < 4) { strcpy(modes[nm], qsoLog[i].mode); modeCnt[nm] = 0; mj = nm++; }
        if (mj >= 0) modeCnt[mj]++;
    }

    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setCursor(5, 3);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.printf(T("Statistiche %02d/%02d/%02d UTC", "Statistics %02d/%02d/%02d UTC"), D, M, Y % 100);

    bool done = valid >= 10;
    SCR.setCursor(5, 16);
    SCR.setTextColor(done ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
    SCR.printf(T("QSO validi: %d/10%s", "Valid QSOs: %d/10%s"), valid, done ? T("  ATTIVAZIONE OK!", "  ACTIVATION OK!") : "");

    SCR.drawRect(5, 27, 230, 8, TFT_LIGHTGREY);
    int fillW = (min(valid, 10) * 228) / 10;
    if (fillW > 0) SCR.fillRect(6, 28, fillW, 6, done ? TFT_GREEN : TFT_YELLOW);

    SCR.setCursor(5, 40);
    SCR.setTextColor(TFT_WHITE, TFT_BLACK);
    SCR.printf(T("Totale: %d   Dupe: %d", "Total: %d   Dupe: %d"), total, total - valid);

    String bl = T("Bande: ", "Bands: ");
    for (int k = 0; k < nb && k < 5; k++) {
        bl += (strlen(bands[k]) > 0 ? bands[k] : "?");
        bl += ":" + String(bandCnt[k]) + " ";
    }
    SCR.setCursor(5, 52);
    SCR.setTextColor(TFT_CYAN, TFT_BLACK);
    SCR.print(bl);

    String ml = T("Modi: ", "Modes: ");
    for (int k = 0; k < nm; k++) ml += String(modes[k]) + ":" + String(modeCnt[k]) + " ";
    SCR.setCursor(5, 64);
    SCR.print(ml);

    SCR.setCursor(5, 76);
    SCR.setTextColor(statsMsg.length() ? statsMsgColor : TFT_YELLOW, TFT_BLACK);
    SCR.print(statsMsg.length() ? statsMsg.c_str() : T("Ultimi QSO (rosso = dupe):", "Last QSOs (red = dupe):"));
    int shown = 0;
    for (int i = qsoLogCount - 1; i >= 0 && shown < 4; i--, shown++) {
        SCR.setCursor(5, 86 + shown * 10);
        SCR.setTextColor(isValidQso(i) ? TFT_WHITE : TFT_RED, TFT_BLACK);
        SCR.printf("%02d:%02d %-10s %s %s", qsoLog[i].hhmm / 100, qsoLog[i].hhmm % 100,
                          qsoLog[i].call, qsoLog[i].band, qsoLog[i].mode);
    }
    if (statsMode == 1) {                                  // conferma annullamento dell'ultimo QSO
        SCR.fillRect(0, 76, 240, 48, TFT_BLACK);
        SCR.setTextColor(TFT_RED, TFT_BLACK);
        printFit(5, 80, 1.5f, 230, T("Annullare ultimo QSO?", "Delete last QSO?"));
        char b2[48];
        snprintf(b2, sizeof(b2), "%s %s %s", lastQso.call, lastQso.freq, lastQso.mode);
        SCR.setTextColor(TFT_WHITE, TFT_BLACK);
        printFit(5, 98, 1.25f, 230, b2);
        drawHint(T("INVIO = si, annulla    ESC = no", "ENTER = yes, delete   ESC = no"));
        return;
    }
    drawHint(T("U annulla ultimo  C correggi  ESC", "U delete last  C edit  ESC"));
}

void handleLogStatsInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;
    if (statsMode == 1) {
        if (kb.isKeyPressed(KEY_ENTER)) {
            bool ok = undoLastQso();
            statsMode = 0;
            statsMsg = ok ? T("Ultimo QSO annullato", "Last QSO deleted") : T("Annullamento fallito (SD)", "Delete failed (SD)");
            statsMsgColor = ok ? TFT_GREEN : TFT_RED;
            needsRedraw = true;
        } else if (escPressed()) {
            statsMode = 0;
            needsRedraw = true;
        }
        return;
    }
    if (kb.isKeyPressed('u') || kb.isKeyPressed('U')) {
        if (lastQso.valid) statsMode = 1;
        else { statsMsg = T("Nessun QSO da annullare", "No QSO to delete"); statsMsgColor = TFT_ORANGE; }
        needsRedraw = true;
        return;
    }
    if (kb.isKeyPressed('c') || kb.isKeyPressed('C')) {
        if (beginEditLastQso()) { statsMsg = ""; currentAppState = APP_LOG_ENTRY; }
        else { statsMsg = T("Nessun QSO da correggere", "No QSO to edit"); statsMsgColor = TFT_ORANGE; }
        needsRedraw = true;
        return;
    }
    if (escPressed() || kb.isKeyPressed(KEY_ENTER) || kb.keysState().tab) {
        statsMsg = "";
        currentAppState = APP_LOG_ENTRY;
        needsRedraw = true;
    }
}

bool saveQsoToSD() {
    if (!sdOk) sdOk = initSD();      // riprova se la SD non era pronta
    if (!sdOk) return false;

    if (!SD.exists("/LOG")) {
        if (!SD.mkdir("/LOG")) return false;
    }

    int Y, M, D, hh, mm, ss;
    clockNow(Y, M, D, hh, mm, ss);     // un solo istante per data, ora e nome file
    if (gKeepTime) { Y = gKeepTime->Y; M = gKeepTime->M; D = gKeepTime->D; hh = gKeepTime->hh; mm = gKeepTime->mm; ss = gKeepTime->ss; }   // correzione: data e ora originali
    char dateTag[8];
    snprintf(dateTag, sizeof(dateTag), "%02d%02d%02d", D, M, Y % 100);
    String path = logFilePath(dateTag);
    if (gKeepTime && gKeepTime->path[0]) path = gKeepTime->path;
    bool isNew = !SD.exists(path.c_str());
    File f = SD.open(path.c_str(), FILE_APPEND);
    if (!f) {   // ripiego su un nome corto
        path = "/LOG/QSO.adi";
        isNew = !SD.exists(path.c_str());
        f = SD.open(path.c_str(), FILE_APPEND);
        if (!f) return false;
    }

    if (isNew) {
        f.print("OLR Suite QRP - ADIF export\n");
        f.print("<ADIF_VER:5>3.1.4 <PROGRAMID:9>OLR Suite <EOH>\n");
    }

    float fVal = freqMhzFromInput();
    char freqFormatted[16];
    snprintf(freqFormatted, sizeof(freqFormatted), "%.6f", fVal);
    String band = getBandFromFreq(fVal);

    char t[10];
    snprintf(t, sizeof(t), "%02d%02d%02d", hh, mm, ss);
    char dateAdif[10];
    snprintf(dateAdif, sizeof(dateAdif), "%04d%02d%02d", Y, M, D);

    String rec = "";
    rec += adifField("CALL", String(logCallsign));
    rec += adifField("QSO_DATE", String(dateAdif));
    rec += adifField("TIME_ON", String(t));
    if (band.length() > 0) rec += adifField("BAND", band);
    rec += adifField("FREQ", String(freqFormatted));
    rec += adifField("MODE", String(logMode));
    rec += adifField("RST_SENT", String(logRstS));
    rec += adifField("RST_RCVD", String(logRstR));
    rec += adifField("STATION_CALLSIGN", String(opCallsign));
    {   // se il corrispondente e' in uno spot POTA/SOTA recente, la sua referenza va nel log (cacciatore)
        const PSpot* ps = spotForCall(logCallsign, nullptr);
        if (ps && ps->ref[0]) {
            if (ps->src == 0) { rec += adifField("SIG", "POTA"); rec += adifField("SIG_INFO", String(ps->ref)); }
            else rec += adifField("SOTA_REF", String(ps->ref));
        }
    }
    if (strlen(potaRef) > 0) {
        if (strchr(potaRef, '/')) {
            rec += adifField("MY_SOTA_REF", String(potaRef));
        } else {
            rec += adifField("MY_SIG", "POTA");
            rec += adifField("MY_SIG_INFO", String(potaRef));
        }
    }
    if (logContest) {
        rec += adifField("STX", String(contestSerial));             // progressivo che ho inviato
        if (logExchR[0]) {
            if (logExchType == 0) rec += adifField("SRX", String(logExchR));      // Progressivo ricevuto: numerico
            else rec += adifField("SRX_STRING", String(logExchR));                // Provincia/Zona/Regione: testo
        }
    }
    rec += "<EOR>\n";

    size_t w = f.print(rec);
    f.flush();
    f.close();
    bool ok = (w == rec.length());
    if (ok) {
        if (logContest && !gKeepTime) { contestSerial++; saveConfigToSD(); }   // non in correzione: non si riconsuma un numero
        addQsoRec(logCallsign, band.c_str(), logMode, dateInt(Y, M, D), (uint16_t)(hh * 100 + mm));
        memset(&lastQso, 0, sizeof(lastQso));                   // per annulla / correggi
        lastQso.valid = true;
        strncpy(lastQso.path, path.c_str(), sizeof(lastQso.path) - 1);
        strncpy(lastQso.call, logCallsign, sizeof(lastQso.call) - 1);
        strncpy(lastQso.freq, logFreq, sizeof(lastQso.freq) - 1);
        strncpy(lastQso.mode, logMode, sizeof(lastQso.mode) - 1);
        strncpy(lastQso.rstS, logRstS, sizeof(lastQso.rstS) - 1);
        strncpy(lastQso.rstR, logRstR, sizeof(lastQso.rstR) - 1);
        lastQso.Y = Y; lastQso.M = M; lastQso.D = D; lastQso.hh = hh; lastQso.mm = mm; lastQso.ss = ss;
    }
    return ok;
}

// Toglie dal file ADIF l'ultimo record (una riga per QSO) e dall'archivio in memoria.
bool undoLastQso() {
    if (!lastQso.valid || !sdOk) return false;
    File f = SD.open(lastQso.path, FILE_READ);
    if (!f) return false;
    uint32_t lastStart = 0;
    bool found = false;
    String lastLine;
    while (f.available()) {
        uint32_t pos = f.position();
        String line = f.readStringUntil('\n');
        if (line.indexOf("<EOR>") >= 0) { lastStart = pos; found = true; lastLine = line; }
    }
    f.close();
    if (!found || adifGet(lastLine, "CALL") != String(lastQso.call)) return false;    // non e' quello atteso: non si tocca nulla
    const char* tmp = "/LOG/_tmp.adi";
    SD.remove(tmp);
    File in = SD.open(lastQso.path, FILE_READ);
    File out = SD.open(tmp, FILE_WRITE);
    if (!in || !out) { if (in) in.close(); if (out) out.close(); return false; }
    uint8_t buf[256];
    uint32_t left = lastStart;
    while (left > 0) {
        size_t n = in.read(buf, left > sizeof(buf) ? sizeof(buf) : left);
        if (n == 0) break;
        out.write(buf, n);
        left -= n;
    }
    in.close();
    out.close();
    if (left != 0) { SD.remove(tmp); return false; }
    SD.remove(lastQso.path);
    if (!SD.rename(tmp, lastQso.path)) return false;
    if (qsoLogCount > 0) qsoLogCount--;
    lastQso.valid = false;
    return true;
}

// Carica nel modulo del log i dati dell'ultimo QSO per correggerli (il vecchio resta finche' non si salva).
bool beginEditLastQso() {
    if (!lastQso.valid) return false;
    memset(logCallsign, 0, sizeof(logCallsign));
    strncpy(logCallsign, lastQso.call, sizeof(logCallsign) - 1);
    memset(logFreq, 0, sizeof(logFreq));
    strncpy(logFreq, lastQso.freq, sizeof(logFreq) - 1);
    memset(logMode, 0, sizeof(logMode));
    strncpy(logMode, lastQso.mode, sizeof(logMode) - 1);
    memset(logRstS, 0, sizeof(logRstS));
    strncpy(logRstS, lastQso.rstS, sizeof(logRstS) - 1);
    memset(logRstR, 0, sizeof(logRstR));
    strncpy(logRstR, lastQso.rstR, sizeof(logRstR) - 1);
    logEditing = true;
    logInputPos = 0;
    return true;
}

#endif

// =====================================================================
//  APP 2 - CW TRAINER
// =====================================================================
void drawCwSel() {
    if (extEnabled) { extBeginNative(); drawCwSelExt(); }
    sessChar = 0;
    SCR.fillScreen(TFT_BLACK);
    SCR.setCursor(10, 5);
    SCR.setTextSize(2);
    SCR.setTextColor(TFT_CYAN, TFT_BLACK);
    SCR.print("CW Trainer");
    const char* names[3] = {T("RX  Ricezione", "RX  Receive"), T("TX  Trasmissione", "TX  Transmit"), T("Setting CW", "CW settings")};
    for (int i = 0; i < 3; i++) {
        SCR.setTextSize(2);
        SCR.setCursor(10, 32 + i * 26);
        if (i == cwSelIndex) SCR.setTextColor(TFT_BLACK, TFT_CYAN);
        else SCR.setTextColor(TFT_WHITE, TFT_BLACK);
        SCR.print(names[i]);
    }
    SCR.setTextSize(1.25f);
    SCR.setCursor(10, 110);
    SCR.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    SCR.printf("TX %d WPM  %d Hz", txWpm, txToneHz);
    drawHint(T(K_UP K_DN " | INVIO | ESC", K_UP K_DN " | ENTER | ESC"));
}

void handleCwSelInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;
    if (escPressed()) { currentAppState = LAUNCHER; needsRedraw = true; return; }
    if (navPrev(false)) { cwSelIndex = (cwSelIndex + 2) % 3; needsRedraw = true; }
    if (navNext(false)) { cwSelIndex = (cwSelIndex + 1) % 3; needsRedraw = true; }
    if (kb.isKeyPressed(KEY_ENTER)) {
        // Vai alla splash della sezione prima del menu vero
        cwSplashStart = millis();
        cwSplashDest = cwSelIndex;
        currentAppState = APP_CW_SPLASH;
        needsRedraw = true;
    }
}

void drawTxMenu() {
    if (extEnabled) { extBeginNative(); drawTxMenuExt(); }
    sessChar = 0;
    SCR.fillScreen(TFT_BLACK);
    SCR.setCursor(10, 3);
    SCR.setTextSize(2);
    SCR.setTextColor(TFT_CYAN, TFT_BLACK);
    SCR.print("CW Trainer - TX");
    SCR.setTextSize(1.5f);
    for (int i = 0; i < 6; i++) {
        SCR.setCursor(10, 24 + i * 15);
        if (i == txMenuIndex) SCR.setTextColor(TFT_BLACK, TFT_CYAN);
        else SCR.setTextColor(TFT_WHITE, TFT_BLACK);
        SCR.print(txModeNames[i]);
    }
    SCR.setTextSize(1);
    drawHint(T(K_UP K_DN " | INVIO | ESC", K_UP K_DN " | ENTER | ESC"));
}

void handleTxMenuInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;
    if (escPressed()) { currentAppState = APP_CW_SEL; needsRedraw = true; return; }
    if (navPrev(false)) { txMenuIndex = (txMenuIndex + 5) % 6; needsRedraw = true; }
    if (navNext(false)) { txMenuIndex = (txMenuIndex + 1) % 6; needsRedraw = true; }
    if (kb.isKeyPressed(KEY_ENTER)) {
        txMode = txMenuIndex;
        currentAppState = APP_CW_TX;
        needsRedraw = true;
    }
}

void drawCwMenu() {
    if (extEnabled) { extBeginNative(); drawCwMenuExt(); }
    sessChar = 0;                     // fuori dall'allenamento valgono i settaggi
    SCR.fillScreen(TFT_BLACK);
    SCR.setCursor(10, 5);
    SCR.setTextSize(2);
    SCR.setTextColor(TFT_CYAN, TFT_BLACK);
    SCR.print("CW Trainer - RX");

    SCR.setTextSize(1.5f);
    for (int i = 0; i < 3; i++) {
        SCR.setCursor(10, 28 + (i * 17));
        if (i == cwMenuIndex) SCR.setTextColor(TFT_BLACK, TFT_CYAN);
        else SCR.setTextColor(TFT_WHITE, TFT_BLACK);

        if (i == 0) {
            const char* modeStr = "Standard";
            if (currentTrainingMode == MODE_GROUPS_5) modeStr = T("Gruppi da 5", "Groups of 5");
            else if (currentTrainingMode == MODE_CALLSIGNS) modeStr = "Callsign";
            else if (currentTrainingMode == MODE_KOCH) modeStr = "Koch";
            SCR.printf(T("Modo: < %s >", "Mode: < %s >"), modeStr);
        } else if (i == 1) {
            if (currentTrainingMode == MODE_KOCH) SCR.printf(T("Livello Koch: < %d >", "Koch level: < %d >"), kochLevel);
            else SCR.print(T("Simboli / QSO", "Symbols / QSO"));
        }
        else SCR.print(T(">> AVVIA ALLENAMENTO <<", ">> START TRAINING <<"));
    }

    SCR.setTextSize(1.25f);
    SCR.setCursor(10, 97);
    SCR.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    SCR.printf("%d/%d WPM  %d Hz  %ds", charWpm, effWpm, toneHz, durationSec);
    SCR.setTextSize(1);
    if (currentTrainingMode == MODE_KOCH) {
        char kc[KOCH_MAX + 1];
        strncpy(kc, kochOrder, kochLevel);
        kc[kochLevel] = 0;
        SCR.setCursor(10, 112);
        SCR.setTextColor(TFT_GREEN, TFT_BLACK);
        SCR.print(kc);
    } else if (useCustomChars) {
        SCR.setCursor(10, 112);
        SCR.setTextColor(TFT_GREEN, TFT_BLACK);
        SCR.printf(T("Custom attivo: %s", "Custom active: %s"), customCharsString.c_str());
    }
    drawHint(T(K_UP K_DN " | " K_LF K_RT " modo/livello | INVIO | ESC", K_UP K_DN " | " K_LF K_RT " mode/level | ENTER | ESC"));
}

void handleCwMenuInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;

    if (escPressed()) {
        currentAppState = APP_CW_SEL;
        needsRedraw = true;
        return;
    }
    if (navPrev(false)) { cwMenuIndex = (cwMenuIndex - 1 + 3) % 3; needsRedraw = true; }
    if (navNext(false)) { cwMenuIndex = (cwMenuIndex + 1) % 3; needsRedraw = true; }

    bool modeLeft = kb.isKeyPressed(',') || kb.isKeyPressed('-');
    bool modeRight = kb.isKeyPressed('/') || kb.isKeyPressed('=') || kb.isKeyPressed(KEY_ENTER);
    if (cwMenuIndex == 0 && (modeLeft || modeRight)) {
        currentTrainingMode = (CWTrainingMode)(((int)currentTrainingMode + (modeLeft ? 3 : 1)) % 4);
        needsRedraw = true;
        return;
    }
    if (cwMenuIndex == 1 && currentTrainingMode == MODE_KOCH) {
        bool lvLeft = kb.isKeyPressed(',') || kb.isKeyPressed('-');
        bool lvRight = kb.isKeyPressed('/') || kb.isKeyPressed('=') || kb.isKeyPressed(KEY_ENTER);
        if (lvLeft || lvRight) {
            kochLevel = constrain(kochLevel + (lvRight ? 1 : -1), 2, KOCH_MAX);
            kochWin = 0; kochWinOk = 0;
            saveConfigToSD();
            needsRedraw = true;
        }
        return;
    }
    if (kb.isKeyPressed(KEY_ENTER)) {
        if (cwMenuIndex == 1) { currentAppState = APP_CW_CHAR_SELECT; charSelectIndex = 0; }
        else if (cwMenuIndex == 2) { startTraining(); return; }
        needsRedraw = true;
    }
}

void drawSettingsMenu() {
    if (extEnabled) { extBeginNative(); drawCwSettingsExt(); }
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setCursor(5, 3);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.print(T("Setting CW", "CW settings"));

    SCR.setTextSize(1.25f);
    for (int r = 0; r < 8; r++) {
        int i = cwSetTop + r;
        if (i >= SETTINGS_COUNT) break;
        SCR.setCursor(5, 15 + r * 12);
        if (i == settingsIndex) SCR.setTextColor(TFT_BLACK, TFT_GREEN);
        else SCR.setTextColor(TFT_WHITE, TFT_BLACK);
        switch (i) {
        case 0: SCR.printf(T("Velocita' carattere: %d WPM ", "Character speed: %d WPM "), charWpm); break;
        case 1: SCR.printf(T("Velocita' effettiva: %d WPM ", "Effective speed: %d WPM "), effWpm); break;
        case 2: SCR.printf(T("Tono: %d Hz ", "Tone: %d Hz "), toneHz); break;
        case 3: SCR.printf("Volume: %d ", volumeLevel); break;
        case 4: SCR.printf(T("Attesa iniziale: %d s ", "Start delay: %d s "), startDelaySec); break;
        case 5: SCR.printf(T("Durata sessione: %d s ", "Session length: %d s "), durationSec); break;
        case 6: SCR.printf(T("Auto-velocita': %s ", "Auto speed: %s "), autoSpeed ? T("SI", "YES") : "NO"); break;
        case 7: SCR.printf(T("Prefisso VVV=AR: %s ", "VVV=AR prefix: %s "), vvvPrefixEnabled ? T("SI", "YES") : "NO"); break;
        case 8: SCR.printf(T("Invio automatico: %s ", "Auto enter: %s "), autoEnter ? T("SI", "YES") : "NO"); break;
        case 9: SCR.printf("TX Keyer: %s ", keyMode == 0 ? "Iambic B" : (keyMode == 1 ? "Iambic A" : T("Tasto vert.", "Straight key"))); break;
        case 10: SCR.printf(T("TX Inverti paddle: %s ", "TX Swap paddle: %s "), keySwap ? T("SI", "YES") : "NO"); break;
        case 11: SCR.printf(T("TX Pin punto: G%d ", "TX Dit pin: G%d "), keyDitPin); break;
        case 12: SCR.printf(T("TX Pin linea: G%d ", "TX Dah pin: G%d "), keyDahPin); break;
        case 13: SCR.printf(T("TX Velocita': %d WPM ", "TX Speed: %d WPM "), txWpm); break;
        case 14: SCR.printf(T("TX Tono: %d Hz ", "TX Tone: %d Hz "), txToneHz); break;
        case 15: SCR.printf("TX Volume: %d ", txVolume); break;
        case 16: SCR.printf(T("TX Durata: %d s ", "TX Length: %d s "), txDurSec); break;
        case 17: SCR.printf(T("TX Auto-velocita': %s ", "TX Auto speed: %s "), txAutoSpeed ? T("SI", "YES") : "NO"); break;
        }
    }
    SCR.setTextSize(1);
    if (settingsIndex >= 13) drawHint(T(K_UP K_DN " voce | " K_LF K_RT " valore | SPAZIO=prova TX", K_UP K_DN " item | " K_LF K_RT " value | SPACE=test TX"));
    else if (settingsIndex >= 11) drawHint(T(K_UP K_DN " voce | " K_LF K_RT " valore | Grove G1 G2", K_UP K_DN " item | " K_LF K_RT " value | Grove G1 G2"));
    else drawHint(T(K_UP K_DN " voce | " K_LF K_RT " valore | SPAZIO=prova", K_UP K_DN " item | " K_LF K_RT " value | SPACE=test"));
}

void handleSettingsInput() {
    auto& kb = M5Cardputer.Keyboard;

    int d = keyRepeatDir();
    if (d != 0) {
        bool first = lastRepeatWasFirst;
        switch (settingsIndex) {
        case 0: charWpm = constrain(charWpm + d, 5, 50); if (effWpm > charWpm) effWpm = charWpm; break;
        case 1: effWpm = constrain(effWpm + d, 3, charWpm); break;
        case 2: toneHz = constrain(toneHz + d * 10, 300, 1200); break;
        case 3: volumeLevel = constrain(volumeLevel + d * 5, 20, 255); M5.Speaker.setVolume(volumeLevel); break;
        case 4: if (first) startDelaySec = constrain(startDelaySec + d, 0, 10); break;
        case 5: durationSec = constrain(durationSec + d * 10, 30, 600); break;
        case 6: if (first) autoSpeed = !autoSpeed; break;
        case 7: if (first) vvvPrefixEnabled = !vvvPrefixEnabled; break;
        case 8: if (first) autoEnter = !autoEnter; break;
        case 9: if (first) keyMode = (keyMode + d + 3) % 3; break;
        case 10: if (first) keySwap = !keySwap; break;
        case 11: if (first) keyDitPin = stepPin(keyDitPin, d, keyDahPin); break;
        case 12: if (first) keyDahPin = stepPin(keyDahPin, d, keyDitPin); break;
        case 13: txWpm = constrain(txWpm + d, 5, 50); break;
        case 14: txToneHz = constrain(txToneHz + d * 10, 300, 1200); break;
        case 15: txVolume = constrain(txVolume + d * 5, 20, 255); M5.Speaker.setVolume(txVolume); break;
        case 16: txDurSec = constrain(txDurSec + d * 10, 30, 600); break;
        case 17: if (first) txAutoSpeed = !txAutoSpeed; break;
        }
        needsRedraw = true;
    }

    if (!(kb.isChange() && kb.isPressed())) return;

    if (escPressed() || kb.isKeyPressed(KEY_ENTER)) {
        saveConfigToSD();
        currentAppState = APP_CW_SEL;
        needsRedraw = true;
        return;
    }
    bool moved = false;
    if (navPrev(false)) { settingsIndex = (settingsIndex - 1 + SETTINGS_COUNT) % SETTINGS_COUNT; moved = true; }
    if (navNext(false)) { settingsIndex = (settingsIndex + 1) % SETTINGS_COUNT; moved = true; }
    if (moved) {
        if (settingsIndex < cwSetTop) cwSetTop = settingsIndex;
        if (settingsIndex > cwSetTop + 7) cwSetTop = settingsIndex - 7;
        needsRedraw = true;
    }

    if (kb.isKeyPressed(' ')) {
        // prova suono: "CQ" alla velocita' impostata
        txActive = (settingsIndex >= 13);                 // le voci TX si provano con velocita', tono e volume del TX
        M5.Speaker.setVolume(curVol());
        playMorse("-.-. --.- ");
        M5.Speaker.stop();
        txActive = false;
        needsRedraw = true;
    }
}

void drawCharSelectMenu() {
    if (extEnabled) { extBeginNative(); drawCharSelectExt(); }
    SCR.fillScreen(TFT_BLACK);
    SCR.setCursor(5, 3);
    SCR.setTextSize(1);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.print(T("Seleziona simboli", "Select symbols"));

    const char* catNames[] = {
        T("1. Lettere (A-Z)", "1. Letters (A-Z)"), T("2. Numeri (0-9)", "2. Numbers (0-9)"), T("3. Punteggiatura", "3. Punctuation"), T("4. Abbreviazioni CW", "4. CW abbreviations"), T("5. Lettere custom", "5. Custom letters")
    };
    bool catStatus[4] = {false, false, false, false};
    for (int i = 0; i < totalItemsCount; i++)
        if (trainingItems[i].enabled) catStatus[trainingItems[i].category] = true;

    SCR.setTextSize(1.5f);
    for (int i = 0; i < 5; i++) {
        SCR.setCursor(8, 17 + (i * 17));
        if (i == charSelectIndex) SCR.setTextColor(TFT_BLACK, TFT_GREEN);
        else SCR.setTextColor(TFT_WHITE, TFT_BLACK);
        SCR.print(catNames[i]);

        SCR.setCursor(190, 17 + (i * 17));
        bool on = (i < 4) ? catStatus[i] : useCustomChars;
        SCR.setTextColor(on ? TFT_GREEN : TFT_RED, TFT_BLACK);
        SCR.print(on ? "[ON] " : "[OFF]");
    }
    SCR.setTextSize(1);
    SCR.setCursor(10, 108);
    SCR.setTextColor(TFT_CYAN, TFT_BLACK);
    SCR.print(T("Custom: INVIO modifica la lista", "Custom: ENTER edits the list"));
    drawHint(T(K_UP K_DN " | SPAZIO on/off | ESC", K_UP K_DN " | SPACE on/off | ESC"));
}

void handleCharSelectInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;

    if (escPressed()) {
        currentAppState = APP_CW_MENU;
        needsRedraw = true;
        return;
    }
    if (navPrev(false)) { charSelectIndex = (charSelectIndex - 1 + 5) % 5; needsRedraw = true; }
    if (navNext(false)) { charSelectIndex = (charSelectIndex + 1) % 5; needsRedraw = true; }

    if (kb.isKeyPressed(' ')) {
        if (charSelectIndex < 4) {
            bool currentOn = false;
            for (int i = 0; i < totalItemsCount; i++)
                if (trainingItems[i].category == charSelectIndex && trainingItems[i].enabled) currentOn = true;
            for (int i = 0; i < totalItemsCount; i++)
                if (trainingItems[i].category == charSelectIndex) trainingItems[i].enabled = !currentOn;
            useCustomChars = false;
        } else {
            useCustomChars = !useCustomChars && customCharsString.length() > 0;
        }
        needsRedraw = true;
    }
    if (kb.isKeyPressed(KEY_ENTER)) {
        currentAppState = (charSelectIndex == 4) ? APP_CW_CUSTOM_INPUT : APP_CW_MENU;
        needsRedraw = true;
    }
}

void drawCustomInputScreen() {
    if (extEnabled) { extBeginNative(); drawCustomInputExt(); }
    SCR.fillScreen(TFT_BLACK);
    SCR.setCursor(5, 5);
    SCR.setTextSize(1.25f);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.print(T("Lettere / numeri custom", "Custom letters / numbers"));

    SCR.setTextColor(TFT_WHITE, TFT_BLACK);
    printFit(10, 30, 1.25f, 226, T("Digita i caratteri da allenare:", "Type the characters to train:"));

    String t = customCharsString + "_";
    SCR.setTextColor(TFT_GREEN, TFT_BLACK);
    printFit(10, 56, 3.0f, 226, t.c_str());

    SCR.setTextColor(TFT_CYAN, TFT_BLACK);
    printFit(10, 102, 1.25f, 226, T("INVIO salva e attiva", "ENTER saves and enables"));
    drawHint(T("CANC=cancella | INVIO | ESC", "DEL=delete | ENTER | ESC"));
}

void handleCustomInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;

    if (escPressed()) {
        currentAppState = APP_CW_CHAR_SELECT;
        needsRedraw = true;
        return;
    }
    if (kb.isKeyPressed(KEY_BACKSPACE)) {
        if (customCharsString.length() > 0) {
            customCharsString.remove(customCharsString.length() - 1);
            needsRedraw = true;
        }
    } else if (kb.isKeyPressed(KEY_ENTER)) {
        useCustomChars = customCharsString.length() > 0;
        saveConfigToSD();
        currentAppState = APP_CW_CHAR_SELECT;
        needsRedraw = true;
    } else {
        char c = typedChar();
        if (c != 0) {
            c = toupper(c);
            if (isalnum(c) && customCharsString.length() < 20) {
                customCharsString += c;
                needsRedraw = true;
            }
        }
    }
}

// ---------------------------------------------------------------------
//  Morse: conversione e riproduzione
// ---------------------------------------------------------------------
static const char* morseOfChar(char c) {
    for (int i = 0; i < totalItemsCount; i++)
        if (!trainingItems[i].isWord && trainingItems[i].text[0] == c) return trainingItems[i].morse;
    return nullptr;
}

// Formato: '.' '-' = elementi, ' ' = fine lettera, '/' = spazio tra parole
static String textToMorse(const String& t) {
    for (int i = 0; i < totalItemsCount; i++)
        if (trainingItems[i].isWord && t == trainingItems[i].text) return String(trainingItems[i].morse) + " ";
    String m = "";
    for (size_t i = 0; i < t.length(); i++) {
        char c = t[i];
        if (c == ' ') { m += "/"; continue; }
        const char* mc = morseOfChar(c);
        if (mc) { m += mc; m += " "; }
    }
    return m;
}

// Attesa interrompibile con ESC (durante l'ascolto)
static void submitAnswer();
static bool cwCapture = false;          // true durante l'ascolto di un esercizio: i tasti premuti vengono gia' raccolti come risposta
static void drawCapturedInput();
static bool cwWait(uint32_t ms) {
    uint32_t t0 = millis();
    while (millis() - t0 < ms) {
        M5Cardputer.update(); uiPresentTick();
        if (escPressed()) { cwAbort = true; return false; }
        if (cwCapture && M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
            if (M5Cardputer.Keyboard.isKeyPressed(KEY_BACKSPACE)) {
                if (userInputStr.length() > 0) { userInputStr.remove(userInputStr.length() - 1); drawCapturedInput(); }
            } else if (!M5Cardputer.Keyboard.isKeyPressed(KEY_ENTER) && !M5Cardputer.Keyboard.keysState().tab) {
                char c = typedChar();
                if (c != 0 && userInputStr.length() < 14) { userInputStr += (char)toupper(c); drawCapturedInput(); }
            }
        }
        delay(1);
    }
    return true;
}

// Timing: punto = 1 unita', linea = 3, pausa tra elementi = 1 (FISSA),
// pausa tra lettere = 3*ta, tra parole = 7*ta.  Con Farnsworth solo
// le pause tra lettere/parole si allungano, mai quelle dentro la lettera.
// L'amplificatore/codec dell'altoparlante si "addormenta" dopo un po' di silenzio e al primo suono
// perde l'inizio. Prima di un ascolto dopo una pausa si riproduce un breve silenzio per svegliarlo.
static int16_t silenceBuf[1600];          // 200 ms a 8000 Hz, tutto a zero
static unsigned long lastSoundEnd = 0;

static bool speakerWarmup(uint32_t ms) {
    M5.Speaker.setVolume(curVol());
    M5.Speaker.playRaw(silenceBuf, 1600, 8000, false, 1, -1, true);
    return cwWait(ms);
}

static bool playMorseCore(const String& m) {
    cwAbort = false;
    int cw = curChar(), ew = curEff();
    if (currentAppState == APP_CW_TRAINING && currentTrainingMode == MODE_KOCH) {     // Koch: caratteri veloci, pause ampie
        int kw = cw / 2; if (kw < 5) kw = 5;
        if (ew > kw) ew = kw;
    }
    float dit = 1200.0f / cw;
    float ta = dit;
    if (ew < cw) ta = (60000.0f / ew - 31.0f * dit) / 19.0f;
    if (ta < dit) ta = dit;

    uint32_t ditMs = (uint32_t)(dit + 0.5f);
    uint32_t dahMs = ditMs * 3;
    uint32_t letterGap = (uint32_t)(3.0f * ta + 0.5f);
    uint32_t wordGap = (uint32_t)(7.0f * ta + 0.5f);
    uint32_t slashGap = (wordGap > 2 * letterGap) ? (wordGap - 2 * letterGap) : 0;

    M5.Speaker.setVolume(curVol());

    for (size_t i = 0; i < m.length(); i++) {
        char c = m[i];
        if (c == '.' || c == '-') {
            uint32_t d = (c == '.') ? ditMs : dahMs;
            cwTone(curTone(), d);
            if (!cwWait(d)) { M5.Speaker.stop(); return false; }
            char nx = (i + 1 < m.length()) ? m[i + 1] : ' ';
            if (nx == '.' || nx == '-') {
                if (!cwWait(ditMs)) { M5.Speaker.stop(); return false; }
            }
        } else if (c == ' ' || c == '/') {
            // nessuna pausa dopo l'ultimo segno: si puo' rispondere subito
            bool more = false;
            for (size_t j = i + 1; j < m.length(); j++) if (m[j] == '.' || m[j] == '-') { more = true; break; }
            if (!more) break;
            if (!cwWait(c == ' ' ? letterGap : slashGap)) return false;
        }
    }
    return true;
}

bool playMorse(const String& m) {
    if (millis() - lastSoundEnd > 600) {
        cwAbort = false;
        if (!speakerWarmup(220)) { lastSoundEnd = millis(); return false; }
    }
    bool ok = playMorseCore(m);
    lastSoundEnd = millis();
    return ok;
}

// ---------------------------------------------------------------------
//  TX: paddle / tasto -> decodifica. Modi: 0 libero, 1 eco lettere, 2 eco gruppi,
//  3 eco nominativi, 4 testo da copiare, 5 QSO simulato
// ---------------------------------------------------------------------
static const char* const txPhrases[] = {
    "CQ CQ DE MYCALL K", "QTH ROMA NAME MARIO", "UR RST 599 599", "TNX FER QSO 73",
    "RIG QRP 5W ANT LOOP", "WX SUNNY TEMP 25", "PSE QRZ DE MYCALL", "73 ES GUD DX",
    "QRP 5W POTA", "AGN PSE QRS", "MYCALL DE IU1ABC K", "TU 73 EE"
};
static const int txPhraseCount = sizeof(txPhrases) / sizeof(txPhrases[0]);

static char morseToChar(const String& m) {
    for (int i = 0; i < totalItemsCount; i++)
        if (!trainingItems[i].isWord && m == trainingItems[i].morse) return trainingItems[i].text[0];
    if (m == "--..--") return ',';
    if (m == "-....-") return '-';
    if (m == "-..-.") return '/';
    if (m == "-...-") return '=';
    return '*';
}

static String txNorm(String s) {
    s.toUpperCase();
    s.replace(" ", "");
    s.trim();
    return s;
}

static String myCallStr() { return strlen(opCallsign) > 0 ? String(opCallsign) : String("IU1ABC"); }

static String genCallsign() {
    char suffix[4] = {0};
    int n = random(2, 4);
    for (int k = 0; k < n; k++) suffix[k] = 'A' + random(0, 26);
    return String(pickCallPrefix()) + String((int)random(0, 10)) + String(suffix);
}

static String echoPool() {
    if (useCustomChars && customCharsString.length() > 0) return customCharsString;
    String p = "";
    for (int i = 0; i < totalItemsCount; i++)
        if (trainingItems[i].enabled && !trainingItems[i].isWord) p += trainingItems[i].text[0];
    if (p.length() == 0) p = "ETIANMSURWDKGOHVF";
    return p;
}

static String txMakeTarget(int mode) {
    String pool = echoPool();
    if (mode == 1) return String(pool[random(0, pool.length())]);
    if (mode == 2) {
        String g = "";
        for (int k = 0; k < 4; k++) g += pool[random(0, pool.length())];
        return g;
    }
    if (mode == 3) return genCallsign();
    String t = txPhrases[random(0, txPhraseCount)];
    t.replace("MYCALL", myCallStr());
    return t;
}

// Registra l'esito e, se attiva, aggiorna l'auto-velocita' (come nell'RX)
static void txRegister(bool ok, const String& exp, const String& got) {
    totalProposed++;
    int delta = 0;
    if (ok) {
        correctAnswers++;
        streakCorrect++;
        wrongStreak = 0;
        if (txAutoSpeed && streakCorrect >= 10 && sessChar < 50) {
            int n = min(50, sessChar + 2);
            delta = n - sessChar;
            sessChar = n;
            streakCorrect = 0;
            if (sessChar > sessPeak) sessPeak = sessChar;
        }
    } else {
        wrongAnswers++;
        streakCorrect = 0;
        wrongStreak++;
        if (txMode >= 1 && txMode <= 4)
            for (size_t i = 0; i < exp.length(); i++)
                if (i >= got.length() || exp[i] != got[i]) errByChar[((uint8_t)exp[i]) & 0x7F]++;
        if (txAutoSpeed && wrongStreak >= 2) {
            wrongStreak = 0;
            if (sessChar > sessBaseChar) { sessChar--; delta = -1; }
        }
    }
    sessEff = constrain(sessBaseEff + (sessChar - sessBaseChar), 3, sessChar);
    if (delta != 0) speedMsg = String(delta > 0 ? "+" : "") + String(delta) + " WPM  (" + String(sessChar) + ")";
}

void saveTxSessionToSD() {
    if (!sdOk) return;
    if (!SD.exists("/LOG")) SD.mkdir("/LOG");
    bool isNew = !SD.exists("/LOG/cw_tx_stats.csv");
    File f = SD.open("/LOG/cw_tx_stats.csv", FILE_APPEND);
    if (f) {
        if (isNew) f.print("Modo,WPM,EFF,Prop,Ok,Err,Ritmo%\n");
        int rh = (keyMode == 2 && txRhythmN > 0) ? (int)(100.0f - 100.0f * txRhythmSum / txRhythmN) : -1;
        f.printf("%s,%d,%d,%d,%d,%d,%d\n", txModeShortIt[txMode], curChar(), curEff(), totalProposed, correctAnswers, wrongAnswers, rh);
        f.close();
    }
}

static void txDrawHeader(long remain) {
    SCR.fillRect(0, 0, 204, 18, TFT_BLACK);
    char hb[56];
    if (txMode == 0) snprintf(hb, sizeof(hb), T("TX libero %dWPM %dHz %s", "TX free %dWPM %dHz %s"), curChar(), txToneHz, keyMode == 0 ? "Iamb.B" : (keyMode == 1 ? "Iamb.A" : T("Tasto", "Key")));
    else if (remain >= 0) snprintf(hb, sizeof(hb), "%s %dWPM %dHz %lds OK:%d ER:%d", txModeShort[txMode], curChar(), txToneHz, remain, correctAnswers, wrongAnswers);
    else snprintf(hb, sizeof(hb), "%s %dWPM %dHz OK:%d ER:%d", txModeShort[txMode], curChar(), txToneHz, correctAnswers, wrongAnswers);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    printFit(3, 3, 1.25f, 198, hb);
}

static void txDrawStatic(long remain) {
    SCR.fillScreen(TFT_BLACK);
    txDrawHeader(remain);
    if (txMode == 0) drawHint(T(K_LF K_RT "WPM " K_UP K_DN "Hz | DEL canc | INVIO azzera | ESC", K_LF K_RT "WPM " K_UP K_DN "Hz | DEL del | ENTER clear | ESC"));
    else if (txMode == 4) drawHint(T("INVIO=invia DEL=canc " K_LF K_RT "WPM " K_UP K_DN "Hz ESC", "ENTER=send DEL=del " K_LF K_RT "WPM " K_UP K_DN "Hz ESC"));
    else drawHint(T("SPAZIO=ripeti INVIO=invia " K_LF K_RT "WPM " K_UP K_DN "Hz", "SPACE=repeat ENTER=send " K_LF K_RT "WPM " K_UP K_DN "Hz"));
    batteryDraw();
}

static void txMsg(const char* t, uint16_t col, int size, int y) {
    SCR.setTextSize(size);
    SCR.setTextColor(col, TFT_BLACK);
    SCR.drawCentreString(t, 120, y, 1);
    SCR.setTextSize(1);
}

static void txDrawInfo(const String& s, uint16_t col) {
    SCR.fillRect(0, 19, 240, 34, TFT_BLACK);
    SCR.setTextColor(col, TFT_BLACK);
    printFit(-1, 26, 2.0f, 232, s.c_str());
}

// modo libero: 3 righe di testo
static void txDrawText(const String& t) {
    SCR.fillRect(0, 18, 240, 76, TFT_BLACK);
    SCR.setTextSize(2);
    SCR.setTextColor(TFT_WHITE, TFT_BLACK);
    String d = t + "_";
    int lines = (d.length() + 18) / 19;
    int first = lines > 3 ? lines - 3 : 0;
    for (int l = first; l < lines; l++) {
        SCR.setCursor(6, 20 + (l - first) * 24);
        SCR.print(d.substring(l * 19, l * 19 + 19));
    }
    SCR.setTextSize(1);
}

// altri modi: 2 righe sotto la riga informativa
static void txDrawTyped(const String& t) {
    SCR.fillRect(0, 54, 240, 42, TFT_BLACK);
    SCR.setTextSize(2);
    SCR.setTextColor(TFT_WHITE, TFT_BLACK);
    String d = t + "_";
    if (d.length() > 38) d = d.substring(d.length() - 38);
    SCR.setCursor(6, 56);
    SCR.print(d.substring(0, 19));
    if (d.length() > 19) {
        SCR.setCursor(6, 78);
        SCR.print(d.substring(19));
    }
    SCR.setTextSize(1);
}

static void txDrawPartial(const String& cur) {
    SCR.fillRect(0, 96, 240, 22, TFT_BLACK);
    SCR.setTextSize(2);
    SCR.setTextColor(TFT_CYAN, TFT_BLACK);
    SCR.setCursor(6, 98);
    SCR.print(cur);
    SCR.setTextSize(1);
}

static void txFeedback(bool ok, const String& expDisp, const String& gotDisp) {
    SCR.fillRect(0, 18, 240, 100, TFT_BLACK);
    if (ok) {
        txMsg("OK!", TFT_GREEN, 4, 28);
        if (speedMsg.length() > 0) {
            txMsg(speedMsg.c_str(), TFT_CYAN, 2, 80);
            speedMsg = "";
            delay(750);
        } else {
            delay(450);
        }
        return;
    }
    txMsg(T("ERRATO", "WRONG"), TFT_RED, 3, 20);
    SCR.setTextColor(TFT_WHITE, TFT_BLACK);
    printFit(-1, 56, 2.0f, 232, expDisp.c_str());
    SCR.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    String g = String(T("hai: ", "you: ")) + gotDisp;
    printFit(-1, 82, 1.5f, 232, g.c_str());
    if (speedMsg.length() > 0) {
        SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
        printFit(-1, 102, 1.5f, 232, speedMsg.c_str());
        speedMsg = "";
    }
    M5.Speaker.tone(200, 200);
    delay(1300);
}

void runTxSession() {
    txActive = true;
    if (extEnabled) extBeginMirror();     // il display esterno segue l'esercizio come specchio del piccolo
    pinMode(keyDitPin, INPUT_PULLUP);
    pinMode(keyDahPin, INPUT_PULLUP);
    auto& kb = M5Cardputer.Keyboard;
    const bool free = (txMode == 0);
    const bool timed = (txMode >= 1 && txMode <= 4);
    String text = "", cur = "", expectDisp = "", qsoCall = "";
    int qsoStep = 0;
    bool needPrep = !free, waiting = false, needEval = false, keepTarget = false;
    bool dirtyText = false, running = true;

    // azzera statistiche di sessione
    totalProposed = correctAnswers = wrongAnswers = streakCorrect = wrongStreak = 0;
    for (int i = 0; i < 128; i++) errByChar[i] = 0;
    speedMsg = "";
    txRhythmSum = 0; txRhythmN = 0;
    if (free) sessChar = 0;
    else {
        sessBaseChar = txWpm; sessBaseEff = txWpm;
        sessChar = txWpm; sessEff = txWpm; sessPeak = txWpm;
    }
    unsigned long sessStart = millis(), lastKb = 0, lastKeep = millis(), lastElEnd = millis(), lastHdr = 0;

    auto remainSec = [&]() -> long {
        if (!timed) return -1;
        long r = (long)txDurSec - (long)((millis() - sessStart) / 1000);
        return r < 0 ? 0 : r;
    };

    txDrawStatic(remainSec());
    if (free) txDrawText(text); else txDrawTyped(text);
    txDrawPartial(cur);
    M5.Speaker.setVolume(curVol());
    M5.Speaker.playRaw(silenceBuf, 1600, 8000, false, 1, -1, true);   // sveglia l'amplificatore
    delay(220);

    bool memDit = false, memDah = false, keyDown = false;
    unsigned long keyT0 = 0;

    auto readPad = [&](bool& d, bool& h) {
        bool a = (digitalRead(keyDitPin) == LOW);
        bool b = (digitalRead(keyDahPin) == LOW);
        if (keySwap) { d = b; h = a; } else { d = a; h = b; }
    };
    auto waitUntil = [&](unsigned long endMs, int el, bool latchOpp) {
        while ((long)(millis() - endMs) < 0) {
            if (latchOpp) {
                bool d, h;
                readPad(d, h);
                if (el == 1 && h) memDah = true;
                if (el == 2 && d) memDit = true;
            }
            delayMicroseconds(300);
        }
    };
    auto flushLetter = [&]() {
        if (cur.length() == 0) return;
        text += morseToChar(cur);
        if (text.length() > 190) text.remove(0, 19);
        cur = "";
        dirtyText = true;
        if (waiting && txMode >= 1 && txMode <= 4 && txNorm(text).length() >= txNorm(expectDisp).length()) needEval = true;
    };
    auto sendEl = [&](int el) {
        unsigned long u = 1200UL / curChar();
        unsigned long len = (el == 1) ? u : 3 * u;
        memDit = memDah = false;
        unsigned long t0 = millis();
        cwTone(curTone(), len);
        waitUntil(t0 + len, el, keyMode == 0);          // iambic B: ricorda il paddle opposto anche durante l'elemento
        lastElEnd = millis();
        if (cur.length() >= 8) flushLetter();
        cur += (el == 1) ? '.' : '-';
        txDrawPartial(cur);
        waitUntil(t0 + len + u, el, true);               // pausa tra elementi = 1 punto
    };

    while (running) {
        unsigned long now = millis();
        if (now - lastKb >= 15) {
            lastKb = now;
            lastActivityMillis = now;
            M5Cardputer.update(); uiPresentTick();
            if (kb.isChange() && kb.isPressed()) {
                if (escPressed()) { running = false; break; }
                else if (kb.isKeyPressed(KEY_BACKSPACE)) {
                    if (cur.length() > 0) { cur = ""; txDrawPartial(cur); }
                    else if (text.length() > 0) { text.remove(text.length() - 1); dirtyText = true; }
                } else if (kb.isKeyPressed(KEY_ENTER)) {
                    if (free) { text = ""; cur = ""; dirtyText = true; txDrawPartial(cur); }
                    else if (waiting) {
                        if (cur.length() > 0) flushLetter();
                        if (text.length() > 0) needEval = true;
                    }
                } else if (kb.isKeyPressed(' ')) {
                    if (!free && waiting && txMode != 4) { keepTarget = true; needPrep = true; waiting = false; }
                } else if (kb.isKeyPressed('-') || kb.isKeyPressed(',') || kb.isKeyPressed('=') || kb.isKeyPressed('/')) {
                    int d = (kb.isKeyPressed('-') || kb.isKeyPressed(',')) ? -1 : 1;
                    txWpm = constrain(txWpm + d, 5, 50);
                    if (!free) {
                        sessBaseChar = sessChar = txWpm;
                        sessBaseEff = sessEff = txWpm;
                        if (sessChar > sessPeak) sessPeak = sessChar;
                    }
                    txDrawStatic(remainSec());
                    dirtyText = true;
                    txDrawPartial(cur);
                } else if (kb.isKeyPressed(';') || kb.isKeyPressed('.')) {      // frecce SU / GIU': tono
                    txToneHz = constrain(txToneHz + (kb.isKeyPressed(';') ? 20 : -20), 300, 1200);
                    txDrawStatic(remainSec());
                    dirtyText = true;
                    txDrawPartial(cur);
                }
            }
        }

        // ---- prepara il prossimo esercizio (modi con bersaglio)
        if (needPrep) {
            needPrep = false;
            text = ""; cur = ""; waiting = false;
            if (timed && remainSec() <= 0 && !keepTarget) { running = false; break; }
            String say = "";
            if (txMode == 5) {
                String my = myCallStr();
                if (qsoCall.length() == 0) qsoCall = genCallsign();
                if (qsoStep == 0) { say = "CQ CQ DE " + qsoCall + " " + qsoCall + " K"; expectDisp = qsoCall + " DE " + my + " K"; }
                else if (qsoStep == 1) { say = my + " DE " + qsoCall + " UR 5NN 5NN K"; expectDisp = qsoCall + " DE " + my + " R 5NN K"; }
                else { say = "R TU 73 DE " + qsoCall + " SK"; expectDisp = "73 DE " + my + " SK"; }
            } else {
                if (!keepTarget || expectDisp.length() == 0) expectDisp = txMakeTarget(txMode);
                if (txMode != 4) say = expectDisp;
            }
            keepTarget = false;
            if (say.length() > 0) {
                txDrawInfo(T("Ascolta...", "Listen..."), TFT_YELLOW);
                txDrawTyped("");
                txDrawPartial(cur);
                bool okp = playMorse(textToMorse(say));
                M5.Speaker.stop();
                if (!okp) { running = false; break; }
            }
            if (txMode == 4) txDrawInfo(expectDisp, TFT_WHITE);
            else if (txMode == 5) txDrawInfo(expectDisp, TFT_CYAN);
            else txDrawInfo(T("Tocca a te", "Your turn"), TFT_GREEN);
            txDrawTyped("");
            txDrawPartial(cur);
            waiting = true;
            lastElEnd = millis();
            lastKeep = millis();
            continue;
        }

        // ---- valuta la risposta
        if (needEval) {
            needEval = false;
            waiting = false;
            String got = txNorm(text), exp = txNorm(expectDisp), my = txNorm(myCallStr());
            bool ok;
            if (txMode == 5) {
                if (qsoStep == 0) ok = got.indexOf(qsoCall) >= 0 && got.indexOf(my) >= 0;
                else if (qsoStep == 1) ok = got.indexOf(qsoCall) >= 0 && got.indexOf(my) >= 0 && got.indexOf("5NN") >= 0;
                else ok = got.indexOf(my) >= 0 && got.indexOf("73") >= 0;
            } else {
                ok = (got == exp);
            }
            txRegister(ok, exp, got);
            txFeedback(ok, expectDisp, text);
            if (txMode == 5 && ok) {
                qsoStep++;
                if (qsoStep >= 3) {
                    txMsg(T("QSO completato!", "QSO completed!"), TFT_GREEN, 2, 50);
                    delay(1500);
                    qsoStep = 0;
                    qsoCall = "";
                }
            }
            txDrawStatic(remainSec());
            needPrep = true;
            continue;
        }

        bool d, h;
        readPad(d, h);

        if (keyMode == 2) {                                 // tasto verticale
            bool down = (d || h);
            if (down && !keyDown) { keyDown = true; keyT0 = millis(); cwToneStart(curTone()); }
            else if (!down && keyDown) {
                keyDown = false;
                cwToneStop(curTone());
                unsigned long t = millis(), dur = t - keyT0, u = 1200UL / curChar();
                if (dur >= 15) {
                    bool isDit = (dur < 2 * u);
                    float ideal = isDit ? (float)u : 3.0f * u;
                    float dev = fabsf((float)dur - ideal) / ideal;
                    txRhythmSum += (dev > 1.0f) ? 1.0f : dev;
                    txRhythmN++;
                    if (cur.length() >= 8) flushLetter();
                    cur += isDit ? '.' : '-';
                    lastElEnd = t;
                    txDrawPartial(cur);
                }
            }
            if (keyDown) { delayMicroseconds(500); continue; }
        } else if (d || h) {                                 // keyer iambic
            int next = (d && h) ? 1 : (d ? 1 : 2);
            while (next) {
                sendEl(next);
                int opp = (next == 1) ? 2 : 1;
                bool d2, h2;
                readPad(d2, h2);
                bool oppHeld = (opp == 1) ? d2 : h2;
                bool sameHeld = (next == 1) ? d2 : h2;
                bool oppMem = (opp == 1) ? memDit : memDah;
                next = (oppMem || oppHeld) ? opp : (sameHeld ? next : 0);
            }
            memDit = memDah = false;
            continue;
        }

        // nessun paddle premuto: pause -> lettera / parola / fine trasmissione
        now = millis();
        unsigned long u = 1200UL / curChar();
        if (cur.length() > 0 && now - lastElEnd >= 2 * u) flushLetter();
        if ((free || waiting) && cur.length() == 0 && text.length() > 0 && text[text.length() - 1] != ' ') {
            float dit = 1200.0f / curChar(), ta = dit;
            if (curEff() < curChar()) ta = (60000.0f / curEff() - 31.0f * dit) / 19.0f;
            if (ta < dit) ta = dit;
            if (now - lastElEnd >= (unsigned long)(5.0f * ta)) { text += ' '; dirtyText = true; }
        }
        if (txMode == 5 && waiting && cur.length() == 0 && text.length() > 0) {
            unsigned long to = 14 * u > 2500 ? 14 * u : 2500;     // QSO: silenzio lungo = fine trasmissione
            if (now - lastElEnd >= to) needEval = true;
        }
        if (dirtyText) {
            if (free) txDrawText(text); else txDrawTyped(text);
            txDrawPartial(cur);
            dirtyText = false;
        }
        if (timed && now - lastHdr >= 1000) { lastHdr = now; txDrawHeader(remainSec()); }
        if (now - lastKeep > 350) {
            lastKeep = now;
            M5.Speaker.playRaw(silenceBuf, 1600, 8000, false, 1, -1, false);   // tiene sveglio l'audio
        }
        batteryTick();
        delayMicroseconds(500);
    }
    M5.Speaker.stop();
    saveConfigToSD();
    txActive = false;
    if (!free && totalProposed > 0) {
        saveTxSessionToSD();
        reportTx = true;
        currentAppState = APP_CW_REPORT;
    } else {
        sessChar = 0;
        currentAppState = APP_TX_MENU;
    }
    needsRedraw = true;
}

// ---------------------------------------------------------------------
//  Allenamento
// ---------------------------------------------------------------------
static void ensureSomethingEnabled() {
    bool any = false;
    for (int i = 0; i < totalItemsCount; i++) if (trainingItems[i].enabled) any = true;
    if (!any) for (int i = 0; i < totalItemsCount; i++) if (trainingItems[i].category == 0) trainingItems[i].enabled = true;
}

// presenta il carattere piu' recente del livello Koch: lo si vede e lo si ascolta tre volte
static void kochIntro() {
    char c = kochOrder[kochLevel - 1];
    char s[2] = {c, 0};
    const char* mc = morseOfChar(c);
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    printFit(-1, 6, 1.5f, 230, T("Nuovo carattere", "New character"));
    SCR.setTextColor(TFT_WHITE, TFT_BLACK);
    printFit(-1, 30, 5.0f, 230, s);
    if (mc) {
        SCR.setTextColor(TFT_CYAN, TFT_BLACK);
        printFit(-1, 92, 2.0f, 230, mc);
        for (int k = 0; k < 3; k++) {
            if (!playMorse(String(mc) + " ")) break;
            if (!cwWait(600)) break;
        }
    } else {
        cwWait(1000);
    }
}

void startTraining() {
    reportTx = false;
    totalProposed = 0;
    correctAnswers = 0;
    wrongAnswers = 0;
    streakCorrect = 0;
    for (int i = 0; i < 128; i++) errByChar[i] = 0;
    ensureSomethingEnabled();
    sessBaseChar = charWpm; sessBaseEff = effWpm;
    sessChar = charWpm; sessEff = effWpm; sessPeak = charWpm;
    wrongStreak = 0;
    speedMsg = "";

    // Pre-roll audio esplicito: forza il warmup dell'amplificatore prima del primo tono
    // dell'allenamento, cosi' nessun carattere viene mozzato all'avvio della sessione.
    lastSoundEnd = 0;
    speakerWarmup(300);

    if (startDelaySec > 0) {
        SCR.fillScreen(TFT_BLACK);
        SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
        printFit(-1, 52, 2.5f, 230, T("Ascolta CW...", "Listen to CW..."));
        if (!cwWait(startDelaySec * 1000)) { currentAppState = APP_CW_MENU; needsRedraw = true; return; }
    }
    if (vvvPrefixEnabled) {
        SCR.fillScreen(TFT_BLACK);
        SCR.setCursor(30, 55);
        SCR.setTextSize(2);
        SCR.setTextColor(TFT_CYAN, TFT_BLACK);
        SCR.print("VVV = AR");
        playMorse("...- ...- ...- -...- .-.-. ");
        if (cwAbort) { M5.Speaker.stop(); currentAppState = APP_CW_MENU; needsRedraw = true; return; }
        cwWait(800);
    }
    if (currentTrainingMode == MODE_KOCH) {
        kochWin = 0; kochWinOk = 0;
        kochIntro();
        cwAbort = false;
    }
    currentAppState = APP_CW_TRAINING;
    sessionStartTime = millis();
    lastTrainSec = 9999;
    selectNewTarget();
    trainPhase = PH_LISTEN;
    needsRedraw = true;
}

void selectNewTarget() {
    userInputStr = "";

    if (currentTrainingMode == MODE_KOCH) {
        int lv = constrain(kochLevel, 2, KOCH_MAX);
        currentStringTarget = "";
        for (int g = 0; g < 5; g++) {
            int i = (random(0, 3) == 0) ? lv - 1 : random(0, lv);       // il carattere nuovo esce piu' spesso
            currentStringTarget += kochOrder[i];
        }
    }
    else if (useCustomChars && customCharsString.length() > 0) {
        currentStringTarget = String(customCharsString[random(0, customCharsString.length())]);
    }
    else if (currentTrainingMode == MODE_STANDARD) {
        int valid[totalItemsCount];
        int count = 0;
        for (int i = 0; i < totalItemsCount; i++) if (trainingItems[i].enabled) valid[count++] = i;
        if (count == 0) { currentStringTarget = "K"; }
        else currentStringTarget = String(trainingItems[valid[random(0, count)]].text);
    }
    else if (currentTrainingMode == MODE_GROUPS_5) {
        int valid[totalItemsCount];
        int count = 0;
        for (int i = 0; i < totalItemsCount; i++) if (trainingItems[i].enabled && !trainingItems[i].isWord) valid[count++] = i;
        if (count == 0) for (int i = 0; i < 26; i++) valid[count++] = i;
        currentStringTarget = "";
        for (int g = 0; g < 5; g++) {
            currentStringTarget += String(trainingItems[valid[random(0, count)]].text);
            if (g < 4) currentStringTarget += " ";
        }
    }
    else {  // callsign: prefisso + cifra + 2-3 lettere
        char suffix[4] = {0};
        int n = random(2, 4);
        for (int k = 0; k < n; k++) suffix[k] = 'A' + random(0, 26);
        currentStringTarget = String(pickCallPrefix()) + String((int)random(0, 10)) + String(suffix);
    }
    needsRedraw = true;
}

static String normalizeAnswer(String s) {
    s.toUpperCase();
    s.replace(" ", "");
    s.trim();
    return s;
}

void finishTraining() {
    M5.Speaker.stop();
    currentAppState = APP_CW_REPORT;
    saveCwSessionToSD();
    needsRedraw = true;
}

void runTraining() {
    if (millis() - sessionStartTime >= (unsigned long)durationSec * 1000UL) {
        finishTraining();
        return;
    }
    if (trainPhase == PH_LISTEN) {
        drawListeningScreen();
        if (userInputStr.length() > 0) drawCapturedInput();
        cwCapture = true;
        bool ok = playMorse(textToMorse(currentStringTarget));
        cwCapture = false;
        M5.Speaker.stop();
        if (!ok) {
            currentAppState = APP_CW_MENU;
            cwMenuIndex = 0;
            needsRedraw = true;
            return;
        }
        trainPhase = PH_INPUT;
        needsRedraw = true;
        if (autoEnter && (currentTrainingMode == MODE_STANDARD || currentTrainingMode == MODE_KOCH || useCustomChars) &&
            normalizeAnswer(userInputStr).length() >= normalizeAnswer(currentStringTarget).length()) submitAnswer();
        return;
    }
    unsigned long sec = (millis() - sessionStartTime) / 1000;
    if (sec != lastTrainSec) { lastTrainSec = sec; if (!needsRedraw) { drawTrainHeader(); if (extEnabled) drawCwExt(false); } }   // solo l'intestazione, senza ridisegnare tutto
    if (needsRedraw) { drawTrainingScreen(); needsRedraw = false; }
    handleTrainingInput();
}

static void drawTrainHeader() {
    long remaining = (long)durationSec - (long)((millis() - sessionStartTime) / 1000);
    if (remaining < 0) remaining = 0;
    char hb[48];
    SCR.fillRect(0, 0, 204, 18, TFT_BLACK);
    snprintf(hb, sizeof(hb), "%d/%dWPM %dHz T:%lds OK:%d ER:%d", curChar(), curEff(), toneHz, remaining, correctAnswers, wrongAnswers);
    SCR.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    printFit(3, 3, 1.25f, 198, hb);
}

void drawListeningScreen() {
    if (extEnabled) { extBeginNative(); drawCwExt(true); }
    SCR.fillScreen(TFT_BLACK);
    drawTrainHeader();
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    printFit(-1, 52, 2.5f, 230, T("Ascolta CW...", "Listen to CW..."));
    drawHint(T("ESC=esci", "ESC=exit"));
    batteryDraw();
}

// durante l'ascolto: quello che si e' gia' scritto
static void drawCapturedInput() {
    SCR.fillRect(0, 84, 240, 30, TFT_BLACK);
    String ui = userInputStr + "_";
    SCR.setTextColor(TFT_WHITE, TFT_BLACK);
    printFit(10, 86, 2.5f, 226, ui.c_str());
}

void drawTrainingScreen() {
    if (extEnabled) { extBeginNative(); drawCwExt(true); }
    SCR.fillScreen(TFT_BLACK);
    drawTrainHeader();
    SCR.setTextColor(TFT_GREEN, TFT_BLACK);
    printFit(10, 28, 1.5f, 226, T("Cosa hai sentito?", "What did you hear?"));
    String ui = userInputStr + "_";
    SCR.setTextColor(TFT_WHITE, TFT_BLACK);
    printFit(10, 58, 3.0f, 226, ui.c_str());
    drawHint(T("INVIO TAB=ripeti ESC | Fn+" K_LF K_RT "WPM " K_UP K_DN "Hz", "ENTER TAB=repeat ESC | Fn+" K_LF K_RT "WPM " K_UP K_DN "Hz"));
}

static void showFeedback(bool ok) {
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(3);
    if (ok) {
        SCR.setTextColor(TFT_GREEN, TFT_BLACK);
        SCR.drawCentreString("OK!", 120, 40, 1);
        if (speedMsg.length() > 0) {
            SCR.setTextSize(2);
            SCR.setTextColor(TFT_CYAN, TFT_BLACK);
            SCR.drawCentreString(speedMsg.c_str(), 120, 85, 1);
            speedMsg = "";
            delay(900);
        } else {
            delay(650);
        }
        return;
    }
    SCR.setTextColor(TFT_RED, TFT_BLACK);
    SCR.drawCentreString(T("ERRATO", "WRONG"), 120, 15, 1);
    SCR.setTextColor(TFT_WHITE, TFT_BLACK);
    printFit(-1, 52, 3.0f, 230, currentStringTarget.c_str());
    if (speedMsg.length() > 0) {
        SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
        printFit(-1, 108, 1.5f, 230, speedMsg.c_str());
        speedMsg = "";
    }
    SCR.setTextSize(1);
    SCR.setTextColor(TFT_CYAN, TFT_BLACK);
    String mm = textToMorse(currentStringTarget);
    mm.replace("/", "  ");
    SCR.drawCentreString(mm.c_str(), 120, 90, 1);
    M5.Speaker.tone(200, 200);
    delay(900);                                    // il tempo di leggere la risposta giusta, poi si passa oltre
    M5.Speaker.stop();
}

// Valuta la risposta, aggiorna punteggio e (se attiva) l'auto-velocita': +2 WPM ogni 10 esatte di fila,
// -1 WPM ogni 2 errate di fila, mai sotto la velocita' di partenza ne' sopra 50. La velocita' effettiva
// (Farnsworth) segue i caratteri mantenendo la stessa differenza.
static void submitAnswer() {
    String t = normalizeAnswer(currentStringTarget);
    String u = normalizeAnswer(userInputStr);
    if (u.length() == 0) { trainPhase = PH_LISTEN; return; }   // INVIO a vuoto = ripeti

    totalProposed++;
    bool ok = (t == u);
    int delta = 0;
    if (ok) {
        correctAnswers++;
        streakCorrect++;
        wrongStreak = 0;
        if (autoSpeed && streakCorrect >= 10 && sessChar < 50) {
            int n = min(50, sessChar + 2);
            delta = n - sessChar;
            sessChar = n;
            streakCorrect = 0;
            if (sessChar > sessPeak) sessPeak = sessChar;
        }
    } else {
        wrongAnswers++;
        streakCorrect = 0;
        wrongStreak++;
        for (size_t i = 0; i < t.length(); i++)
            if (i >= u.length() || t[i] != u[i]) errByChar[((uint8_t)t[i]) & 0x7F]++;
        if (autoSpeed && wrongStreak >= 2) {
            wrongStreak = 0;
            if (sessChar > sessBaseChar) { sessChar--; delta = -1; }
        }
    }
    sessEff = constrain(sessBaseEff + (sessChar - sessBaseChar), 3, sessChar);
    if (delta != 0) speedMsg = String(delta > 0 ? "+" : "") + String(delta) + " WPM  (" + String(sessChar) + ")";
    showFeedback(ok);
    if (currentTrainingMode == MODE_KOCH) {
        kochWin++;
        if (ok) kochWinOk++;
        if (kochWin >= 10) {
            if (kochWinOk >= 9 && kochLevel < KOCH_MAX) {
                kochLevel++;
                saveConfigToSD();
                kochIntro();
                cwAbort = false;
            }
            kochWin = 0; kochWinOk = 0;
        }
    }
    selectNewTarget();
    trainPhase = PH_LISTEN;
    needsRedraw = true;
}

void handleTrainingInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;

    if (escPressed()) {
        currentAppState = APP_CW_MENU;
        cwMenuIndex = 0;
        needsRedraw = true;
        return;
    }
    if (kb.keysState().fn) {           // Fn + frecce: velocita' (sinistra/destra) e tono (su/giu') anche durante l'allenamento
        int dw = (kb.isKeyPressed(',') ? -1 : 0) + (kb.isKeyPressed('/') ? 1 : 0);
        int dt = (kb.isKeyPressed(';') ? 1 : 0) + (kb.isKeyPressed('.') ? -1 : 0);
        if (dw != 0) {
            charWpm = constrain(charWpm + dw, 5, 50);
            effWpm = constrain(effWpm + dw, 3, charWpm);
            sessBaseChar = sessChar = charWpm;
            sessBaseEff = sessEff = effWpm;
            if (sessChar > sessPeak) sessPeak = sessChar;
        }
        if (dt != 0) toneHz = constrain(toneHz + dt * 20, 300, 1200);
        if (dw != 0 || dt != 0) { saveConfigToSD(); needsRedraw = true; }
        return;
    }
    if (kb.keysState().tab) {          // TAB = riascolta
        userInputStr = "";
        trainPhase = PH_LISTEN;
        return;
    }
    if (kb.isKeyPressed(KEY_ENTER)) {
        submitAnswer();
        return;
    }
    if (kb.isKeyPressed(KEY_BACKSPACE)) {
        if (userInputStr.length() > 0) { userInputStr.remove(userInputStr.length() - 1); needsRedraw = true; }
        return;
    }
    char c = typedChar();
    if (c != 0 && userInputStr.length() < 14) {
        userInputStr += (char)toupper(c);
        needsRedraw = true;
        // modo standard (o lettere custom): la risposta parte appena scritti tutti i caratteri attesi
        if (autoEnter && (currentTrainingMode == MODE_STANDARD || currentTrainingMode == MODE_KOCH || useCustomChars) &&
            normalizeAnswer(userInputStr).length() >= normalizeAnswer(currentStringTarget).length()) {
            submitAnswer();
        }
    }
}

void drawReportScreen() {
    if (extEnabled) { extBeginNative(); drawReportExt(); }
    SCR.fillScreen(TFT_BLACK);
    SCR.setCursor(10, 4);
    SCR.setTextSize(2);
    SCR.setTextColor(TFT_GREEN, TFT_BLACK);
    SCR.print(reportTx ? "Report TX" : "Report CW");
    if (reportTx) {
        SCR.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
        printFit(130, 8, 1.25f, 108, txModeShort[txMode]);
    }

    char b[56];
    SCR.setTextColor(TFT_WHITE, TFT_BLACK);
    snprintf(b, sizeof(b), T("Risposte: %d   Corrette: %d", "Answers: %d   Correct: %d"), totalProposed, correctAnswers);
    printFit(10, 28, 1.25f, 228, b);
    int pct = totalProposed > 0 ? (correctAnswers * 100) / totalProposed : 0;
    snprintf(b, sizeof(b), T("Errate: %d   Precisione: %d%%", "Wrong: %d   Accuracy: %d%%"), wrongAnswers, pct);
    printFit(10, 41, 1.25f, 228, b);
    if (autoSpeed) snprintf(b, sizeof(b), "WPM: %d -> %d (max %d)", sessBaseChar, curChar(), sessPeak);
    else snprintf(b, sizeof(b), T("Velocita': %d/%d WPM", "Speed: %d/%d WPM"), curChar(), curEff());
    printFit(10, 54, 1.25f, 228, b);
    if (reportTx && keyMode == 2 && txRhythmN > 0) {
        snprintf(b, sizeof(b), T("Ritmo del tasto: %d%%", "Keying rhythm: %d%%"), (int)(100.0f - 100.0f * txRhythmSum / txRhythmN));
        SCR.setTextColor(TFT_CYAN, TFT_BLACK);
        printFit(10, 65, 1.25f, 228, b);
    }

    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    printFit(10, 78, 1.25f, 228, T("Piu' sbagliati:", "Most missed:"));

    int tmp[128];
    for (int i = 0; i < 128; i++) tmp[i] = errByChar[i];
    String list = "";
    for (int k = 0; k < 6; k++) {
        int best = -1, bestV = 0;
        for (int i = 0; i < 128; i++) if (tmp[i] > bestV) { bestV = tmp[i]; best = i; }
        if (best < 0) break;
        list += String((char)best) + "(" + String(bestV) + ") ";
        tmp[best] = 0;
    }
    if (list.length() == 0) {
        SCR.setTextColor(TFT_GREEN, TFT_BLACK);
        printFit(10, 92, 1.5f, 228, T("nessuno!", "none!"));
    } else {
        SCR.setTextColor(TFT_RED, TFT_BLACK);
        printFit(10, 92, 1.5f, 228, list.c_str());
    }
    drawHint(T("INVIO o ESC = torna al menu", "ENTER or ESC = back to menu"));
}

// ===== Display esterno: CW Trainer (listen / input / report) =====
static void cwExtHeader() {
    long remaining = (long)durationSec - (long)((millis() - sessionStartTime) / 1000);
    if (remaining < 0) remaining = 0;
    extLcd.fillRect(0, 0, 320, 32, 0x0841);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_YELLOW, 0x0841);
    char b[32];
    snprintf(b, sizeof(b), "%d/%d WPM", curChar(), curEff());
    extLcd.setCursor(6, 2); extLcd.print(b);
    extLcd.setTextColor(TFT_CYAN, 0x0841);
    snprintf(b, sizeof(b), "%d Hz", toneHz);
    extLcd.setCursor(160, 2); extLcd.print(b);
    extLcd.setTextColor(TFT_WHITE, 0x0841);
    snprintf(b, sizeof(b), "T:%lds", remaining);
    extLcd.setCursor(242, 2); extLcd.print(b);
    extLcd.setTextSize(1);
    extLcd.setTextColor(TFT_GREEN, 0x0841);
    snprintf(b, sizeof(b), "OK %d", correctAnswers);
    extLcd.setCursor(6, 20); extLcd.print(b);
    extLcd.setTextColor(TFT_RED, 0x0841);
    snprintf(b, sizeof(b), "ER %d", wrongAnswers);
    extLcd.setCursor(70, 20); extLcd.print(b);
    int tot = correctAnswers + wrongAnswers;
    if (tot > 0) {
        int pct = (correctAnswers * 100) / tot;
        extLcd.setTextColor(pct >= 80 ? TFT_GREEN : (pct >= 50 ? TFT_YELLOW : TFT_RED), 0x0841);
        snprintf(b, sizeof(b), "%d%%", pct);
        extLcd.setCursor(130, 20); extLcd.print(b);
    }
    // modo
    extLcd.setTextColor(TFT_LIGHTGREY, 0x0841);
    const char* mnm = "";
    switch (currentTrainingMode) {
      case MODE_STANDARD: mnm = T("Caratteri", "Characters"); break;
      case MODE_GROUPS_5: mnm = T("Gruppi 5", "Groups 5"); break;
      case MODE_CALLSIGNS: mnm = T("Nominativi", "Callsigns"); break;
      case MODE_KOCH: mnm = "Koch"; break;
    }
    if (currentTrainingMode == MODE_KOCH) {
        snprintf(b, sizeof(b), "%s %d", mnm, kochLevel);
    } else snprintf(b, sizeof(b), "%s", mnm);
    extLcd.setCursor(220, 20); extLcd.print(b);
}

void drawCwExt(bool full) {
    if (!extEnabled || !extUp) return;
    if (full) extLcd.fillScreen(TFT_BLACK);
    cwExtHeader();

    if (trainPhase == PH_LISTEN) {
        // Grande "ASCOLTA"
        extLcd.fillRect(0, 36, 320, 160, TFT_BLACK);
        extLcd.setTextSize(5);
        extLcd.setTextColor(TFT_YELLOW, TFT_BLACK);
        extLcd.drawCentreString(T("ASCOLTA", "LISTEN"), 160, 80);
        extLcd.setTextSize(2);
        extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
        extLcd.drawCentreString(T("Scrivi mentre senti", "Type while listening"), 160, 150);
        // mostra l'input catturato (anche in ascolto)
        if (userInputStr.length() > 0) {
            extLcd.fillRect(0, 180, 320, 24, TFT_BLACK);
            extLcd.setTextSize(3);
            extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
            String ui = userInputStr + "_";
            extLcd.drawCentreString(ui.c_str(), 160, 180);
        }
    } else {
        // Fase di input
        extLcd.fillRect(0, 36, 320, 170, TFT_BLACK);
        extLcd.setTextSize(2);
        extLcd.setTextColor(TFT_GREEN, TFT_BLACK);
        extLcd.setCursor(10, 46); extLcd.print(T("Cosa hai sentito?", "What did you hear?"));
        extLcd.setTextSize(5);
        extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
        String ui = userInputStr + "_";
        extLcd.drawCentreString(ui.c_str(), 160, 90);
    }

    // Piede di pagina con suggerimenti
    extLcd.fillRect(0, 220, 320, 20, TFT_BLACK);
    extLcd.setTextSize(1);
    extLcd.setTextColor(TFT_DARKGREY, TFT_BLACK);
    if (trainPhase == PH_LISTEN) extLcd.drawCentreString(T("ESC=esci", "ESC=exit"), 160, 226);
    else extLcd.drawCentreString(T("INVIO=verifica  TAB=ripeti  ESC=esci  Fn+freccia WPM/Hz", "ENTER=check  TAB=repeat  ESC=exit  Fn+arrow WPM/Hz"), 160, 226);
}

void drawReportExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    extLcd.fillRect(0, 0, 320, 28, 0x0841);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_YELLOW, 0x0841);
    extLcd.setCursor(6, 6);
    extLcd.print(reportTx ? "Report TX" : "Report CW");
    if (reportTx) {
        extLcd.setTextColor(TFT_LIGHTGREY, 0x0841);
        extLcd.setCursor(180, 6); extLcd.print(txModeShort[txMode]);
    }

    // Percentuale gigante
    int pct = totalProposed > 0 ? (correctAnswers * 100) / totalProposed : 0;
    uint16_t pcol = pct >= 90 ? TFT_GREEN : (pct >= 70 ? TFT_YELLOW : (pct >= 50 ? TFT_ORANGE : TFT_RED));
    extLcd.setTextSize(6);
    extLcd.setTextColor(pcol, TFT_BLACK);
    char b[16]; snprintf(b, sizeof(b), "%d%%", pct);
    extLcd.drawCentreString(b, 160, 40);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
    extLcd.drawCentreString(T("precisione", "accuracy"), 160, 100);

    // Dettagli
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
    extLcd.setCursor(10, 128);
    extLcd.printf(T("Risposte %d  OK %d  Err %d", "Answers %d  OK %d  Err %d"), totalProposed, correctAnswers, wrongAnswers);
    extLcd.setCursor(10, 150);
    if (autoSpeed) extLcd.printf("WPM %d -> %d (max %d)", sessBaseChar, curChar(), sessPeak);
    else extLcd.printf(T("Velocita' %d/%d WPM", "Speed %d/%d WPM"), curChar(), curEff());

    // Peggiori
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_YELLOW, TFT_BLACK);
    extLcd.setCursor(10, 180); extLcd.print(T("Piu' sbagliati:", "Most missed:"));
    int tmp[128]; for (int i = 0; i < 128; i++) tmp[i] = errByChar[i];
    String list = "";
    for (int k = 0; k < 6; k++) {
        int best = -1, bestV = 0;
        for (int i = 0; i < 128; i++) if (tmp[i] > bestV) { bestV = tmp[i]; best = i; }
        if (best < 0) break;
        list += String((char)best) + "(" + String(bestV) + ") ";
        tmp[best] = 0;
    }
    extLcd.setTextSize(2);
    if (list.length() == 0) { extLcd.setTextColor(TFT_GREEN, TFT_BLACK); list = T("nessuno!", "none!"); }
    else extLcd.setTextColor(TFT_RED, TFT_BLACK);
    extLcd.setCursor(10, 202); extLcd.print(list);

    extLcd.setTextSize(1);
    extLcd.setTextColor(TFT_DARKGREY, TFT_BLACK);
    extLcd.drawCentreString(T("INVIO o ESC = menu", "ENTER or ESC = menu"), 160, 230);
}



void saveCwSessionToSD() {
    if (!sdOk) return;
    if (!SD.exists("/LOG")) SD.mkdir("/LOG");
    bool isNew = !SD.exists("/LOG/cw_stats.csv");
    File f = SD.open("/LOG/cw_stats.csv", FILE_APPEND);
    if (f) {
        if (isNew) f.print("WPM,EFF,Risposte,Ok,Err,Durata\n");
        f.printf("%d,%d,%d,%d,%d,%d\n", curChar(), curEff(), totalProposed, correctAnswers, wrongAnswers, durationSec);
        f.close();
    }
}

// =====================================================================
//  APP 3 - LOOP MAGNETICA
//  (la posizione e' solo un valore a schermo: il pilotaggio del motore
//   va aggiunto con il driver hardware che usi)
// =====================================================================
static void tuneMotor(int delta) {
    if (loopIsLinked()) {
        loopSendCmd(LCMD_MOVE, delta);
    } else {
        motorPosition = constrain(motorPosition + delta, minLimit, maxLimit);
    }
    needsRedraw = true;
}

void drawLoopMenu() {
    if (extEnabled) { extBeginNative(); drawLoopMenuExt(); }
    SCR.fillScreen(TFT_BLACK);
    SCR.setCursor(5, 4);
    SCR.setTextSize(1);
    SCR.setTextColor(TFT_CYAN, TFT_BLACK);
    SCR.print(T("Loop Magnetica", "Magnetic Loop"));

    // Stato link ESP-NOW
    bool linked = loopIsLinked();
    SCR.setCursor(130, 4);
    if (loopPairing) { SCR.setTextColor(TFT_YELLOW, TFT_BLACK); SCR.print(T("ricerca...", "searching...")); }
    else if (linked) {
        SCR.setTextColor(TFT_GREEN, TFT_BLACK);
        SCR.printf("linked%s", loopRemoteMoving ? " MOV" : "");
    } else if (loopPaired) {
        SCR.setTextColor(TFT_ORANGE, TFT_BLACK); SCR.print(T("non in linea", "offline"));
    } else {
        SCR.setTextColor(TFT_DARKGREY, TFT_BLACK); SCR.print("standalone");
    }

    SCR.setCursor(10, 18);
    SCR.setTextSize(2);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    int pos = linked ? (int)loopRemotePos : motorPosition;
    int lo = linked ? (int)loopRemoteMin : minLimit;
    int hi = linked ? (int)loopRemoteMax : maxLimit;
    SCR.printf("Pos: %d", pos);

    // barra di posizione
    int barX = 10, barY = 40, barW = 220, barH = 7;
    SCR.drawRect(barX, barY, barW, barH, TFT_LIGHTGREY);
    int span = max(1, hi - lo);
    int fillW = (int)((long)(pos - lo) * (barW - 2) / span);
    SCR.fillRect(barX + 1, barY + 1, constrain(fillW, 0, barW - 2), barH - 2, linked ? TFT_GREEN : TFT_DARKGREY);

    SCR.setTextSize(1);
    const char* options[] = {
        T("1. Sintonia fine   (passo 5)", "1. Fine tuning    (step 5)"),
        T("2. Sintonia coarse (passo 50)", "2. Coarse tuning  (step 50)"),
        T("3. Gestione 8 memorie", "3. Manage 8 memories"),
        T("4. Calibrazione (0 e max)", "4. Calibration (0 and max)"),
        loopPaired ? T("5. Scollega ricevitore", "5. Unlink receiver") : T("5. Cerca ricevitore", "5. Find receiver")
    };
    for (int i = 0; i < 5; i++) {
        SCR.setCursor(10, 55 + (i * 11));
        if (i == loopMenuIndex) SCR.setTextColor(TFT_BLACK, TFT_GREEN);
        else SCR.setTextColor(TFT_WHITE, TFT_BLACK);
        SCR.print(options[i]);
    }
    drawHint(T(K_UP K_DN " voce | " K_LF K_RT " (tieni) | INVIO | ESC", K_UP K_DN " item | " K_LF K_RT " (hold) | ENTER | ESC"));
}

void handleLoopInput() {
    if (loopMenuIndex <= 1) {
        int d = keyRepeatDir();
        if (d != 0) tuneMotor(d * (loopMenuIndex == 0 ? 5 : 50));
    }

    auto& kb = M5Cardputer.Keyboard;
    // Timeout del pairing (10 s)
    if (loopPairing && millis() - loopPairStart > 10000) { loopPairing = false; needsRedraw = true; }
    if (!(kb.isChange() && kb.isPressed())) return;

    if (escPressed()) {
        currentAppState = LAUNCHER;
        needsRedraw = true;
        return;
    }
    if (navPrev(false)) { loopMenuIndex = (loopMenuIndex - 1 + 5) % 5; needsRedraw = true; }
    if (navNext(false)) { loopMenuIndex = (loopMenuIndex + 1) % 5; needsRedraw = true; }

    if (kb.isKeyPressed(KEY_ENTER)) {
        if (loopMenuIndex == 2) {
            currentAppState = APP_LOOP_MEMORIES;
            selectedMemoryIndex = 0;
            if (loopIsLinked()) loopRequestMemList();   // sincronizza dalle NVS del Loop
            needsRedraw = true;
        }
        else if (loopMenuIndex == 3) { currentAppState = APP_LOOP_CALIB; loopCalibEnter(); needsRedraw = true; }
        else if (loopMenuIndex == 4) {
            if (loopPaired) loopUnpair();
            else loopStartPairing();
            needsRedraw = true;
        }
    }
}

void drawLoopMemoriesMenu() {
    if (extEnabled) { extBeginNative(); drawLoopMemoriesExt(); }
    SCR.fillScreen(TFT_BLACK);
    SCR.setCursor(5, 4);
    SCR.setTextSize(1);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    int shownPos = loopIsLinked() ? (int)loopRemotePos : motorPosition;
    SCR.printf(T("Memorie loop   Pos attuale: %d", "Loop memories  Current pos: %d"), shownPos);

    for (int i = 0; i < 8; i++) {
        int x = (i < 4) ? 10 : 125;
        int y = 25 + ((i % 4) * 20);
        SCR.setCursor(x, y);
        if (i == selectedMemoryIndex) SCR.setTextColor(TFT_BLACK, TFT_GREEN);
        else SCR.setTextColor(TFT_WHITE, TFT_BLACK);
        SCR.printf("%d:%s %d", i + 1, loopMemories[i].name, loopMemories[i].steps);
    }
    SCR.setCursor(10, 108);
    SCR.setTextColor(TFT_CYAN, TFT_BLACK);
    SCR.print(T("INVIO=vai  SPAZIO=salva qui", "ENTER=go  SPACE=save here"));
    drawHint(T(K_LF K_RT " sposta | " K_UP K_DN " memoria | ESC", K_LF K_RT " move | " K_UP K_DN " memory | ESC"));
}

void handleLoopMemoriesInput() {
    int d = keyRepeatDir();
    if (d != 0) tuneMotor(d * 5);

    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;

    if (escPressed()) {
        saveConfigToSD();
        currentAppState = APP_LOOP_MENU;
        loopMenuIndex = 0;
        needsRedraw = true;
        return;
    }
    // nelle memorie ';' ',' = su/sinistra, '.' '/' = giu/destra
    if (navPrev(false)) { selectedMemoryIndex = (selectedMemoryIndex - 1 + 8) % 8; needsRedraw = true; }
    if (navNext(false)) { selectedMemoryIndex = (selectedMemoryIndex + 1) % 8; needsRedraw = true; }

    if (kb.isKeyPressed(KEY_ENTER)) {
        int32_t target = loopMemories[selectedMemoryIndex].steps;
        if (loopIsLinked()) {
            // Richiama la memoria direttamente dal Loop: usa i suoi limiti e la sua posizione memorizzata
            loopSendMemGo(selectedMemoryIndex);
            loopMemTarget = constrain(target, (int)loopRemoteMin, (int)loopRemoteMax);
        } else {
            motorPosition = constrain(target, minLimit, maxLimit);
        }
        currentAppState = APP_LOOP_MENU;
        loopMenuIndex = 0;
        needsRedraw = true;
    } else if (kb.isKeyPressed(' ')) {
        // Salva la posizione CORRENTE nella memoria selezionata
        if (loopIsLinked()) {
            // La verita' sta sul Loop: usiamo la posizione reale (loopRemotePos) e salviamo
            // su NVS della ESP32 Loop (sopravvive al reboot, sincronia con l'interfaccia web).
            // Aggiorniamo subito anche la copia locale per feedback immediato.
            loopMemories[selectedMemoryIndex].steps = (int)loopRemotePos;
            loopSendMemSet(selectedMemoryIndex, loopMemories[selectedMemoryIndex].name, LOOP_POS_CURRENT);
            // il Loop ci rispondera' con LRSP_STATUS + LRSP_MEMLIST aggiornata
        } else {
            loopMemories[selectedMemoryIndex].steps = motorPosition;
        }
        saveConfigToSD();   // mantieni copia locale su SD per uso offline
        needsRedraw = true;
    }
}

void drawLoopLimitsMenu() {
    if (extEnabled) { extBeginNative(); drawLoopLimitsExt(); }
    static const int STEPS[] = {1, 5, 10, 50, 100, 500};
    int step = STEPS[limitsStepIdx];
    SCR.fillScreen(TFT_BLACK);
    SCR.setCursor(5, 4);
    SCR.setTextSize(1);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.print(T("Finecorsa loop", "Loop limits"));
    // Indicatore passo in alto a destra
    SCR.setTextColor(TFT_CYAN, TFT_BLACK);
    SCR.setCursor(140, 4);
    SCR.printf(T("passo %d", "step %d"), step);

    SCR.setTextSize(2);
    SCR.setCursor(15, 35);
    SCR.setTextColor(limitsIndex == 0 ? TFT_BLACK : TFT_WHITE, limitsIndex == 0 ? TFT_GREEN : TFT_BLACK);
    SCR.printf("Min: %d  ", minLimit);
    SCR.setCursor(15, 65);
    SCR.setTextColor(limitsIndex == 1 ? TFT_BLACK : TFT_WHITE, limitsIndex == 1 ? TFT_GREEN : TFT_BLACK);
    SCR.printf("Max: %d  ", maxLimit);

    SCR.setTextSize(1);
    SCR.setCursor(15, 100);
    SCR.setTextColor(TFT_CYAN, TFT_BLACK);
    SCR.print(T("INVIO salva  TAB+<,/> cambia passo", "ENTER save  TAB+<,/> change step"));
    drawHint(T(K_UP K_DN " campo | " K_LF K_RT " valore | INVIO", K_UP K_DN " field | " K_LF K_RT " value | ENTER"));
}

void handleLoopLimitsInput() {
    static const int STEPS[] = {1, 5, 10, 50, 100, 500};
    const int NSTEPS = 6;
    auto& kb = M5Cardputer.Keyboard;
    int step = STEPS[limitsStepIdx];

    int d = keyRepeatDir();
    if (d != 0 && !kb.keysState().tab) {       // movimento valore (frecce senza TAB)
        if (limitsIndex == 0) minLimit = constrain(minLimit + d * step, 0, maxLimit - 1);
        else maxLimit = constrain(maxLimit + d * step, minLimit + 1, 99999);
        if (loopIsLinked()) {
            if (limitsIndex == 0) loopSendCmd(LCMD_SET_MIN, minLimit);
            else loopSendCmd(LCMD_SET_MAX, maxLimit);
        }
        needsRedraw = true;
    }

    if (!(kb.isChange() && kb.isPressed())) return;

    // TAB + ,  o  TAB + /  (ovvero TAB + sinistra o destra): cambia passo
    if (kb.keysState().tab) {
        if (kb.isKeyPressed(',') || kb.isKeyPressed(';')) {
            limitsStepIdx = (limitsStepIdx + NSTEPS - 1) % NSTEPS;
            needsRedraw = true;
            return;
        }
        if (kb.isKeyPressed('/') || kb.isKeyPressed('.')) {
            limitsStepIdx = (limitsStepIdx + 1) % NSTEPS;
            needsRedraw = true;
            return;
        }
    }

    if (escPressed() || kb.isKeyPressed(KEY_ENTER)) {
        motorPosition = constrain(motorPosition, minLimit, maxLimit);
        saveConfigToSD();
        currentAppState = APP_LOOP_MENU;
        loopMenuIndex = 0;
        needsRedraw = true;
        return;
    }
    if (navPrev(false) || navNext(false)) { limitsIndex = 1 - limitsIndex; needsRedraw = true; }
}


// =====================================================================
//  Display esterno 320x240: Impostazioni e POTA/SOTA
// =====================================================================
void drawGlobalSettingsExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    // Barra
    extLcd.fillRect(0, 0, 320, 24, 0x0841);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_YELLOW, 0x0841);
    extLcd.setCursor(4, 4); extLcd.print(T("IMPOSTAZIONI", "SETTINGS"));
#if FEAT_NET
    if (clockSet) {
        int Y, M, D, h, mi, s2; clockNow(Y, M, D, h, mi, s2);
        char tb[12]; snprintf(tb, sizeof(tb), "%02d:%02d UTC", h, mi);
        extLcd.setTextColor(TFT_LIGHTGREY, 0x0841);
        extLcd.setCursor(192, 4); extLcd.print(tb);
    }
#endif

    // 11 righe disponibili (y da 32 a 32+11*18=230)
    const int ROWS = 11, ROWH = 18;
    char name[32], val[20], ob[16];
    int selRow = settingsPos - settingsTop;
    if (selRow < 0 || selRow >= ROWS) {
        if (settingsPos < settingsTop) settingsTop = settingsPos;
        else if (settingsPos >= settingsTop + ROWS) settingsTop = settingsPos - ROWS + 1;
    }
    for (int k = 0; k < ROWS; k++) {
        int i = settingsTop + k;
        if (i >= SETTINGS_ITEMS) break;
        const int id = setMap[i];
        int y = 32 + k * ROWH;
        bool sel = (settingsPos == i);
        if (sel) extLcd.fillRect(0, y - 2, 320, ROWH, TFT_GREEN);
        name[0] = val[0] = 0;
        switch (id) {
        case 24: strcpy(name, "Lingua / Language"); strcpy(val, langCfg == 1 ? "EN" : "IT"); break;   // v2.9
        case 0: strcpy(name, T("Standby schermo", "Screen standby")); if (sleepSecs > 0) snprintf(val, sizeof(val), "%ds", sleepSecs); else strcpy(val, T("mai", "never")); break;
        case 1: strcpy(name, T("Luminosita'", "Brightness")); snprintf(val, sizeof(val), "%d%%", displayBrightness * 100 / 255); break;
        case 2: strcpy(name, "Volume CW"); snprintf(val, sizeof(val), "%d%%", volumeLevel * 100 / 255); break;
        case 3: offsetStr(ob, sizeof(ob)); strcpy(name, T("Fuso locale", "Local time zone")); snprintf(val, sizeof(val), "%s", ob); break;
        case 4: strcpy(name, T("Reti WiFi salvate", "Saved WiFi networks")); snprintf(val, sizeof(val), "%d", wifiSavedCount()); break;
        case 5: strcpy(name, T("Sincronizza ora", "Sync time now")); strcpy(val, T("INVIO", "ENTER")); break;
        case 6: strcpy(name, T("Sync ora auto", "Auto time sync")); strcpy(val, autoSyncTime ? T("SI", "YES") : "NO"); break;
#if FEAT_LOG
        case 7: strcpy(name, "Cluster"); snprintf(val, sizeof(val), "%.10s", clHost); break;
        case 8: { static const char* const sz[3] = {T("grande", "large"),T("medio", "medium"),T("normale", "normal")}; strcpy(name, T("Testo cluster", "Cluster text")); snprintf(val, sizeof(val), "%s", sz[clSize]); } break;
        case 9: strcpy(name, "Spot auto"); if (autoSpotMin == 0) strcpy(val, "NO"); else snprintf(val, sizeof(val), "%d min", autoSpotMin); break;
#endif
#if FEAT_SAT
        case 11: strcpy(name, T("Data/ora a mano", "Manual date/time")); strcpy(val, T("INVIO", "ENTER")); break;
        case 12: strcpy(name, T("Locatore", "Locator")); snprintf(val, sizeof(val), "%s", qthLoc[0] ? qthLoc : "---"); break;
        case 13: strcpy(name, T("Altitudine", "Altitude")); snprintf(val, sizeof(val), "%d m", qthAltM); break;
        case 14: strcpy(name, T("Elev. minima", "Min. elevation")); snprintf(val, sizeof(val), T("%d gradi", "%d deg"), minElev); break;
        case 15: strcpy(name, T("Orari passaggi", "Pass times")); strcpy(val, timeLocal ? T("locale", "local") : "UTC"); break;
        case 16: strcpy(name, T("Aggiorna TLE", "Update TLE")); strcpy(val, T("INVIO", "ENTER")); break;
        case 17: strcpy(name, T("TLE all'avvio", "TLE at startup")); strcpy(val, bootUpdate ? T("SI", "YES") : "NO"); break;
#endif
        case 18: strcpy(name, T("Display esterno", "External display")); strcpy(val, extEnabled ? T("SI", "YES") : "NO"); break;
        case 23: strcpy(name, T("Modello display est.", "Ext. display model")); strcpy(val, extModel == 0 ? "Standard" : "Area512"); break;
#if FEAT_SAT
        case 19: strcpy(name, T("Allarme AOS", "AOS alarm")); strcpy(val, aosAlarmOn ? T("SI", "YES") : "NO"); break;
#endif
        case 20: strcpy(name, T("GPS (ora/locatore)", "GPS (time/locator)")); strcpy(val, gpsOn ? T("SI", "YES") : "NO"); break;
        case 21: strcpy(name, "GPS pin RX"); snprintf(val, sizeof(val), "G%d", gpsRxPin); break;
        case 22: strcpy(name, "GPS baud"); snprintf(val, sizeof(val), "%d", gpsBaud); break;
        default: strcpy(name, T("Informazioni / guida", "Information / help")); break;
        }
        extLcd.setTextSize(2);
        extLcd.setTextColor(sel ? TFT_BLACK : TFT_WHITE, sel ? TFT_GREEN : TFT_BLACK);
        extLcd.setCursor(6, y);
        extLcd.print(name);
        extLcd.setTextColor(sel ? TFT_BLACK : TFT_CYAN, sel ? TFT_GREEN : TFT_BLACK);
        int vw = extLcd.textWidth(val);
        extLcd.setCursor(300 - vw, y);
        extLcd.print(val);
    }
    // Frecce scorrimento
    extLcd.setTextSize(1);
    extLcd.setTextColor(TFT_DARKGREY, 0x0841);
    if (settingsTop > 0) { extLcd.setCursor(304, 32); extLcd.print("^"); }
    if (settingsTop + ROWS < SETTINGS_ITEMS) { extLcd.setCursor(304, 220); extLcd.print("v"); }
}

#if FEAT_LOG
void drawPotaExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    extLcd.fillRect(0, 0, 320, 24, 0x0841);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_YELLOW, 0x0841);
    extLcd.setCursor(4, 4); extLcd.print("POTA/SOTA");

    int idx[MAX_PSPOTS];
    int n = pBuildView(idx);
    char hd[16]; snprintf(hd, sizeof(hd), "%d/%d", n, pspotCount);
    extLcd.setTextColor(TFT_WHITE, 0x0841);
    extLcd.setCursor(192, 4); extLcd.print(hd);
    static const char* const srcNames[3] = {T("TUTTE", "ALL"),"POTA","SOTA"};
    extLcd.setTextSize(1);
    extLcd.setTextColor(TFT_CYAN, TFT_BLACK);
    extLcd.setCursor(4, 26); extLcd.printf(T("Fonte:%s  Banda:%s  Modo:%s", "Src:%s  Band:%s  Mode:%s"), srcNames[pSrc], clBandNames[pBand], clModeNames[pMode]);

    const int ROWS = 10, ROWH = 17;   // 10 righe (non 11): con 11 l'ultima riga arrivava a y=229 e si
                                       // sovrapponeva al dettaglio sotto (che parte da y=226)
    if (pSel < pTop) pTop = pSel;
    if (pSel >= pTop + ROWS) pTop = pSel - ROWS + 1;
    long nowM = spotNowMin();
    for (int r = 0; r < ROWS; r++) {
        int k = pTop + r;
        if (k >= n) break;
        const PSpot& sp = pspots[idx[k]];
        bool sel = (k == pSel);
        int y = 42 + r * ROWH;
        if (sel) extLcd.fillRect(0, y - 2, 320, ROWH, TFT_GREEN);
        char fq[16];
        unsigned long fw = sp.khz10 / 10, fd = sp.khz10 % 10;
        if (fd == 0) snprintf(fq, sizeof(fq), "%lu", fw);
        else snprintf(fq, sizeof(fq), "%lu.%lu", fw, fd);
        if (strlen(fq) > 7) snprintf(fq, sizeof(fq), "%lu", fw);
        char ag[8];
        int amin = (sp.ts > 0 && nowM >= 0) ? (int)(nowM - (long)sp.ts) : ageFromHhmm(sp.hhmm);
        if (sp.ts > 0 && nowM >= 0 && amin < 0) amin = 0;
        ageText(ag, sizeof(ag), amin, sp.hhmm);
        extLcd.setTextSize(2);
        extLcd.setTextColor(sel ? TFT_BLACK : (sp.src == 0 ? TFT_WHITE : TFT_ORANGE), sel ? TFT_GREEN : TFT_BLACK);
        extLcd.setCursor(4, y);
        extLcd.printf("%7.7s %-9.9s %-4.4s %s", fq, sp.call, sp.mode, ag);
    }
    if (n == 0) {
        extLcd.setTextSize(2);
        extLcd.setTextColor(TFT_DARKGREY, TFT_BLACK);
        extLcd.drawCentreString(pspotCount > 0 ? T("Nessuno spot con questi filtri", "No spots with these filters") : T("R per scaricare", "R to download"), 160, 120);
    }
    // Dettaglio in basso
    // y=220-230: sopra la riga di hint mirrorata da drawHint() (231-240) - prima
    // stava a 226-240 e veniva quasi del tutto cancellata dal fillRect del hint
    if (n > 0) {
        const PSpot& sp = pspots[idx[pSel]];
        extLcd.fillRect(0, 220, 320, 10, TFT_BLACK);
        extLcd.setTextSize(1);
        extLcd.setTextColor(TFT_CYAN, TFT_BLACK);
        extLcd.setCursor(4, 221);
        extLcd.printf("%s %-.16s %-.20s", sp.ref, sp.call, sp.name);
    }
}
#else
void drawPotaExt() {}
#endif


// =====================================================================
//  Schermate ext dedicate (CW + Splash) - v2.63
// =====================================================================
void drawCwSelExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    extLcd.fillRect(0, 0, 320, 32, 0x0841);
    extLcd.setTextSize(3);
    extLcd.setTextColor(TFT_CYAN, 0x0841);
    extLcd.drawCentreString("CW Trainer", 160, 4);
    const char* names[3] = {T("RX  Ricezione", "RX  Receive"), T("TX  Trasmissione", "TX  Transmit"), T("Setting CW", "CW settings")};
    for (int i = 0; i < 3; i++) {
        int y = 55 + i * 48;
        if (i == cwSelIndex) {
            extLcd.fillRect(10, y - 6, 300, 40, TFT_CYAN);
            extLcd.setTextColor(TFT_BLACK, TFT_CYAN);
        } else {
            extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
        }
        extLcd.setTextSize(3);
        extLcd.drawCentreString(names[i], 160, y);
    }
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    char b[32]; snprintf(b, sizeof(b), "TX %d WPM  %d Hz", txWpm, txToneHz);
    extLcd.drawCentreString(b, 160, 210);
}

void drawTxMenuExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    extLcd.fillRect(0, 0, 320, 32, 0x0841);
    extLcd.setTextSize(3);
    extLcd.setTextColor(TFT_CYAN, 0x0841);
    extLcd.drawCentreString("CW Trainer - TX", 160, 4);
    for (int i = 0; i < 6; i++) {
        int y = 46 + i * 28;
        if (i == txMenuIndex) {
            extLcd.fillRect(10, y - 3, 300, 24, TFT_CYAN);
            extLcd.setTextColor(TFT_BLACK, TFT_CYAN);
        } else {
            extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
        }
        extLcd.setTextSize(2);
        extLcd.setCursor(20, y);
        extLcd.print(txModeNames[i]);
    }
}

void drawCwMenuExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    extLcd.fillRect(0, 0, 320, 32, 0x0841);
    extLcd.setTextSize(3);
    extLcd.setTextColor(TFT_CYAN, 0x0841);
    extLcd.drawCentreString("CW Trainer - RX", 160, 4);
    for (int i = 0; i < 3; i++) {
        int y = 55 + i * 46;
        if (i == cwMenuIndex) {
            extLcd.fillRect(10, y - 6, 300, 38, TFT_CYAN);
            extLcd.setTextColor(TFT_BLACK, TFT_CYAN);
        } else {
            extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
        }
        extLcd.setTextSize(2);
        char b[48];
        if (i == 0) {
            const char* modeStr = "Standard";
            if (currentTrainingMode == MODE_GROUPS_5) modeStr = T("Gruppi da 5", "Groups of 5");
            else if (currentTrainingMode == MODE_CALLSIGNS) modeStr = "Callsign";
            else if (currentTrainingMode == MODE_KOCH) modeStr = "Koch";
            snprintf(b, sizeof(b), T("Modo: < %s >", "Mode: < %s >"), modeStr);
        } else if (i == 1) {
            if (currentTrainingMode == MODE_KOCH) snprintf(b, sizeof(b), T("Livello Koch: < %d >", "Koch level: < %d >"), kochLevel);
            else snprintf(b, sizeof(b), T("Simboli / QSO", "Symbols / QSO"));
        } else {
            snprintf(b, sizeof(b), T(">> AVVIA ALLENAMENTO <<", ">> START TRAINING <<"));
        }
        extLcd.drawCentreString(b, 160, y);
    }
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    char b[48]; snprintf(b, sizeof(b), "%d/%d WPM  %d Hz  %ds", charWpm, effWpm, toneHz, durationSec);
    extLcd.drawCentreString(b, 160, 184);
    if (currentTrainingMode == MODE_KOCH) {
        char kc[KOCH_MAX + 1];
        strncpy(kc, kochOrder, kochLevel);
        kc[kochLevel] = 0;
        extLcd.setTextColor(TFT_GREEN, TFT_BLACK);
        extLcd.drawCentreString(kc, 160, 208);
    } else if (useCustomChars) {
        snprintf(b, sizeof(b), T("Custom attivo: %s", "Custom active: %s"), customCharsString.c_str());
        extLcd.setTextColor(TFT_GREEN, TFT_BLACK);
        extFitSize(2, b, 300);
        extLcd.drawCentreString(b, 160, 208, 1);
    }
}

void drawCwSettingsExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    extLcd.fillRect(0, 0, 320, 32, 0x0841);
    extLcd.setTextSize(3);
    extLcd.setTextColor(TFT_YELLOW, 0x0841);
    extLcd.drawCentreString(T("Setting CW", "CW settings"), 160, 4);
    extLcd.setTextSize(2);
    for (int r = 0; r < 8; r++) {
        int i = cwSetTop + r;
        if (i >= SETTINGS_COUNT) break;
        int y = 42 + r * 22;
        if (i == settingsIndex) {
            extLcd.fillRect(5, y - 3, 310, 20, TFT_GREEN);
            extLcd.setTextColor(TFT_BLACK, TFT_GREEN);
        } else {
            extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
        }
        extLcd.setCursor(10, y);
        char b[64];
        switch (i) {
        case 0: snprintf(b, sizeof(b), T("Vel. carattere: %d WPM", "Char speed: %d WPM"), charWpm); break;
        case 1: snprintf(b, sizeof(b), T("Vel. effettiva: %d WPM", "Eff. speed: %d WPM"), effWpm); break;
        case 2: snprintf(b, sizeof(b), T("Tono: %d Hz", "Tone: %d Hz"), toneHz); break;
        case 3: snprintf(b, sizeof(b), "Volume: %d", volumeLevel); break;
        case 4: snprintf(b, sizeof(b), T("Attesa iniziale: %d s", "Start delay: %d s"), startDelaySec); break;
        case 5: snprintf(b, sizeof(b), T("Durata sessione: %d s", "Session length: %d s"), durationSec); break;
        case 6: snprintf(b, sizeof(b), T("Auto-velocita': %s", "Auto speed: %s"), autoSpeed ? T("SI", "YES") : "NO"); break;
        case 7: snprintf(b, sizeof(b), "VVV=AR: %s", vvvPrefixEnabled ? T("SI", "YES") : "NO"); break;
        case 8: snprintf(b, sizeof(b), T("Invio automatico: %s", "Auto enter: %s"), autoEnter ? T("SI", "YES") : "NO"); break;
        case 9: snprintf(b, sizeof(b), "TX Keyer: %s", keyMode == 0 ? "Iambic B" : (keyMode == 1 ? "Iambic A" : T("Tasto vert.", "Straight key"))); break;
        case 10: snprintf(b, sizeof(b), T("TX Inverti paddle: %s", "TX Swap paddle: %s"), keySwap ? T("SI", "YES") : "NO"); break;
        case 11: snprintf(b, sizeof(b), T("TX Pin punto: G%d", "TX Dit pin: G%d"), keyDitPin); break;
        case 12: snprintf(b, sizeof(b), T("TX Pin linea: G%d", "TX Dah pin: G%d"), keyDahPin); break;
        case 13: snprintf(b, sizeof(b), T("TX Velocita': %d WPM", "TX Speed: %d WPM"), txWpm); break;
        case 14: snprintf(b, sizeof(b), T("TX Tono: %d Hz", "TX Tone: %d Hz"), txToneHz); break;
        case 15: snprintf(b, sizeof(b), "TX Volume: %d", txVolume); break;
        case 16: snprintf(b, sizeof(b), T("TX Durata: %d s", "TX Length: %d s"), txDurSec); break;
        case 17: snprintf(b, sizeof(b), T("TX Auto-velocita': %s", "TX Auto speed: %s"), txAutoSpeed ? T("SI", "YES") : "NO"); break;
        default: b[0]=0;
        }
        extLcd.print(b);
    }
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_DARKGREY, TFT_BLACK);
    if (cwSetTop > 0) extLcd.drawCentreString("^", 300, 36);
    if (cwSetTop + 8 < SETTINGS_COUNT) extLcd.drawCentreString("v", 300, 210);
}

void drawCharSelectExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    extLcd.fillRect(0, 0, 320, 32, 0x0841);
    extLcd.setTextSize(3);
    extLcd.setTextColor(TFT_YELLOW, 0x0841);
    extLcd.drawCentreString(T("Simboli", "Symbols"), 160, 4);
    const char* catNames[] = {
        T("Lettere (A-Z)", "Letters (A-Z)"), T("Numeri (0-9)", "Numbers (0-9)"), T("Punteggiatura", "Punctuation"), T("Abbreviazioni CW", "CW abbreviations"), T("Lettere custom", "Custom letters")
    };
    bool catStatus[4] = {false, false, false, false};
    for (int i = 0; i < totalItemsCount; i++)
        if (trainingItems[i].enabled) catStatus[trainingItems[i].category] = true;
    for (int i = 0; i < 5; i++) {
        int y = 46 + i * 32;
        bool sel = (i == charSelectIndex);
        if (sel) {
            extLcd.fillRect(5, y - 3, 310, 28, TFT_GREEN);
            extLcd.setTextColor(TFT_BLACK, TFT_GREEN);
        } else {
            extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
        }
        extLcd.setTextSize(2);
        extLcd.setCursor(15, y);
        extLcd.print(catNames[i]);
        bool on = (i < 4) ? catStatus[i] : useCustomChars;
        if (sel) extLcd.setTextColor(on ? 0x0400 : 0x8000, TFT_GREEN);
        else extLcd.setTextColor(on ? TFT_GREEN : TFT_RED, TFT_BLACK);
        extLcd.setCursor(248, y);
        extLcd.print(on ? "[ON] " : "[OFF]");
    }
}

void drawCustomInputExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    extLcd.fillRect(0, 0, 320, 32, 0x0841);
    extLcd.setTextSize(3);
    extLcd.setTextColor(TFT_YELLOW, 0x0841);
    extLcd.drawCentreString(T("Caratteri custom", "Custom characters"), 160, 4);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
    extLcd.drawCentreString(T("Digita i caratteri da allenare:", "Type the characters to train:"), 160, 50);
    String t = customCharsString + "_";
    extLcd.fillRect(10, 85, 300, 70, 0x1082);
    extLcd.drawRect(10, 85, 300, 70, TFT_GREEN);
    extLcd.setTextSize(4);
    extLcd.setTextColor(TFT_GREEN, 0x1082);
    extLcd.drawCentreString(t.c_str(), 160, 100);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_CYAN, TFT_BLACK);
    extLcd.drawCentreString(T("INVIO salva e attiva", "ENTER saves and enables"), 160, 175);
    extLcd.setTextSize(1);
    extLcd.setTextColor(TFT_DARKGREY, TFT_BLACK);
    extLcd.drawCentreString(T("CANC=cancella  INVIO=salva  ESC=annulla", "DEL=delete  ENTER=save  ESC=cancel"), 160, 215);
}

void drawSplashScreenExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    extLcd.drawRect(4, 4, 312, 232, 0x0841);
    extLcd.drawRect(5, 5, 310, 230, 0x18C3);
    // Logo (largo e basso) in alto, testo sotto - come sul piccolo schermo ma piu' distanziato
    drawRleOn(extLcd, (320 - IMG_SPLASH.w) / 2, 20, IMG_SPLASH);
    int ty = 20 + IMG_SPLASH.h + 14;
    extLcd.setTextSize(3);
    extLcd.setTextColor(TFT_GREEN, TFT_BLACK);
    extLcd.drawCentreString("OLR SUITE", 160, ty);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
    extLcd.drawCentreString("QRP", 160, ty + 26);
    extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    char b[40]; snprintf(b, sizeof(b), "de IU1OLR   v%s", APP_VERSION);
    extLcd.drawCentreString(b, 160, ty + 46);
}

void drawSplashStatusExt(const char* t, uint16_t col) {
    if (!extEnabled || !extUp) return;
    extLcd.fillRect(10, 205, 300, 22, TFT_BLACK);
    extLcd.setTextSize(2);
    extLcd.setTextColor(col, TFT_BLACK);
    extLcd.drawCentreString(t, 160, 208);
}


// =====================================================================
//  Loop Magnetica a tutto schermo (ext) - v2.65
// =====================================================================
void drawLoopMenuExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    // Barra titolo
    extLcd.fillRect(0, 0, 320, 32, 0x0841);
    extLcd.setTextSize(3);
    extLcd.setTextColor(TFT_CYAN, 0x0841);
    extLcd.setCursor(6, 4); extLcd.print(T("Loop Magnetica", "Magnetic Loop"));

    // Stato link in alto a destra
    bool linked = loopIsLinked();
    extLcd.setTextSize(2);
    extLcd.setCursor(190, 10);
    if (loopPairing) { extLcd.setTextColor(TFT_YELLOW, 0x0841); extLcd.print(T("ricerca...", "searching...")); }
    else if (linked) {
        extLcd.setTextColor(TFT_GREEN, 0x0841);
        extLcd.printf("linked%s", loopRemoteMoving ? " MOV" : "");
    } else if (loopPaired) {
        extLcd.setTextColor(TFT_ORANGE, 0x0841); extLcd.print(T("non in linea", "offline"));
    } else {
        extLcd.setTextColor(TFT_DARKGREY, 0x0841); extLcd.print("standalone");
    }

    // Posizione gigante
    int pos = linked ? (int)loopRemotePos : motorPosition;
    int lo  = linked ? (int)loopRemoteMin : minLimit;
    int hi  = linked ? (int)loopRemoteMax : maxLimit;

    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    extLcd.setCursor(10, 42); extLcd.print(T("Posizione", "Position"));

    char pb[16]; snprintf(pb, sizeof(pb), "%d", pos);
    extLcd.setTextSize(6);
    extLcd.setTextColor(linked ? TFT_GREEN : TFT_YELLOW, TFT_BLACK);
    extLcd.drawCentreString(pb, 160, 60);

    // Range min/max sotto
    extLcd.setTextSize(1);
    extLcd.setTextColor(TFT_DARKGREY, TFT_BLACK);
    char rb[32]; snprintf(rb, sizeof(rb), "min %d  max %d", lo, hi);
    extLcd.drawCentreString(rb, 160, 110);

    // Barra di posizione grande
    int barX = 20, barY = 124, barW = 280, barH = 16;
    extLcd.drawRect(barX, barY, barW, barH, TFT_LIGHTGREY);
    int span = (hi > lo) ? (hi - lo) : 1;
    int fillW = (int)((long)(pos - lo) * (barW - 2) / span);
    if (fillW < 0) fillW = 0;
    if (fillW > barW - 2) fillW = barW - 2;
    extLcd.fillRect(barX + 1, barY + 1, fillW, barH - 2, linked ? TFT_GREEN : TFT_DARKGREY);

    // Opzioni menu
    const char* options[] = {
        T("1. Sintonia fine (5)", "1. Fine tuning (5)"),
        T("2. Sintonia coarse (50)", "2. Coarse tuning (50)"),
        T("3. Memorie", "3. Memories"),
        T("4. Calibrazione", "4. Calibration"),
        loopPaired ? T("5. Scollega ricevitore", "5. Unlink receiver") : T("5. Cerca ricevitore", "5. Find receiver")
    };
    extLcd.setTextSize(2);
    for (int i = 0; i < 5; i++) {
        int y = 150 + i * 14;
        if (i == loopMenuIndex) {
            extLcd.fillRect(6, y - 2, 308, 16, TFT_GREEN);
            extLcd.setTextColor(TFT_BLACK, TFT_GREEN);
        } else {
            extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
        }
        extLcd.setCursor(10, y);
        extLcd.print(options[i]);
    }
}

void drawLoopMemoriesExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    // Barra titolo
    extLcd.fillRect(0, 0, 320, 32, 0x0841);
    extLcd.setTextSize(3);
    extLcd.setTextColor(TFT_YELLOW, 0x0841);
    extLcd.setCursor(6, 4); extLcd.print(T("Memorie Loop", "Loop memories"));
    // Pos attuale a destra
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_WHITE, 0x0841);
    int extShownPos = loopIsLinked() ? (int)loopRemotePos : motorPosition;
    char pb[16]; snprintf(pb, sizeof(pb), "Pos: %d", extShownPos);
    extLcd.setCursor(192, 10); extLcd.print(pb);

    // Griglia 4x2 di memorie (ciascuna 150x40, due colonne)
    for (int i = 0; i < 8; i++) {
        int col = i / 4, row = i % 4;
        int x = 10 + col * 155;
        int y = 42 + row * 42;
        bool sel = (i == selectedMemoryIndex);
        if (sel) {
            extLcd.fillRoundRect(x, y, 145, 36, 5, TFT_GREEN);
            extLcd.drawRoundRect(x, y, 145, 36, 5, TFT_WHITE);
            extLcd.setTextColor(TFT_BLACK, TFT_GREEN);
        } else {
            extLcd.drawRoundRect(x, y, 145, 36, 5, TFT_DARKGREY);
            extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
        }
        // Numero + nome banda
        extLcd.setTextSize(2);
        extLcd.setCursor(x + 6, y + 4);
        extLcd.printf("%d.%s", i + 1, loopMemories[i].name);
        // Steps
        extLcd.setTextSize(1);
        if (sel) extLcd.setTextColor(0x0400, TFT_GREEN);
        else extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
        extLcd.setCursor(x + 6, y + 22);
        extLcd.printf(T("%d passi", "%d steps"), loopMemories[i].steps);
    }

    // Suggerimento in basso
    extLcd.fillRect(0, 212, 320, 28, 0x0841);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_CYAN, 0x0841);
    extLcd.drawCentreString(T("INVIO = vai   SPAZIO = salva qui", "ENTER = go   SPACE = save here"), 160, 217);
}

void drawLoopLimitsExt() {
    if (!extEnabled || !extUp) return;
    static const int STEPS[] = {1, 5, 10, 50, 100, 500};
    int step = STEPS[limitsStepIdx];
    extLcd.fillScreen(TFT_BLACK);
    // Barra titolo
    extLcd.fillRect(0, 0, 320, 32, 0x0841);
    extLcd.setTextSize(3);
    extLcd.setTextColor(TFT_YELLOW, 0x0841);
    extLcd.setCursor(6, 4); extLcd.print(T("Finecorsa Loop", "Loop limits"));
    // Indicatore passo
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_CYAN, 0x0841);
    char sb[16]; snprintf(sb, sizeof(sb), T("passo %d", "step %d"), step);
    extLcd.setCursor(200, 10); extLcd.print(sb);

    // Posizione attuale al centro, grande
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    extLcd.drawCentreString(T("Posizione attuale", "Current position"), 160, 42);
    int limPos = loopIsLinked() ? (int)loopRemotePos : motorPosition;
    char pb[16]; snprintf(pb, sizeof(pb), "%d", limPos);
    extLcd.setTextSize(5);
    extLcd.setTextColor(TFT_YELLOW, TFT_BLACK);
    extLcd.drawCentreString(pb, 160, 60);

    // Due campi Min/Max grandi, selezionabili
    for (int i = 0; i < 2; i++) {
        int y = 118 + i * 50;
        bool sel = (i == limitsIndex);
        if (sel) {
            extLcd.fillRoundRect(10, y, 300, 44, 6, TFT_GREEN);
            extLcd.setTextColor(TFT_BLACK, TFT_GREEN);
        } else {
            extLcd.drawRoundRect(10, y, 300, 44, 6, TFT_DARKGREY);
            extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
        }
        extLcd.setTextSize(2);
        extLcd.setCursor(20, y + 6);
        extLcd.print(i == 0 ? "Min" : "Max");
        extLcd.setTextSize(3);
        extLcd.setCursor(100, y + 10);
        extLcd.printf("%d", i == 0 ? minLimit : maxLimit);
    }

    // Suggerimento in basso
    extLcd.fillRect(0, 218, 320, 22, 0x0841);
    extLcd.setTextSize(1);
    extLcd.setTextColor(TFT_CYAN, 0x0841);
    extLcd.drawCentreString(T("UP/DN campo   LF/RT valore   TAB+LF/RT passo   INVIO salva", "UP/DN field   LF/RT value   TAB+LF/RT step   ENTER save"), 160, 224);
}


// =====================================================================
//  Sotto-menu SAT (unifica Satelliti + Passaggi) - v2.67
// =====================================================================
int satMenuIndex = 0;   // 0 = Satelliti (elenco), 1 = Passaggi (prossimi)

void drawSatMenu() {
    if (extEnabled) { extBeginNative(); drawSatMenuExt(); }
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setCursor(5, 3);
    SCR.setTextColor(TFT_CYAN, TFT_BLACK);
    SCR.print(T("SATELLITI", "SATELLITES"));

    const char* label = ""; const char* tagline = "";
    uint16_t col = TFT_WHITE;
    if (satMenuIndex == 0) { label = T("ELENCO", "LIST"); tagline = T("Scegli i preferiti", "Choose favourites"); col = 0xFDE4; }
    else if (satMenuIndex == 1) { label = T("PASSAGGI", "PASSES"); tagline = T("Prossimi passaggi preferiti", "Next favourite passes"); col = 0xFC40; }
    else { label = T("ROTORE", "ROTOR"); tagline = T("Tracking az/el automatico", "Automatic az/el tracking"); col = 0xA728; }

    SCR.fillTriangle(14, 60, 4, 68, 14, 76, TFT_DARKGREY);
    SCR.fillTriangle(226, 60, 236, 68, 226, 76, TFT_DARKGREY);
    SCR.setTextSize(3);
    SCR.setTextColor(col, TFT_BLACK);
    SCR.drawCentreString(label, 120, 38, 1);
    SCR.setTextSize(1);
    SCR.setTextColor(TFT_WHITE, TFT_BLACK);
    SCR.drawCentreString(tagline, 120, 80, 1);
}

void drawSatMenuExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    extLcd.fillRect(0, 0, 320, 32, 0x0841);
    extLcd.setTextSize(3);
    extLcd.setTextColor(TFT_CYAN, 0x0841);
    extLcd.drawCentreString(T("SATELLITI", "SATELLITES"), 160, 4);
    const char* label = ""; const char* desc = "";
    uint16_t col = TFT_GREEN;
    if (satMenuIndex == 0) { label = T("ELENCO", "LIST"); desc = T("Scegli i satelliti preferiti", "Choose favourite satellites"); col = 0xFDE4; }
    else if (satMenuIndex == 1) { label = T("PASSAGGI", "PASSES"); desc = T("Prossimi passaggi dei preferiti", "Next passes of favourites"); col = 0xFC40; }
    else { label = T("ROTORE", "ROTOR"); desc = T("Tracking az/el automatico", "Automatic az/el tracking"); col = 0xA728; }

    extLcd.setTextSize(4);
    extLcd.setTextColor(TFT_YELLOW, TFT_BLACK);
    extLcd.setCursor(10, 100); extLcd.print("<");
    extLcd.setCursor(290, 100); extLcd.print(">");
    extFitSize(5, label, 280);
    extLcd.setTextColor(col, TFT_BLACK);
    extLcd.drawCentreString(label, 160, 100, 1);
    extFitSize(2, desc, 300);
    extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    extLcd.drawCentreString(desc, 160, 190, 1);
}

void handleSatMenuInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;
    if (escPressed()) { currentAppState = LAUNCHER; needsRedraw = true; return; }
    const int NPAGES = 3;
    if (kb.isKeyPressed(',') || kb.isKeyPressed(';')) { satMenuIndex = (satMenuIndex + NPAGES - 1) % NPAGES; needsRedraw = true; }
    else if (kb.isKeyPressed('/') || kb.isKeyPressed('.')) { satMenuIndex = (satMenuIndex + 1) % NPAGES; needsRedraw = true; }
    else if (kb.isKeyPressed(KEY_ENTER)) {
        if (satMenuIndex == 0) { currentAppState = APP_SATLIST; }
        else if (satMenuIndex == 1) { currentAppState = APP_PASSES; }
        else { currentAppState = APP_TRACK_ROT; }
        needsRedraw = true;
    }
}




// =====================================================================
//  Beep di feedback Loop - v2.72
// =====================================================================
static void loopBeepMin() {
    if (millis() - loopBeepLastMs < 300) return;
    loopBeepLastMs = millis();
    M5.Speaker.tone(440, 100); delay(120); M5.Speaker.stop();
}
static void loopBeepMax() {
    if (millis() - loopBeepLastMs < 300) return;
    loopBeepLastMs = millis();
    M5.Speaker.tone(1200, 100); delay(120); M5.Speaker.stop();
}
static void loopBeepMem() {
    if (millis() - loopBeepLastMs < 300) return;
    loopBeepLastMs = millis();
    M5.Speaker.tone(880, 70); delay(80);
    M5.Speaker.tone(1320, 100); delay(120);
    M5.Speaker.stop();
}

static void loopArrivalTick() {
    if (!loopIsLinked()) return;
    bool justStopped = (loopPrevMoving && !loopRemoteMoving);
    if (justStopped) {
        int32_t pos = loopRemotePos;
        if (loopMemTarget >= 0 && abs(pos - loopMemTarget) <= 2) {
            loopBeepMem();
            loopMemTarget = -1;
        }
        else if (pos <= loopRemoteMin) loopBeepMin();
        else if (pos >= loopRemoteMax) loopBeepMax();
    }
    loopPrevPos = loopRemotePos;
    loopPrevMoving = loopRemoteMoving;
}

// =====================================================================
//  Procedura guidata di calibrazione Loop - v2.69
// =====================================================================
int loopCalibStep = 0;      // 0 = porta a zero, 1 = porta al massimo
int32_t loopCalibOldMin = 0;
int32_t loopCalibOldMax = 10000;

void loopCalibEnter() {
    loopCalibStep = 0;
    // Memorizza i limiti attuali per ripristino su ESC
    if (loopIsLinked()) {
        loopCalibOldMin = loopRemoteMin;
        loopCalibOldMax = loopRemoteMax;
    } else {
        loopCalibOldMin = minLimit;
        loopCalibOldMax = maxLimit;
    }
    // Sblocca limiti sulla ESP per permettere movimento in entrambe le direzioni
    if (loopIsLinked()) {
        loopSendCmd(LCMD_SET_MIN, -100000);
        loopSendCmd(LCMD_SET_MAX,  100000);
    }
}

void drawLoopCalib() {
    if (extEnabled) { extBeginNative(); drawLoopCalibExt(); }
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setCursor(5, 3);
    SCR.setTextColor(TFT_CYAN, TFT_BLACK);
    SCR.print(T("CALIBRAZIONE LOOP", "LOOP CALIBRATION"));
    SCR.setTextSize(1.25f);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.setCursor(5, 18);
    SCR.printf(T("Passo %d/2:", "Step %d/2:"), loopCalibStep + 1);
    SCR.setCursor(5, 32);
    SCR.setTextColor(TFT_WHITE, TFT_BLACK);
    if (loopCalibStep == 0) SCR.print(T("Porta a punto 0 (chiuso)", "Move to point 0 (closed)"));
    else                     SCR.print(T("Porta al massimo (aperto)", "Move to maximum (open)"));
    SCR.setTextSize(1);
    SCR.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    SCR.setCursor(5, 46);
    SCR.print(loopCalibStep == 0 ? T("Muovi finche' e' tutto chiuso.", "Move until fully closed.") : T("Muovi finche' e' tutto aperto.", "Move until fully open."));
    SCR.setCursor(5, 56);
    SCR.print(T("Poi INVIO conferma, ESC annulla.", "Then ENTER confirms, ESC cancels."));
    int32_t pos = loopIsLinked() ? loopRemotePos : (int32_t)motorPosition;
    SCR.setTextSize(3);
    SCR.setTextColor(TFT_GREEN, TFT_BLACK);
    char b[16]; snprintf(b, sizeof(b), "%ld", (long)pos);
    SCR.drawCentreString(b, 120, 74, 1);
    drawHint(T(K_LF K_RT " muovi  Fn+" K_LF K_RT " veloce  INVIO conferma  ESC", K_LF K_RT " move  Fn+" K_LF K_RT " fast  ENTER confirm  ESC"));
}

void drawLoopCalibExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    extLcd.fillRect(0, 0, 320, 32, 0x0841);
    extLcd.setTextSize(3);
    extLcd.setTextColor(TFT_CYAN, 0x0841);
    extLcd.drawCentreString(T("CALIBRAZIONE LOOP", "LOOP CALIBRATION"), 160, 4);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_YELLOW, TFT_BLACK);
    char step[32]; snprintf(step, sizeof(step), T("Passo %d di 2", "Step %d of 2"), loopCalibStep + 1);
    extLcd.drawCentreString(step, 160, 44);
    extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
    extLcd.setTextSize(3);
    extLcd.drawCentreString(loopCalibStep == 0 ? T("Punto 0 (chiuso)", "Point 0 (closed)") : T("Punto MAX (aperto)", "Point MAX (open)"), 160, 72);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    extLcd.drawCentreString(loopCalibStep == 0 ? T("Muovi finche' e' tutto chiuso", "Move until fully closed") : T("Muovi finche' e' tutto aperto", "Move until fully open"), 160, 108);
    int32_t pos = loopIsLinked() ? loopRemotePos : (int32_t)motorPosition;
    char b[16]; snprintf(b, sizeof(b), "%ld", (long)pos);
    extLcd.setTextSize(5);
    extLcd.setTextColor(TFT_GREEN, TFT_BLACK);
    extLcd.drawCentreString(b, 160, 138);
    extLcd.fillRect(0, 212, 320, 28, 0x0841);
    extLcd.setTextSize(2);
    extLcd.setTextColor(TFT_CYAN, 0x0841);
    extLcd.drawCentreString(T("LF/RT muovi (+Fn veloce)   INVIO conferma", "LF/RT move (+Fn fast)   ENTER confirm"), 160, 217);
}

void handleLoopCalibInput() {
    auto& kb = M5Cardputer.Keyboard;
    int d = keyRepeatDir();
    if (d != 0) {
        bool fast = kb.keysState().fn;        // Fn tenuto = passo coarse (50), altrimenti fine (5)
        tuneMotor(d * (fast ? 50 : 5));
    }
    if (!(kb.isChange() && kb.isPressed())) return;
    if (escPressed()) {
        // Annulla: ripristina i limiti originali sulla ESP
        if (loopIsLinked()) {
            loopSendCmd(LCMD_SET_MIN, loopCalibOldMin);
            loopSendCmd(LCMD_SET_MAX, loopCalibOldMax);
        }
        currentAppState = APP_LOOP_MENU;
        loopMenuIndex = 0;
        needsRedraw = true;
        return;
    }
    if (kb.isKeyPressed(KEY_ENTER)) {
        if (loopCalibStep == 0) {
            // Fissa posizione attuale come 0; i limiti restano sbloccati per il passo 2
            if (loopIsLinked()) {
                loopSendCmd(LCMD_SET_ZERO, 0);
            } else {
                motorPosition = 0;
            }
            loopCalibStep = 1;
            needsRedraw = true;
        } else {
            // Fissa il massimo = posizione attuale, poi riblocca limiti a (0, cur)
            int32_t cur = loopIsLinked() ? loopRemotePos : (int32_t)motorPosition;
            if (cur < 10) cur = 10;
            if (loopIsLinked()) {
                loopSendCmd(LCMD_SET_MIN, 0);
                loopSendCmd(LCMD_SET_MAX, cur);
            }
            maxLimit = cur;
            minLimit = 0;
            saveConfigToSD();
            currentAppState = APP_LOOP_MENU;
            loopMenuIndex = 0;
            needsRedraw = true;
        }
    }
}


// =====================================================================
//  Sotto-menu CLUSTER (unifica DX + POTA/SOTA + Propagazione) - v2.76
// =====================================================================
int clusterMenuIndex = 0;

void drawClusterMenu() {
    if (extEnabled) { extBeginNative(); drawClusterMenuExt(); }
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setCursor(5, 3);
    SCR.setTextColor(TFT_CYAN, TFT_BLACK);
    SCR.print("CLUSTER");

    const char* label = ""; const char* tagline = "";
    uint16_t col = TFT_WHITE;
    if (clusterMenuIndex == 0) { label = "DX CLUSTER"; tagline = T("Spot via telnet", "Spots via telnet"); col = 0xFC68; }
    else if (clusterMenuIndex == 1) { label = "POTA/SOTA"; tagline = T("Attivazioni natura e parchi", "Parks and summits activations"); col = 0x4F8E; }
    else { label = T("PROPAGAZIONE", "PROPAGATION"); tagline = T("Condizioni bande real-time", "Real-time band conditions"); col = 0x4E7F; }

    SCR.fillTriangle(14, 60, 4, 68, 14, 76, TFT_DARKGREY);
    SCR.fillTriangle(226, 60, 236, 68, 226, 76, TFT_DARKGREY);
    SCR.setTextSize(3);
    SCR.setTextColor(col, TFT_BLACK);
    SCR.drawCentreString(label, 120, 38, 1);
    SCR.setTextSize(1);
    SCR.setTextColor(TFT_WHITE, TFT_BLACK);
    SCR.drawCentreString(tagline, 120, 80, 1);
}

void drawClusterMenuExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    extLcd.fillRect(0, 0, 320, 32, 0x0841);
    extLcd.setTextSize(3);
    extLcd.setTextColor(TFT_CYAN, 0x0841);
    extLcd.drawCentreString("CLUSTER", 160, 4);
    const char* label = ""; const char* desc = "";
    uint16_t col = TFT_GREEN;
    if (clusterMenuIndex == 0) { label = "DX CLUSTER"; desc = T("Spot via telnet", "Spots via telnet"); col = 0xFC68; }
    else if (clusterMenuIndex == 1) { label = "POTA / SOTA"; desc = T("Attivazioni natura e parchi", "Parks and summits activations"); col = 0x4F8E; }
    else { label = T("PROPAGAZIONE", "PROPAGATION"); desc = T("Condizioni bande in tempo reale", "Real-time band conditions"); col = 0x4E7F; }
    extLcd.setTextSize(4);
    extLcd.setTextColor(TFT_YELLOW, TFT_BLACK);
    extLcd.setCursor(10, 100); extLcd.print("<");
    extLcd.setCursor(290, 100); extLcd.print(">");
    extFitSize(5, label, 280);
    extLcd.setTextColor(col, TFT_BLACK);
    extLcd.drawCentreString(label, 160, 100, 1);
    extFitSize(2, desc, 300);
    extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    extLcd.drawCentreString(desc, 160, 190);
}

void handleClusterMenuInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;
    if (escPressed()) { currentAppState = LAUNCHER; needsRedraw = true; return; }
    const int N = 3;
    if (kb.isKeyPressed(',') || kb.isKeyPressed(';')) { clusterMenuIndex = (clusterMenuIndex + N - 1) % N; needsRedraw = true; }
    else if (kb.isKeyPressed('/') || kb.isKeyPressed('.')) { clusterMenuIndex = (clusterMenuIndex + 1) % N; needsRedraw = true; }
    else if (kb.isKeyPressed(KEY_ENTER)) {
        if (clusterMenuIndex == 0) { currentAppState = APP_CLUSTER; clSel = 0; clTop = 0; clAutoStart = true; }
        else if (clusterMenuIndex == 1) { currentAppState = APP_POTA; pSel = 0; pTop = 0; pAutoStart = true; }
        else { currentAppState = APP_PROPAGATION; }
        needsRedraw = true;
    }
}

// =====================================================================
//  Schermata ATTIVITA' BANDE - non piu' un placeholder: conta gli spot DX
//  Cluster gia' in memoria per banda (stile "funcluster"), niente dati finti.
// =====================================================================
static int bandActCount[12];   // indicizzato come clBandNames (0 inutilizzato)
static int bandActOrder[11];   // indici 1..11 ordinati per attivita' decrescente
static int bandActTotal = 0;

static void computeBandActivity() {
    for (int i = 0; i < 12; i++) bandActCount[i] = 0;
    for (int i = 0; i < spotCount; i++) {
        uint8_t b = spots[i].band;
        if (b >= 1 && b < 12) bandActCount[b]++;
    }
    bandActTotal = spotCount;
    for (int i = 0; i < 11; i++) bandActOrder[i] = i + 1;
    for (int a = 1; a < 11; a++) {               // insertion sort, decrescente
        int v = bandActOrder[a], c = bandActCount[v], b = a - 1;
        while (b >= 0 && bandActCount[bandActOrder[b]] < c) { bandActOrder[b + 1] = bandActOrder[b]; b--; }
        bandActOrder[b + 1] = v;
    }
}
static uint16_t activityColor(int count, int maxCount) {
    if (count == 0) return TFT_DARKGREY;
    if (maxCount <= 0) return TFT_WHITE;
    int lvl = (count * 3 + maxCount - 1) / maxCount;   // 1..3
    return lvl >= 3 ? TFT_GREEN : (lvl == 2 ? TFT_YELLOW : TFT_ORANGE);
}

void drawPropagation() {
    computeBandActivity();
    if (extEnabled) { extBeginNative(); drawPropagationExt(); }
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setCursor(5, 3);
    SCR.setTextColor(TFT_CYAN, TFT_BLACK);
    SCR.print(T("ATTIVITA' BANDE", "BAND ACTIVITY"));
    SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
    SCR.setCursor(5, 13);
    char hb[40]; snprintf(hb, sizeof(hb), T("%d spot DX Cluster  (vai su Cluster per agg.)", "%d DX Cluster spots  (open Cluster to upd.)"), bandActTotal);
    SCR.print(hb);
    int maxCount = bandActCount[bandActOrder[0]];
    for (int r = 0; r < 11; r++) {
        int bi = bandActOrder[r];
        int y = 26 + r * 10;
        int cnt = bandActCount[bi];
        uint16_t col = activityColor(cnt, maxCount);
        SCR.setTextColor(TFT_WHITE, TFT_BLACK);
        SCR.setCursor(5, y); SCR.print(clBandNames[bi]);
        int barW = maxCount > 0 ? (cnt * 120) / maxCount : 0;
        SCR.fillRect(45, y, barW, 8, col);
        SCR.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
        SCR.setCursor(170, y); SCR.printf("%d", cnt);
    }
    if (bandActTotal == 0) {
        SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
        SCR.setCursor(5, 122); SCR.print(T("Nessuno spot: apri Cluster e aggiorna (R)", "No spots: open Cluster and refresh (R)"));
    }
}

void drawPropagationExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    extLcd.fillRect(0, 0, 320, 32, 0x0841);
    extLcd.setTextSize(3);
    extLcd.setTextColor(TFT_CYAN, 0x0841);
    extLcd.drawCentreString(T("ATTIVITA' BANDE", "BAND ACTIVITY"), 160, 4);
    extLcd.setTextSize(1.5f);
    extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    char hb[48]; snprintf(hb, sizeof(hb), T("%d spot DX Cluster in memoria (vai su Cluster per aggiornare)", "%d DX Cluster spots in memory (open Cluster to refresh)"), bandActTotal);
    extLcd.setCursor(10, 40); extLcd.print(hb);
    int maxCount = bandActCount[bandActOrder[0]];
    for (int r = 0; r < 11; r++) {
        int bi = bandActOrder[r];
        int y = 60 + r * 16;
        int cnt = bandActCount[bi];
        uint16_t col = activityColor(cnt, maxCount);
        extLcd.setTextSize(2);
        extLcd.setTextColor(TFT_WHITE, TFT_BLACK);
        extLcd.setCursor(10, y); extLcd.print(clBandNames[bi]);
        int barW = maxCount > 0 ? (cnt * 220) / maxCount : 0;
        extLcd.fillRect(80, y, barW, 14, col);
        extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
        extLcd.setCursor(310 - (cnt >= 10 ? 18 : 10), y); extLcd.printf("%d", cnt);
    }
    if (bandActTotal == 0) {
        extLcd.setTextSize(2);
        extLcd.setTextColor(TFT_DARKGREY, TFT_BLACK);
        extLcd.drawCentreString(T("Nessuno spot: apri Cluster e aggiorna (R)", "No spots: open Cluster and refresh (R)"), 160, 220);
    }
}

void handlePropagationInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;
    if (escPressed()) { currentAppState = APP_CLUSTER_MENU; needsRedraw = true; return; }
    // niente da aggiornare qui: i conteggi vengono dagli spot DX Cluster gia' in memoria,
    // scaricati entrando nella schermata Cluster (R li aggiorna li')
}

// =====================================================================
//  Schermata Tracking rotore - v2.78
// =====================================================================
void drawTrackRot() {
    if (extEnabled) { extBeginNative(); drawTrackRotExt(); }
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(1);
    SCR.setCursor(5, 3);
    SCR.setTextColor(TFT_CYAN, TFT_BLACK);
    SCR.print(T("TRACKING ROTORE", "ROTOR TRACKING"));
#if FEAT_SAT
    if (!rotorPaired) {
        SCR.setTextSize(2);
        SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
        SCR.drawCentreString(rotorPairing ? T("RICERCA ROTORE...", "SEARCHING ROTOR...") : T("ROTORE NON AGGANCIATO", "ROTOR NOT LINKED"), 120, 50, 1);
        SCR.setTextSize(1);
        SCR.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
        if (!rotorPairing) SCR.drawCentreString(T("ENTER per agganciare", "ENTER to link"), 120, 90, 1);
        drawHint(T("ESC indietro", "ESC back"));
        return;
    }
    if (rotorUiState == ROTOR_UI_CALIB) {
        float target = rotorCalibTargetAz + rotorCalibNudgeDeciDeg / 10.0f;
        while (target >= 360.0f) target -= 360.0f;
        while (target < 0.0f) target += 360.0f;
        SCR.setTextSize(2);
        SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
        SCR.drawCentreString(T("ORIENTA LA BASE", "ORIENT THE BASE"), 120, 25, 1);
        SCR.setTextSize(3);
        SCR.setTextColor(TFT_GREEN, TFT_BLACK);
        SCR.drawCentreString(String((int)roundf(target)) + T(" GRADI", " DEG"), 120, 52, 1);
        SCR.setTextSize(1);
        SCR.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
        SCR.drawCentreString(T("bussola - ruota l'intero cavalletto", "compass - turn the whole tripod"), 120, 86, 1);
        SCR.drawCentreString(T("LEFT/RIGHT = aggiusta fine", "LEFT/RIGHT = fine adjust"), 120, 98, 1);
        drawHint(T("ENTER confermo   ESC annulla", "ENTER confirm   ESC cancel"));
        return;
    }
    {
        bool link = rotorIsLinked();
        SCR.setTextSize(2);
        SCR.setTextColor(link ? TFT_GREEN : TFT_RED, TFT_BLACK);
        SCR.drawCentreString(link ? T("AGGANCIATO", "LINKED") : T("LINK PERSO", "LINK LOST"), 120, 30, 1);
        SCR.setTextSize(1);
        SCR.setTextColor(TFT_WHITE, TFT_BLACK);
        SCR.drawCentreString(T("Centro base: ", "Base centre: ") + String((int)roundf(rotorCalibCenterAz)) + T(" gradi", " deg"), 120, 58, 1);
        SCR.drawCentreString("Servo AZ " + String(rotorRemoteAz / 10.0f, 1) + "  EL " + String(rotorRemoteEl / 10.0f, 1), 120, 70, 1);
        bool tracking = rotorTrackedSat == trkSat && trkPassOk && nowT() >= trkPass.aos && nowT() <= trkPass.los;
        if (rotorPassSent) {
            SCR.setTextColor(TFT_GREEN, TFT_BLACK);
            SCR.drawCentreString(T("Passaggio caricato sul rotore (autonomo)", "Pass loaded on the rotor (autonomous)"), 120, 85, 1);
        } else {
            SCR.setTextColor(TFT_WHITE, TFT_BLACK);
            SCR.drawCentreString(tracking ? T("Tracking in corso", "Tracking in progress") : T("In attesa di un passaggio", "Waiting for a pass"), 120, 85, 1);
        }
        SCR.setTextColor(TFT_WHITE, TFT_BLACK);
        SCR.drawCentreString("Trim EL: " + String(rotorElTrimDeciDeg / 10.0f, 1) + T(" gradi  [ , / ]", " deg  [ , / ]"), 120, 97, 1);
        SCR.setTextColor(rotorAzReverse ? TFT_ORANGE : TFT_WHITE, TFT_BLACK);
        SCR.drawCentreString(String(T("AZ invertito: ", "AZ reversed: ")) + (rotorAzReverse ? T("SI", "YES") : "no") + "  [r]", 120, 109, 1);
        SCR.fillRect(0, 119, 240, 10, TFT_BLACK);
        if (radioMsgRecent()) {
            SCR.setTextColor(radioMsgCol, TFT_BLACK);
            SCR.drawCentreString(radioMsg, 120, 119, 1);
        }
        SCR.setTextColor(TFT_WHITE, TFT_BLACK);
        if (!rotorPassSent && trkSat >= 0 && trkPassOk) drawHint(T("T=invia passaggio  P=stop/park  5=sgancia", "T=send pass  P=stop/park  5=unlink"));
        else if (!rotorPassSent) drawHint(T("T=scegli passaggio  P=stop/park  5=sgancia", "T=choose pass  P=stop/park  5=unlink"));
        else drawHint(T("P=stop/park  5=sgancia  ESC indietro", "P=stop/park  5=unlink  ESC back"));
    }
#else
    SCR.setTextSize(2);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    SCR.drawCentreString(T("RICHIEDE I SATELLITI", "REQUIRES SATELLITES"), 120, 50, 1);
    drawHint(T("ESC indietro", "ESC back"));
#endif
}

void drawTrackRotExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    extLcd.fillRect(0, 0, 320, 32, 0x0841);
    extLcd.setTextSize(3);
    extLcd.setTextColor(TFT_CYAN, 0x0841);
    extLcd.drawCentreString(T("TRACKING ROTORE", "ROTOR TRACKING"), 160, 4);
#if FEAT_SAT
    if (!rotorPaired) {
        extLcd.setTextSize(3);
        extLcd.setTextColor(TFT_YELLOW, TFT_BLACK);
        extLcd.drawCentreString(rotorPairing ? T("Ricerca rotore...", "Searching rotor...") : T("Non agganciato", "Not linked"), 160, 100);
        return;
    }
    if (rotorUiState == ROTOR_UI_CALIB) {
        float target = rotorCalibTargetAz + rotorCalibNudgeDeciDeg / 10.0f;
        while (target >= 360.0f) target -= 360.0f;
        while (target < 0.0f) target += 360.0f;
        extLcd.setTextSize(3);
        extLcd.setTextColor(TFT_YELLOW, TFT_BLACK);
        extLcd.drawCentreString(T("Orienta la base verso", "Orient the base towards"), 160, 80);
        extLcd.setTextSize(4);
        extLcd.setTextColor(TFT_GREEN, TFT_BLACK);
        extLcd.drawCentreString(String((int)roundf(target)) + T(" gradi", " deg"), 160, 130);
        return;
    }
    {
        bool link = rotorIsLinked();
        extLcd.setTextSize(3);
        extLcd.setTextColor(link ? TFT_GREEN : TFT_RED, TFT_BLACK);
        extLcd.drawCentreString(link ? T("Agganciato", "Linked") : T("Link perso", "Link lost"), 160, 90);
        extLcd.setTextSize(2);
        extLcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
        extLcd.drawCentreString(T("Centro base: ", "Base centre: ") + String((int)roundf(rotorCalibCenterAz)) + T(" gradi", " deg"), 160, 160);
        extLcd.drawCentreString("Trim EL: " + String(rotorElTrimDeciDeg / 10.0f, 1) + T(" gradi", " deg"), 160, 185);
        extLcd.setTextColor(rotorAzReverse ? TFT_ORANGE : TFT_LIGHTGREY, TFT_BLACK);
        extLcd.drawCentreString(String(T("AZ invertito: ", "AZ reversed: ")) + (rotorAzReverse ? T("SI", "YES") : "no"), 160, 210);
        if (rotorPassSent) {
            extLcd.setTextColor(TFT_GREEN, TFT_BLACK);
            extLcd.drawCentreString(T("Passaggio autonomo caricato", "Autonomous pass loaded"), 160, 235);
        }
    }
#else
    extLcd.setTextSize(3);
    extLcd.setTextColor(TFT_YELLOW, TFT_BLACK);
    extLcd.drawCentreString(T("Richiede i satelliti", "Requires satellites"), 160, 100);
#endif
}

void handleTrackRotInput() {
    auto& kb = M5Cardputer.Keyboard;
    if (!(kb.isChange() && kb.isPressed())) return;
#if FEAT_SAT
    if (!rotorPaired) {
        if (escPressed()) { currentAppState = APP_SAT_MENU; needsRedraw = true; return; }
        if (kb.isKeyPressed(KEY_ENTER) && !rotorPairing) { rotorStartPairing(); needsRedraw = true; }
        return;
    }
    if (rotorUiState == ROTOR_UI_CALIB) {
        if (escPressed()) {
            rotorUiState = ROTOR_UI_READY;
            currentAppState = APP_SAT_MENU;
            needsRedraw = true;
            return;
        }
        if (kb.isKeyPressed(',')) { rotorCalibNudgeDeciDeg -= 10; needsRedraw = true; }
        else if (kb.isKeyPressed('/')) { rotorCalibNudgeDeciDeg += 10; needsRedraw = true; }
        else if (kb.isKeyPressed(KEY_ENTER)) {
            rotorTrimDeciDeg += rotorCalibNudgeDeciDeg;
            rotorCalibCenterAz = rotorCalibTargetAz;
            rotorCalibrated = true;
            loopCfgDirty = true;
            rotorUiState = ROTOR_UI_READY;
            // calibrazione confermata: invia subito il passaggio, senza dover premere T a mano
            if (trkPassOk) {
                if (rotorSendPass()) radioSetMsg(T("Passaggio inviato al rotore (autonomo)", "Pass sent to the rotor (autonomous)"), TFT_GREEN);
                else radioSetMsg(T("Rotore: invio al passaggio non riuscito", "Rotor: sending the pass failed"), TFT_RED);
            }
            currentAppState = rotorPendingAfterCalib;
            needsRedraw = true;
        }
        return;
    }
    if (escPressed()) { currentAppState = APP_SAT_MENU; needsRedraw = true; return; }
    if (kb.isKeyPressed('5')) { rotorUnpair(); needsRedraw = true; }
    // trim fisso dello zero elevazione (corno del servo), regolabile a vista senza rifare la calibrazione az:
    // persiste subito (non serve un passaggio attivo per vederne l'effetto sul prossimo GOTO)
    if (kb.isKeyPressed(',')) { rotorElTrimDeciDeg -= 10; loopCfgDirty = true; needsRedraw = true; }
    else if (kb.isKeyPressed('/')) { rotorElTrimDeciDeg += 10; loopCfgDirty = true; needsRedraw = true; }
    // inversione senso di rotazione azimut (corno del servo montato al contrario)
    if (kb.isKeyPressed('r')) { rotorAzReverse = !rotorAzReverse; loopCfgDirty = true; needsRedraw = true; }
    // invia l'intero passaggio selezionato al rotore: da quel momento lo segue da solo.
    // Se non c'e' ancora un satellite/passaggio scelto (es. si e' entrati qui dritti da
    // SAT MENU, senza passare dall'elenco), T porta alla lista dei prossimi passaggi
    // invece di non far nulla: li si scegli il satellite e si torna qui pronti per T.
    if (kb.isKeyPressed('t') && !rotorPassSent) {
        if (trkSat >= 0 && trkPassOk) {
            if (rotorSendPass()) radioSetMsg(T("Passaggio inviato al rotore (autonomo)", "Pass sent to the rotor (autonomous)"), TFT_GREEN);
            else radioSetMsg(!rotorCalibrated ? T("Rotore non calibrato per questo passaggio", "Rotor not calibrated for this pass") : T("Passaggio troppo breve/invalido", "Pass too short/invalid"), TFT_RED);
            needsRedraw = true;
        } else {
            currentAppState = APP_PASSES;
            needsRedraw = true;
        }
    }
    // STOP/PARK: cancella un eventuale passaggio in corso sul rotore e lo centra
    if (kb.isKeyPressed('p')) {
        rotorSendStopPark();
        needsRedraw = true;
    }
#else
    if (escPressed()) { currentAppState = APP_SAT_MENU; needsRedraw = true; return; }
#endif
}

// =====================================================================
//  Splash CW Trainer (RX / TX / Setting) - v2.76
// =====================================================================
void drawCwSplash() {
    if (extEnabled) { extBeginNative(); drawCwSplashExt(); }
    SCR.fillScreen(TFT_BLACK);
    SCR.setTextSize(2);
    SCR.setTextColor(TFT_CYAN, TFT_BLACK);
    SCR.drawCentreString("CW TRAINER", 120, 10, 1);
    SCR.setTextSize(6);
    SCR.setTextColor(TFT_YELLOW, TFT_BLACK);
    const char* big = cwSplashDest == 0 ? "RX" : (cwSplashDest == 1 ? "TX" : "SET");
    SCR.drawCentreString(big, 120, 42, 1);
    SCR.setTextSize(2);
    SCR.setTextColor(TFT_GREEN, TFT_BLACK);
    const char* lbl = cwSplashDest == 0 ? T("Ricezione", "Receive") : (cwSplashDest == 1 ? T("Trasmissione", "Transmit") : T("Impostazioni", "Settings"));
    SCR.drawCentreString(lbl, 120, 105, 1);
    SCR.setTextSize(1);
    SCR.setTextColor(TFT_DARKGREY, TFT_BLACK);
    SCR.drawCentreString(T("tasto per saltare", "key to skip"), 120, 125, 1);
}

void drawCwSplashExt() {
    if (!extEnabled || !extUp) return;
    extLcd.fillScreen(TFT_BLACK);
    extLcd.setTextSize(3);
    extLcd.setTextColor(TFT_CYAN, TFT_BLACK);
    extLcd.drawCentreString("CW TRAINER", 160, 30);
    extLcd.setTextSize(12);
    extLcd.setTextColor(TFT_YELLOW, TFT_BLACK);
    const char* big = cwSplashDest == 0 ? "RX" : (cwSplashDest == 1 ? "TX" : "SET");
    extLcd.drawCentreString(big, 160, 70);
    extLcd.setTextSize(3);
    extLcd.setTextColor(TFT_GREEN, TFT_BLACK);
    const char* lbl = cwSplashDest == 0 ? T("Ricezione", "Receive") : (cwSplashDest == 1 ? T("Trasmissione", "Transmit") : T("Impostazioni", "Settings"));
    extLcd.drawCentreString(lbl, 160, 190);
}

void handleCwSplashInput() {
    // Dopo 1.3 s o tasto -> vai alla sezione reale
    bool keyPressed = M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed();
    if (millis() - cwSplashStart > 1300 || keyPressed) {
        if (cwSplashDest == 0) { currentAppState = APP_CW_MENU; cwMenuIndex = 0; }
        else if (cwSplashDest == 1) { currentAppState = APP_TX_MENU; }
        else { currentAppState = APP_CW_SETTINGS; settingsIndex = 0; cwSetTop = 0; }
        needsRedraw = true;
    }
}

// =====================================================================
//  CW ASSIST (decoder CW + TX via CAT): codice in cwassist.h
// =====================================================================
#if FEAT_CWA
#include "cwassist.h"
#endif
