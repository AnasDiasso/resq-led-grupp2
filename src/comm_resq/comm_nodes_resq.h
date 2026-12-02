/*
 * comm_nodes_resq.h  –  resQ:s ersättning för modulen comm_nodes i Grupp K:s libcomm.a 0.7.0
 *
 * K:s bibliotek levereras förkompilerat. Dess MAC-tabell (NOD_MAC) har bara K:s fyra kort, och
 * comm_update() slänger varje paket från en MAC som inte finns i tabellen. comm_nodes_resq.c
 * definierar därför samma fem symboler som K:s comm_nodes.c.o. Länkaren hämtar då aldrig K:s modul
 * ur arkivet, och resten av K:s kod (core, routing, reliable, keepalive, wifi) används oförändrad.
 *
 * Signaturerna är utlästa ur libcomm.a (objdump), eftersom K:s comm_internal.h inte ingår i leveransen.
 * Byter K version av libcomm.a måste det här kontrolleras igen (se docs/comm_k_integration.md).
 */
#ifndef COMM_NODES_RESQ_H
#define COMM_NODES_RESQ_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

extern const uint8_t COMM_BROADCAST_MAC[6];

uint8_t comm_nodes_count(void);                                   /* högsta K-ID i tabellen (32) */
bool    comm_nodes_mac_for_id(uint8_t id, uint8_t mac_out[6]);    /* false = ID saknar MAC */
uint8_t comm_nodes_id_for_mac(const uint8_t mac[6]);              /* 0 = okänd MAC */
uint8_t comm_nodes_id_for_own_mac(void);                          /* K-ID för det här kortet, 0 = finns inte i tabellen */

#ifdef __cplusplus
}
#endif

#endif
