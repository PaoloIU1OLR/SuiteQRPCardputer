// gps.h - parser NMEA minimale (RMC + GGA) e locatore Maidenhead. C++ puro, testabile su PC.
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

namespace gps {

struct Fix {
    bool     timeOk = false;      // data+ora valide (RMC con stato A)
    bool     posOk  = false;      // posizione valida
    int      Y = 0, M = 0, D = 0, h = 0, mi = 0, s = 0;   // UTC
    double   lat = 0, lon = 0;
    float    altM = 0;
    bool     altOk = false;
    int      sats = 0;
    uint32_t sentences = 0;       // frasi NMEA valide ricevute (diagnostica)
    uint32_t stamp = 0;           // incrementa a ogni RMC valido
};

class Parser {
public:
    Fix fix;
    // alimenta un carattere; ritorna true quando una frase valida e' stata elaborata
    bool feed(char c) {
        if (c == '$') { n = 0; on = true; return false; }
        if (!on) return false;
        if (c == '\r' || c == '\n') { on = false; buf[n] = 0; return n > 6 ? handle() : false; }
        if (n < (int)sizeof(buf) - 1) buf[n++] = c; else on = false;
        return false;
    }
private:
    char buf[96]; int n = 0; bool on = false;

    static int hex(char c) { return c >= '0' && c <= '9' ? c - '0' : (c >= 'A' && c <= 'F' ? c - 'A' + 10 : (c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1)); }

    bool handle() {
        char* star = strchr(buf, '*');
        if (!star || star[1] == 0 || star[2] == 0) return false;
        uint8_t cs = 0;
        for (char* p = buf; p < star; p++) cs ^= (uint8_t)*p;
        int hi = hex(star[1]), lo = hex(star[2]);
        if (hi < 0 || lo < 0 || cs != (uint8_t)(hi * 16 + lo)) return false;
        *star = 0;
        char* f[20]; int nf = 0;
        char* p = buf;
        f[nf++] = p;
        while (*p && nf < 20) { if (*p == ',') { *p = 0; f[nf++] = p + 1; } p++; }
        if (strlen(f[0]) < 5) return false;
        const char* t = f[0] + 2;              // salta il talker (GP, GN, BD, GL...)
        if (!strncmp(t, "RMC", 3) && nf >= 10) { rmc(f, nf); fix.sentences++; return true; }
        if (!strncmp(t, "GGA", 3) && nf >= 10) { gga(f, nf); fix.sentences++; return true; }
        return false;
    }
    static bool num2(const char* s, int& v) { if (s[0] < '0' || s[0] > '9' || s[1] < '0' || s[1] > '9') return false; v = (s[0] - '0') * 10 + (s[1] - '0'); return true; }
    static bool coord(const char* s, const char* hemi, bool lonField, double& out) {
        int dg = lonField ? 3 : 2;
        if ((int)strlen(s) < dg + 2 || !hemi[0]) return false;
        char d[4] = {0, 0, 0, 0};
        memcpy(d, s, dg);
        double deg = atoi(d), min = atof(s + dg);
        double v = deg + min / 60.0;
        if (hemi[0] == 'S' || hemi[0] == 'W') v = -v;
        out = v; return true;
    }
    void rmc(char** f, int) {
        if (f[2][0] != 'A') { fix.timeOk = false; fix.posOk = false; return; }
        int h, mi, s, d, mo, y;
        if (strlen(f[1]) < 6 || strlen(f[9]) < 6) return;
        if (!num2(f[1], h) || !num2(f[1] + 2, mi) || !num2(f[1] + 4, s)) return;
        if (!num2(f[9], d) || !num2(f[9] + 2, mo) || !num2(f[9] + 4, y)) return;
        if (h > 23 || mi > 59 || s > 60 || mo < 1 || mo > 12 || d < 1 || d > 31) return;
        double la, lo;
        bool pos = coord(f[3], f[4], false, la) && coord(f[5], f[6], true, lo);
        fix.h = h; fix.mi = mi; fix.s = s > 59 ? 59 : s; fix.D = d; fix.M = mo; fix.Y = 2000 + y;
        fix.timeOk = fix.Y >= 2024;                      // scarta date palesemente errate (modulo senza fix completo)
        if (pos) { fix.lat = la; fix.lon = lo; fix.posOk = true; }
        fix.stamp++;
    }
    void gga(char** f, int) {
        int q = atoi(f[6]);
        fix.sats = atoi(f[7]);
        if (q > 0 && f[9][0]) { fix.altM = (float)atof(f[9]); fix.altOk = true; }
    }
};

// Locatore Maidenhead a 6 caratteri (es. JN35ma). out >= 7 byte.
inline void toLocator(double lat, double lon, char* out) {
    double lo = lon + 180.0, la = lat + 90.0;
    if (lo < 0) lo = 0; if (lo >= 360) lo = 359.9999;
    if (la < 0) la = 0; if (la >= 180) la = 179.9999;
    int f1 = (int)(lo / 20), f2 = (int)(la / 10);
    lo -= f1 * 20; la -= f2 * 10;
    int s1 = (int)(lo / 2), s2 = (int)(la / 1);
    lo -= s1 * 2; la -= s2 * 1;
    int u1 = (int)(lo * 12), u2 = (int)(la * 24);
    if (u1 > 23) u1 = 23; if (u2 > 23) u2 = 23;
    out[0] = 'A' + f1; out[1] = 'A' + f2; out[2] = '0' + s1; out[3] = '0' + s2;
    out[4] = 'a' + u1; out[5] = 'a' + u2; out[6] = 0;
}

} // namespace gps
