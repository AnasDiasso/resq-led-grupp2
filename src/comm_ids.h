#pragma once
// Hur resQ:s noder och meddelanden heter i Grupp K:s radionät (comm 0.7.0, API 0.3).
//
// Två olika nummer:
//   nod   nodens nummer i topology.json (1-18). Används av NodeController, route.cpp, lamporna och som
//         avsändare i det signerade larmpaketet. Ändras inte.
//   K-ID  kortets adress i K:s nät, det som ges till comm_init(). K-ID 1-4 är K:s egna kort (4 = gateway),
//         så våra noder får nod + 4 (5-22). Bryggnoden har 32.
#include <stdint.h>

#define RESQ_COMM_ID_OFFSET   4     // K-ID = nod + 4
#define RESQ_COMM_BRIDGE_ID   32    // bryggnoden mot simulatorn (COMM_NODE_ID_MAX)
#define RESQ_MAX_NODE         (RESQ_COMM_BRIDGE_ID - RESQ_COMM_ID_OFFSET - 1)   // 27: högsta nod som får ett eget K-ID

// Meddelandetyp för larmpaketet (14 byte, AlarmPacket). Måste ligga i 1-127.
// ANMÄLS TILL GRUPP K I ÄRENDE Ä-001 (se docs/arende_grupp_k.md) innan det används i det gemensamma nätet.
#define RESQ_MSG_ALARM        16

// "Jag lever": 1 byte (nodnumret) som broadcast var RESQ_HELLO_MS. Används bara för att visa vilka kort
// som är uppkopplade (bryggan -> simulatorn), eftersom K:s statuscallback inte säger till när en nod
// hörs första gången. Inte signerat: det styr inga larm eller lampor. ANMÄLS TILL GRUPP K (Ä-001).
#define RESQ_MSG_HELLO        17
#define RESQ_HELLO_MS         2000

// Statusmeddelanden (node_messaging.cpp). Skickas som broadcast till de andra noderna och till servern
// (COMM_NODE_SERVER, via K:s gateway). Inte signerade: de styr inga larm eller lampor. ANMÄLS TILL GRUPP K (Ä-001).
#define RESQ_MSG_EMPTY_STATUS    2   // 1 byte: 0 = okänt (sensorn inte redo), 1 = tomt, 2 = någon är där
#define RESQ_MSG_NODE_STATUS     3   // 1 byte: 0 = fel (ERROR), 1 = aktiv
#define RESQ_MSG_PASSAGE_STATUS  4   // 2 byte: antal personer, uint16 little-endian

static inline uint8_t resq_comm_id_for_node(uint8_t node) {
    return (node >= 1 && node <= RESQ_MAX_NODE) ? (uint8_t)(node + RESQ_COMM_ID_OFFSET) : 0;
}

static inline uint8_t resq_node_for_comm_id(uint8_t commId) {   // 0 = inte en av våra noder (K:s kort eller bryggan)
    return (commId > RESQ_COMM_ID_OFFSET && commId < RESQ_COMM_BRIDGE_ID) ? (uint8_t)(commId - RESQ_COMM_ID_OFFSET) : 0;
}
