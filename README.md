# OLR Suite QRP

Firmware per **M5Stack Cardputer / Cardputer ADV** (ESP32) per attività radioamatoriali in portatile: log QSO, allenamento CW, controllo di una loop magnetica motorizzata, assistenza al QSO in CW e inseguimento satelliti con l'Icom IC-705, più le due ESP32 periferiche (Loop e rotore az/el) comandate via ESP-NOW.

Autore: **IU1OLR** — canale YouTube: [youtube.com/@iu1olr](https://www.youtube.com/@iu1olr)

> ## 🇮🇹 Italiano · 🇬🇧 English
> **Dalla v2.9 la Suite è disponibile in italiano e in inglese.** Al primo avvio (nessun file di configurazione sulla SD) la prima schermata chiede la lingua: `1 = Italiano`, `2 = English`. Poi si cambia in qualsiasi momento da **Settaggi → Lingua / Language** (←/→ per scegliere, INVIO per riavviare nella nuova lingua).
>
> **Since v2.9 the Suite is available in Italian and English.** On first start (no configuration file on the SD card) the very first screen asks for the language: `1 = Italiano`, `2 = English`. You can change it at any time in **Settings → Lingua / Language** (←/→ to choose, ENTER to restart in the new language).
>
> ⬇️ **Firmware pronto / Ready-to-flash firmware:** [`OLR_Suite/firmware_bin/`](OLR_Suite/firmware_bin/) — **`OLR_Suite_v2.9.bin`** immagine completa da flashare all'indirizzo / full image to flash at `0x0` (stesso contenuto di / same as `OLR_Suite_v2.9.ino.merged.bin`); `OLR_Suite_v2.9.ino.bin` per/for M5Launcher.

## English summary

OLR Suite QRP is a firmware for the **M5Stack Cardputer ADV** for portable ham radio: QSO log with ADIF export and POTA/SOTA activation counter, CW trainer (Koch, paddle TX), CW Assist (CW decoder with suggested replies and CAT transmit), satellite tracking with automatic Doppler for the Icom IC-705, remote magnetic loop control and a portable az/el satellite rotor (via ESP-NOW), DX Cluster, POTA/SOTA spots and contest calendar. **The whole interface is available in English** (internal screen and external 2.8" display). The detailed documentation below is in Italian.

## Struttura del repository

| Cartella | Contenuto |
|---|---|
| [`OLR_Suite/`](OLR_Suite/) | Firmware principale per il Cardputer ADV (Log, CW Trainer, CW Assist, Satelliti/IC-705, Loop) |
| [`firmware_loop/`](firmware_loop/) | Firmware ESP32 ricevitore per la Loop Magnetica — `OLR_LoopRX_v2.0` (ESP-NOW + AP/pagina web) |
| [`firmware_rotore/`](firmware_rotore/) | Firmware ESP32 ricevitore per il rotore az/el satellitare (ESP-NOW + AP/pagina web) |
| [`firmware_rotore_http/`](firmware_rotore_http/) | Variante del firmware del rotore con endpoint HTTP `/api/passload` (`ESPNOW_Rotore_HTTP.ino`) più `olr_rotor_app.html`: app web (TLE, calcolo passaggio, DEMO, allineamento) servita dal rotore stesso su `/app`, come "cervello" alternativo al Cardputer da cellulare |
| [`rotore_3d/`](rotore_3d/) | Disegni 3D (OpenSCAD .scad + progetto slicer .3mf) della tasca/staffa per i servo del rotore |

## Moduli (Cardputer ADV)

- **Light QRP Log** — log QSO con esportazione ADIF, controllo dupe, contatore QSO per attivazione POTA/SOTA, supporto Contest con progressivo automatico.
- **CW Trainer** — allenamento alla ricezione Morse (metodo Koch), macro e impostazioni dedicate.
- **CW Assist** — decodifica il CW ricevuto dalla radio (audio IC-705 via WiFi o microfono interno), propone le risposte e trasmette via CAT.
- **Loop Magnetica** — comando wireless (ESP-NOW) di un motore passo-passo 28BYJ-48/ULN2003 con memorie di posizione.
- **Satelliti / IC-705** — tracking satelliti radioamatoriali (TLE da CelesTrak/AMSAT) con calcolo Doppler e controllo della radio via WiFi o USB; rotore az/el portatile comandato via ESP-NOW.
- **DX Cluster, POTA/SOTA, Calendario Contest** — spot e dati scaricati via WiFi, con cache offline su SD.
- **🇮🇹/🇬🇧 Lingua italiana e inglese** (dalla v2.9) — tutte le schermate, sul display interno e su quello esterno; scelta al primo avvio e dai Settaggi.

Il firmware supporta anche IC-705, Xiegu G90/X6100, QRP Labs QMX e (tr)uSDX nella sezione radio (il 705 solo via WiFi, le altre solo via USB).

## Funzionalità in dettaglio

### Log QSO (Light QRP Log)

- **Controllo duplicati**: mentre si digita il nominativo, confronta il "call base" (ignorando suffissi come `/P`, `/M`, `/QRP` e prefissi) con i QSO già loggati **nello stesso giorno UTC**. Tre esiti: nuovo contatto, **DUPE** (stesso nominativo, banda e modo: "DUPE!" in rosso su schermo interno ed esterno), oppure già lavorato ma su banda/modo diverso (QSO valido, non bloccato).
- **Regola di validità POTA**: stesso nominativo + stessa banda + stesso modo + stesso giorno UTC conta come un solo QSO valido ai fini dell'attivazione; un DUPE resta comunque salvato nel log come promemoria ma non entra nel conteggio.
- **Contatore attivazione**: mostrato a schermo come "X/10" (soglia POTA), diventa verde al raggiungimento.
- **Archivio**: fino a 100 QSO in RAM (buffer a scorrimento, scarta il più vecchio se pieno); esportazione su SD in **ADIF** più un CSV di appoggio; comando **Annulla/Correggi ultimo QSO** che riusa data/ora originali invece dell'ora corrente.
- **Modalità Contest**: riga dedicata "Contest: SI/NO"; se attiva si sceglie il tipo di scambio ricevuto (Progressivo, Provincia, Zona CQ, Regione) come 5° campo. Il progressivo inviato si autoincrementa a ogni QSO e il contatore è **condiviso con CW Assist** (un solo numero di serie per entrambi).
- **Comandi pensati per i pile-up**: tasti freccia (su/giù muovono, sinistra/destra cambiano valore) senza bisogno del tasto Fn; frequenza digitata come sole cifre ("07150" → 7.150 MHz); standby schermo dopo inattività, riattivazione con un tasto qualsiasi.
- **Frequenza dalla radio collegata**: se IC-705 o QMX sono connessi e pronti, il campo frequenza del QSO segue automaticamente il VFO della radio (etichetta "(radio)", non editabile) invece di essere digitato a mano; senza radio collegata resta come prima.

### CW Trainer — Ricezione

- **Quattro modalità**: Standard (caratteri singoli abilitabili uno per uno), Gruppi da 5 casuali, Nominativi generati (prefisso + cifra + 2-3 lettere), **metodo Koch**.
- **Metodo Koch**: si parte da 2 caratteri in un ordine fisso di apprendimento (K, M, U, R, E, S, N, A, P, T, L, W, I, punto, J, Z, F, O, Y, V, G, 5, Q, 9, 2, H, 3, 8, B, ?, 4, 7, C, 1, D, 6, 0, X — 38 simboli totali); ogni finestra di 10 gruppi da 5 caratteri viene valutata e, se la precisione è **≥ 90%**, si sblocca il carattere successivo. Il carattere appena introdotto compare più spesso nei gruppi successivi (1 probabilità su 3), e all'avanzamento di livello il nuovo carattere viene presentato e fatto sentire 3 volte prima di riprendere l'esercizio.
- **Caratteri custom**: stringa configurabile (fino a 20 caratteri, es. "KM") da cui pescare a caso un singolo carattere, per allenarsi solo su un sottoinsieme a scelta invece che seguire l'ordine Koch.
- **Velocità**: velocità del singolo segno (WPM) e velocità "effettiva" regolabili separatamente (spaziatura più ampia a parità di velocità del segno, come il metodo Farnsworth); tono (300–1200 Hz) e volume regolabili.
- **Dopo un errore**: solo notifica e passaggio al carattere/gruppo successivo, senza re-ascolto — per restare rapidi durante l'allenamento, con invio automatico della risposta appena digitata la lunghezza corretta.
- **Report**: durata sessione configurabile (30–600 s), statistiche salvate su SD a fine sessione.

### CW Trainer — Trasmissione (paddle/tasto via Grove)

- **Collegamento hardware**: paddle (punto/linea) o tasto verticale sui pin Grove **G1/G2** di default, riconfigurabili su altri GPIO liberi; scambio punto/linea invertibile da menu senza toccare i cavi.
- **Tre modalità keyer**: Iambic B, Iambic A, Tasto verticale manuale (nessuna memoria elementi). In Iambic B il paddle opposto viene "ricordato" anche durante l'elemento in corso (non solo nella pausa), dando lo squeeze tipico di questo modo.
- **Sei modalità di esercizio**: libero; eco lettera singola; eco gruppo di 4; eco nominativo generato; dettato di frasi predefinite da copiare (es. "CQ CQ DE <mio nominativo> K"); **QSO simulato** in 3 passi (CQ → risposta con rapporto 5NN → 73 finali), con testo atteso generato dinamicamente.
- **Auto-velocità**: 10 risposte corrette di fila alzano la velocità di 2 WPM (fino a 50); 2 errori di fila la abbassano di 1 WPM, con indicazione a schermo della variazione in tempo reale.
- **Decodifica reale del proprio Morse**: ogni elemento trasmesso dal paddle viene convertito in carattere e confrontato col testo atteso — il trainer "ascolta" davvero quello che si trasmette, non solo i tempi.
- **Controlli live**: velocità e tono modificabili al volo durante l'esercizio, tasto per saltare al bersaglio successivo, statistiche salvate su SD (velocità, proposti/corretti/errati e, per il tasto verticale, una percentuale di regolarità della cadenza).

### CW Assist — decodifica audio/CAT con risposta automatica

- **Decoder audio**: campioni a 8000 Hz (l'audio dell'IC-705 via WiFi, a 48 kHz, viene prima ridotto con un filtro FIR passa-basso) → filtro **Goertzel con finestra di Hann** sul tono → inviluppo → **soglia adattiva** che si autocalibra su rumore di fondo e picco del segnale → classificazione delle durate in punti/linee/spazi → caratteri, **compresi i prosegni** (`<AR> <SK> <KN> <BK> <BT> <AS>`). La **velocità (WPM) si stima da sola** dalle ultime durate ricevute, senza doverla impostare a mano. Due sorgenti audio selezionabili: IC-705 via WiFi o microfono interno del Cardputer.
- **Riconoscimento del contesto del QSO**: il testo decodificato è scansionato per parole chiave esatte (mai per somiglianza, per evitare macro sbagliate) — `CQ`/`QRZ`, `DE`, fine turno (`K`/`KN`/`AR`/`BK`), saluti (`GM/GA/GE/GN`, ripresi identici nella risposta), ringraziamenti (`TNX/TKS/THX/TU`), chiusura (`73/88/SK/CL`), richiesta di ripetere (`AGN`) o di rapporto (`HW/CPY`), campi informativi (`NAME/OP/QTH/RIG/ANT/PWR/WX`, con nome e QTH dell'altro operatore memorizzati per riuso), più abbreviazioni comuni (`UR, RST, R, RR, FB, ES, OM, QRS, QRM, QRN, QSB, QRP, QSL, QRL`). Distingue inoltre il proprio eco/demo da una vera chiamata in arrivo.
- **Macro proposta automaticamente** in base allo stato del QSO (CQ, chiamata al DX, scambio rapporto, 73 finali, QRZ?): tiene conto di cosa è già stato inviato, se l'altro ha chiuso il turno, di eventuali silenzi o timeout dopo un proprio CQ senza risposta; se l'altro chiede "AGN" ripropone esattamente lo stesso testo già trasmesso.
- **5 macro testuali** con segnaposto (nominativo DX, proprio nominativo, rapporto impostato, saluto ripreso, info raccolte) che si espandono con i dati reali del QSO in corso, segnalando un errore invece di inviare un testo incompleto se manca un dato necessario (es. nessun DX impostato).
- **Trasmissione via CAT** direttamente alla radio (comandi CI-V all'IC-705). **Comandi rapidi**: `Fn+1..5` invia la macro N, `Spazio` scorre tra le macro proposte, `Fn+N` corregge il nominativo del DX, `Fn+L` registra il QSO nel log, frecce per la sensibilità RX, `Q` per chiedere QRS (rallentare) all'altro operatore.
- Il progressivo di contest è condiviso con il Log (vedi sopra).

### Satelliti — tracking, Doppler automatico e rotore az/el

- **Propagazione orbitale**: implementazione propria e compatta dell'algoritmo **SGP4** per satelliti "near-earth" (periodo < 225 minuti — tutti i satelliti radioamatoriali LEO: ISS, SO-50, RS-44, FO-29, AO-7...), con TLE scaricati da CelesTrak/AMSAT.
- **Doppler automatico** (calcolato 4 volte al secondo): sui **transponder FM** sposta sia il down-link che l'up-link della frequenza esatta calcolata dal fattore Doppler istantaneo; sui **transponder lineari** due modalità — frequenza di ascolto nel transponder fissata (l'uplink la segue), oppure modalità "ricerca" in cui il sistema legge il VFO comandato manualmente sulla radio e ne deduce la frequenza "al satellite", così si può muovere il VFO nel passabanda e il TX segue automaticamente.
- **Anti-jitter**: il VFO viene aggiornato solo se lo scostamento supera 50 Hz (FM) o 10 Hz (lineare), per non tempestare la radio di comandi; se la radio sta trasmettendo (PTT attivo) il Doppler non tocca le frequenze, per non disturbare un QSO in corso.
- **Collegamento alla radio**: via **WiFi** (protocollo di rete Icom — porte 50001 controllo/login/token, 50002 CI-V, 50003 audio opzionale — con login utente/password e token rinnovato ogni 60 secondi) oppure via **USB** (il Cardputer fa da host USB, radio riconosciuta come porta seriale CDC-ACM), alternative tra loro.
- **Rotore az/el automatico** (aggiornato 1 volta al secondo): attivo solo quando il rotore è agganciato via ESP-NOW e calibrato per il passaggio corrente, nella finestra AOS→LOS del satellite in tracking. Calcola azimut/elevazione reali dal modello orbitale e li confronta col centro-corsa calibrato (il centro dell'arco del passaggio specifico, non un riferimento fisso come il Nord — va ricalcolato se cambia il passaggio); se la differenza supera il range utile del servo, tenta automaticamente la tecnica del **"flip"** (azimut+180°, elevazione invertita) per restare nella corsa meccanica.
- **Calibrazione rotore**: prima di ogni tracking con un passaggio "nuovo" (centro-arco diverso di oltre 20° da quello già calibrato, o satellite diverso), il firmware forza una schermata di calibrazione: centra e spegne i servo, indica all'operatore dove orientare manualmente il treppiede, che poi conferma. Il pairing ESP-NOW del rotore è indipendente da quello della Loop Magnetica: i due dispositivi si agganciano/sganciano senza interferire a vicenda.

### Loop Magnetica (comando wireless)

- Protocollo ESP-NOW dedicato e indipendente da quello del rotore, condiviso col firmware ricevitore `OLR_LoopRX_v2.0`: comandi di movimento, posizionamento assoluto, azzeramento, stop, lettura stato, impostazione limiti min/max e backlash, pairing.
- **8 memorie di posizione** nominabili per cambiare banda rapidamente senza dover "cercare" a vista la risonanza.
- Limiti di corsa impostabili via software, nessun finecorsa fisico: zero e range li definisce l'operatore; beep di conferma al raggiungimento di minimo/massimo/memoria.
- Il ricevitore ESP32 fa anche da Access Point con pagina web di controllo manuale, per pilotare la Loop anche senza Cardputer (es. da smartphone).

### DX Cluster

- Connessione telnet configurabile (host/porta, default `dxfun.com:8000`), con una sequenza di login temporizzata (attesa minima/massima prima di richiedere gli ultimi 30 spot, o finché il server non è "silenzioso" da un certo tempo) per evitare che il comando venga ignorato se inviato troppo presto — con un secondo tentativo automatico se il primo non produce risultati.
- Buffer di spot con filtri per banda (12 bande, 160m–6m) e modo (CW/SSB/DIGI/tutti), dimensione testo regolabile.
- Alla riconnessione gli spot vecchi restano visibili finché non arriva il nuovo elenco completo (nessuno schermo vuoto durante il refresh).

### POTA / SOTA

- Spot scaricati dalle rispettive API ufficiali, con filtri per fonte (tutte/solo POTA/solo SOTA), banda e modo.
- **Aggiornamento automatico** configurabile: spento, oppure ogni 1/5/10/15 minuti, scaricato in background senza interrompere la visualizzazione della lista corrente.

### Calendario Contest

- Fonte: feed RSS del **WA7BNM Contest Calendar** (eventi dei successivi ~8 giorni, con orari e link al dettaglio), con parsing di diversi formati di data/ora e gestione corretta del cambio d'anno.
- Cache offline su SD: senza connessione mostra l'ultimo calendario scaricato.

### GPS e orario

- Parser NMEA (frasi RMC e GGA, con verifica del checksum) per data/ora UTC, posizione, quota e numero di satelliti in vista; da qui si deriva anche il **locatore Maidenhead** usato nei calcoli satellitari.
- Modulo di riferimento M5Stack Unit GPS v1.1 su porta Grove, pin e baud rate configurabili dai Settings.

### Impostazioni generali

- **Lingua / Language** (prima voce dei Settaggi): italiano o inglese, salvata come `LANG=IT` / `LANG=EN` nel file di configurazione; il cambio vale dal riavvio (INVIO riavvia subito). Le scritte occupano solo memoria del programma (flash), non RAM.
- Schermata **Setting CW** dedicata con tutti i parametri di ricezione e trasmissione descritti sopra (velocità, tono, volume, keyer, pin Grove, auto-velocità...).
- Impostazioni di sistema: due reti WiFi memorizzabili, sincronizzazione ora/data UTC da internet, standby e luminosità schermo, offset UTC, host/porta del DX Cluster — tutte persistite su file di configurazione testuale sulla SD e ricaricate all'avvio.

### Display esterno (mirror 320×240)

- Driver dedicato per pannello ILI9341 320×240 via SPI che duplica/estende le schermate principali (Log, CW Trainer, Satelliti/Tracking, Cluster, Loop) con layout nativi a tutto schermo pensati per la leggibilità su schermo più grande, non un semplice mirror in scala.
- Supporta anche il modulo ILI9341 320×240 venduto come "Area512": nei Settaggi, "Modello display est." permette di scegliere tra lo schermo originale (**Standard**) e questo (**Area512**), che ha ordine colore (RGB/BGR) e orientamento diversi. La scelta resta salvata sulla SD e non influisce sulla configurazione dello schermo Standard già testata e funzionante.

## Hardware

- M5Stack Cardputer ADV (ESP32-S3FN8, nessuna PSRAM, 512 KB SRAM)
- Scheda SD (consigliata FAT32, 32 GB)
- Modulo GPS M5Stack Unit GPS v1.1 su porta Grove (opzionale, per data/ora/locatore)
- Display esterno 2.8" ILI9341 320x240 SPI (opzionale, mirror esteso) — supportati sia il modello originale sia il modulo "Area512", selezionabili nei Settaggi
- **Loop Magnetica**: ESP32-WROOM-32 (HEEMOL, USB-C 38 pin) + driver ULN2003 + motore passo-passo 28BYJ-48 (5V)
- **Rotore az/el**: ESP32-WROOM-32 (stessa famiglia) + 2× servo digitali DS3230 Pro 270°, direct drive, alimentazione dedicata 5–6.8V

## Compilazione

### OLR_Suite (Cardputer ADV)

- Arduino IDE 2.3.10
- Scheda **M5Cardputer** (pacchetto M5Stack)
- Schema di partizione **Huge APP (3 MB)**
- Librerie **M5GFX** e **M5Unified** ≥ 0.3.0: su Cardputer/ADV questa versione sposta di 1 la numerazione assoluta delle rotazioni (`getRotation()` parte da 0 invece che da 1); lo sketch usa già `setRotation(0)` per restare nell'orientamento di sempre.

All'inizio di `OLR_Suite/OLR_Suite_v2.9.ino` si sceglie la build decommentando **una sola** delle macro:

| Macro | Contenuto |
|---|---|
| *(nessuna)* | Suite completa (Log, CW Trainer, Loop, Satelliti, CW Assist) |
| `BUILD_LOG` | Solo Log QSO + DX Cluster + POTA/SOTA |
| `BUILD_CW` | Solo CW Trainer (senza WiFi) |
| `BUILD_LOOP` | Solo comando Loop Magnetica (senza WiFi) |
| `BUILD_SAT` | Solo satelliti + radio IC-705 (con WiFi) |
| `BUILD_NOCW` | Tutto tranne il CW Trainer (per liberare RAM) |

### firmware_loop e firmware_rotore (ESP32 periferiche)

- Arduino IDE, scheda **ESP32 Dev Module** (pacchetto espressif/arduino-esp32)
- `firmware_rotore` e `firmware_rotore_http` richiedono la libreria **ESP32Servo** (Kevin Harrington / madhephaestus, Library Manager)
- Entrambi fanno da Access Point con pagina web di controllo manuale (puntamento/test), oltre a ricevere i comandi ESP-NOW dal Cardputer; i due pairing (Loop e Rotore) sono indipendenti tra loro

### firmware_rotore_http — app web satellitare dal cellulare

Stesso firmware di `firmware_rotore`, con in più un endpoint HTTP `/api/passload` che accetta un passaggio satellitare completo (orario e punti az/el) in un solo invio, e lo esegue da solo seguendo il proprio orologio — senza bisogno di comandi continui dal "cervello" che lo genera. Il rotore resta comunque "muto": chi genera il passaggio (Cardputer via ESP-NOW, o il cellulare via questo endpoint) deve avergli già applicato calibrazione, centro dell'arco ed eventuale inversione.

La pagina `/app` (servita direttamente dal rotore, raggiungibile da telefono collegandosi al suo WiFi, nessuna app da installare) usa questo endpoint per offrire dal cellulare lo stesso flusso del Cardputer. **Il cellulare può pilotare il rotore in totale autonomia, senza Cardputer**: basta collegarsi al WiFi del rotore e aprire `/app`, tutto il resto (TLE, calcolo del passaggio, allineamento, invio) avviene lì — il Cardputer resta un "cervello" alternativo, non un requisito.

1. **TLE** — scarica i satelliti da CelesTrak (se c'è internet) oppure carica un file `tle.txt` salvato in locale; li mette in cache nel browser per l'uso successivo offline
2. **Osservatore** — locatore Maidenhead per la propria posizione
3. **Passaggio** — scelta satellite, calcolo del prossimo passaggio (SGP4 via libreria `satellite.js`) con conto alla rovescia all'AOS, oppure un bottone **DEMO** che genera un passaggio fittizio (arco 180°, come il DEMO del Cardputer) per testare il rotore senza aspettare un satellite vero
4. **Allineamento** — stesso meccanismo del Cardputer: il rotore va al centro dell'arco calcolato, l'operatore ruota fisicamente il treppiede e conferma, solo dopo si abilita l'invio
5. **Invio al rotore** — manda il passaggio completo a `/api/passload`; da quel momento il rotore lo segue da solo

Endpoint HTTP aggiunti rispetto a `firmware_rotore`: `GET /app` (pagina), `POST /api/passload` (carica il passaggio). Gli altri endpoint (`/api/goto`, `/api/park`, `/api/status`, `/api/setelmax`, `/api/resetelmax`) sono gli stessi già presenti in `firmware_rotore`.

## Firmware precompilati

Tutti e tre i moduli hanno i binari compilati pronti al flash (app-only `.bin` per M5Launcher, `.merged.bin` per flash diretto via USB con `esptool`, più bootloader/partizioni separati):

- [`OLR_Suite/firmware_bin/`](OLR_Suite/firmware_bin/) — suite **v2.9 (italiano/inglese)** per Cardputer ADV
- [`firmware_loop/firmware_bin/`](firmware_loop/firmware_bin/) — `OLR_LoopRX_v2.0` per l'ESP32 della Loop Magnetica
- [`firmware_rotore/firmware_bin/`](firmware_rotore/firmware_bin/) — per l'ESP32 del rotore az/el

## Disegni 3D del rotore

In [`rotore_3d/`](rotore_3d/) ci sono i disegni della tasca/staffa che alloggia i due servo DS3230 Pro del rotore az/el:

- `rotore_boom60.scad` — variante OpenSCAD per boom ~60 mm
- `rotore_boom90.scad` — variante OpenSCAD per boom ~90 mm
- `rotore_v4.3mf` — versione 4 del progetto, già pronta per lo slicer (formato 3MF)

Gli `.scad` si aprono e si esportano in STL con [OpenSCAD](https://openscad.org/); il `.3mf` si apre direttamente nello slicer (es. Bambu Studio, PrusaSlicer, Orca Slicer).

## Crediti e codice di terze parti

Questo progetto è in gran parte scritto da zero, ma alcune parti si appoggiano al lavoro di altri progetti open source:

- **`OLR_Suite/icom705.h`** — la sequenza dei pacchetti per il collegamento WiFi all'IC-705 (sessioni UDP di controllo/CI-V/audio) è ripresa da **[CP705](https://github.com/hamrec/cp705)** di Dean KD3AN (licenza MIT, Copyright © 2025), a sua volta derivato da **kappanhang** (nonoo) e da **wfview**. Vedi [`THIRD_PARTY_LICENSES.md`](THIRD_PARTY_LICENSES.md).
- **`OLR_Suite/sgp4lite.h`** — implementazione compatta dell'algoritmo SGP4 (propagazione orbitale per satelliti "near-earth") basata sul paper di riferimento Vallado et al., *"Revisiting Spacetrack Report #3"* (2006), costanti WGS-72.
- **`firmware_rotore`** — usa la libreria **[ESP32Servo](https://github.com/madhephaestus/ESP32Servo)** di Kevin Harrington / madhephaestus (libreria esterna, non modificata e non inclusa nel repo: va installata dal Library Manager).
- **Fonti dati** (non codice): [WA7BNM Contest Calendar](https://www.contestcalendar.com), [POTA API](https://api.pota.app), [SOTA API](https://api2.sota.org.uk), [CelesTrak](https://celestrak.org), [AMSAT](https://www.amsat.org).
- Distribuzione dei `.bin` pensata per l'uso con **[M5Launcher](https://github.com/bmorcelli/M5Launcher)** (bmorcelli).

## Licenza

Il codice di questo progetto (© IU1OLR) è distribuito sotto **[PolyForm Noncommercial License 1.0.0](https://polyformproject.org/licenses/noncommercial/1.0.0)**, con alcune condizioni aggiuntive — testo completo in [`LICENSE`](LICENSE). In breve:

- **Uso libero solo non commerciale**: studio, uso personale, progetti hobbistici/amatoriali, didattica, enti non profit. Qualsiasi uso commerciale richiede un accordo separato con l'autore.
- **Obbligo di contatto**: chi vuole usare, modificare o distribuire una parte sostanziale del codice deve prima contattare l'autore (via GitHub [@PaoloIU1OLR](https://github.com/PaoloIU1OLR) o email iu1oscarlimaradio@gmail.com).
- **Obbligo di condivisione**: chi realizza modifiche o opere derivate deve comunicarle all'autore e, se le distribuisce a terzi, renderle disponibili con le stesse condizioni.

Le porzioni derivate da CP705 restano inoltre soggette alla licenza MIT originale (testo completo in [`THIRD_PARTY_LICENSES.md`](THIRD_PARTY_LICENSES.md)).

## Supporto al progetto

Se il firmware ti è utile e vuoi offrirmi un caffè: **[paypal.me/PaoloRendano](https://paypal.me/PaoloRendano)** — grazie! 📻
