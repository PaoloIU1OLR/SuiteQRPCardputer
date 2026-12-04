// contestcal.h - calendario contest WA7BNM (feed RSS): lettura del feed e delle date. OLR Suite, IU1OLR.
//
// Nessuna dipendenza da Arduino: si prova anche sul PC (test/contesttest.cpp).
// Fonte: WA7BNM Contest Calendar, https://www.contestcalendar.com (feed RSS). Il feed da' solo titolo, orari
// e un link al dettaglio, per circa 8 giorni.
#pragma once
#include "i18n.h"   // v2.9: T("it","en")
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <strings.h>

// Un contest del calendario: inizio/fine in minuti dal 1970 (UTC; se "local" sono ore locali del contest)
struct ContestEv { char name[34]; char mode[6]; char ref[12]; char when[28]; uint8_t weekly; uint8_t local; uint32_t start; uint32_t end; };

// giorni dal 1/1/1970 (calendario civile)
static long cstDays(int y, int m, int d) {
    y -= m <= 2;
    long era = (y >= 0 ? y : y - 399) / 400;
    long yoe = y - era * 400;
    long doy = (153L * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static const char* const CST_MON[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
static const char* const CST_WDIt[7] = {"Do", "Lu", "Ma", "Me", "Gi", "Ve", "Sa"};
static const char* const CST_WDEn[7] = {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};
#define CST_WD I18N_ARR(CST_WD)   // v2.9
static int cstMonOf(const char* p) {
    for (int i = 0; i < 12; i++) if (strncasecmp(p, CST_MON[i], 3) == 0) return i + 1;
    return 0;
}
static bool cstDigits(const char* p, int n) {
    for (int i = 0; i < n; i++) if (!isdigit((unsigned char)p[i])) return false;
    return true;
}
static int cstNum4(const char* p) { return (p[0] - '0') * 1000 + (p[1] - '0') * 100 + (p[2] - '0') * 10 + (p[3] - '0'); }
static long cstMin(int y, int m, int d, int hhmm) { return cstDays(y, m, d) * 1440L + (hhmm / 100) * 60 + hhmm % 100; }
// anno di una data "mese giorno" senza anno, rispetto alla data di costruzione del feed (cambio d'anno compreso)
static int cstYear(int mon, int baseY, int baseM) {
    if (mon - baseM > 6) return baseY - 1;
    if (baseM - mon > 6) return baseY + 1;
    return baseY;
}
// una finestra: "0300Z-0400Z, Oct 29"  |  "1200Z, Oct 31 to 1159Z, Nov 1"  |  "1500-2400 local, Oct 30"
static bool cstParseWindow(const char* w, int baseY, int baseM, long& st, long& en, bool& loc) {
    const char* p = w;
    while (*p == ' ') p++;
    if (!cstDigits(p, 4)) return false;
    int t1 = cstNum4(p); p += 4;
    if (*p == 'Z') p++;
    int t2 = -1;
    if (*p == '-') {
        p++;
        if (!cstDigits(p, 4)) return false;
        t2 = cstNum4(p); p += 4;
        if (*p == 'Z') p++;
    }
    while (*p == ' ') p++;
    if (!strncmp(p, "local", 5)) { loc = true; p += 5; }
    while (*p == ' ') p++;
    if (*p != ',') return false;
    p++;
    while (*p == ' ') p++;
    int mon = cstMonOf(p);
    if (!mon) return false;
    p += 3;
    while (*p == ' ') p++;
    int day = atoi(p);
    if (day < 1 || day > 31) return false;
    while (isdigit((unsigned char)*p)) p++;
    int y1 = cstYear(mon, baseY, baseM);
    st = cstMin(y1, mon, day, t1);
    en = st;
    while (*p == ' ') p++;
    if (!strncmp(p, "to ", 3)) {
        p += 3;
        while (*p == ' ') p++;
        if (!cstDigits(p, 4)) return false;
        int t3 = cstNum4(p); p += 4;
        if (*p == 'Z') p++;
        while (*p == ' ') p++;
        if (*p != ',') return false;
        p++;
        while (*p == ' ') p++;
        int mon2 = cstMonOf(p);
        if (!mon2) return false;
        p += 3;
        while (*p == ' ') p++;
        int day2 = atoi(p);
        if (day2 < 1 || day2 > 31) return false;
        en = cstMin(cstYear(mon2, baseY, baseM), mon2, day2, t3);
    } else if (t2 >= 0) {
        en = cstMin(y1, mon, day, t2);
        if (en < st) en += 1440;
    }
    return en >= st;
}
// descrizione completa, anche con piu' finestre separate da " and "
static bool cstParseWhen(const char* d, int baseY, int baseM, long& st, long& en, bool& loc) {
    char buf[100];
    strncpy(buf, d, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = 0;
    bool first = true;
    loc = false;
    char* p = buf;
    while (p && *p) {
        char* nx = strstr(p, " and ");
        if (nx) *nx = 0;
        long s2 = 0, e2 = 0;
        bool l2 = false;
        if (cstParseWindow(p, baseY, baseM, s2, e2, l2)) {
            if (first) { st = s2; en = e2; loc = l2; first = false; }
            else if (s2 >= st && e2 - st < 20L * 1440L) { if (e2 > en) en = e2; }      // scarta le finestre fuori luogo (refusi nel feed)
        }
        p = nx ? nx + 5 : nullptr;
    }
    if (first) return false;
    if (en <= st) en = st + 60;
    return true;
}
static void cstDecode(char* s) {
    static const struct { const char* from; char to; } ent[] = {{"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&apos;", '\''}, {"&#39;", '\''}};
    for (auto& e : ent) {
        size_t fl = strlen(e.from);
        char* p;
        while ((p = strstr(s, e.from)) != nullptr) { *p = e.to; memmove(p + 1, p + fl, strlen(p + fl) + 1); }
    }
}
// parola intera (non dentro un'altra): "Data" si, "Database" no
static bool cstHasWord(const char* u, const char* w) {
    size_t wl = strlen(w);
    for (const char* p = u; (p = strstr(p, w)) != nullptr; p++) {
        bool before = p == u || !isalpha((unsigned char)p[-1]);
        bool after = !isalpha((unsigned char)p[wl]);
        if (before && after) return true;
    }
    return false;
}
// modo dedotto dal titolo (il feed non lo da')
static void cstGuessMode(const char* title, char* out) {
    char u[48];
    size_t i = 0;
    for (; title[i] && i < sizeof(u) - 1; i++) u[i] = toupper((unsigned char)title[i]);
    u[i] = 0;
    const char* m = "-";
    if (strstr(u, "RTTY")) m = "RTTY";
    else if (strstr(u, "FT8")) m = "FT8";
    else if (strstr(u, "FT4")) m = "FT4";
    else if (strstr(u, "PSK") || cstHasWord(u, "DIGITAL") || cstHasWord(u, "DATA")) m = "DIGI";
    else if (cstHasWord(u, "SSB") || cstHasWord(u, "PHONE")) m = "SSB";
    else if (strstr(u, "CW") || strstr(u, "QCX") || strstr(u, "SKCC") || strstr(u, "TELEGRAPHY") || strstr(u, "MORSE")) m = "CW";
    else if (cstHasWord(u, "AM") || strstr(u, "AMPLITUDE")) m = "AM";
    strcpy(out, m);
}

// Lettura a flusso del feed RSS: si danno i byte man mano che arrivano; ogni <item> diventa un ContestEv.
struct CstRss {
    ContestEv* out = nullptr;
    int cap = 0, count = 0;
    int baseY = 0, baseM = 0;            // data di costruzione del feed (serve per l'anno delle date)
    char tag[20]; int tagN = 0;
    bool inTag = false, inItem = false;
    int field = 0;                       // 1 title, 2 link, 3 description, 4 lastBuildDate
    char title[44], link[80], desc[100], lb[48];
    int tN = 0, lN = 0, dN = 0, bN = 0;

    void begin(ContestEv* o, int capacity, int fallbackY, int fallbackM) {
        out = o; cap = capacity; count = 0; baseY = fallbackY; baseM = fallbackM;
        tagN = 0; inTag = inItem = false; field = 0; tN = lN = dN = bN = 0;
        title[0] = link[0] = desc[0] = lb[0] = 0;
    }
    void commit() {
        if (count >= cap || !title[0] || !desc[0]) return;
        cstDecode(title); cstDecode(desc);
        ContestEv& e = out[count];
        memset(&e, 0, sizeof(e));
        strncpy(e.name, title, sizeof(e.name) - 1);
        strncpy(e.when, desc, sizeof(e.when) - 1);
        cstGuessMode(title, e.mode);
        const char* r = strstr(link, "ref=");
        if (r) strncpy(e.ref, r + 4, sizeof(e.ref) - 1);
        e.weekly = strstr(link, "weeklycontdetails") != nullptr;
        long s1 = 0, e1 = 0;
        bool loc = false;
        if (baseY && cstParseWhen(desc, baseY, baseM, s1, e1, loc)) { e.start = (uint32_t)s1; e.end = (uint32_t)e1; e.local = loc; }
        for (int k = 0; k < count; k++) if (out[k].start == e.start && !strcmp(out[k].name, e.name) && !strcmp(out[k].when, e.when)) return;   // doppione
        count++;
    }
    void onTag() {
        tag[tagN] = 0;
        bool closing = tag[0] == '/';
        char* nm = closing ? tag + 1 : tag;
        char* sp = strpbrk(nm, " /");
        if (sp) *sp = 0;
        if (!closing && !strcmp(nm, "item")) { inItem = true; tN = lN = dN = 0; title[0] = link[0] = desc[0] = 0; field = 0; }
        else if (closing && !strcmp(nm, "item")) { if (inItem) commit(); inItem = false; field = 0; }
        else if (!closing && inItem && !strcmp(nm, "title")) { field = 1; tN = 0; }
        else if (!closing && inItem && !strcmp(nm, "link")) { field = 2; lN = 0; }
        else if (!closing && inItem && !strcmp(nm, "description")) { field = 3; dN = 0; }
        else if (!closing && !strcmp(nm, "lastBuildDate")) { field = 4; bN = 0; }
        else if (closing && field) {
            if (field == 1) title[tN] = 0; else if (field == 2) link[lN] = 0; else if (field == 3) desc[dN] = 0;
            else if (field == 4) {                         // "Thu, 29 Oct 2026 10:15:00 +0000"
                lb[bN] = 0;
                const char* q = strchr(lb, ',');
                q = q ? q + 1 : lb;
                while (*q == ' ') q++;
                while (isdigit((unsigned char)*q)) q++;
                while (*q == ' ') q++;
                int mm = cstMonOf(q);
                if (mm) { q += 3; while (*q == ' ') q++; int yy = atoi(q); if (yy > 2000) { baseY = yy; baseM = mm; } }
            }
            field = 0;
        }
    }
    void feed(const uint8_t* buf, int n) {
        for (int i = 0; i < n; i++) {
            char c = (char)buf[i];
            if (c == '<') { inTag = true; tagN = 0; continue; }
            if (inTag) {
                if (c != '>') { if (tagN < (int)sizeof(tag) - 1) tag[tagN++] = c; continue; }
                inTag = false;
                onTag();
                continue;
            }
            switch (field) {
            case 1: if (tN < (int)sizeof(title) - 1) title[tN++] = c; break;
            case 2: if (lN < (int)sizeof(link) - 1) link[lN++] = c; break;
            case 3: if (dN < (int)sizeof(desc) - 1) desc[dN++] = c; break;
            case 4: if (bN < (int)sizeof(lb) - 1) lb[bN++] = c; break;
            default: break;
            }
        }
    }
};
