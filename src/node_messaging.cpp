#include <Arduino.h>
#include <stdint.h>
#include <limits.h>

#include "node_messaging.h"
//#include "comm_api.h"
#include "comm_ids.h"

// --------------------------------------------------
// MEDDELANDETYPER
// --------------------------------------------------

static constexpr uint8_t EMPTY_STATUS_TYPE   = 2;
static constexpr uint8_t NODE_STATUS_TYPE    = 3;
static constexpr uint8_t PASSAGE_STATUS_TYPE = 4;

// Status för EMPTY_STATUS
static constexpr uint8_t STATUS_UNKNOWN   = 0;
static constexpr uint8_t STATUS_EMPTY     = 1;
static constexpr uint8_t STATUS_OCCUPIED  = 2;

// Status för NODE_STATUS
static constexpr uint8_t NODE_ACTIVE = 1;
static constexpr uint8_t NODE_ERROR  = 0;

// Skicka status var 30:e sekund
static constexpr uint32_t STATUS_INTERVAL_MS = 30000;

// Försök skicka igen efter 1 sekund om sändningen misslyckas
static constexpr uint32_t RETRY_INTERVAL_MS = 1000;

// --------------------------------------------------
// LAGRING AV ANDRA NODERS STATUS
// --------------------------------------------------

struct RemoteNodeStatus {
    uint8_t emptyStatus = STATUS_UNKNOWN;
    uint16_t passageCount = 0;
    uint8_t nodeStatus = NODE_ACTIVE;

    bool hasEmptyStatus = false;
    bool hasPassageStatus = false;
    bool hasNodeStatus = false;
};

// ResQ-noderna har ID 1 till RESQ_MAX_NODE.
// Index 0 används inte.
static RemoteNodeStatus remoteNodes[RESQ_MAX_NODE + 1];

// --------------------------------------------------
// HJÄLPFUNKTION FÖR SÄNDNING
// --------------------------------------------------

static bool sendStatus(uint8_t destination,
                       uint8_t type,
                       const uint8_t *data,
                       uint8_t len)
{
    return comm_send(destination, type, data, len) == COMM_OK;
}

// --------------------------------------------------
// EMPTY_STATUS
// 1 byte:
// 0 = UNKNOWN
// 1 = EMPTY
// 2 = OCCUPIED
// --------------------------------------------------

void NodeMessaging::updateEmptyStatus(
    bool sensorReady,
    bool present,
    uint32_t now)
{
    static uint8_t lastStatus = 255;

    static uint32_t lastPeerAttempt = 0;
    static uint32_t lastServerAttempt = 0;

    static bool peerAttempted = false;
    static bool serverAttempted = false;

    uint8_t status = STATUS_UNKNOWN;

    if (sensorReady) {
        status = present ? STATUS_OCCUPIED : STATUS_EMPTY;
    }

    bool changed = (status != lastStatus);

    bool sendPeers =
        changed ||
        !peerAttempted ||
        (uint32_t)(now - lastPeerAttempt) >= STATUS_INTERVAL_MS;

    bool sendServer =
        changed ||
        !serverAttempted ||
        (uint32_t)(now - lastServerAttempt) >= STATUS_INTERVAL_MS;

    uint8_t payload[1] = { status };

    if (sendPeers &&
        (!peerAttempted ||
         (uint32_t)(now - lastPeerAttempt) >= RETRY_INTERVAL_MS)) {

        if (sendStatus(COMM_NODE_BROADCAST,
                       EMPTY_STATUS_TYPE,
                       payload,
                       sizeof(payload))) {
            peerAttempted = true;
            lastPeerAttempt = now;
        }
    }

    if (sendServer &&
        (!serverAttempted ||
         (uint32_t)(now - lastServerAttempt) >= RETRY_INTERVAL_MS)) {

        if (sendStatus(COMM_NODE_SERVER,
                       EMPTY_STATUS_TYPE,
                       payload,
                       sizeof(payload))) {
            serverAttempted = true;
            lastServerAttempt = now;
        }
    }

    lastStatus = status;
}

// --------------------------------------------------
// PASSAGE_STATUS
// 2 bytes: uint16_t personantal (little-endian)
// --------------------------------------------------

