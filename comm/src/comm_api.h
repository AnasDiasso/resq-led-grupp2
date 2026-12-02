/*
 * comm_api.h  –  Kommunikationsgränssnitt för DA298A Grupp 2
 *
 * Ansvarig:  Grupp K (Hassan Alzoubi, Mhdali Zaghmout)
 * Används av: Grupp G
 * Version:   API 0.3, bibliotek 0.7.0 (2026-11-30) – de sex funktionerna
 *            enligt specifikationen, nod-ID 1–32 (ärende Ä-006).
 *            Nytt i 0.7.0: comm_send(COMM_NODE_SERVER, …) fungerar. Paketet
 *            går via kedjan till gateway-noden (nod-ID 4) och vidare till
 *            servern. Funktionerna är oförändrade.
 *
 * Grupp G inkluderar BARA denna fil. Allt annat (ESP-NOW, MAC-adresser,
 * ACK, keep-alive, routing, gateway) sköts internt av Grupp K.
 *
 * Så här används API:t i en Arduino-sketch:
 *
 *   #include "comm_api.h"
 *
 *   void ta_emot(uint8_t src_id, uint8_t msg_type,
 *                const uint8_t *data, uint8_t len) {
 *       // Hantera meddelandet här. Kopiera datan om den behövs senare,
 *       // pekaren gäller bara under anropet.
 *   }
 *
 *   void nodstatus(uint8_t node_id, bool is_alive) {
 *       // is_alive == false: noden har tappats. true: den är tillbaka.
 *   }
 *
 *   void setup() {
 *       comm_init(1);                          // denna nod har ID 1
 *       comm_register_rx_callback(ta_emot);
 *       comm_register_status_callback(nodstatus);
 *   }
 *
 *   void loop() {
 *       comm_update();                         // MÅSTE anropas ofta
 *       // ... egen kod, utan långa delay() ...
 *   }
 */

#ifndef COMM_API_H
#define COMM_API_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {   /* gör att filen fungerar både från .ino (C++) och .c */
#endif

/* ------------------------------------------------------------------ */
/* Adresser (nod-ID)                                                   */
/* ------------------------------------------------------------------ */

#define COMM_NODE_SERVER     0    /* Servern. Paketet går via gateway-noden. */
#define COMM_NODE_BROADCAST  255  /* Alla noder. Skickas UTAN ACK, ingen garanti. */
#define COMM_NODE_ID_MIN     1    /* Vanliga noder har ID 1 ... 32.          */
#define COMM_NODE_ID_MAX     32   /* Räcker för klassens 18 noder + gateway. */

/* ------------------------------------------------------------------ */
/* Meddelandetyper                                                     */
/* ------------------------------------------------------------------ */

/*
 * Grupp G väljer egna meddelandetyper inom intervallet nedan och
 * anmäler dem i ärende Ä-001, så att de kommer in i specifikationen.
 * Värden utanför intervallet används internt av Grupp K och avvisas
 * av comm_send().
 */
#define COMM_MSG_APP_FIRST   1
#define COMM_MSG_APP_LAST    127

/* Största mängd data (byte) som får skickas i ett meddelande.
 * ESP-NOW tillåter 250 byte per paket; resten går till K:s pakethuvud. */
#define COMM_MAX_DATA_LEN    240

/* ------------------------------------------------------------------ */
/* Returvärden                                                         */
/* ------------------------------------------------------------------ */

#define COMM_OK                 0
#define COMM_ERR_INVALID_ARG   -1  /* fel nod-ID, meddelandetyp eller längd */
#define COMM_ERR_QUEUE_FULL    -2  /* för många meddelanden väntar på ACK   */
#define COMM_ERR_INIT          -3  /* ESP-NOW startade inte / comm_init saknas */

/* ------------------------------------------------------------------ */
/* Callback-typer (funktioner som Grupp G skriver)                     */
/* ------------------------------------------------------------------ */

/* Anropas när ett applikationsmeddelande har tagits emot.
 * data pekar på en intern buffert som bara gäller under anropet. */
typedef void (*comm_rx_cb_t)(uint8_t src_id, uint8_t msg_type,
                             const uint8_t *data, uint8_t len);

/* Anropas när en nod tappas (is_alive = false) eller kommer tillbaka (true). */
typedef void (*comm_status_cb_t)(uint8_t node_id, bool is_alive);


/* ------------------------------------------------------------------ */
/* Funktioner                                                          */
/* ------------------------------------------------------------------ */

/* Startar kommunikationen och sätter denna nods ID.
 * Anropas en gång i setup().
 * Returnerar COMM_OK, COMM_ERR_INVALID_ARG eller COMM_ERR_INIT. */
int comm_init(uint8_t my_node_id);

/* Lägger ett meddelande i sändkön till nod dest_id
 * (eller COMM_NODE_SERVER / COMM_NODE_BROADCAST).
 * Funktionen väntar INTE på ACK. COMM_OK betyder att meddelandet är
 * köat; om leveransen sedan misslyckas räknas det i stats.failed.
 * Returnerar COMM_OK, COMM_ERR_INVALID_ARG, COMM_ERR_QUEUE_FULL eller
 * COMM_ERR_INIT. */
int comm_send(uint8_t dest_id, uint8_t msg_type,
              const uint8_t *data, uint8_t len);


/* Registrerar G:s funktion för mottagna meddelanden. NULL stänger av. */
void comm_register_rx_callback(comm_rx_cb_t cb);

/* Registrerar G:s funktion för nodstatus. NULL stänger av. */
void comm_register_status_callback(comm_status_cb_t cb);

/* Hämtar statistik sedan comm_init(). Gäller meddelanden till en
 * enskild nod (med ACK), inte broadcast.
 *   *sent   = meddelanden som G har skickat med comm_send()
 *   *acked  = av dessa: kvitterade (levererade)
 *   *failed = av dessa: gav upp efter alla återsändningar
 * En pekare som är NULL hoppas över. */
void comm_get_stats(uint32_t *sent, uint32_t *acked, uint32_t *failed);

/* Sköter allt som ska ske i bakgrunden: återsändningar, keep-alive,
 * vidarebefordran och leverans av mottagna meddelanden.
 * Anropas i varje varv av loop(). Alla callbacks ovan anropas härifrån,
 * alltså i G:s egen loop och aldrig samtidigt som G:s övriga kod. */
void comm_update(void);

#ifdef __cplusplus
}
#endif

#endif /* COMM_API_H */
