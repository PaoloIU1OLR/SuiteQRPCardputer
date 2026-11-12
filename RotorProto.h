// RotorProto.h - protocollo ESP-NOW tra Cardputer (OLR Suite) e la ESP32 del rotore az/el
// Indipendente dal protocollo della Loop (OLR_LoopProto.h): MAC, pairing e canale separati,
// cosi' Loop e Rotore si possono agganciare/sganciare uno senza toccare l'altro.
// Lo stesso identico file va incluso sia nel firmware del Cardputer sia in quello del rotore.
//
// Filosofia: il rotore e' "muto". Tutta l'astronomia (satellite -> az/el), la calibrazione
// (centro azimut scelto per il passaggio) e l'eventuale "flip" (quando l'azimut richiesto
// esce dai 270 gradi del servo) si calcolano sul Cardputer. Il rotore riceve solo due angoli
// servo gia' pronti (0..2700 decimi di grado) e li esegue.
#pragma once
#include <stdint.h>

#define ROTOR_MAGIC   0xBD     // diverso da LOOP_MAGIC (0xBC): stesso canale ESP-NOW, pacchetti distinguibili
#define ROTOR_PROTO   1

// Comandi (RotorCmd.type)
enum : uint8_t {
    RCMD_PAIR      = 1,   // abbinamento (inviare in broadcast FF:FF:FF:FF:FF:FF)
    RCMD_GOTO      = 2,   // az/el = angolo SERVO in decimi di grado (0..2700), non azimut compass
    RCMD_PARK      = 3,   // vai al centro (1350 = 135.0 gradi) e spegni i PWM: posizione di riferimento fisica
    RCMD_GET       = 4,   // chiede solo lo stato
    RCMD_STOP      = 5    // ferma dove si trova adesso
};

// Risposte (RotorStatus.type)
#define RRSP_STATUS   0xA2

// Flag in RotorStatus.flags
#define RFLAG_PAIRED   0x01
#define RFLAG_PARKED   0x02

struct __attribute__((packed)) RotorCmd {
    uint8_t  magic;      // ROTOR_MAGIC
    uint8_t  type;       // RCMD_*
    uint8_t  proto;      // ROTOR_PROTO
    uint8_t  _pad;
    int16_t  az;         // angolo servo AZ, decimi di grado (0..2700)
    int16_t  el;         // angolo servo EL, decimi di grado (0..2700)
    uint32_t seq;
};  // 12 byte

struct __attribute__((packed)) RotorStatus {
    uint8_t  magic;      // ROTOR_MAGIC
    uint8_t  type;       // RRSP_STATUS
    uint8_t  proto;
    uint8_t  flags;      // RFLAG_*
    int16_t  az;         // ultimo angolo servo AZ comandato
    int16_t  el;         // ultimo angolo servo EL comandato
    uint16_t fwVersion;  // es. 100 = v1.00
    uint32_t lastSeq;    // ultimo seq eseguito (conferma comando)
};  // 16 byte
