#pragma once
// Låtsas-version av Grupp K:s comm_api.h för datortester. Samma sex funktioner och samma regler:
// callbacks körs bara från comm_update(), broadcast får ingen ACK, typ 1-127, max 240 byte.
// comm_send() lägger meddelandet i en "luft"-kö. comm_update() levererar kön till rx-callbacken
// (loopback), så att det en nod skickar kommer tillbaka till samma nod, som om en annan nod hade hört det.
#include <stdint.h>
#include <vector>
#include "comm_api.h"

struct FakeCommMsg {
    uint8_t src;
    uint8_t dest;
    uint8_t type;
    std::vector<uint8_t> data;
};

extern std::vector<FakeCommMsg> g_commSent;    // allt som comm_send har tagit emot (för kontroller)
extern bool g_commLoopback;                    // true: comm_update levererar g_commSent-kön till rx-callbacken
extern int  g_commSendResult;                  // svar från comm_send (COMM_OK, eller ett fel att testa)
extern int  g_commUpdates;                     // antal anrop av comm_update
extern bool g_commInCallback;                  // sant medan en callback körs (kontroll av att den körs från comm_update)
extern std::vector<uint32_t> g_randomQueue;    // nästa värden från esp_random (sedan en enkel räknare)

void fake_comm_reset();
// Lägger ett meddelande i luften, som om nod src hade skickat det. Levereras vid nästa comm_update().
void fake_comm_inject(uint8_t src, uint8_t type, const uint8_t *data, uint8_t len);
// Rapporterar nodstatus vid nästa comm_update(), som K:s keep-alive.
void fake_comm_status(uint8_t node, bool alive);
uint8_t fake_comm_my_id();
