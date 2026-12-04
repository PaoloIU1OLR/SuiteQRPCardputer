// qmx.h - collegamento alla QRP Labs QMX via USB (protocollo CAT stile Kenwood TS-480)
//
// La QMX si presenta come porta seriale USB standard (CDC-ACM). Il firmware fa da host USB
// e invia comandi ASCII terminati da ';', ad esempio "FA00014074000;" per sintonizzarsi
// su 14.074 MHz. Supporta anche IF; (stato completo), MD; (modo), TX;/RX;.
//
// L'infrastruttura USB e' identica a quella di icom705.h; qui cambia solo il framing dei
// pacchetti (ASCII invece che binario CI-V).

#pragma once
#include "i18n.h"   // v2.9: T("it","en")
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include "usb/usb_host.h"
#include "esp_intr_alloc.h"

namespace qmx {

enum State { ST_IDLE = 0, ST_WIFI, ST_READY, ST_ERROR };
enum Err { E_NONE = 0, E_USB, E_USB_INSTALL, E_USB_NODEV, E_USB_NOTCDC, E_USB_SETUP, E_LOST };

struct Config { uint8_t dummy; };

static volatile int  g_state = ST_IDLE;
static volatile int  g_err = E_NONE;
static volatile bool g_stop = false;
static char          g_radioName[17] = "";
static Config        g_cfg;
static TaskHandle_t  g_task = nullptr;
static QueueHandle_t g_txq = nullptr, g_rxq = nullptr;
static const int     CAT_MAX = 48;
static volatile uint32_t g_rxFrames = 0;

static volatile uint32_t g_freq = 0;        // Hz, VFO A
static volatile uint8_t  g_mode = 0;        // 1=LSB 2=USB 3=CW 4=FM 5=AM 6=FSK 7=CWR
static volatile bool     g_tx = false;

// ---------------------------------------------------------------------------
//  USB CDC-ACM
// ---------------------------------------------------------------------------
static bool s_usbInstalled = false;
static TaskHandle_t s_usbLibTask = nullptr;
static usb_host_client_handle_t s_usbClient = nullptr;
static usb_device_handle_t s_usbDev = nullptr;
static volatile uint8_t s_usbNewAddr = 0;
static volatile bool s_usbGone = false;
static uint8_t s_usbIntfComm = 0, s_usbIntfData = 1, s_usbEpIn = 0, s_usbEpOut = 0;
static uint16_t s_usbMps = 64;
static usb_transfer_t* s_usbIn = nullptr;
static usb_transfer_t* s_usbOut = nullptr;
static usb_transfer_t* s_usbCtrl = nullptr;
static volatile bool s_usbOutBusy = false, s_usbCtrlDone = false, s_usbCtrlOk = false;
static char s_lineBuf[CAT_MAX];
static int s_lineLen = 0;

static const char* errText(int e) {
    switch (e) {
        case E_NONE: return T("Nessun errore", "No error");
        case E_USB: return T("Errore USB", "USB error");
        case E_USB_INSTALL: return T("USB host non disponibile", "USB host not available");
        case E_USB_NODEV: return T("Nessun dispositivo USB rilevato", "No USB device detected");
        case E_USB_NOTCDC: return T("Dispositivo USB non riconosciuto come QMX", "USB device not recognized as QMX");
        case E_USB_SETUP: return T("Impossibile aprire la porta CAT", "Cannot open the CAT port");
        case E_LOST: return T("Collegamento USB perso", "USB connection lost");
        default: return T("Errore", "Error");
    }
}
static const char* stateText(int s) {
    switch (s) {
        case ST_IDLE: return T("non collegato", "not connected");
        case ST_WIFI: return T("ricerca USB", "searching USB");
        case ST_READY: return T("collegato", "connected");
        case ST_ERROR: return T("errore", "error");
        default: return "";
    }
}

static void fail(int e) { g_err = e; g_state = ST_ERROR; }

// Parse una linea CAT ricevuta dalla QMX
static void parseLine(const char* s, int n) {
    if (n < 2) return;
    if (s[0] == 'F' && s[1] == 'A' && n >= 13) {
        // FA + 11 cifre = frequenza Hz
        uint64_t f = 0;
        for (int i = 2; i < 13; i++) if (s[i] >= '0' && s[i] <= '9') f = f * 10 + (s[i] - '0');
        g_freq = (uint32_t)f;
    } else if (s[0] == 'M' && s[1] == 'D' && n >= 3) {
        g_mode = (uint8_t)(s[2] - '0');
    } else if (s[0] == 'I' && s[1] == 'F' && n >= 38) {
        // Formato IF: FFFFFFFFFFF SSSSSS OOOO [1 char] T [MM]...
        // offset 2..13 = freq (11 cifre)
        uint64_t f = 0;
        for (int i = 2; i < 13; i++) if (s[i] >= '0' && s[i] <= '9') f = f * 10 + (s[i] - '0');
        if (f > 0) g_freq = (uint32_t)f;
        // offset 28 (circa): TX/RX indicator (0 RX, 1 TX)
        if (n > 28 && (s[28] == '0' || s[28] == '1')) g_tx = (s[28] == '1');
        // offset 29: modo (1-9)
        if (n > 29 && s[29] >= '1' && s[29] <= '9') g_mode = (uint8_t)(s[29] - '0');
    } else if (s[0] == 'T' && s[1] == 'X') {
        g_tx = true;
    } else if (s[0] == 'R' && s[1] == 'X') {
        g_tx = false;
    }
    g_rxFrames++;
}

static void usbFeed(const uint8_t* d, int n) {
    for (int i = 0; i < n; i++) {
        char c = (char)d[i];
        if (c == ';' || c == '\n' || c == '\r') {
            if (s_lineLen > 0) { parseLine(s_lineBuf, s_lineLen); s_lineLen = 0; }
        } else if (s_lineLen < CAT_MAX - 1) {
            s_lineBuf[s_lineLen++] = c;
        } else { s_lineLen = 0; }
    }
}

static void usbLibTaskFn(void*) {
    for (;;) {
        uint32_t flags = 0;
        usb_host_lib_handle_events(portMAX_DELAY, &flags);
        if (flags & USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS) usb_host_device_free_all();
    }
}
static void usbClientEvent(const usb_host_client_event_msg_t* msg, void*) {
    if (msg->event == USB_HOST_CLIENT_EVENT_NEW_DEV) s_usbNewAddr = msg->new_dev.address;
    else if (msg->event == USB_HOST_CLIENT_EVENT_DEV_GONE) s_usbGone = true;
}
static void usbInDone(usb_transfer_t* t) {
    if (t->status == USB_TRANSFER_STATUS_COMPLETED && t->actual_num_bytes > 0) usbFeed(t->data_buffer, t->actual_num_bytes);
    if (!g_stop && !s_usbGone && t->status != USB_TRANSFER_STATUS_NO_DEVICE && t->status != USB_TRANSFER_STATUS_CANCELED) {
        t->num_bytes = s_usbMps;
        usb_host_transfer_submit(t);
    }
}
static void usbOutDone(usb_transfer_t*) { s_usbOutBusy = false; }
static void usbCtrlDone(usb_transfer_t* t) { s_usbCtrlOk = (t->status == USB_TRANSFER_STATUS_COMPLETED); s_usbCtrlDone = true; }

static bool usbCdcRequest(uint8_t req, uint16_t value, const uint8_t* data, uint16_t len) {
    usb_setup_packet_t* sp = (usb_setup_packet_t*)s_usbCtrl->data_buffer;
    sp->bmRequestType = 0x21; sp->bRequest = req; sp->wValue = value;
    sp->wIndex = s_usbIntfComm; sp->wLength = len;
    if (len) memcpy(s_usbCtrl->data_buffer + sizeof(usb_setup_packet_t), data, len);
    s_usbCtrl->num_bytes = sizeof(usb_setup_packet_t) + len;
    s_usbCtrl->device_handle = s_usbDev;
    s_usbCtrl->bEndpointAddress = 0; s_usbCtrl->callback = usbCtrlDone; s_usbCtrlDone = false;
    if (usb_host_transfer_submit_control(s_usbClient, s_usbCtrl) != ESP_OK) return false;
    uint32_t t0 = millis();
    while (!s_usbCtrlDone && millis() - t0 < 1000) usb_host_client_handle_events(s_usbClient, pdMS_TO_TICKS(10));
    return s_usbCtrlDone && s_usbCtrlOk;
}

static bool usbFindCdc(const usb_config_desc_t* cfg) {
    const uint8_t* p = (const uint8_t*)cfg; int total = cfg->wTotalLength;
    int commNum = -1, dataNum = -1; uint8_t epIn = 0, epOut = 0; uint16_t mps = 64;
    int curIntf = -1, curClass = -1;
    for (int off = 0; off + 2 <= total; off += p[off]) {
        uint8_t len = p[off], type = p[off + 1]; if (len < 2) break;
        if (type == 0x04 && off + 9 <= total) {
            curIntf = p[off + 2]; curClass = p[off + 5];
            if (curClass == 0x02 && commNum < 0) commNum = curIntf;
            if (curClass == 0x0A && dataNum < 0 && commNum >= 0) dataNum = curIntf;
        } else if (type == 0x05 && off + 7 <= total && curIntf == dataNum && dataNum >= 0 && curClass == 0x0A) {
            uint8_t addr = p[off + 2], attr = p[off + 3] & 0x03;
            uint16_t m = p[off + 4] | (p[off + 5] << 8);
            if (attr == 0x02) {
                if ((addr & 0x80) && !epIn) { epIn = addr; mps = m & 0x7FF; }
                if (!(addr & 0x80) && !epOut) epOut = addr;
            }
        }
    }
    if (commNum < 0 || dataNum < 0 || !epIn || !epOut) return false;
    s_usbIntfComm = commNum; s_usbIntfData = dataNum; s_usbEpIn = epIn; s_usbEpOut = epOut;
    s_usbMps = mps ? mps : 64; return true;
}

static void usbCloseDevice() {
    if (s_usbIn) { usb_host_endpoint_halt(s_usbDev, s_usbEpIn); usb_host_endpoint_flush(s_usbDev, s_usbEpIn); usb_host_endpoint_clear(s_usbDev, s_usbEpIn); }
    for (int i = 0; i < 20; i++) usb_host_client_handle_events(s_usbClient, pdMS_TO_TICKS(5));
    if (s_usbDev) {
        usb_host_interface_release(s_usbClient, s_usbDev, s_usbIntfData);
        usb_host_device_close(s_usbClient, s_usbDev);
        s_usbDev = nullptr;
    }
    if (s_usbIn) { usb_host_transfer_free(s_usbIn); s_usbIn = nullptr; }
    if (s_usbOut) { usb_host_transfer_free(s_usbOut); s_usbOut = nullptr; }
    if (s_usbCtrl) { usb_host_transfer_free(s_usbCtrl); s_usbCtrl = nullptr; }
}

static void usbTask(void*) {
    g_state = ST_WIFI;
    if (!s_usbInstalled) {
        usb_host_config_t hc = {}; hc.skip_phy_setup = false; hc.intr_flags = ESP_INTR_FLAG_LEVEL1;
        esp_err_t r = usb_host_install(&hc);
        if (r != ESP_OK && r != ESP_ERR_INVALID_STATE) { fail(E_USB_INSTALL); g_task = nullptr; vTaskDelete(nullptr); return; }
        if (r == ESP_OK) xTaskCreatePinnedToCore(usbLibTaskFn, "usblib", 4096, nullptr, 3, &s_usbLibTask, 0);
        s_usbInstalled = true;
    }
    usb_host_client_config_t cc = {}; cc.is_synchronous = false; cc.max_num_event_msg = 5;
    cc.async.client_event_callback = usbClientEvent; cc.async.callback_arg = nullptr;
    s_usbNewAddr = 0; s_usbGone = false; s_lineLen = 0;
    if (usb_host_client_register(&cc, &s_usbClient) != ESP_OK) { fail(E_USB_INSTALL); g_task = nullptr; vTaskDelete(nullptr); return; }

    bool ok = false; uint32_t t0 = millis(), lastScan = 0;
    while (!g_stop && !ok && millis() - t0 < 12000) {
        usb_host_client_handle_events(s_usbClient, pdMS_TO_TICKS(50));
        if (millis() - lastScan < 300) continue;
        lastScan = millis();
        uint8_t list[8]; int nd = 0;
        if (usb_host_device_addr_list_fill(8, list, &nd) != ESP_OK) continue;
        for (int i = 0; i < nd && !ok; i++) {
            usb_device_handle_t h = nullptr;
            const usb_device_desc_t* dd = nullptr;
            const usb_config_desc_t* cd = nullptr;
            if (usb_host_device_open(s_usbClient, list[i], &h) != ESP_OK) continue;
            if (usb_host_get_device_descriptor(h, &dd) == ESP_OK &&
                usb_host_get_active_config_descriptor(h, &cd) == ESP_OK && usbFindCdc(cd)) {
                s_usbDev = h;
                strcpy(g_radioName, "QMX");
                ok = true;
            } else usb_host_device_close(s_usbClient, h);
        }
        if (!ok && nd > 0 && millis() - t0 > 6000) break;
    }
    if (g_stop) { usb_host_client_deregister(s_usbClient); s_usbClient = nullptr; g_state = ST_IDLE; g_err = E_NONE; g_task = nullptr; vTaskDelete(nullptr); return; }
    if (!ok) {
        uint8_t list[8]; int nd = 0; usb_host_device_addr_list_fill(8, list, &nd);
        fail(nd > 0 ? E_USB_NOTCDC : E_USB_NODEV);
        usb_host_client_deregister(s_usbClient); s_usbClient = nullptr; g_task = nullptr; vTaskDelete(nullptr); return;
    }
    s_usbGone = false;

    ok = usb_host_interface_claim(s_usbClient, s_usbDev, s_usbIntfData, 0) == ESP_OK &&
         usb_host_transfer_alloc(64, 0, &s_usbCtrl) == ESP_OK &&
         usb_host_transfer_alloc(s_usbMps, 0, &s_usbIn) == ESP_OK &&
         usb_host_transfer_alloc(64, 0, &s_usbOut) == ESP_OK;
    if (ok) {
        // QMX usa 115200 8N1 di default. DTR=1 e RTS=1 per abilitare la seriale CDC
        const uint8_t lc[7] = {0x00, 0xC2, 0x01, 0x00, 0, 0, 8};
        usbCdcRequest(0x20, 0, lc, 7);
        usbCdcRequest(0x22, 0x0003, nullptr, 0);          // DTR=1 RTS=1
        s_usbIn->device_handle = s_usbDev; s_usbIn->bEndpointAddress = s_usbEpIn;
        s_usbIn->callback = usbInDone; s_usbIn->num_bytes = s_usbMps;
        ok = usb_host_transfer_submit(s_usbIn) == ESP_OK;
    }
    if (!ok) { fail(E_USB_SETUP); usbCloseDevice(); usb_host_client_deregister(s_usbClient); s_usbClient = nullptr; g_task = nullptr; vTaskDelete(nullptr); return; }

    g_state = ST_READY;
    // Richiesta iniziale: freq VFO A e modo
    const char* init = "FA;MD;";
    for (const char* p = init; *p; ++p) {
        uint8_t m[1 + CAT_MAX]; m[0] = 1; m[1] = *p;
        xQueueSend(g_txq, m, 0);
    }
    while (!g_stop && !s_usbGone) {
        usb_host_client_handle_events(s_usbClient, pdMS_TO_TICKS(5));
        uint8_t m[1 + CAT_MAX];
        if (!s_usbOutBusy && xQueueReceive(g_txq, m, 0) == pdTRUE) {
            memcpy(s_usbOut->data_buffer, m + 1, m[0]);
            s_usbOut->num_bytes = m[0];
            s_usbOut->device_handle = s_usbDev;
            s_usbOut->bEndpointAddress = s_usbEpOut;
            s_usbOut->callback = usbOutDone;
            s_usbOutBusy = true;
            if (usb_host_transfer_submit(s_usbOut) != ESP_OK) s_usbOutBusy = false;
        }
    }
    if (s_usbGone && !g_stop) fail(E_LOST);
    usbCloseDevice();
    usb_host_client_deregister(s_usbClient); s_usbClient = nullptr;
    if (g_stop) { g_state = ST_IDLE; g_err = E_NONE; }
    g_task = nullptr; vTaskDelete(nullptr);
}

// ---------------------------------------------------------------------------
//  API pubblica
// ---------------------------------------------------------------------------
static bool busy() { return g_state != ST_IDLE && g_state != ST_ERROR && g_task != nullptr; }
static bool ready() { return g_state == ST_READY; }

static void sendCat(const char* cmd) {
    if (!g_txq || !cmd) return;
    int n = strlen(cmd); if (n <= 0 || n >= CAT_MAX) return;
    uint8_t m[1 + CAT_MAX]; m[0] = (uint8_t)n; memcpy(m + 1, cmd, n);
    xQueueSend(g_txq, m, 0);
}
static void setFreq(uint32_t hz) {
    char b[16]; snprintf(b, sizeof(b), "FA%011lu;", (unsigned long)hz);
    sendCat(b);
}
static void setMode(uint8_t civMode) {
    // mappa i codici CI-V ai codici Kenwood: LSB=1 USB=2 CW=3 FM=4 AM=5 RTTY=6 CWR=7
    uint8_t k = 2;    // default USB
    switch (civMode) {
        case 0x00: k = 1; break;  // LSB
        case 0x01: k = 2; break;  // USB
        case 0x03: k = 3; break;  // CW
        case 0x04: k = 6; break;  // RTTY
        case 0x05: k = 4; break;  // FM
        case 0x07: k = 7; break;  // CW-R
        case 0x08: k = 9; break;  // RTTY-R
        case 0x02: k = 5; break;  // AM
    }
    char b[8]; snprintf(b, sizeof(b), "MD%u;", k);
    sendCat(b);
}
static uint32_t getFreq() { return g_freq; }
static uint8_t  getMode() { return g_mode; }
static bool     isTx()    { return g_tx; }

static void start(const Config& cfg) {
    if (g_task) return;
    g_cfg = cfg; g_err = E_NONE; g_stop = false; g_rxFrames = 0;
    g_freq = 0; g_mode = 0; g_tx = false; g_radioName[0] = 0;
    if (!g_txq) g_txq = xQueueCreate(16, 1 + CAT_MAX);
    if (!g_rxq) g_rxq = xQueueCreate(16, 1 + CAT_MAX);
    xTaskCreatePinnedToCore(usbTask, "qmxcat", 6144, nullptr, 4, &g_task, 1);
}

static void stop() {
    g_stop = true;
    uint32_t t0 = millis();
    while (g_task && millis() - t0 < 3000) delay(10);
    g_state = ST_IDLE; g_err = E_NONE;
}

}   // namespace qmx
