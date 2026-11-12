// cwactx.h - riconoscimento delle parole tipiche del CW e contesto del QSO (CW Assist, OLR Suite)
//
// Nessuna dipendenza da Arduino: si prova anche sul PC (test/ctxtest.cpp).
//
// Il decoder isola nel testo ricevuto le parole piu' usate (CQ, DE, K, KN, AR, BK, GM, GA, GE, GN,
// TNX, TU, 73, SK, AGN, HW, NAME, QTH, RIG, ANT, PWR, WX ...). Da queste e da cio' che si e' gia'
// trasmesso si ricava a che punto e' il QSO e quale macro conviene proporre:
//   1 CQ   2 chiama il DX   3 scambio rapporto   4 73 finali   5 QRZ?
// Il riconoscimento e' ESATTO sulle parole intere (nessuna correzione "a occhio"): meglio una parola
// in meno colorata che una colorata per errore, perche' da queste si decide cosa proporre.
#pragma once
#include <stdint.h>
#include <string.h>
#include <ctype.h>

namespace cwactx {

enum Kind : uint8_t { K_NONE = 0, K_CQ, K_DE, K_TURN, K_GREET, K_THANKS, K_BYE, K_AGAIN, K_HW, K_INFO, K_MISC };

struct Kw { const char* w; Kind k; };
static const Kw KWS[] = {
    {"CQ", K_CQ}, {"QRZ", K_CQ},                                   // chi cerca stazioni (QRZ: "chi mi chiama?")
    {"DE", K_DE},
    {"K", K_TURN}, {"KN", K_TURN}, {"AR", K_TURN}, {"BK", K_TURN}, // fine trasmissione: tocca a te
    {"GM", K_GREET}, {"GA", K_GREET}, {"GE", K_GREET}, {"GN", K_GREET},
    {"TNX", K_THANKS}, {"TKS", K_THANKS}, {"THX", K_THANKS}, {"TU", K_THANKS},
    {"73", K_BYE}, {"73S", K_BYE}, {"88", K_BYE}, {"SK", K_BYE}, {"CL", K_BYE},
    {"AGN", K_AGAIN}, {"PSE", K_MISC}, {"PLS", K_MISC},
    {"HW", K_HW}, {"CPY", K_HW},                                   // "come mi copi?": vuole il rapporto
    {"NAME", K_INFO}, {"OP", K_INFO}, {"QTH", K_INFO}, {"RIG", K_INFO}, {"ANT", K_INFO}, {"PWR", K_INFO}, {"WX", K_INFO},
    {"UR", K_MISC}, {"RST", K_MISC}, {"R", K_MISC}, {"RR", K_MISC}, {"FB", K_MISC}, {"ES", K_MISC}, {"OM", K_MISC},
    {"QRS", K_MISC}, {"QRM", K_MISC}, {"QRN", K_MISC}, {"QSB", K_MISC}, {"QRP", K_MISC}, {"QSL", K_MISC}, {"QRL", K_MISC},
};

// maiuscole, senza < > e senza punteggiatura ai bordi (le "?" restano fuori dal confronto)
static int norm(const char* in, char* out, int n) {
    int k = 0;
    for (const char* p = in; *p && k < n - 1; p++) {
        char c = *p;
        if (c == '<' || c == '>') continue;
        out[k++] = (char)toupper((unsigned char)c);
    }
    out[k] = 0;
    while (k > 0 && (out[k - 1] == '?' || out[k - 1] == '.' || out[k - 1] == ',' || out[k - 1] == '!')) out[--k] = 0;
    int s = 0;
    while (out[s] == '?' || out[s] == '.' || out[s] == ',') s++;
    if (s) memmove(out, out + s, k - s + 1);
    return (int)strlen(out);
}
static Kind kindOf(const char* w) {
    for (const Kw& e : KWS) if (!strcmp(w, e.w)) return e.k;
    return K_NONE;
}

struct Ctx {
    // --- dall'ultima mia trasmissione: cosa ha detto l'altro
    bool tAny, tCq, tMyCall, tOtherCall, tRst, tGreet, tThanks, tBye, tAgain, tHw, tInfo, tTurnEnd;
    // --- tutto il QSO
    bool qRstRecv;                    // ha gia' dato il suo rapporto
    bool qSentCQ, qSentCall, qSentRst, qSent73;
    char greet[3];                    // ultimo saluto sentito (GM/GA/GE/GN): lo si ripete uguale
    uint8_t lastMacro;                // ultima macro trasmessa (0 = testo libero / nessuna)
    bool meSending;                   // ho sentito "DE <mio nominativo>": sono io che trasmetto (eco / demo), non mi sta chiamando nessuno
    uint32_t ver;                     // cambia a ogni evento ricevuto
    uint8_t  infoMask;                // etichette d'informazione (IB_*) date dall'altro nel suo ultimo turno
    uint8_t  qInfoSent;               // etichette che ho gia' trasmesso in questo QSO
    char     hisName[16];             // nome dell'altro (dopo NAME / OP), se sentito
    char     hisQth[20];              // suo QTH, se sentito
    char     hisRst[8];               // rapporto che ha dato a me (es. 579, 5NN)
};

// bit delle etichette d'informazione
enum : uint8_t { IB_NAME = 1, IB_QTH = 2, IB_RIG = 4, IB_ANT = 8, IB_PWR = 16, IB_WX = 32 };
static uint8_t infoBit(const char* w) {
    if (!strcmp(w, "NAME") || !strcmp(w, "OP")) return IB_NAME;
    if (!strcmp(w, "QTH")) return IB_QTH;
    if (!strcmp(w, "RIG")) return IB_RIG;
    if (!strcmp(w, "ANT")) return IB_ANT;
    if (!strcmp(w, "PWR")) return IB_PWR;
    if (!strcmp(w, "WX")) return IB_WX;
    return 0;
}

static void reset(Ctx& c) { memset(&c, 0, sizeof(c)); }
static void turnReset(Ctx& c) {
    c.tAny = c.tCq = c.tMyCall = c.tOtherCall = c.tRst = c.tGreet = c.tThanks = c.tBye = c.tAgain = c.tHw = c.tInfo = c.tTurnEnd = false;
    c.infoMask = 0;
}

// "A DE B": B trasmette e A e' il chiamato. Il mio nominativo DOPO "DE" (o ripetuto subito dopo) e' la mia trasmissione,
// non una chiamata a me: si ignora fino al prossimo K / KN / AR / BK o a un altro nominativo dopo "DE".
static void onMyCall(Ctx& c, bool afterDe) {
    if (afterDe) c.meSending = true;
    if (c.meSending) { c.tAny = true; return; }
    c.tAny = c.tMyCall = true; c.ver++;
}
static void onOtherCall(Ctx& c, bool afterDe) {
    if (afterDe) c.meSending = false;
    c.tAny = c.tOtherCall = true; c.ver++;
}
static void onRst(Ctx& c, const char* w = nullptr) {
    c.tAny = c.tRst = true; c.qRstRecv = true; c.ver++;
    if (w && !c.hisRst[0]) { strncpy(c.hisRst, w, sizeof(c.hisRst) - 1); c.hisRst[sizeof(c.hisRst) - 1] = 0; }   // il primo rapporto sentito: quello che da' a me
}
static void onKeyword(Ctx& c, Kind k, const char* w) {
    c.tAny = true;
    c.ver++;
    switch (k) {
    case K_CQ:     c.tCq = true; break;
    case K_TURN:   c.tTurnEnd = true; c.meSending = false; break;
    case K_GREET:  c.tGreet = true; strncpy(c.greet, w, 2); c.greet[2] = 0; break;
    case K_THANKS: c.tThanks = true; break;
    case K_BYE:    c.tBye = true; break;
    case K_AGAIN:  c.tAgain = true; break;
    case K_HW:     c.tHw = true; break;
    case K_INFO:   c.tInfo = true; c.infoMask |= infoBit(w); break;
    default: break;
    }
}
// valore che segue un'etichetta (NAME MARIO, QTH TORINO): memorizza nome e QTH dell'altro
static void onInfoValue(Ctx& c, const char* label, const char* val) {
    uint8_t b = infoBit(label);
    if (b == IB_NAME && !c.hisName[0]) { strncpy(c.hisName, val, sizeof(c.hisName) - 1); c.hisName[sizeof(c.hisName) - 1] = 0; }
    else if (b == IB_QTH && !c.hisQth[0]) { strncpy(c.hisQth, val, sizeof(c.hisQth) - 1); c.hisQth[sizeof(c.hisQth) - 1] = 0; }
}
// Quali informazioni mettere nella risposta (maschera IB_*). have = quelle che ho impostato.
//  - Normale: al primo scambio NAME e QTH di default, in piu' tutto cio' che l'altro ha dato (si ricambia).
//  - POTA / SOTA / Contest: il minimo, solo cio' che l'altro ha dato / chiesto.
//  - mai cio' che ho gia' trasmesso in questo QSO (salvo ripetizione su AGN, gestita a parte).
static uint8_t infoWanted(const Ctx& c, bool normalMode, uint8_t have) {
    uint8_t w = (uint8_t)(c.infoMask & ~IB_WX);
    if (normalMode) w |= (uint8_t)(IB_NAME | IB_QTH);
    w &= (uint8_t)~c.qInfoSent;
    return (uint8_t)(w & have);
}
static void onTxInfo(Ctx& c, uint8_t mask) { c.qInfoSent |= mask; }

// ---- espansione dei modelli di macro (file /CWASSIST/macros.txt)
//  {ME} {DX} {RST} {TAG} {GREET} {HIS} {EXCH} {INFO} {NAME} {QTH} {RIG} {ANT} {PWR} {POTAREF} {SOTAREF} {SER}
struct MacroVals {
    const char *me = "", *dx = "", *rst = "", *tag = "", *greet = "", *his = "", *exch = "", *info = "",
               *name = "", *qth = "", *rig = "", *ant = "", *pwr = "", *potaRef = "", *sotaRef = "", *ser = "";
};
// true = ok. false = err spiega cosa manca (serve DX / segnaposto sconosciuto).
static bool expandMacro(const char* tpl, const MacroVals& v, char* out, int n, const char** err) {
    static const struct { const char* k; int off; } T[] = {
        {"ME", 0}, {"DX", 1}, {"RST", 2}, {"TAG", 3}, {"GREET", 4}, {"HIS", 5}, {"EXCH", 6}, {"INFO", 7},
        {"NAME", 8}, {"QTH", 9}, {"RIG", 10}, {"ANT", 11}, {"PWR", 12}, {"POTAREF", 13}, {"SOTAREF", 14}, {"SER", 15}};
    const char* val[16] = {v.me, v.dx, v.rst, v.tag, v.greet, v.his, v.exch, v.info, v.name, v.qth, v.rig, v.ant, v.pwr, v.potaRef, v.sotaRef, v.ser};
    char tmp[200]; int k = 0;
    if (err) *err = "";
    for (const char* p = tpl; *p && k < (int)sizeof(tmp) - 1; p++) {
        if (*p != '{') { tmp[k++] = *p; continue; }
        const char* e = strchr(p, '}');
        if (!e || e - p > 8) { tmp[k++] = *p; continue; }
        char key[10]; int L = (int)(e - p - 1);
        for (int i = 0; i < L; i++) key[i] = (char)toupper((unsigned char)p[1 + i]);
        key[L] = 0;
        int idx = -1;
        for (auto& t : T) if (!strcmp(t.k, key)) idx = t.off;
        if (idx < 0) { if (err) *err = "segnaposto sconosciuto"; return false; }
        if (idx == 1 && !val[1][0]) { if (err) *err = "serve un DX (Fn+N)"; return false; }
        for (const char* q = val[idx]; *q && k < (int)sizeof(tmp) - 1; q++) tmp[k++] = *q;
        p = e;
    }
    tmp[k] = 0;
    // spazi doppi e ai bordi (un segnaposto vuoto non lascia buchi)
    int o = 0; bool sp = true;
    for (int i = 0; tmp[i] && o < n - 1; i++) {
        if (tmp[i] == ' ') { if (!sp) { out[o++] = ' '; sp = true; } }
        else { out[o++] = tmp[i]; sp = false; }
    }
    while (o > 0 && out[o - 1] == ' ') o--;
    out[o] = 0;
    return true;
}

// trasmissione mia: macro 1..5, 0 = testo libero. Chiude il "turno" dell'altro.
static void onTx(Ctx& c, int macro) {
    turnReset(c);
    c.lastMacro = (uint8_t)macro;
    if (macro == 1) c.qSentCQ = true;
    else if (macro == 2) c.qSentCall = true;
    else if (macro == 3) c.qSentRst = true;
    else if (macro == 4) c.qSent73 = true;
}

// Macro da proporre (0 = nessuna). now/lastRxMs/txEndMs in millisecondi; txIdle = non sto trasmettendo.
// Si propone solo a fine trasmissione dell'altro (K / KN / AR / BK) o dopo qualche secondo di silenzio.
static int propose(const Ctx& c, uint32_t now, uint32_t lastRxMs, uint32_t txEndMs, bool txIdle) {
    if (!txIdle) return 0;
    // niente da dire e nessuno risponde: dopo il mio CQ si chiede chi c'e', dopo il QRZ? si richiama
    if (!c.tAny) {
        if (txEndMs && now - txEndMs > 8000) {
            if (c.lastMacro == 1) return 5;
            if (c.lastMacro == 5) return 1;
        }
        return 0;
    }
    bool ready = c.tTurnEnd || (now - lastRxMs > 2500);
    if (!ready) return 0;
    // chiusura: 73 / SK sentiti, oppure rapporti scambiati
    if (c.tBye) return c.qSent73 ? 0 : 4;
    if (c.qSentRst) {
        if (c.tAgain && c.lastMacro) return c.lastMacro;          // chiede di ripetere: si ripete
        if (c.tRst || c.qRstRecv) return c.qSent73 ? 0 : 4;
        return 0;
    }
    // non ho ancora dato il rapporto: lo do se mi hanno risposto / chiamato / chiesto il rapporto
    if ((c.qSentCQ || c.qSentCall) && (c.tMyCall || c.tRst || c.tGreet || c.tHw)) return 3;
    if (c.tMyCall && c.tOtherCall) return 3;                      // "IU1OLR DE IK1ABC": mi chiama
    if (c.tAgain && c.lastMacro) return c.lastMacro;
    if (c.tCq && !c.qSentCQ && !c.qSentCall) return 2;            // CQ di un altro: rispondo
    return 0;
}

}  // namespace cwactx
