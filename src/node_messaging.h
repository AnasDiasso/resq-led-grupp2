#pragma once

#include <stdint.h>

class NodeMessaging {
public:
    // Skicka status från den egna noden
    void updateEmptyStatus(bool sensorReady, bool present, uint32_t now);
    void updatePassageStatus(int32_t currentOccupancy, uint32_t now);
    void updateNodeStatus(bool isError, uint32_t now);

    // Ta emot status från andra noder
    static void onMessageReceived(
        uint8_t srcId,
        uint8_t msgType,
        const uint8_t *data,
        uint8_t len
    );

private:
    // Hantera inkommande statusmeddelanden
    static void handleEmptyStatus(uint8_t nodeId, uint8_t status);
    static void handlePassageStatus(uint8_t nodeId, uint16_t count);
    static void handleNodeStatus(uint8_t nodeId, uint8_t status);
};