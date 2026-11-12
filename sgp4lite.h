// sgp4lite.h - SGP4 "near-earth" (orbite basse, periodo < 225 minuti) per 705-Sat
// Traduzione compatta dell'algoritmo di riferimento (Vallado et al., "Revisiting Spacetrack
// Report #3", 2006), costanti WGS-72 come previsto per i TLE NORAD.
// I satelliti radioamatoriali in orbita bassa (ISS, SO-50, RS-44, FO-29, AO-7...) sono tutti
// "near-earth": i satelliti in orbita alta (deep space) vengono segnalati e non calcolati.
#pragma once
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>

namespace sgp4lite {

static const double PI2   = 6.283185307179586;
static const double DEG   = 0.017453292519943295;
static const double RE    = 6378.135;            // km (WGS-72)
static const double MU    = 398600.8;
static const double XKE   = 0.07436691613317342; // 60 / sqrt(RE^3 / MU)
static const double J2    = 0.001082616;
static const double J3    = -0.00000253881;
static const double J4    = -0.00000165597;
static const double J3OJ2 = J3 / J2;
static const double X2O3  = 2.0 / 3.0;

struct Elements {
    char   name[24];
    uint32_t norad;
    double epoch;          // secondi dal 2000-01-01 00:00 UTC
    double bstar, inclo, nodeo, ecco, argpo, mo, no_kozai;   // radianti, rad/min
};

struct Model {
    bool   ok;             // false: TLE non valido o orbita alta (deep space)
    bool   isimp;
    double epoch;
    double bstar, inclo, nodeo, ecco, argpo, mo, no;
    double ao, con41, cc1, cc4, cc5, d2, d3, d4, delmo, eta, argpdot, omgcof, sinmao,
           t2cof, t3cof, t4cof, t5cof, x1mth2, x7thm1, mdot, nodedot, xlcof, xmcof, nodecf, aycof;
};

// "-11606-4" -> -0.11606e-4   (formato TLE a esponente implicito)
static double impliedExp(const char* s, int len) {
    char b[16]; int n = 0;
    for (int i = 0; i < len && n < 15; i++) if (s[i] != ' ') b[n++] = s[i];
    b[n] = 0;
    if (n == 0) return 0;
    int i = 0; double sign = 1;
    if (b[0] == '-' || b[0] == '+') { if (b[0] == '-') sign = -1; i = 1; }
    char mant[16]; int m = 0;
    while (b[i] && b[i] != '-' && b[i] != '+') mant[m++] = b[i++];
    mant[m] = 0;
    int ex = b[i] ? atoi(b + i) : 0;
    return sign * atof(mant) * pow(10.0, ex - m);
}

static double field(const char* s, int from, int len) {
    char b[24];
    if (len > 23) len = 23;
    memcpy(b, s + from, len);
    b[len] = 0;
    return atof(b);
}

static bool checksumOk(const char* l) {
    int sum = 0;
    for (int i = 0; i < 68; i++) {
        char c = l[i];
        if (c >= '0' && c <= '9') sum += c - '0';
        else if (c == '-') sum += 1;
    }
    return (l[68] - '0') == sum % 10;
}

// giorni del 2000..anno (per l'epoca del TLE)
static double yearStartSec(int year) {
    long days = 0;
    for (int y = 2000; y < year; y++) days += ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 366 : 365;
    for (int y = year; y < 2000; y++) days -= ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 366 : 365;
    return days * 86400.0;
}

// Legge le due righe del TLE. Ritorna false se il formato e' sbagliato.
static bool parseTLE(const char* l1, const char* l2, Elements& e) {
    if (strlen(l1) < 69 || strlen(l2) < 69) return false;
    if (l1[0] != '1' || l2[0] != '2') return false;
    if (!checksumOk(l1) || !checksumOk(l2)) return false;
    e.norad = (uint32_t)field(l1, 2, 5);
    int yy = (int)field(l1, 18, 2);
    int year = yy < 57 ? 2000 + yy : 1900 + yy;
    double days = field(l1, 20, 12);
    e.epoch = yearStartSec(year) + (days - 1.0) * 86400.0;
    e.bstar = impliedExp(l1 + 53, 8);
    e.inclo = field(l2, 8, 8) * DEG;
    e.nodeo = field(l2, 17, 8) * DEG;
    char ec[12] = "0.";
    memcpy(ec + 2, l2 + 26, 7);
    ec[9] = 0;
    e.ecco = atof(ec);
    e.argpo = field(l2, 34, 8) * DEG;
    e.mo = field(l2, 43, 8) * DEG;
    e.no_kozai = field(l2, 52, 11) * PI2 / 1440.0;
    return e.no_kozai > 0;
}

static void init(const Elements& e, Model& s) {
    memset(&s, 0, sizeof(s));
    s.epoch = e.epoch;
    s.bstar = e.bstar; s.inclo = e.inclo; s.nodeo = e.nodeo; s.ecco = e.ecco;
    s.argpo = e.argpo; s.mo = e.mo;

    // ---- initl
    double eccsq = s.ecco * s.ecco;
    double omeosq = 1.0 - eccsq;
    double rteosq = sqrt(omeosq);
    double cosio = cos(s.inclo);
    double cosio2 = cosio * cosio;
    double ak = pow(XKE / e.no_kozai, X2O3);
    double d1 = 0.75 * J2 * (3.0 * cosio2 - 1.0) / (rteosq * omeosq);
    double del = d1 / (ak * ak);
    double adel = ak * (1.0 - del * del - del * (1.0 / 3.0 + 134.0 * del * del / 81.0));
    del = d1 / (adel * adel);
    s.no = e.no_kozai / (1.0 + del);
    s.ao = pow(XKE / s.no, X2O3);
    double sinio = sin(s.inclo);
    double po = s.ao * omeosq;
    double con42 = 1.0 - 5.0 * cosio2;
    s.con41 = -con42 - cosio2 - cosio2;
    double posq = po * po;
    double rp = s.ao * (1.0 - s.ecco);

    if (PI2 / s.no >= 225.0) { s.ok = false; return; }       // deep space: non gestito
    if (s.ecco >= 1.0 || s.ecco < 0 || rp < 1.0) { s.ok = false; return; }

    // ---- sgp4init (parte near-earth)
    double ss = 78.0 / RE + 1.0;
    double qzms2t = pow((120.0 - 78.0) / RE, 4);
    s.isimp = rp < (220.0 / RE + 1.0);
    double sfour = ss, qzms24 = qzms2t;
    double perige = (rp - 1.0) * RE;
    if (perige < 156.0) {
        sfour = perige - 78.0;
        if (perige < 98.0) sfour = 20.0;
        qzms24 = pow((120.0 - sfour) / RE, 4);
        sfour = sfour / RE + 1.0;
    }
    double pinvsq = 1.0 / posq;
    double tsi = 1.0 / (s.ao - sfour);
    s.eta = s.ao * s.ecco * tsi;
    double etasq = s.eta * s.eta;
    double eeta = s.ecco * s.eta;
    double psisq = fabs(1.0 - etasq);
    double coef = qzms24 * pow(tsi, 4);
    double coef1 = coef / pow(psisq, 3.5);
    double cc2 = coef1 * s.no * (s.ao * (1.0 + 1.5 * etasq + eeta * (4.0 + etasq)) +
                 0.375 * J2 * tsi / psisq * s.con41 * (8.0 + 3.0 * etasq * (8.0 + etasq)));
    s.cc1 = s.bstar * cc2;
    double cc3 = 0.0;
    if (s.ecco > 1.0e-4) cc3 = -2.0 * coef * tsi * J3OJ2 * s.no * sinio / s.ecco;
    s.x1mth2 = 1.0 - cosio2;
    s.cc4 = 2.0 * s.no * coef1 * s.ao * omeosq *
            (s.eta * (2.0 + 0.5 * etasq) + s.ecco * (0.5 + 2.0 * etasq) -
             J2 * tsi / (s.ao * psisq) *
             (-3.0 * s.con41 * (1.0 - 2.0 * eeta + etasq * (1.5 - 0.5 * eeta)) +
              0.75 * s.x1mth2 * (2.0 * etasq - eeta * (1.0 + etasq)) * cos(2.0 * s.argpo)));
    s.cc5 = 2.0 * coef1 * s.ao * omeosq * (1.0 + 2.75 * (etasq + eeta) + eeta * etasq);
    double cosio4 = cosio2 * cosio2;
    double temp1 = 1.5 * J2 * pinvsq * s.no;
    double temp2 = 0.5 * temp1 * J2 * pinvsq;
    double temp3 = -0.46875 * J4 * pinvsq * pinvsq * s.no;
    s.mdot = s.no + 0.5 * temp1 * rteosq * s.con41 + 0.0625 * temp2 * rteosq * (13.0 - 78.0 * cosio2 + 137.0 * cosio4);
    s.argpdot = -0.5 * temp1 * con42 + 0.0625 * temp2 * (7.0 - 114.0 * cosio2 + 395.0 * cosio4) +
                temp3 * (3.0 - 36.0 * cosio2 + 49.0 * cosio4);
    double xhdot1 = -temp1 * cosio;
    s.nodedot = xhdot1 + (0.5 * temp2 * (4.0 - 19.0 * cosio2) + 2.0 * temp3 * (3.0 - 7.0 * cosio2)) * cosio;
    s.omgcof = s.bstar * cc3 * cos(s.argpo);
    s.xmcof = 0.0;
    if (s.ecco > 1.0e-4) s.xmcof = -X2O3 * coef * s.bstar / eeta;
    s.nodecf = 3.5 * omeosq * xhdot1 * s.cc1;
    s.t2cof = 1.5 * s.cc1;
    if (fabs(cosio + 1.0) > 1.5e-12) s.xlcof = -0.25 * J3OJ2 * sinio * (3.0 + 5.0 * cosio) / (1.0 + cosio);
    else s.xlcof = -0.25 * J3OJ2 * sinio * (3.0 + 5.0 * cosio) / 1.5e-12;
    s.aycof = -0.5 * J3OJ2 * sinio;
    s.delmo = pow(1.0 + s.eta * cos(s.mo), 3);
    s.sinmao = sin(s.mo);
    s.x7thm1 = 7.0 * cosio2 - 1.0;
    if (!s.isimp) {
        double cc1sq = s.cc1 * s.cc1;
        s.d2 = 4.0 * s.ao * tsi * cc1sq;
        double temp = s.d2 * tsi * s.cc1 / 3.0;
        s.d3 = (17.0 * s.ao + sfour) * temp;
        s.d4 = 0.5 * temp * s.ao * tsi * (221.0 * s.ao + 31.0 * sfour) * s.cc1;
        s.t3cof = s.d2 + 2.0 * cc1sq;
        s.t4cof = 0.25 * (3.0 * s.d3 + s.cc1 * (12.0 * s.d2 + 10.0 * cc1sq));
        s.t5cof = 0.2 * (3.0 * s.d4 + 12.0 * s.cc1 * s.d3 + 6.0 * s.d2 * s.d2 + 15.0 * cc1sq * (2.0 * s.d2 + cc1sq));
    }
    s.ok = true;
}

// Posizione (km) e velocita' (km/s) nel sistema TEME, tsince in minuti dall'epoca del TLE.
static bool propagate(const Model& s, double t, double r[3], double v[3]) {
    if (!s.ok) return false;
    double xmdf = s.mo + s.mdot * t;
    double argpdf = s.argpo + s.argpdot * t;
    double nodedf = s.nodeo + s.nodedot * t;
    double argpm = argpdf, mm = xmdf;
    double t2 = t * t;
    double nodem = nodedf + s.nodecf * t2;
    double tempa = 1.0 - s.cc1 * t;
    double tempe = s.bstar * s.cc4 * t;
    double templ = s.t2cof * t2;
    if (!s.isimp) {
        double delomg = s.omgcof * t;
        double delmtemp = 1.0 + s.eta * cos(xmdf);
        double delm = s.xmcof * (delmtemp * delmtemp * delmtemp - s.delmo);
        double temp = delomg + delm;
        mm = xmdf + temp;
        argpm = argpdf - temp;
        double t3 = t2 * t, t4 = t3 * t;
        tempa = tempa - s.d2 * t2 - s.d3 * t3 - s.d4 * t4;
        tempe = tempe + s.bstar * s.cc5 * (sin(mm) - s.sinmao);
        templ = templ + s.t3cof * t3 + t4 * (s.t4cof + t * s.t5cof);
    }
    double nm = s.no, em = s.ecco, inclm = s.inclo;
    double am = pow(XKE / nm, X2O3) * tempa * tempa;
    nm = XKE / pow(am, 1.5);
    em = em - tempe;
    if (em >= 1.0 || em < -0.001 || am < 0.95) return false;
    if (em < 1.0e-6) em = 1.0e-6;
    mm = mm + s.no * templ;
    double xlm = mm + argpm + nodem;
    nodem = fmod(nodem, PI2);
    argpm = fmod(argpm, PI2);
    xlm = fmod(xlm, PI2);
    mm = fmod(xlm - argpm - nodem, PI2);
    double sinip = sin(inclm), cosip = cos(inclm);

    double axnl = em * cos(argpm);
    double temp = 1.0 / (am * (1.0 - em * em));
    double aynl = em * sin(argpm) + temp * s.aycof;
    double xl = mm + argpm + nodem + temp * s.xlcof * axnl;
    double u = fmod(xl - nodem, PI2);
    double eo1 = u, tem5 = 9999.9, sineo1 = 0, coseo1 = 0;
    int ktr = 1;
    while (fabs(tem5) >= 1.0e-12 && ktr <= 10) {
        sineo1 = sin(eo1);
        coseo1 = cos(eo1);
        tem5 = 1.0 - coseo1 * axnl - sineo1 * aynl;
        tem5 = (u - aynl * coseo1 + axnl * sineo1 - eo1) / tem5;
        if (fabs(tem5) >= 0.95) tem5 = tem5 > 0.0 ? 0.95 : -0.95;
        eo1 = eo1 + tem5;
        ktr++;
    }
    double ecose = axnl * coseo1 + aynl * sineo1;
    double esine = axnl * sineo1 - aynl * coseo1;
    double el2 = axnl * axnl + aynl * aynl;
    double pl = am * (1.0 - el2);
    if (pl < 0.0) return false;
    double rl = am * (1.0 - ecose);
    double rdotl = sqrt(am) * esine / rl;
    double rvdotl = sqrt(pl) / rl;
    double betal = sqrt(1.0 - el2);
    temp = esine / (1.0 + betal);
    double sinu = am / rl * (sineo1 - aynl - axnl * temp);
    double cosu = am / rl * (coseo1 - axnl + aynl * temp);
    double su = atan2(sinu, cosu);
    double sin2u = (cosu + cosu) * sinu;
    double cos2u = 1.0 - 2.0 * sinu * sinu;
    temp = 1.0 / pl;
    double temp1 = 0.5 * J2 * temp;
    double temp2 = temp1 * temp;
    double mrt = rl * (1.0 - 1.5 * temp2 * betal * s.con41) + 0.5 * temp1 * s.x1mth2 * cos2u;
    su = su - 0.25 * temp2 * s.x7thm1 * sin2u;
    double xnode = nodem + 1.5 * temp2 * cosip * sin2u;
    double xinc = inclm + 1.5 * temp2 * cosip * sinip * cos2u;
    double mvt = rdotl - nm * temp1 * s.x1mth2 * sin2u / XKE;
    double rvdot = rvdotl + nm * temp1 * (s.x1mth2 * cos2u + 1.5 * s.con41) / XKE;
    double sinsu = sin(su), cossu = cos(su);
    double snod = sin(xnode), cnod = cos(xnode);
    double sini = sin(xinc), cosi = cos(xinc);
    double xmx = -snod * cosi, xmy = cnod * cosi;
    double ux = xmx * sinsu + cnod * cossu;
    double uy = xmy * sinsu + snod * cossu;
    double uz = sini * sinsu;
    double vx = xmx * cossu - cnod * sinsu;
    double vy = xmy * cossu - snod * sinsu;
    double vz = sini * cossu;
    const double vkmpersec = RE * XKE / 60.0;
    r[0] = mrt * ux * RE; r[1] = mrt * uy * RE; r[2] = mrt * uz * RE;
    v[0] = (mvt * ux + rvdot * vx) * vkmpersec;
    v[1] = (mvt * uy + rvdot * vy) * vkmpersec;
    v[2] = (mvt * uz + rvdot * vz) * vkmpersec;
    return mrt >= 1.0;
}

// Tempo siderale medio di Greenwich (radianti); t2000 = secondi dal 2000-01-01 00:00 UTC
static double gmst(double t2000) {
    double jd = 2451544.5 + t2000 / 86400.0;
    double tut1 = (jd - 2451545.0) / 36525.0;
    double temp = -6.2e-6 * tut1 * tut1 * tut1 + 0.093104 * tut1 * tut1 +
                  (876600.0 * 3600.0 + 8640184.812866) * tut1 + 67310.54841;
    temp = fmod(temp * DEG / 240.0, PI2);
    if (temp < 0.0) temp += PI2;
    return temp;
}

struct Observer {
    double lat, lon, altKm;          // radianti, km
    double ecef[3];
    double sinLat, cosLat, sinLon, cosLon;
};

static void setObserver(Observer& o, double latDeg, double lonDeg, double altM) {
    o.lat = latDeg * DEG; o.lon = lonDeg * DEG; o.altKm = altM / 1000.0;
    const double a = 6378.137, f = 1.0 / 298.257223563;
    double e2 = f * (2.0 - f);
    o.sinLat = sin(o.lat); o.cosLat = cos(o.lat);
    o.sinLon = sin(o.lon); o.cosLon = cos(o.lon);
    double N = a / sqrt(1.0 - e2 * o.sinLat * o.sinLat);
    o.ecef[0] = (N + o.altKm) * o.cosLat * o.cosLon;
    o.ecef[1] = (N + o.altKm) * o.cosLat * o.sinLon;
    o.ecef[2] = (N * (1.0 - e2) + o.altKm) * o.sinLat;
}

struct Look {
    double az, el;          // gradi
    double range;           // km
    double rangeRate;       // km/s (positivo = si allontana)
    double lat, lon, alt;   // punto sotto il satellite (gradi, km)
    double centralAngle;    // angolo al centro della Terra tra osservatore e satellite (radianti)
};

// Calcola dove si trova il satellite visto dall'osservatore all'istante t2000 (secondi dal 2000)
static bool look(const Model& s, const Observer& o, double t2000, Look& L) {
    double r[3], v[3];
    if (!propagate(s, (t2000 - s.epoch) / 60.0, r, v)) return false;
    double g = gmst(t2000);
    double cg = cos(g), sg = sin(g);
    // TEME -> ECEF (senza moto polare: errore trascurabile per i nostri scopi)
    double re[3] = { cg * r[0] + sg * r[1], -sg * r[0] + cg * r[1], r[2] };
    const double we = 7.29211514670698e-5;   // rad/s
    double ve[3] = { cg * v[0] + sg * v[1] + we * re[1], -sg * v[0] + cg * v[1] - we * re[0], v[2] };
    double rx = re[0] - o.ecef[0], ry = re[1] - o.ecef[1], rz = re[2] - o.ecef[2];
    double S = o.sinLat * o.cosLon * rx + o.sinLat * o.sinLon * ry - o.cosLat * rz;
    double E = -o.sinLon * rx + o.cosLon * ry;
    double Z = o.cosLat * o.cosLon * rx + o.cosLat * o.sinLon * ry + o.sinLat * rz;
    L.range = sqrt(rx * rx + ry * ry + rz * rz);
    L.el = asin(Z / L.range) / DEG;
    double az = atan2(E, -S) / DEG;
    if (az < 0) az += 360.0;
    L.az = az;
    L.rangeRate = (rx * ve[0] + ry * ve[1] + rz * ve[2]) / L.range;
    double rs = sqrt(re[0] * re[0] + re[1] * re[1] + re[2] * re[2]);
    double ro = sqrt(o.ecef[0] * o.ecef[0] + o.ecef[1] * o.ecef[1] + o.ecef[2] * o.ecef[2]);
    double c = (re[0] * o.ecef[0] + re[1] * o.ecef[1] + re[2] * o.ecef[2]) / (rs * ro);
    if (c > 1) c = 1;
    if (c < -1) c = -1;
    L.centralAngle = acos(c);
    L.lat = asin(re[2] / rs) / DEG;            // geocentrica: basta per mostrarla
    L.lon = atan2(re[1], re[0]) / DEG;
    L.alt = rs - 6371.0;
    return true;
}

} // namespace sgp4lite
