// Bryggnod (K-ID 32): kopplar sim/server.py (USB, 115200) till Grupp K:s radionät.
// Ingen NodeController, inga lampor, ingen HMAC-kontroll (simulatorn kontrollerar). Protokollet: bridge_proto.h.
// Byggs med:  pio run -e bridge -t upload
#include <Arduino.h>
#include <WiFi.h>
#include "comm_api.h"
#include "comm_ids.h"
#include "comm_resq/comm_nodes_resq.h"
#include "bridge_proto.h"

static const int REPEATS = 3;                 // broadcast har ingen ACK: tre kopior, som noderna
static const uint32_t REPEAT_GAP_MS = 15;

struct Pending {
    uint8_t pkt[BRIDGE_PKT_LEN];
    uint8_t left = 0;
    uint32_t due = 0;
};
static Pending pending[8];
static BridgeLineBuffer lineBuf;
static bool started = false;

static bool timeReached(uint32_t now, uint32_t target) { return (int32_t)(now - target) >= 0; }

static int sendOnce(const uint8_t *pkt) {
    return comm_send(COMM_NODE_BROADCAST, RESQ_MSG_ALARM, pkt, (uint8_t)BRIDGE_PKT_LEN);
}

// K:s callbacks körs från comm_update() i loop(), så Serial används aldrig från två trådar samtidigt.
static void onRx(uint8_t src, uint8_t type, const uint8_t *data, uint8_t len) {
    char line[BRIDGE_LINE_MAX];
    if (type == RESQ_MSG_HELLO) {                                   // "jag lever": visas som uppkopplad
        if (bridge_format_hello(src, line, sizeof line)) Serial.println(line);
        return;
    }
    if (type == RESQ_MSG_EMPTY_STATUS || type == RESQ_MSG_NODE_STATUS || type == RESQ_MSG_PASSAGE_STATUS) {
        if (bridge_format_status(src, type, data, len, line, sizeof line)) Serial.println(line);
        return;
    }
    if (type != RESQ_MSG_ALARM || len != BRIDGE_PKT_LEN) return;   // bara våra larmpaket
    if (bridge_format_rx(src, data, len, line, sizeof line)) Serial.println(line);
}

static void onStatus(uint8_t id, bool alive) {
    Serial.print("LINK ");
    Serial.print((int)id);
    Serial.println(alive ? " up" : " down");
}

static void printReady() {
    Serial.print("BRIDGE READY ");
    Serial.print((int)RESQ_COMM_BRIDGE_ID);
    Serial.print(" MAC ");
    Serial.println(WiFi.macAddress());
}

static void handleLine(const char *line) {
    if (line[0] == '\0') return;
    if (strcmp(line, "h") == 0) { printReady(); return; }
    if (!started) { Serial.println("ERR comm_init misslyckades"); return; }
    uint8_t pkt[BRIDGE_PKT_LEN];
    const char *err = bridge_parse_tx(line, pkt);
    if (err) {
        Serial.print("ERR ");
        Serial.println(err);
        return;
    }
    int rc = sendOnce(pkt);
    if (rc != COMM_OK) {
        Serial.print("ERR comm_send ");
        Serial.println(rc);
        return;
    }
    for (Pending &p : pending) {
        if (p.left == 0) {
            memcpy(p.pkt, pkt, sizeof pkt);
            p.left = REPEATS - 1;
            p.due = millis() + REPEAT_GAP_MS;
            break;
        }
    }
    Serial.println("TXOK");
}

void setup() {
    Serial.begin(115200);
    delay(300);
    int rc = comm_init(RESQ_COMM_BRIDGE_ID);
    started = (rc == COMM_OK);
    if (!started) {
        Serial.print("ERR comm_init ");
        Serial.println(rc);
        return;
    }
    comm_register_rx_callback(onRx);
    comm_register_status_callback(onStatus);
    printReady();
    if (comm_nodes_id_for_own_mac() != RESQ_COMM_BRIDGE_ID) {
        Serial.println("VARNING: bryggans MAC star inte pa K-ID 32 i src/comm_resq/nodes_mac.h. Noderna slanger det den skickar.");
    }
}

void loop() {
    comm_update();                                 // i varje varv, inga långa delay()
    uint32_t now = millis();
    for (Pending &p : pending) {
        if (p.left > 0 && timeReached(now, p.due)) {
            sendOnce(p.pkt);
            p.left--;
            p.due = now + REPEAT_GAP_MS;
        }
    }
    while (Serial.available() > 0) {
        if (lineBuf.push((char)Serial.read())) {
            if (lineBuf.overflowed()) Serial.println("ERR for lang rad");
            else handleLine(lineBuf.line());
        }
    }
}
