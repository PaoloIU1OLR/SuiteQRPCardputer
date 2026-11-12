# OLR Suite QRP

Firmware per **M5Stack Cardputer / Cardputer ADV** (ESP32) per attività radioamatoriali in portatile: log QSO, allenamento CW, controllo di una loop magnetica motorizzata, assistenza al QSO in CW e inseguimento satelliti con l'Icom IC-705, più le due ESP32 periferiche (Loop e rotore az/el) comandate via ESP-NOW.

Autore: **IU1OLR**

## Struttura del repository

| Cartella | Contenuto |
|---|---|
| [`OLR_Suite/`](OLR_Suite/) | Firmware principale per il Cardputer ADV (Log, CW Trainer, CW Assist, Satelliti/IC-705, Loop) |
| [`firmware_loop/`](firmware_loop/) | Firmware ESP32 ricevitore per la Loop Magnetica (ESP-NOW + AP/pagina web) |
| [`firmware_rotore/`](firmware_rotore/) | Firmware ESP32 ricevitore per il rotore az/el satellitare (ESP-NOW + AP/pagina web) |
| [`rotore_3d/`](rotore_3d/) | Disegni OpenSCAD (.scad) della tasca/staffa per i servo del rotore, due varianti per diametro boom |

## Moduli (Cardputer ADV)

- **Light QRP Log** — log QSO con esportazione ADIF, controllo dupe, contatore QSO per attivazione POTA/SOTA, supporto Contest con progressivo automatico.
- **CW Trainer** — allenamento alla ricezione Morse (metodo Koch), macro e impostazioni dedicate.
- **CW Assist** — decodifica il CW ricevuto dalla radio (audio IC-705 via WiFi o microfono interno), propone le risposte e trasmette via CAT.
- **Loop Magnetica** — comando wireless (ESP-NOW) di un motore passo-passo 28BYJ-48/ULN2003 con memorie di posizione.
- **Satelliti / IC-705** — tracking satelliti radioamatoriali (TLE da CelesTrak/AMSAT) con calcolo Doppler e controllo della radio via WiFi o USB; rotore az/el portatile comandato via ESP-NOW.
- **DX Cluster, POTA/SOTA, Calendario Contest** — spot e dati scaricati via WiFi, con cache offline su SD.

Il firmware supporta anche IC-705, Xiegu G90/X6100, QRP Labs QMX e (tr)uSDX nella sezione radio (il 705 solo via WiFi, le altre solo via USB).

## Hardware

- M5Stack Cardputer ADV (ESP32-S3FN8, nessuna PSRAM, 512 KB SRAM)
- Scheda SD (consigliata FAT32, 32 GB)
- Modulo GPS M5Stack Unit GPS v1.1 su porta Grove (opzionale, per data/ora/locatore)
- Display esterno 2.8" ILI9341 320x240 SPI (opzionale, mirror esteso)
- **Loop Magnetica**: ESP32-WROOM-32 (HEEMOL, USB-C 38 pin) + driver ULN2003 + motore passo-passo 28BYJ-48 (5V)
- **Rotore az/el**: ESP32-WROOM-32 (stessa famiglia) + 2× servo digitali DS3230 Pro 270°, direct drive, alimentazione dedicata 5–6.8V

## Compilazione

### OLR_Suite (Cardputer ADV)

- Arduino IDE 2.3.10
- Scheda **M5Cardputer** (pacchetto M5Stack)
- Schema di partizione **Huge APP (3 MB)**

All'inizio di `OLR_Suite/OLR_Suite_v2.7.ino` si sceglie la build decommentando **una sola** delle macro:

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
- `firmware_rotore` richiede la libreria **ESP32Servo** (Kevin Harrington / madhephaestus, Library Manager)
- Entrambi fanno da Access Point con pagina web di controllo manuale (puntamento/test), oltre a ricevere i comandi ESP-NOW dal Cardputer; i due pairing (Loop e Rotore) sono indipendenti tra loro

## Firmware precompilati

- [`OLR_Suite/firmware_bin/`](OLR_Suite/firmware_bin/) — binari della suite v2.7 per Cardputer ADV, pronti per il flash via SD + [M5Launcher](https://github.com/bmorcelli/M5Launcher) oppure via `esptool`:
  - `OLR_Suite_v2.7.ino.bin` — applicazione (da usare con M5Launcher)
  - `OLR_Suite_v2.7.ino.merged.bin` — immagine completa (bootloader + partizioni + app) per flash diretto via USB
  - `OLR_Suite_v2.7.ino.bootloader.bin`, `OLR_Suite_v2.7.ino.partitions.bin`, `boot_app0.bin` — componenti separati
- [`firmware_rotore/firmware_bin/`](firmware_rotore/firmware_bin/) — stessa struttura di binari per l'ESP32 del rotore az/el
- `firmware_loop` non ha ancora un binario precompilato in repo: va compilato dal sorgente

## Disegni 3D del rotore

In [`rotore_3d/`](rotore_3d/) ci sono i disegni OpenSCAD della tasca/staffa che alloggia i due servo DS3230 Pro del rotore az/el, in due varianti per il diametro del tubo boom su cui si monta:

- `rotore_boom60.scad` — variante per boom ~60 mm
- `rotore_boom90.scad` — variante per boom ~90 mm (versione più recente)

Si aprono e si esportano in STL con [OpenSCAD](https://openscad.org/).

## Crediti e codice di terze parti

Questo progetto è in gran parte scritto da zero, ma alcune parti si appoggiano al lavoro di altri progetti open source:

- **`OLR_Suite/icom705.h`** — la sequenza dei pacchetti per il collegamento WiFi all'IC-705 (sessioni UDP di controllo/CI-V/audio) è ripresa da **[CP705](https://github.com/hamrec/cp705)** di Dean KD3AN (licenza MIT, Copyright © 2025), a sua volta derivato da **kappanhang** (nonoo) e da **wfview**. Vedi [`THIRD_PARTY_LICENSES.md`](THIRD_PARTY_LICENSES.md).
- **`OLR_Suite/sgp4lite.h`** — implementazione compatta dell'algoritmo SGP4 (propagazione orbitale per satelliti "near-earth") basata sul paper di riferimento Vallado et al., *"Revisiting Spacetrack Report #3"* (2006), costanti WGS-72.
- **`firmware_rotore`** — usa la libreria **[ESP32Servo](https://github.com/madhephaestus/ESP32Servo)** di Kevin Harrington / madhephaestus (libreria esterna, non modificata e non inclusa nel repo: va installata dal Library Manager).
- **Fonti dati** (non codice): [WA7BNM Contest Calendar](https://www.contestcalendar.com), [POTA API](https://api.pota.app), [SOTA API](https://api2.sota.org.uk), [CelesTrak](https://celestrak.org), [AMSAT](https://www.amsat.org).
- Distribuzione dei `.bin` pensata per l'uso con **[M5Launcher](https://github.com/bmorcelli/M5Launcher)** (bmorcelli).

## Licenza

Repository privato. Le porzioni derivate da CP705 restano soggette alla licenza MIT originale (testo completo in [`THIRD_PARTY_LICENSES.md`](THIRD_PARTY_LICENSES.md)); il resto del codice è © IU1OLR, tutti i diritti riservati salvo diverso accordo.
