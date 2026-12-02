/*
 * comm_nodes_resq.c  –  ERSÄTTER modulen comm_nodes.c.o i Grupp K:s libcomm.a 0.7.0 (se comm_nodes_resq.h)
 *
 * ÄNDRING MOT K:s KOD (resQ, markerad):
 *   - Tabellen har plats för K-ID 1-32 (COMM_NODE_ID_MAX) i stället för 1-4.
 *   - K-ID 1-4: K:s fyra MAC-adresser, OFÖRÄNDRADE (utlästa byte för byte ur K:s NOD_MAC).
 *   - K-ID 5-22 och 32: resQ:s kort, från nodes_mac.h.
 *   - En post med bara nollor räknas som tom: den matchar ingen MAC och ger ingen peer.
 *   - comm_nodes_count() svarar 32 i stället för 4.
 * Allt annat i K:s bibliotek är orört. comm_api.h är oförändrad.
 */
#include <string.h>
#include "comm_api.h"
#include "comm_nodes_resq.h"

#ifdef ESP_PLATFORM
#include "esp_wifi.h"
#endif

/* ---- Kontroller vid kompilering av nodes_mac.h ---------------------------------------------- */
#define RESQ_NODE_MAC(kid, nod, a, b, c, d, e, f)                                                   \
    _Static_assert((kid) > 4 && (kid) <= COMM_NODE_ID_MAX, "K-ID 1-4 tillhor Grupp K, max 32");     \
    _Static_assert((nod) == 0 ? (kid) == COMM_NODE_ID_MAX : (kid) == (nod) + 4,                       \
                   "K-ID ska vara nod + 4 (bryggan: nod 0, K-ID 32)");
#include "nodes_mac.h"
#undef RESQ_NODE_MAC

/* Varje K-ID får bara stå en gång: en dubblett ger två enum-konstanter med samma namn. */
#define RESQ_NODE_MAC(kid, nod, a, b, c, d, e, f) RESQ_KID_ONCE_##kid,
enum resq_kid_once {
#include "nodes_mac.h"
    RESQ_KID_ONCE_END
};
#undef RESQ_NODE_MAC

/* ---- Tabellen, indexerad med K-ID - 1 (som K:s NOD_MAC) ------------------------------------- */
const uint8_t COMM_BROADCAST_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

#define RESQ_NODE_MAC(kid, nod, a, b, c, d, e, f) [(kid) - 1] = {a, b, c, d, e, f},
static const uint8_t NOD_MAC_RESQ[COMM_NODE_ID_MAX][6] = {
    /* Grupp K:s kort, oförändrade från libcomm.a 0.7.0. Får inte tas bort. */
    [0] = {0xEC, 0xC9, 0xFF, 0xFD, 0x4C, 0x30},   /* K-ID 1 */
    [1] = {0xEC, 0xC9, 0xFF, 0xFD, 0x51, 0x9C},   /* K-ID 2 */
    [2] = {0xEC, 0xC9, 0xFF, 0xFE, 0x51, 0x90},   /* K-ID 3 */
    [3] = {0xEC, 0xC9, 0xFF, 0xFE, 0xC9, 0x5C},   /* K-ID 4, gateway */
    /* resQ */
#include "nodes_mac.h"
};
#undef RESQ_NODE_MAC

static bool tom(const uint8_t *mac) {
    for (int i = 0; i < 6; i++) {
        if (mac[i] != 0) return false;
    }
    return true;
}

uint8_t comm_nodes_count(void) {
    return COMM_NODE_ID_MAX;
}

bool comm_nodes_mac_for_id(uint8_t id, uint8_t mac_out[6]) {
    if (id < COMM_NODE_ID_MIN || id > COMM_NODE_ID_MAX || mac_out == NULL) return false;
    const uint8_t *mac = NOD_MAC_RESQ[id - 1];
    if (tom(mac)) return false;
    memcpy(mac_out, mac, 6);
    return true;
}

uint8_t comm_nodes_id_for_mac(const uint8_t mac[6]) {
    if (mac == NULL || tom(mac)) return 0;
    for (int i = 0; i < COMM_NODE_ID_MAX; i++) {
        if (!tom(NOD_MAC_RESQ[i]) && memcmp(NOD_MAC_RESQ[i], mac, 6) == 0) return (uint8_t)(i + 1);
    }
    return 0;
}

uint8_t comm_nodes_id_for_own_mac(void) {
#ifdef ESP_PLATFORM
    uint8_t mac[6] = {0};
    if (esp_wifi_get_mac(WIFI_IF_STA, mac) != ESP_OK) return 0;
    return comm_nodes_id_for_mac(mac);
#else
    return 0;   /* datortester: ingen radio */
#endif
}
