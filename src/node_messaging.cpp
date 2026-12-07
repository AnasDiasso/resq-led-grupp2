#include <Arduino.h>
#include <string.h>
#include "node_messaging.h"
#include "comm_ids.h"

static const uint8_t STATUS_UNKNOWN  = 0;   // RESQ_MSG_EMPTY_STATUS
static const uint8_t STATUS_EMPTY    = 1;
static const uint8_t STATUS_OCCUPIED = 2;

static const uint8_t NODE_ERROR  = 0;       // RESQ_MSG_NODE_STATUS
static const uint8_t NODE_ACTIVE = 1;

static const uint32_t STATUS_INTERVAL_MS = 30000;   // skicka igen även utan ändring
static const uint32_t RETRY_INTERVAL_MS  = 1000;    // nytt försök efter misslyckad sändning

// Andra noders status. Index 0 används inte.
static NodeMessaging::RemoteNodeStatus remoteNodes[RESQ_MAX_NODE + 1];

static bool elapsed(uint32_t now, uint32_t since, uint32_t ms) { return (uint32_t)(now - since) >= ms; }

// Utskrift i seriemonitorn, t.ex. "MSG TX NODE_STATUS aktiv -> alla" och "MSG RX nod 8 EMPTY_STATUS tomt".
// Prefixet MSG läses inte av simulatorn (sim/server.py läser EVT-raderna).
static void printStatus(uint8_t msgType, const uint8_t *data, uint8_t len) {
    switch (msgType) {
        case RESQ_MSG_NODE_STATUS:
            Serial.print("NODE_STATUS ");
            Serial.print(len == 1 && data[0] == NODE_ERROR ? "fel" : "aktiv");
            break;
        case RESQ_MSG_EMPTY_STATUS:
            Serial.print("EMPTY_STATUS ");
            Serial.print(len != 1 ? "?" : data[0] == STATUS_EMPTY ? "tomt" : data[0] == STATUS_OCCUPIED ? "upptaget" : "okant");
            break;
        case RESQ_MSG_PASSAGE_STATUS:
            Serial.print("PASSAGE_STATUS ");
            Serial.print(len == 2 ? (int)(data[0] | (data[1] << 8)) : -1);
            break;
        default:
            Serial.print("typ ");
            Serial.print((int)msgType);
    }
}

static void printTx(uint8_t msgType, const uint8_t *data, uint8_t len, bool toServer, bool ok) {
    Serial.print("MSG TX ");
    printStatus(msgType, data, len);
    Serial.print(toServer ? " -> server" : " -> alla");
    Serial.println(ok ? "" : " MISSLYCKADES (nytt forsok varje sekund, skrivs inte ut igen)");
}

void NodeMessaging::publish(Outbox &box, uint8_t msgType, const uint8_t *data, uint8_t len, bool toServer,
                            uint32_t now) {
    if (!radio) return;
    bool changed = !box.sent || box.len != len || memcmp(box.data, data, len) != 0;
    if (!changed && !elapsed(now, box.sentAt, STATUS_INTERVAL_MS)) return;
    if (box.failed && !elapsed(now, box.triedAt, RETRY_INTERVAL_MS)) return;
    if (anySent && !elapsed(now, lastTxAt, SEND_GAP_MS)) return;   // nästa varv, när det gått 20 ms

    anySent = true;
    lastTxAt = now;
    box.triedAt = now;
    bool wasFailing = box.failed;
    box.failed = !radio->sendStatus(msgType, data, len, toServer);
    if (box.failed) {                // ändringen ligger kvar och skickas vid nästa försök
        if (!wasFailing) printTx(msgType, data, len, toServer, false);
        return;
    }
    printTx(msgType, data, len, toServer, true);
    box.sent = true;
    memcpy(box.data, data, len);
    box.len = len;
    box.sentAt = now;
}

void NodeMessaging::updateEmptyStatus(bool sensorReady, bool present, uint32_t now) {
    uint8_t status = STATUS_UNKNOWN;
    if (sensorReady) status = present ? STATUS_OCCUPIED : STATUS_EMPTY;
    publish(emptyPeers, RESQ_MSG_EMPTY_STATUS, &status, 1, false, now);
    publish(emptyServer, RESQ_MSG_EMPTY_STATUS, &status, 1, true, now);
}

void NodeMessaging::updatePassageStatus(int32_t currentOccupancy, uint32_t now) {
    if (currentOccupancy < 0) currentOccupancy = 0;
    if (currentOccupancy > 0xFFFF) currentOccupancy = 0xFFFF;
    uint16_t count = (uint16_t)currentOccupancy;
    uint8_t payload[2] = { (uint8_t)(count & 0xFF), (uint8_t)(count >> 8) };
    publish(passagePeers, RESQ_MSG_PASSAGE_STATUS, payload, 2, false, now);
    publish(passageServer, RESQ_MSG_PASSAGE_STATUS, payload, 2, true, now);
}

void NodeMessaging::updateNodeStatus(bool isError, uint32_t now) {
    uint8_t status = isError ? NODE_ERROR : NODE_ACTIVE;
    publish(nodePeers, RESQ_MSG_NODE_STATUS, &status, 1, false, now);
    publish(nodeServer, RESQ_MSG_NODE_STATUS, &status, 1, true, now);
}

void NodeMessaging::onMessageReceived(uint8_t srcId, uint8_t msgType, const uint8_t *data, uint8_t len) {
    if (data == nullptr) return;
    uint8_t node = resq_node_for_comm_id(srcId);     // K-ID -> nodnummer. 0 = K:s kort eller bryggan
    if (node == 0) return;
    RemoteNodeStatus &r = remoteNodes[node];
    Serial.print("MSG RX nod ");
    Serial.print((int)node);
    Serial.print(" ");
    printStatus(msgType, data, len);
    Serial.println();

    switch (msgType) {
        case RESQ_MSG_EMPTY_STATUS:
            if (len != 1 || data[0] > STATUS_OCCUPIED) return;
            r.emptyStatus = data[0];
            r.hasEmptyStatus = true;
            break;
        case RESQ_MSG_NODE_STATUS:
            if (len != 1 || data[0] > NODE_ACTIVE) return;
            r.nodeStatus = data[0];
            r.hasNodeStatus = true;
            break;
        case RESQ_MSG_PASSAGE_STATUS:
            if (len != 2) return;
            r.passageCount = (uint16_t)(data[0] | (data[1] << 8));
            r.hasPassageStatus = true;
            break;
        default:
            break;
    }
}

const NodeMessaging::RemoteNodeStatus *NodeMessaging::remote(uint8_t node) {
    return (node >= 1 && node <= RESQ_MAX_NODE) ? &remoteNodes[node] : nullptr;
}