void NodeMessaging::updatePassageStatus(
    int32_t currentOccupancy,
    uint32_t now)
{
    static uint16_t lastCount = UINT16_MAX;

    static uint32_t lastPeerAttempt = 0;
    static uint32_t lastServerAttempt = 0;

    static bool peerAttempted = false;
    static bool serverAttempted = false;

    if (currentOccupancy < 0) {
        currentOccupancy = 0;
    }

    if (currentOccupancy > UINT16_MAX) {
        currentOccupancy = UINT16_MAX;
    }

    uint16_t count = static_cast<uint16_t>(currentOccupancy);

    bool changed = (count != lastCount);

    bool sendPeers =
        changed ||
        !peerAttempted ||
        (uint32_t)(now - lastPeerAttempt) >= STATUS_INTERVAL_MS;

    bool sendServer =
        changed ||
        !serverAttempted ||
        (uint32_t)(now - lastServerAttempt) >= STATUS_INTERVAL_MS;

    uint8_t payload[2] = {
        static_cast<uint8_t>(count & 0xFF),
        static_cast<uint8_t>((count >> 8) & 0xFF)
    };

    if (sendPeers &&
        (!peerAttempted ||
         (uint32_t)(now - lastPeerAttempt) >= RETRY_INTERVAL_MS)) {

        if (sendStatus(COMM_NODE_BROADCAST,
                       PASSAGE_STATUS_TYPE,
                       payload,
                       sizeof(payload))) {
            peerAttempted = true;
            lastPeerAttempt = now;
        }
    }

    if (sendServer &&
        (!serverAttempted ||
         (uint32_t)(now - lastServerAttempt) >= RETRY_INTERVAL_MS)) {

        if (sendStatus(COMM_NODE_SERVER,
                       PASSAGE_STATUS_TYPE,
                       payload,
                       sizeof(payload))) {
            serverAttempted = true;
            lastServerAttempt = now;
        }
    }

    lastCount = count;
}

// --------------------------------------------------
// NODE_STATUS
// 1 byte:
// 0 = ERROR
// 1 = ACTIVE
// --------------------------------------------------

void NodeMessaging::updateNodeStatus(bool isError, uint32_t now)
{
    static uint8_t lastStatus = 255;

    static uint32_t lastPeerAttempt = 0;
    static uint32_t lastServerAttempt = 0;

    static bool peerAttempted = false;
    static bool serverAttempted = false;

    uint8_t status = isError ? NODE_ERROR : NODE_ACTIVE;

    bool changed = (status != lastStatus);

    bool sendPeers =
        changed ||
        !peerAttempted ||
        (uint32_t)(now - lastPeerAttempt) >= STATUS_INTERVAL_MS;

    bool sendServer =
        changed ||
        !serverAttempted ||
        (uint32_t)(now - lastServerAttempt) >= STATUS_INTERVAL_MS;

    uint8_t payload[1] = { status };

    if (sendPeers &&
        (!peerAttempted ||
         (uint32_t)(now - lastPeerAttempt) >= RETRY_INTERVAL_MS)) {

        if (sendStatus(COMM_NODE_BROADCAST,
                       NODE_STATUS_TYPE,
                       payload,
                       sizeof(payload))) {
            peerAttempted = true;
            lastPeerAttempt = now;
        }
    }

    if (sendServer &&
        (!serverAttempted ||
         (uint32_t)(now - lastServerAttempt) >= RETRY_INTERVAL_MS)) {

        if (sendStatus(COMM_NODE_SERVER,
                       NODE_STATUS_TYPE,
                       payload,
                       sizeof(payload))) {
            serverAttempted = true;
            lastServerAttempt = now;
        }
    }

    lastStatus = status;
}

// --------------------------------------------------
// MOTTAGNING AV MEDDELANDEN
// --------------------------------------------------

void NodeMessaging::onMessageReceived(
    uint8_t srcId,
    uint8_t msgType,
    const uint8_t *data,
    uint8_t len)
{
    if (data == nullptr) {
        return;
    }

    // Grupp K-ID konverteras till ResQ-ID
    uint8_t nodeId = resq_node_for_comm_id(srcId);

    // Ignorera gateway och okända noder
    if (nodeId == 0 || nodeId > RESQ_MAX_NODE) {
        return;
    }

    switch (msgType) {

        case EMPTY_STATUS_TYPE:
            if (len != 1 || data[0] > STATUS_OCCUPIED) {
                return;
            }

            handleEmptyStatus(nodeId, data[0]);
            break;

        case NODE_STATUS_TYPE:
            if (len != 1 || data[0] > NODE_ACTIVE) {
                return;
            }

            handleNodeStatus(nodeId, data[0]);
            break;

        case PASSAGE_STATUS_TYPE:
            if (len != 2) {
                return;
            }

            {
                uint16_t count =
                    static_cast<uint16_t>(data[0]) |
                    (static_cast<uint16_t>(data[1]) << 8);

                handlePassageStatus(nodeId, count);
            }
            break;

        default:
            break;
    }
}

// --------------------------------------------------
// LAGRA EMPTY_STATUS
// --------------------------------------------------

void NodeMessaging::handleEmptyStatus(uint8_t nodeId, uint8_t status)
{
    remoteNodes[nodeId].emptyStatus = status;
    remoteNodes[nodeId].hasEmptyStatus = true;
}

// --------------------------------------------------
// LAGRA PASSAGE_STATUS
// --------------------------------------------------

void NodeMessaging::handlePassageStatus(uint8_t nodeId, uint16_t count)
{
    remoteNodes[nodeId].passageCount = count;
    remoteNodes[nodeId].hasPassageStatus = true;
}

// --------------------------------------------------
// LAGRA NODE_STATUS
// --------------------------------------------------

void NodeMessaging::handleNodeStatus(uint8_t nodeId, uint8_t status)
{
    remoteNodes[nodeId].nodeStatus = status;
    remoteNodes[nodeId].hasNodeStatus = true;
}