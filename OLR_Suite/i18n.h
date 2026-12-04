// i18n.h - v2.9: lingua italiano/inglese della Suite (richiesta utente, 04/12/2026).
// Ogni scritta a schermo e' T("italiano", "english"): restituisce solo un puntatore,
// le due frasi restano nella flash del programma (nessuna RAM in piu').
// La lingua si sceglie al primo avvio (nessun file di configurazione sulla SD) e poi nei
// Settaggi (LANG=IT/EN in /suite_config.txt); il cambio vale dal riavvio successivo.
#pragma once
namespace I18n {
inline bool &en() { static bool v = false; return v; }
}
inline const char *T(const char *it, const char *en) { return I18n::en() ? en : it; }
// Array globali tradotti: si dichiarano due array (It/En) e si usa questa macro per sceglierli.
#define I18N_ARR(name) (I18n::en() ? name##En : name##It)
